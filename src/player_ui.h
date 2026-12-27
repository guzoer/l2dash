#pragma once
// Tampilan Sound Player (320x240). Bisa dirender di komputer.
#include <stdio.h>
#include <string.h>
#include "apps.h"
#include "mp3info.h"

#define SPEC_Y 56
#define SPEC_H 94
#define LIB_ROWS 5

struct PlayerView {
  const char *title;
  int index, count, sec, total, kbps, hz, volume;
  bool stereo, vbr, playing;
  const uint8_t *bars, *peaks;
};

// Potong teks agar muat selebar w
template <class G> void aFit(G &g, const char *s, int x, int y, int w, const lgfx::IFont *f, uint16_t col) {
  char b[80]; snprintf(b, sizeof b, "%s", s);
  g.setFont(f);
  int n = strlen(b);
  if (g.textWidth(b) > w)
    while (n > 1) {
      do n--; while (n > 1 && (b[n] & 0xC0) == 0x80);   // jangan memotong di tengah huruf UTF-8
      snprintf(b + n, sizeof b - n, "...");
      if (g.textWidth(b) <= w) break;
    }
  aText(g, b, x, y, f, col, middle_left);
}

template <class G> void renderSpectrum(G &g, const uint8_t *bars, const uint8_t *peaks) {
  g.fillRect(0, SPEC_Y, 272, SPEC_H, A_BG);
  for (int i = 0; i < SPEC_BARS; i++) {
    int x = 6 + i * 11, base = SPEC_Y + SPEC_H;
    g.fillRect(x, base - bars[i], 9, bars[i], i < 6 ? A_YEL : A_BLUE);
    if (peaks[i] > 2) g.fillRect(x, base - peaks[i], 9, 2, A_TXT);
  }
}

static inline void mmss(char *b, size_t n, int s) { snprintf(b, n, "%d:%02d", s / 60, s % 60); }

template <class G> void renderPlayer(G &g, const PlayerView &p) {
  const lgfx::IFont *b9 = &fonts::FreeSansBold9pt7b, *s = &fonts::DejaVu12;
  aButton(g, 4, 4, 68, 30, "Home");
  aFit(g, p.count ? p.title : "No MP3 in /music", 78, 19, 156, b9, A_TXT);
  aButton(g, 240, 4, 76, 30, "Library", A_ACC);
  char info[64] = "";
  if (p.count && p.hz) {
    char br[12];
    if (p.vbr) snprintf(br, sizeof br, "VBR"); else snprintf(br, sizeof br, "%dk", p.kbps);
    snprintf(info, sizeof info, "MP3 %s  %gk  %s   %d of %d", br, p.hz / 1000.0, p.stereo ? "stereo" : "mono", p.index + 1, p.count);
  }
  aText(g, info, 6, 46, s, A_DIM, middle_left);
  renderSpectrum(g, p.bars, p.peaks);
  aText(g, "150", 24, 158, s, A_DIM); aText(g, "400", 72, 158, s, A_DIM); aText(g, "1k", 130, 158, s, A_DIM);
  aText(g, "2.5k", 184, 158, s, A_DIM); aText(g, "6k", 238, 158, s, A_DIM);
  aButton(g, 276, 56, 40, 34, "+", A_ACC, A_TXT, &fonts::FreeSansBold12pt7b);
  char b[16]; snprintf(b, sizeof b, "%d%%", p.volume);
  aText(g, b, 296, 105, b9, A_TXT);
  aButton(g, 276, 120, 40, 34, "-", A_ACC, A_TXT, &fonts::FreeSansBold12pt7b);
  mmss(b, sizeof b, p.sec); aText(g, b, 4, 178, s, A_TXT, middle_left);
  mmss(b, sizeof b, p.total); aText(g, b, 316, 178, s, A_TXT, middle_right);
  int w = p.total > 0 ? 224 * (p.sec > p.total ? p.total : p.sec) / p.total : 0;
  g.fillRoundRect(48, 175, 224, 6, 3, A_CARD);
  g.fillRoundRect(48, 175, w, 6, 3, A_BLUE);
  g.fillCircle(48 + w, 178, 7, A_TXT);
  for (int i = 0; i < 6; i++) g.fillRoundRect(4 + i * 53, 196, 48, 40, 6, i == 2 ? A_ACC : A_CARD);
  int cy = 216;
  g.fillRect(17, cy - 7, 3, 14, A_TXT); g.fillTriangle(36, cy - 7, 36, cy + 7, 25, cy, A_TXT);
  aText(g, "-10", 81, cy, b9, A_TXT);
  if (p.playing) { g.fillRect(128, cy - 8, 5, 16, A_TXT); g.fillRect(138, cy - 8, 5, 16, A_TXT); }
  else g.fillTriangle(129, cy - 9, 129, cy + 9, 144, cy, A_TXT);
  aText(g, "+10", 187, cy, b9, A_TXT);
  g.fillTriangle(230, cy - 7, 230, cy + 7, 241, cy, A_TXT); g.fillRect(246, cy - 7, 3, 14, A_TXT);
  g.fillRect(286, cy - 7, 14, 14, A_TXT);
}

// names = judul untuk halaman ini (maksimal LIB_ROWS)
template <class G> void renderLibrary(G &g, const char *const *names, int shown, int current, int page, int pages, int sleepMin) {
  aButton(g, 4, 4, 68, 32, "Back");
  aText(g, "Library", 82, 20, &fonts::FreeSansBold9pt7b, A_TXT, middle_left);
  char b[24];
  if (sleepMin) snprintf(b, sizeof b, "Sleep: %d min", sleepMin); else snprintf(b, sizeof b, "Sleep: off");
  aButton(g, 188, 4, 128, 32, b);
  if (!shown) aText(g, "Put MP3 files in /music", 160, 110, &fonts::FreeSans9pt7b, A_DIM);
  for (int i = 0; i < shown; i++) {
    int y = 42 + i * 31;
    g.fillRoundRect(4, y, 312, 28, 6, i == current ? A_ACC : A_CARD);
    aFit(g, names[i], 14, y + 14, 292, &fonts::FreeSans9pt7b, A_TXT);
  }
  aButton(g, 4, 200, 100, 36, "Prev");
  snprintf(b, sizeof b, "%d / %d", page + 1, pages);
  aText(g, b, 160, 218, &fonts::DejaVu12, A_DIM);
  aButton(g, 216, 200, 100, 36, "Next");
}
