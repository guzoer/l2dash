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
static String netSsid, netPass;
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

static void netTask(void *) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(netSsid.c_str(), netPass.c_str());
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) delay(500);
  bool ok = false;
  if (WiFi.status() == WL_CONNECTED) {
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
  if (net.busy || !netSsid.length()) return;
  net.busy = true; netLat = lat; netLon = lon;
  if (xTaskCreate(netTask, "net", 12288, nullptr, 1, nullptr) != pdPASS) net.busy = false;
}
