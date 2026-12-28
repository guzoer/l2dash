#pragma once
// Wi-Fi sebentar: sinkron jam, ambil cuaca (Open-Meteo), lalu mati.
#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <time.h>
#include <esp_sntp.h>
#include <esp_timer.h>
#include "wifi_list.h"
#include "wifi_ui.h"

struct NetData {
  volatile bool hasWx = false, fresh = false, synced = false, busy = false, failed = false;
  int temp = 0, code = 0, rain = 0;
  uint32_t wxAt = 0;
  // prediksi per jam
  volatile int hN = 0;
  uint32_t hAt[25];
  int8_t hTemp[25];
  uint8_t hCode[25], hRain[25];
};
static NetData net;
static WifiList wifiSaved;             // diisi dari layar WiFi, disimpan di NVS
static WifiNet wifiFile = {"", ""};    // dari wifi.txt
static char netUsed[33] = "";          // jaringan terakhir yang berhasil
static bool haveNet() { return wifiSaved.n > 0 || wifiFile.ssid[0]; }
static double netLat, netLon;
// Diisi callback SNTP, jadi jawaban yang terlambat tetap tercatat
static volatile uint32_t ntpCount = 0;
static int64_t ntpTimeUs, ntpAtUs;
static void ntpArrived(struct timeval *tv) {
  ntpTimeUs = tv->tv_sec * 1000000LL + tv->tv_usec; ntpAtUs = esp_timer_get_time();
  ntpCount = ntpCount + 1; net.synced = true;
}

static bool httpGet(const String &url, String &body) {
  esp_http_client_config_t c = {};
  c.url = url.c_str();
  c.crt_bundle_attach = esp_crt_bundle_attach;   // sertifikat server diperiksa
  c.timeout_ms = 10000;
  esp_http_client_handle_t h = esp_http_client_init(&c);
  bool ok = false;
  if (h && esp_http_client_open(h, 0) == ESP_OK) {
    esp_http_client_fetch_headers(h);
    if (esp_http_client_get_status_code(h) == 200) {
      char buf[513]; int n; body = "";
      while ((n = esp_http_client_read(h, buf, 512)) > 0 && body.length() < 16000) { buf[n] = 0; body += buf; }
      ok = n == 0;
    }
  }
  if (h) esp_http_client_cleanup(h);
  return ok;
}

// Salinan untuk netTask, agar aman bila daftar diubah saat menyambung
static WifiNet netTry[WIFI_MAX + 1];
static int netTries = 0;

static bool wifiJoin(const WifiNet &w, int halfSecs) {
  WiFi.disconnect();
  WiFi.begin(w.ssid, w.pass[0] ? w.pass : nullptr);
  for (int i = 0; i < halfSecs && WiFi.status() != WL_CONNECTED; i++) delay(500);
  if (WiFi.status() != WL_CONNECTED) return false;
  snprintf(netUsed, sizeof netUsed, "%s", w.ssid);
  return true;
}
// Yang terlihat dicoba dulu (sinyal terkuat); sisanya mungkin tersembunyi
static bool wifiConnectAny() {
  if (netTries == 1) return wifiJoin(netTry[0], 40);
  int rssi[WIFI_MAX + 1];
  for (int i = 0; i < netTries; i++) rssi[i] = -1000;
  int n = WiFi.scanNetworks();
  for (int k = 0; k < n; k++)
    for (int i = 0; i < netTries; i++)
      if (WiFi.SSID(k) == netTry[i].ssid && WiFi.RSSI(k) > rssi[i]) rssi[i] = WiFi.RSSI(k);
  WiFi.scanDelete();
  bool done[WIFI_MAX + 1] = {};
  for (int t = 0; t < netTries; t++) {
    int best = -1;
    for (int i = 0; i < netTries; i++) if (!done[i] && (best < 0 || rssi[i] > rssi[best])) best = i;
    done[best] = true;
    if (wifiJoin(netTry[best], rssi[best] > -1000 ? 30 : 16)) return true;
  }
  return false;
}

// ---------- Scan untuk layar WiFi ----------
static ScanItem scanList[SCAN_MAX];
static volatile int scanN = 0;
static void scanTask(void *) {
  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks(), count = 0;
  for (int k = 0; k < n; k++) {
    String s = WiFi.SSID(k);
    if (!s.length() || s.length() > 32) continue;
    int at = 0;
    while (at < count && strcmp(scanList[at].ssid, s.c_str())) at++;
    if (at < count || count >= SCAN_MAX) continue;   // hasil sudah urut sinyal
    snprintf(scanList[count].ssid, 33, "%s", s.c_str());
    scanList[count].rssi = WiFi.RSSI(k);
    scanList[count++].open = WiFi.encryptionType(k) == WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete(); WiFi.mode(WIFI_OFF);
  scanN = count; net.fresh = true; net.busy = false;
  vTaskDelete(nullptr);
}
static bool scanStart() {
  if (net.busy) return false;
  net.busy = true; scanN = 0;
  if (xTaskCreate(scanTask, "scan", 6144, nullptr, 1, nullptr) != pdPASS) net.busy = false;
  return true;
}

static void netTask(void *) {
  WiFi.mode(WIFI_STA);
  bool ok = false;
  if (wifiConnectAny()) {
    uint32_t before = ntpCount;
    sntp_set_time_sync_notification_cb(ntpArrived);
    configTime(0, 0, "id.pool.ntp.org", "pool.ntp.org");
    for (int i = 0; i < 30 && ntpCount == before; i++) delay(500);
    String body;
    JsonDocument doc;
    String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(netLat, 4) + "&longitude=" + String(netLon, 4) +
                 "&current=temperature_2m,weather_code&hourly=temperature_2m,weather_code,precipitation_probability"
                 "&forecast_hours=25&timeformat=unixtime";
    if (httpGet(url, body) && !deserializeJson(doc, body) && doc["current"]["temperature_2m"].is<float>()) {
      net.temp = lroundf(doc["current"]["temperature_2m"].as<float>());
      net.code = doc["current"]["weather_code"] | 0;
      net.rain = doc["hourly"]["precipitation_probability"][0] | 0;
      JsonObject h = doc["hourly"];
      int n = 0;
      for (; n < 25 && h["time"][n].is<uint32_t>(); n++) {
        net.hAt[n] = h["time"][n].as<uint32_t>();
        net.hTemp[n] = lroundf(h["temperature_2m"][n] | 0.0f);
        net.hCode[n] = h["weather_code"][n] | 0;
        net.hRain[n] = h["precipitation_probability"][n] | 0;
      }
      net.hN = n;
      net.wxAt = millis(); net.hasWx = true; ok = true;
    }
  }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  net.failed = !ok; net.fresh = true; net.busy = false;
  vTaskDelete(nullptr);
}

static void netStart(double lat, double lon) {
  if (net.busy || !haveNet()) return;
  netTries = 0;
  for (int i = 0; i < wifiSaved.n; i++) netTry[netTries++] = wifiSaved.net[i];
  if (wifiFile.ssid[0] && wifiSaved.find(wifiFile.ssid) < 0) netTry[netTries++] = wifiFile;
  net.busy = true; netLat = lat; netLon = lon;
  if (xTaskCreate(netTask, "net", 12288, nullptr, 1, nullptr) != pdPASS) net.busy = false;
}
