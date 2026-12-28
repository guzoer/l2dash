#pragma once
// Layar utama 320x240. Dipisah agar bisa dirender di komputer (tools/preview.cpp).
#include <stdio.h>
#include <string.h>

struct HomeData {
  char date[32], clock[8], batt[8], city[40];
  int battPct;                 // -1 = tidak diketahui
  bool timeValid, mute;
  bool hasWx; int temp, code, rain;
  const char *wxNote;          // ditampilkan bila belum ada data
  char pt[5][6];               // Subuh, Dzuhur, Ashar, Maghrib, Isya
  int next;                    // 0..4, -1 = tidak ada
};

#define H_BG   0x10A5
#define H_CARD 0x1928
#define H_YEL  0xFE47
#define H_SUB  0x9D18
#define H_BLUE 0x6E5F

static inline const char *wxName(int c) {
  if (c == 0) return "Clear";
  if (c <= 2) return "Partly cloudy";
  if (c == 3) return "Cloudy";
  if (c <= 48) return "Fog";
  if (c <= 57) return "Drizzle";
  if (c <= 67) return "Rain";
  if (c <= 77) return "Snow";
  if (c <= 82) return "Showers";
  if (c <= 86) return "Snow";
  return "T-storms";
}

// Potong teks yang terlalu lebar untuk font yang sedang dipakai, diakhiri ".."
template <class G> const char *fitText(G &g, const char *s, int maxW) {
  static char b[64];
  snprintf(b, sizeof b, "%s", s);
  for (int n = strlen(b); n > 3 && g.textWidth(b) > maxW; n--) snprintf(b + n - 3, 3, "..");
  return b;
}

template <class G> void wxIcon(G &g, int x, int y, int code) {
  if (code <= 2) {   // matahari
    g.fillCircle(x + (code ? 8 : 0), y - (code ? 8 : 0), code ? 9 : 14, H_YEL);
    if (code == 0) return;
  }
  uint16_t c = 0xD6BC;
  g.fillCircle(x - 9, y + 1, 8, c); g.fillCircle(x + 1, y - 5, 12, c); g.fillCircle(x + 11, y + 1, 8, c);
  g.fillRoundRect(x - 17, y + 1, 37, 9, 4, c);
  if (code >= 95) {
    g.fillTriangle(x + 2, y + 10, x - 6, y + 21, x + 2, y + 19, H_YEL);
    g.fillTriangle(x, y + 18, x + 7, y + 17, x - 3, y + 30, H_YEL);
  } else if (code >= 51) {
    for (int i = -10; i <= 10; i += 10) g.drawWideLine(x + i, y + 15, x + i - 3, y + 23, 1.5f, H_BLUE);
  }
}

template <class G> void renderHome(G &g, const HomeData &d) {
  auto put = [&](const char *s, int x, int y, const lgfx::IFont *f, uint16_t col, textdatum_t dt) {
    g.setFont(f); g.setTextColor(col); g.setTextDatum(dt); g.drawString(s, x, y);
  };
  g.fillScreen(H_BG);
  put(d.timeValid ? d.date : "Clock not set", 10, 14, &fonts::FreeSansBold9pt7b, H_YEL, middle_left);
  if (d.mute) put("MUTE", 240, 14, &fonts::FreeSans9pt7b, 0xFD20, middle_right);
  put(d.batt, 280, 14, &fonts::FreeSans9pt7b, 0xFFFF, middle_right);
  g.drawRect(288, 6, 24, 12, 0xFFFF);
  if (d.battPct >= 0) g.fillRect(290, 8, 20 * d.battPct / 100, 8, d.battPct > 20 ? 0x07E0 : 0xF800);

  // jam besar
  g.setTextSize(1.35f);
  put(d.timeValid ? d.clock : "--:--", 97, 70, &fonts::FreeSansBold24pt7b, 0xFFFF, middle_center);
  g.setTextSize(1);
  g.setFont(&fonts::FreeSans9pt7b);
  put(fitText(g, d.city, 178), 97, 108, &fonts::FreeSans9pt7b, H_SUB, middle_center);

  // cuaca
  g.fillRoundRect(188, 28, 124, 96, 10, H_CARD);
  if (d.hasWx) {
    char b[24];
    wxIcon(g, 217, 50, d.code);
    snprintf(b, sizeof b, "%d", d.temp);
    put(b, 271, 58, &fonts::FreeSansBold18pt7b, 0xFFFF, middle_center);
    int w = g.textWidth(b);
    g.drawCircle(271 + w / 2 + 5, 47, 3, 0xFFFF); g.drawCircle(271 + w / 2 + 5, 47, 4, 0xFFFF);
    put(wxName(d.code), 250, 93, &fonts::FreeSansBold9pt7b, H_BLUE, middle_center);
    snprintf(b, sizeof b, "rain %d%%", d.rain);
    put(b, 250, 113, &fonts::FreeSans9pt7b, H_SUB, middle_center);
  } else {
    put("Weather", 250, 62, &fonts::FreeSansBold9pt7b, H_BLUE, middle_center);
    put(d.wxNote, 250, 86, &fonts::FreeSans9pt7b, H_SUB, middle_center);
  }

  // strip sholat
  static const char *N[5] = {"Fajr", "Dhuhr", "Asr", "Maghrib", "Isha"};
  g.fillRoundRect(8, 144, 304, 80, 10, H_CARD);
  for (int i = 0; i < 5; i++) {
    int x = 12 + i * 59;
    bool on = i == d.next;
    if (on) g.fillRoundRect(x + 2, 150, 56, 68, 8, H_YEL);
    put(N[i], x + 30, 170, &fonts::DejaVu12, on ? H_BG : H_SUB, middle_center);
    put(d.pt[i], x + 30, 197, &fonts::FreeSansBold9pt7b, on ? H_BG : 0xFFFF, middle_center);
  }
}
