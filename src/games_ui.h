#pragma once
// Tampilan menu Games, Minesweeper, Connect Four, dan Tic-Tac-Toe (320x240)
#include <stdio.h>
#include "apps.h"
#include "games.h"

struct Tally { int you = 0, cpu = 0, draw = 0; bool hard = false; };

template <class G> void renderGames(G &g) {
  aButton(g, 4, 4, 68, 32, "Home");
  aText(g, "Games", 82, 20, &fonts::FreeSansBold9pt7b, A_YEL, middle_left);
  const char *n[5] = {"Sudoku", "Minesweeper", "Connect Four", "Tic-Tac-Toe", "Chess"};
  for (int i = 0; i < 5; i++)
    aStripe(g, 8 + (i % 2) * 154, 46 + (i / 2) * 64, i == 4 ? 304 : 150, 58, n[i], i % 2 ? A_BLUE : A_YEL, &fonts::FreeSansBold9pt7b);
}

template <class G> void renderMines(G &g, const Mines &m) {
  const lgfx::IFont *b9 = &fonts::FreeSansBold9pt7b;
  for (int i = 0; i < 81; i++) {
    int x = 3 + (i % 9) * 26, y = 3 + (i / 9) * 26;
    bool boom = m.lost && m.mine[i];
    bool open = m.open[i] || boom;
    g.fillRoundRect(x + 1, y + 1, 24, 24, 3, boom && m.open[i] ? 0xF800 : open ? A_CARD : A_YEL);
    if (boom) g.fillCircle(x + 13, y + 13, 7, m.open[i] ? A_BG : 0xF800);
    else if (m.flag[i] || (m.won && m.mine[i])) {
      g.fillRect(x + 9, y + 6, 2, 15, A_BG);
      g.fillTriangle(x + 11, y + 6, x + 11, y + 14, x + 20, y + 10, 0xF800);
    } else if (open && m.count(i)) {
      char d[2] = {(char)('0' + m.count(i)), 0};
      aText(g, d, x + 13, y + 14, b9, m.count(i) == 1 ? A_BLUE : m.count(i) == 2 ? A_YEL : 0xF800);
    }
  }
  aButton(g, 242, 4, 75, 32, "Back");
  char b[16];
  if (m.won) aText(g, "You win!", 279, 54, b9, A_YEL);
  else if (m.lost) aText(g, "Boom!", 279, 54, b9, 0xF800);
  else { snprintf(b, sizeof b, "Mines %d", MINE_COUNT - m.flags()); aText(g, b, 279, 54, b9, A_TXT); }
  snprintf(b, sizeof b, "%02d:%02d", m.sec / 60, m.sec % 60);
  aText(g, b, 279, 76, &fonts::DejaVu12, A_DIM);
  aButton(g, 242, 94, 75, 44, "Dig", m.flagMode ? A_CARD : A_YEL, m.flagMode ? A_TXT : A_BG, b9);
  aButton(g, 242, 142, 75, 44, "Flag", m.flagMode ? A_YEL : A_CARD, m.flagMode ? A_BG : A_TXT, b9);
  aButton(g, 242, 204, 75, 32, "New", A_ACC);
}

template <class G> void sidePanel(G &g, int winner, bool cpuTurn, const Tally &t, int levelY, bool draws) {
  const lgfx::IFont *b9 = &fonts::FreeSansBold9pt7b, *s = &fonts::DejaVu12;
  aButton(g, 242, 4, 75, 32, "Back");
  if (winner == 1) { aText(g, "You", 279, 60, b9, A_YEL); aText(g, "win!", 279, 80, b9, A_YEL); }
  else if (winner == 2) { aText(g, "CPU", 279, 60, b9, A_BLUE); aText(g, "wins", 279, 80, b9, A_BLUE); }
  else if (winner == 3) aText(g, "Draw", 279, 70, b9, A_TXT);
  else if (cpuTurn) aText(g, "CPU...", 279, 70, b9, A_DIM);
  else { aText(g, "Your", 279, 60, b9, A_YEL); aText(g, "turn", 279, 80, b9, A_YEL); }
  char b[16];
  snprintf(b, sizeof b, "You  %d", t.you); aText(g, b, 279, 112, s, A_TXT);
  snprintf(b, sizeof b, "CPU  %d", t.cpu); aText(g, b, 279, 132, s, A_TXT);
  if (draws) { snprintf(b, sizeof b, "Draw %d", t.draw); aText(g, b, 279, 150, s, A_DIM); }
  aButton(g, 242, levelY, 75, 34, t.hard ? "Hard" : "Easy");
  aButton(g, 242, 204, 75, 32, "New", A_ACC);
}

// Panel samping mode berdua: t.you = kemenangan pemain 1, t.cpu = pemain 2
template <class G> void duoPanel(G &g, int winner, int turn, const Tally &t, const char *p1, const char *p2, uint16_t c1, uint16_t c2, int levelY) {
  const lgfx::IFont *b9 = &fonts::FreeSansBold9pt7b, *s = &fonts::DejaVu12;
  aButton(g, 242, 4, 75, 32, "Back");
  int who = winner ? winner : turn;
  if (winner == 3) aText(g, "Draw", 279, 70, b9, A_TXT);
  else {
    uint16_t col = who == 1 ? c1 : c2;
    aText(g, who == 1 ? p1 : p2, 279, 60, b9, col);
    aText(g, winner ? "wins!" : "turn", 279, 80, b9, col);
  }
  char b[16];
  snprintf(b, sizeof b, "%s  %d", p1, t.you); aText(g, b, 279, 112, s, c1);
  snprintf(b, sizeof b, "%s  %d", p2, t.cpu); aText(g, b, 279, 132, s, c2);
  snprintf(b, sizeof b, "Draw %d", t.draw); aText(g, b, 279, 150, s, A_DIM);
  aButton(g, 242, levelY, 75, 34, "2 Players");
  aButton(g, 242, 204, 75, 32, "New", A_ACC);
}

template <class G> void renderFour(G &g, const Four &f, const Tally &t, bool duo) {
  g.fillRoundRect(2, 20, 236, 206, 8, 0x1A33);
  for (int i = 0; i < 42; i++) {
    int x = 19 + (i % 7) * 33, y = 39 + (i / 7) * 33;
    g.fillCircle(x, y, 14, f.c[i] == 1 ? A_YEL : f.c[i] == 2 ? 0xF800 : A_BG);
  }
  if (f.winner == 1 || f.winner == 2)
    for (int k = 0; k < 4; k++) {   // tandai empat yang sebaris
      int i = f.line[k];
      g.fillCircle(19 + (i % 7) * 33, 39 + (i / 7) * 33, 5, A_TXT);
    }
  if (duo) duoPanel(g, f.winner, f.turn(), t, "Yellow", "Red", A_YEL, 0xF800, 162);
  else sidePanel(g, f.winner, f.cpuTurn, t, 162, false);
}

template <class G> void renderToe(G &g, const Toe &z, const Tally &t, bool duo) {
  for (int i = 0; i < 9; i++) {
    int x = 6 + (i % 3) * 76, y = 6 + (i / 3) * 76, cx = x + 36, cy = y + 36;
    bool win = (z.winner == 1 || z.winner == 2) && (i == z.line[0] || i == z.line[1] || i == z.line[2]);
    g.fillRoundRect(x, y, 72, 72, 8, win ? A_ACC : A_CARD);
    if (z.c[i] == 1)
      for (int k = -3; k <= 3; k++) {
        g.drawLine(cx - 20 + k, cy - 20, cx + 20 + k, cy + 20, A_YEL);
        g.drawLine(cx + 20 + k, cy - 20, cx - 20 + k, cy + 20, A_YEL);
      }
    if (z.c[i] == 2) g.fillArc(cx, cy, 24, 18, 0, 360, A_BLUE);
  }
  if (!duo) { sidePanel(g, z.winner, z.cpuTurn, t, 164, true); return; }
  duoPanel(g, z.winner, z.turn(), t, "X", "O", A_YEL, A_BLUE, 164);
}
