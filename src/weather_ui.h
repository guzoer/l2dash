#pragma once
// Prediksi cuaca 24 jam ke depan, 6 jam per halaman (320x240)
#include "apps.h"
#include "home.h"

struct HourWx { int hour, wday, temp, code, rain; };
struct HourView {
  const HourWx *h; int n, page;
  const char *city;
  const char *note;    // ditampilkan bila n == 0
  bool busy;
};
#define WX_COLS 6
static inline int wxPages(int n) { return n > 0 ? (n + WX_COLS - 1) / WX_COLS : 1; }

template <class G> void renderHours(G &g, const HourView &v) {
  static const char *DAY[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  aButton(g, 4, 4, 68, 32, "Back");
  aText(g, "Next 24 hours", 82, 20, &fonts::FreeSansBold9pt7b, H_YEL, middle_left);
  const char *city = v.city;   // ruang sempit: tanpa awalan
  if (!strncmp(city, "Kota ", 5) || !strncmp(city, "Kab. ", 5)) city += 5;
  g.setFont(&fonts::DejaVu12);
  aText(g, fitText(g, city, 96), 314, 20, &fonts::DejaVu12, H_SUB, middle_right);
  if (!v.n) aText(g, v.note, 160, 120, &fonts::FreeSans9pt7b, H_SUB);
  for (int i = 0; i < WX_COLS && v.page * WX_COLS + i < v.n; i++) {
    int k = v.page * WX_COLS + i, x = 5 + i * 52, cx = x + 24;
    const HourWx &w = v.h[k];
    bool now = k == 0;
    uint16_t txt = now ? H_BG : 0xFFFF;
    g.fillRoundRect(x, 42, 50, 156, 8, now ? H_YEL : H_CARD);
    char b[12];
    if (now) snprintf(b, sizeof b, "Now");
    else if (w.hour == 0) snprintf(b, sizeof b, "%s", DAY[w.wday]);   // ganti hari
    else snprintf(b, sizeof b, "%02d:00", w.hour);
    aText(g, b, cx + 1, 56, &fonts::DejaVu12, now ? H_BG : w.hour == 0 ? H_YEL : H_SUB);
    if (now) g.fillRoundRect(x + 3, 68, 44, 54, 6, H_CARD);
    wxIcon(g, cx - 1, w.code <= 2 ? 96 : 90, w.code);
    snprintf(b, sizeof b, "%d", w.temp);
    aText(g, b, cx - 2, 141, &fonts::FreeSansBold12pt7b, txt);
    int tw = g.textWidth(b);
    g.drawCircle(cx - 2 + tw / 2 + 4, 134, 2, txt);
    snprintf(b, sizeof b, "%d%%", w.rain);
    aText(g, b, cx + 1, 166, &fonts::DejaVu12, now ? H_BG : H_BLUE);
    g.fillRoundRect(x + 8, 180, 34, 8, 3, H_BG);
    if (w.rain) g.fillRoundRect(x + 8, 180, 34 * w.rain / 100 + 1, 8, 3, H_BLUE);
  }
  bool prev = v.page > 0, next = v.page + 1 < wxPages(v.n);
  aButton(g, 5, 204, 96, 32, "< Earlier", A_CARD, prev ? A_TXT : 0x4A72);
  aButton(g, 112, 204, 96, 32, v.busy ? "Updating" : "Refresh");
  aButton(g, 219, 204, 96, 32, "Later >", next ? A_ACC : A_CARD, next ? A_TXT : 0x4A72);
}
