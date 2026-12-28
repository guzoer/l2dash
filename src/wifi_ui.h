#pragma once
// Layar WiFi: daftar tersimpan, hasil scan, dan papan ketik (320x240)
#include "apps.h"
#include "home.h"
#include "wifi_list.h"

struct ScanItem { char ssid[33]; int8_t rssi; bool open; };
#define SCAN_MAX 20
#define SCAN_ROWS 4

template <class G> void wifiHead(G &g, const char *title, const char *back) {
  aButton(g, 4, 4, 68, 32, back);
  aText(g, title, 82, 20, &fonts::FreeSansBold9pt7b, A_YEL, middle_left);
}
template <class G> void wifiRow(G &g, int y, const char *name, const char *info, int bars, bool mark) {
  g.fillRoundRect(4, y, 312, 34, 6, A_CARD);
  if (mark) g.fillRoundRect(9, y + 6, 5, 22, 2, A_ACC);
  g.setFont(&fonts::FreeSans9pt7b);
  aText(g, fitText(g, name, bars >= 0 ? 180 : 140), 22, y + 17, &fonts::FreeSans9pt7b, A_TXT, middle_left);
  if (info) aText(g, info, bars >= 0 ? 266 : 250, y + 17, &fonts::DejaVu12, A_DIM, middle_right);
  if (bars >= 0)
    for (int i = 0; i < 4; i++) g.fillRect(284 + i * 6, y + 23 - i * 4, 4, 4 + i * 4, i < bars ? A_BLUE : 0x3A51);
}

// fileSsid: jaringan dari wifi.txt (tidak bisa dihapus dari sini), "" bila tidak ada
template <class G> void renderWifi(G &g, const WifiList &w, const char *fileSsid, const char *used, int sure, const char *status) {
  wifiHead(g, "WiFi", "Back");
  int y = 42;
  for (int i = 0; i < w.n; i++, y += 36) {
    wifiRow(g, y, w.net[i].ssid, !strcmp(used, w.net[i].ssid) ? "last used" : "saved", -1, !strcmp(used, w.net[i].ssid));
    aButton(g, 258, y + 3, 54, 28, sure == i ? "Sure?" : "Delete", sure == i ? A_WARN : 0x3A51, sure == i ? A_BG : A_TXT);
  }
  if (fileSsid[0] && w.find(fileSsid) < 0 && y < 186)
    wifiRow(g, y, fileSsid, "wifi.txt", -1, !strcmp(used, fileSsid));
  else if (!w.n) aText(g, "No network saved yet", 160, 100, &fonts::FreeSans9pt7b, A_DIM);
  aText(g, status, 160, 190, &fonts::DejaVu12, A_DIM);
  aButton(g, 4, 200, 154, 36, "Add network", A_ACC);
  aButton(g, 162, 200, 154, 36, "Connect now");
}

template <class G> void renderScan(G &g, const ScanItem *s, int n, int page, bool busy, const WifiList &w) {
  wifiHead(g, "Choose network", "Back");
  if (busy) aText(g, "Scanning...", 160, 115, &fonts::FreeSans9pt7b, A_DIM);
  else if (!n) aText(g, "Nothing found (2.4 GHz only)", 160, 115, &fonts::FreeSans9pt7b, A_DIM);
  for (int i = 0; !busy && i < SCAN_ROWS && page * SCAN_ROWS + i < n; i++) {
    const ScanItem &it = s[page * SCAN_ROWS + i];
    int bars = it.rssi > -55 ? 4 : it.rssi > -67 ? 3 : it.rssi > -78 ? 2 : 1;
    wifiRow(g, 42 + i * 38, it.ssid, w.find(it.ssid) >= 0 ? "saved" : it.open ? "open" : nullptr, bars, false);
  }
  aButton(g, 4, 198, 102, 36, "Rescan");
  aButton(g, 109, 198, 102, 36, "Type name");
  aButton(g, 214, 198, 102, 36, "Next >");
}

// ---------- Papan ketik ----------
struct Keyboard {
  char text[64] = "";
  int max = 63;
  bool shift = false, sym = false, hide = false;
  void start(int m) { text[0] = 0; max = m; shift = sym = hide = false; }
};
static inline const char *kbRow(const Keyboard &k, int r) {
  static const char *lo[4] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
  static const char *up[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
  static const char *sy[4] = {"!@#$%^&*()", "-_=+[]{}\\|", ";:'\"<>/?,", "`~."};
  return (k.sym ? sy : k.shift ? up : lo)[r];
}
// Posisi tombol pertama di baris r
static inline int kbLeft(const Keyboard &k, int r) {
  return r == 3 ? (k.sym ? 112 : 48) : (320 - (int)strlen(kbRow(k, r)) * 32) / 2;
}
// Terapkan sentuhan pada papan ketik; true bila sentuhan mengenai tombol
static inline bool kbTap(Keyboard &k, int x, int y) {
  int len = strlen(k.text);
  auto put = [&](char c) { if (len < k.max) { k.text[len] = c; k.text[len + 1] = 0; } };
  if (y >= 42 && y < 80 && x >= 260) { k.hide = !k.hide; return true; }
  if (y < 84) return false;
  if (y >= 208) {
    if (x < 73) k.sym = !k.sym;
    else if (x < 247) put(' ');
    else put('.');
    return true;
  }
  int r = (y - 84) / 31;
  if (r == 3 && x < 47) { if (!k.sym) k.shift = !k.shift; return true; }
  if (r == 3 && x >= 272) { if (len) k.text[len - 1] = 0; return true; }
  const char *row = kbRow(k, r);
  int i = (x - kbLeft(k, r)) / 32;
  if (x >= kbLeft(k, r) && i < (int)strlen(row)) put(row[i]);
  return true;
}
template <class G> void renderKeyboard(G &g, const Keyboard &k, const char *title, const char *action, const char *hint) {
  const lgfx::IFont *b9 = &fonts::FreeSansBold9pt7b;
  aButton(g, 4, 4, 68, 32, "Back");
  g.setFont(b9);
  aText(g, fitText(g, title, 158), 82, 20, b9, A_YEL, middle_left);
  aButton(g, 248, 4, 68, 32, action, A_ACC);
  g.fillRoundRect(4, 42, 252, 36, 6, A_CARD);
  char b[66];
  int len = strlen(k.text);
  if (k.hide) { memset(b, '*', len); b[len] = 0; } else strcpy(b, k.text);
  strcat(b, "_");
  g.setFont(b9);
  const char *shown = b;
  while (*shown && g.textWidth(shown) > 232) shown++;   // tampilkan bagian akhir
  if (len) aText(g, shown, 14, 60, b9, A_TXT, middle_left);
  else aText(g, hint, 14, 60, &fonts::DejaVu12, A_DIM, middle_left);
  aButton(g, 260, 42, 56, 36, k.hide ? "Show" : "Hide");
  for (int r = 0; r < 4; r++) {
    const char *row = kbRow(k, r);
    for (int i = 0; row[i]; i++) {
      char c[2] = {row[i], 0};
      aButton(g, kbLeft(k, r) + i * 32 + 1, 84 + r * 31, 30, 29, c, A_CARD, A_TXT, b9);
    }
  }
  if (!k.sym) aButton(g, 1, 177, 45, 29, "Shift", k.shift ? A_ACC : 0x3A51);
  aButton(g, 273, 177, 46, 29, "Del", 0x3A51);
  aButton(g, 1, 209, 70, 30, k.sym ? "abc" : "#+=", 0x3A51);
  aButton(g, 75, 209, 170, 30, "space");
  aButton(g, 249, 209, 70, 30, ".", 0x3A51);
}
