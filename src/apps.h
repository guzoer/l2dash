#pragma once
// Tampilan Menu, Calculator, Pomodoro, dan Sudoku (320x240). Bisa dirender di komputer.
#include <stdio.h>
#include "calc.h"
#include "sudoku.h"

#define A_CARD 0x1928   // tema sama dengan layar utama
#define A_ACC  0x2D6B
#define A_DIM  0x9D18
#define A_WARN 0xFD20
#define A_YEL  0xFE47
#define A_BLUE 0x6E5F
#define A_TXT  0xFFFF
#define A_BG   0x10A5

template <class G>
void aText(G &g, const char *s, int x, int y, const lgfx::IFont *f, uint16_t col, textdatum_t d = middle_center) {
  g.setFont(f); g.setTextColor(col); g.setTextDatum(d); g.drawString(s, x, y);
}
template <class G>
void aButton(G &g, int x, int y, int w, int h, const char *s, uint16_t col = A_CARD, uint16_t txt = A_TXT,
             const lgfx::IFont *f = &fonts::FreeSans9pt7b) {
  g.fillRoundRect(x, y, w, h, 6, col);
  aText(g, s, x + w / 2, y + h / 2, f, txt);
}

// Tombol menu dengan garis warna di kiri
template <class G>
void aStripe(G &g, int x, int y, int w, int h, const char *s, uint16_t stripe, const lgfx::IFont *f = &fonts::FreeSans9pt7b,
             uint16_t col = A_CARD, uint16_t txt = A_TXT) {
  g.fillRoundRect(x, y, w, h, 8, col);
  g.fillRoundRect(x + 6, y + 9, 5, h - 18, 2, stripe);
  aText(g, s, x + w / 2 + 5, y + h / 2, f, txt);
}

// ---------- Menu: dua kolom ----------
template <class G> void renderMenu(G &g, bool mute) {
  aButton(g, 4, 4, 68, 32, "Home");
  aText(g, "Menu", 82, 20, &fonts::FreeSansBold9pt7b, A_YEL, middle_left);
  const char *lab[8] = {"Prayer Times", "Select City", "Calculator", "Pomodoro", "Games", "Player", "Settings",
                        mute ? "Mute: ON" : "Mute: off"};
  for (int i = 0; i < 8; i++) {
    bool m = i == 7 && mute;
    aStripe(g, 8 + (i % 2) * 154, 46 + (i / 2) * 48, 150, 42, lab[i], m ? A_BG : i % 2 ? A_BLUE : A_YEL,
            &fonts::FreeSans9pt7b, m ? A_WARN : A_CARD, m ? A_BG : A_TXT);
  }
}

// ---------- Calculator ----------
static const char CALC_KEYS[21] = "CD%/789*456-123+N0.=";

template <class G> void renderCalc(G &g, const Calc &c) {
  aButton(g, 4, 4, 54, 54, "Home");
  g.fillRoundRect(62, 4, 254, 54, 6, A_CARD);
  g.setFont(&fonts::FreeSansBold24pt7b);
  bool big = g.textWidth(c.entry) <= 222;   // angka panjang memakai huruf lebih kecil
  if (c.op) { char o[2] = {c.op == '*' ? 'x' : c.op, 0}; aText(g, o, 72, 15, &fonts::FreeSansBold9pt7b, A_YEL); }
  aText(g, c.entry, 308, 32, big ? &fonts::FreeSansBold24pt7b : &fonts::FreeSansBold18pt7b, A_TXT, middle_right);
  for (int i = 0; i < 20; i++) {
    char k = CALC_KEYS[i], one[2] = {k, 0};
    const char *s = k == 'D' ? "DEL" : k == 'N' ? "+/-" : k == '*' ? "x" : one;
    uint16_t col = k == '=' ? A_YEL : (i % 4 == 3) ? A_ACC : i < 3 ? 0x3A51 : A_CARD;
    aButton(g, 4 + (i % 4) * 79, 64 + (i / 4) * 35, 75, 33, s, col, k == '=' ? A_BG : A_TXT, &fonts::FreeSansBold12pt7b);
  }
}

// ---------- Pomodoro ----------
struct PomoView {
  int left, total;   // detik
  bool running, isBreak;
  int focusMin, done, customMin;
};
static const int POMO_MIN[2] = {15, 25};
#define POMO_LO 1
#define POMO_HI 90
// Slider: x 72..248 mewakili POMO_LO..POMO_HI menit
static inline int pomoFromX(int x) {
  int v = POMO_LO + ((x - 72) * (POMO_HI - POMO_LO) + 88) / 176;
  return v < POMO_LO ? POMO_LO : v > POMO_HI ? POMO_HI : v;
}

template <class G> void renderPomo(G &g, const PomoView &p) {
  aButton(g, 4, 4, 68, 32, "Home");
  aText(g, p.isBreak ? "Break" : "Focus", 82, 20, &fonts::FreeSansBold9pt7b, p.isBreak ? A_BLUE : A_YEL, middle_left);
  char b[24];
  snprintf(b, sizeof b, "Done: %d", p.done);
  aText(g, b, 310, 20, &fonts::FreeSans9pt7b, A_DIM, middle_right);
  // cincin 12 segmen, berkurang seiring waktu
  int lit = (p.left * 12 + p.total - 1) / p.total;
  for (int i = 0; i < 12; i++)
    g.fillArc(108, 138, 92, 78, 270 + i * 30 + 2, 270 + i * 30 + 28,
              i < lit ? (uint16_t)(p.isBreak ? A_BLUE : A_YEL) : (uint16_t)A_CARD);
  snprintf(b, sizeof b, "%02d:%02d", p.left / 60, p.left % 60);
  aText(g, b, 108, 138, &fonts::FreeSansBold24pt7b, A_TXT);
  for (int i = 0; i < 2; i++) {
    snprintf(b, sizeof b, "%d min", POMO_MIN[i]);
    aButton(g, 214, 46 + i * 38, 102, 34, b, p.focusMin == POMO_MIN[i] ? A_ACC : A_CARD);
  }
  snprintf(b, sizeof b, "%d min *", p.customMin);   // * = bisa diubah
  bool custom = p.focusMin != POMO_MIN[0] && p.focusMin != POMO_MIN[1];
  aButton(g, 214, 122, 102, 34, b, custom ? A_ACC : A_CARD);
  aButton(g, 214, 162, 102, 36, p.running ? "Pause" : "Start", A_YEL, A_BG, &fonts::FreeSansBold9pt7b);
  aButton(g, 214, 202, 102, 34, "Reset");
}

template <class G> void renderPomoSet(G &g, int min) {
  aButton(g, 4, 4, 68, 32, "Back");
  aText(g, "Custom focus", 82, 20, &fonts::FreeSansBold9pt7b, A_YEL, middle_left);
  char b[8]; snprintf(b, sizeof b, "%d", min);
  g.setTextSize(1.35f); aText(g, b, 160, 78, &fonts::FreeSansBold24pt7b, A_TXT); g.setTextSize(1);
  aText(g, "minutes", 160, 114, &fonts::FreeSans9pt7b, A_DIM);
  aButton(g, 8, 132, 46, 44, "-", A_CARD, A_TXT, &fonts::FreeSansBold18pt7b);
  aButton(g, 266, 132, 46, 44, "+", A_CARD, A_TXT, &fonts::FreeSansBold18pt7b);
  int kx = 72 + (min - POMO_LO) * 176 / (POMO_HI - POMO_LO);
  g.fillRoundRect(68, 150, 184, 8, 4, A_CARD);
  g.fillRoundRect(68, 150, kx - 68, 8, 4, A_YEL);
  g.fillCircle(kx, 154, 13, A_TXT);
  aText(g, "1", 72, 178, &fonts::FreeSans9pt7b, A_DIM);
  aText(g, "90", 248, 178, &fonts::FreeSans9pt7b, A_DIM);
  aButton(g, 60, 196, 200, 40, "Set", A_YEL, A_BG, &fonts::FreeSansBold9pt7b);
}

// ---------- Sudoku ----------
#define SDK_X 3
#define SDK_Y 3
#define SDK_C 26
static const char *SDK_LEVEL[3] = {"Easy", "Medium", "Hard"};

template <class G> void renderSudoku(G &g, const Sudoku &s, int sel) {
  int selVal = sel >= 0 ? s.cell[sel] : 0;
  for (int i = 0; i < 81; i++) {
    int x = SDK_X + (i % 9) * SDK_C, y = SDK_Y + (i / 9) * SDK_C;
    uint16_t bg = i == sel ? A_ACC : (selVal && s.cell[i] == selVal) ? 0x3A0E : s.given[i] ? 0x220D : A_BG;
    g.fillRect(x, y, SDK_C, SDK_C, bg);
    g.drawRect(x, y, SDK_C + 1, SDK_C + 1, 0x4A72);
    if (s.cell[i]) {
      char d[2] = {(char)('0' + s.cell[i]), 0};
      uint16_t col = sdkConflict(s, i) ? 0xF800 : s.given[i] ? A_TXT : A_BLUE;
      aText(g, d, x + SDK_C / 2 + 1, y + SDK_C / 2 + 1, &fonts::FreeSansBold9pt7b, col);
    }
  }
  for (int i = 0; i <= 9; i += 3) {   // garis kotak 3x3 lebih tebal
    g.fillRect(SDK_X + i * SDK_C - 1, SDK_Y, 2, 9 * SDK_C, A_TXT);
    g.fillRect(SDK_X, SDK_Y + i * SDK_C - 1, 9 * SDK_C, 2, A_TXT);
  }
  aButton(g, 242, 4, 75, 30, "Home");
  for (int i = 0; i < 10; i++) {
    char d[4];
    if (i < 9) snprintf(d, sizeof d, "%d", i + 1); else snprintf(d, sizeof d, "DEL");
    aButton(g, 242 + (i % 2) * 39, 40 + (i / 2) * 32, 36, 29, d, A_CARD, A_TXT, &fonts::FreeSansBold9pt7b);
  }
  if (sdkSolved(s)) aButton(g, 242, 204, 75, 32, "Solved!", A_YEL, A_BG);
  else aButton(g, 242, 204, 75, 32, "New", A_ACC);
}

template <class G> void renderSudokuMenu(G &g, const Sudoku &s) {
  aButton(g, 4, 4, 68, 32, "Home");
  aText(g, "Sudoku", 82, 20, &fonts::FreeSansBold9pt7b, A_YEL, middle_left);
  for (int i = 0; i < 3; i++) {
    char b[24]; snprintf(b, sizeof b, "New: %s", SDK_LEVEL[i]);
    aButton(g, 40, 48 + i * 46, 240, 40, b);
  }
  if (s.ready && !sdkSolved(s)) aButton(g, 40, 188, 240, 40, "Continue", A_ACC);
}
