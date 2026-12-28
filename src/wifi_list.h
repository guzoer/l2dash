#pragma once
// Daftar jaringan WiFi tersimpan. Tanpa Arduino agar bisa dites.
#include <string.h>
#include <stdio.h>

#define WIFI_MAX 4
struct WifiNet { char ssid[33], pass[64]; };
struct WifiList {
  int n = 0;
  WifiNet net[WIFI_MAX] = {};
  int find(const char *ssid) const {
    for (int i = 0; i < n; i++) if (!strcmp(net[i].ssid, ssid)) return i;
    return -1;
  }
  // Ganti sandi bila sudah ada; false bila penuh
  bool add(const char *ssid, const char *pass) {
    if (!ssid[0]) return false;
    int i = find(ssid);
    if (i < 0) { if (n >= WIFI_MAX) return false; i = n++; }
    snprintf(net[i].ssid, sizeof net[i].ssid, "%s", ssid);
    snprintf(net[i].pass, sizeof net[i].pass, "%s", pass);
    return true;
  }
  void remove(int i) {
    if (i < 0 || i >= n) return;
    for (; i < n - 1; i++) net[i] = net[i + 1];
    n--;
  }
};
