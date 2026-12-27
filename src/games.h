#pragma once
// Logika Minesweeper, Connect Four, dan Tic-Tac-Toe. Tanpa Arduino agar bisa dites.
#include <stdint.h>
#include <string.h>
#include <initializer_list>

typedef uint32_t (*GameRng)();
static void (*gameTick)() = nullptr;   // dipanggil saat CPU berpikir, agar musik tidak putus

// ---------- Minesweeper 9x9 ----------
#define MINE_W 9
#define MINE_COUNT 10
struct Mines {
  bool mine[81] = {0}, open[81] = {0}, flag[81] = {0};
  bool placed = false, lost = false, won = false, flagMode = false;
  int sec = 0;

  static bool near(int a, int b) {
    int dr = a / 9 - b / 9, dc = a % 9 - b % 9;
    return dr >= -1 && dr <= 1 && dc >= -1 && dc <= 1;
  }
  int count(int i) const {
    int n = 0;
    for (int j = 0; j < 81; j++) n += j != i && near(i, j) && mine[j];
    return n;
  }
  int flags() const { int n = 0; for (int i = 0; i < 81; i++) n += flag[i]; return n; }
  void reset() { *this = Mines(); }
  // Ranjau dipasang setelah ketukan pertama, jauh dari kotak itu
  void place(int first, GameRng rnd) {
    for (int n = 0; n < MINE_COUNT;) {
      int i = rnd() % 81;
      if (!mine[i] && !near(i, first)) { mine[i] = true; n++; }
    }
    placed = true;
  }
  void reveal(int i) {
    if (open[i] || flag[i]) return;
    open[i] = true;
    if (mine[i] || count(i)) return;
    for (int j = 0; j < 81; j++) if (near(i, j)) reveal(j);
  }
  void tap(int i, GameRng rnd) {
    if (lost || won || open[i]) return;
    if (flagMode) { flag[i] = !flag[i]; return; }
    if (flag[i]) return;
    if (!placed) place(i, rnd);
    reveal(i);
    if (mine[i]) { lost = true; return; }
    int closed = 0;
    for (int j = 0; j < 81; j++) closed += !open[j];
    won = closed == MINE_COUNT;
  }
};

// ---------- Connect Four: 1 = pemain, 2 = CPU ----------
struct Four {
  uint8_t c[42] = {0};            // baris 0 di atas
  int winner = 0;                 // 1, 2, atau 3 = seri
  int8_t line[4] = {-1, -1, -1, -1};
  bool cpuTurn = false;

  void reset() { *this = Four(); }
  // giliran dalam mode berdua: kuning (1) selalu mulai
  int turn() const {
    int n = 0; for (int i = 0; i < 42; i++) n += c[i] == 1 ? 1 : c[i] == 2 ? -1 : 0;
    return n > 0 ? 2 : 1;
  }
  int drop(int col, int who) {
    for (int r = 5; r >= 0; r--) if (!c[r * 7 + col]) { c[r * 7 + col] = who; return r * 7 + col; }
    return -1;
  }
  // Cari empat sebaris; mengembalikan pemiliknya
  int findWin(int8_t *out) const {
    static const int D[4][2] = {{0, 1}, {1, 0}, {1, 1}, {1, -1}};
    for (int r = 0; r < 6; r++) for (int k = 0; k < 7; k++) {
      int who = c[r * 7 + k];
      if (!who) continue;
      for (auto &d : D) {
        int er = r + 3 * d[0], ek = k + 3 * d[1], n = 1;
        if (er >= 6 || ek < 0 || ek >= 7) continue;
        while (n < 4 && c[(r + n * d[0]) * 7 + k + n * d[1]] == who) n++;
        if (n == 4) {
          if (out) for (int j = 0; j < 4; j++) out[j] = (r + j * d[0]) * 7 + k + j * d[1];
          return who;
        }
      }
    }
    return 0;
  }
  bool full() const { for (int k = 0; k < 7; k++) if (!c[k]) return false; return true; }
  // Jalankan langkah; false bila kolom penuh atau game sudah selesai
  bool play(int col, int who) {
    if (winner || drop(col, who) < 0) return false;
    winner = findWin(line);
    if (!winner && full()) winner = 3;
    cpuTurn = !winner && who == 1;
    return true;
  }
  // Nilai posisi dari sudut pandang `who`
  int score(int who) const {
    static const int D[4][2] = {{0, 1}, {1, 0}, {1, 1}, {1, -1}};
    int s = 0;
    for (int r = 0; r < 6; r++) {
      s += c[r * 7 + 3] == who ? 3 : c[r * 7 + 3] ? -3 : 0;
      for (int k = 0; k < 7; k++) for (auto &d : D) {
        int er = r + 3 * d[0], ek = k + 3 * d[1];
        if (er >= 6 || ek < 0 || ek >= 7) continue;
        int mine = 0, other = 0;
        for (int n = 0; n < 4; n++) {
          int v = c[(r + n * d[0]) * 7 + k + n * d[1]];
          if (v == who) mine++; else if (v) other++;
        }
        if (!other) s += mine == 3 ? 40 : mine == 2 ? 6 : 0;
        if (!mine) s -= other == 3 ? 50 : other == 2 ? 6 : 0;
      }
    }
    return s;
  }
  int search(int who, int depth, int a, int b) {
    static const int ORDER[7] = {3, 2, 4, 1, 5, 0, 6};
    if (gameTick && depth >= 2) gameTick();
    bool any = false;
    for (int col : ORDER) {
      int i = drop(col, who);
      if (i < 0) continue;
      any = true;
      int v = findWin(nullptr) ? 100000 + depth : depth <= 1 ? score(who) : -search(3 - who, depth - 1, -b, -a);
      c[i] = 0;
      if (v > a) a = v;
      if (a >= b) break;
    }
    return any ? a : 0;
  }
  int cpuMove(bool hard, GameRng rnd) {
    static const int ORDER[7] = {3, 2, 4, 1, 5, 0, 6};
    // menang langsung, lalu cegah kemenangan pemain
    for (int who : {2, 1})
      for (int col : ORDER) {
        int i = drop(col, who);
        if (i < 0) continue;
        bool w = findWin(nullptr) == who;
        c[i] = 0;
        if (w) return col;
      }
    if (!hard) { int col; do col = rnd() % 7; while (c[col]); return col; }
    int best = -1000000, pick = -1;
    for (int col : ORDER) {
      int i = drop(col, 2);
      if (i < 0) continue;
      int v = -search(1, 4, -1000000, -best);
      c[i] = 0;
      if (v > best) { best = v; pick = col; }
    }
    return pick;
  }
};

// ---------- Tic-Tac-Toe: 1 = pemain (X), 2 = CPU (O) ----------
struct Toe {
  uint8_t c[9] = {0};
  int winner = 0;                 // 1, 2, atau 3 = seri
  int8_t line[3] = {-1, -1, -1};
  bool cpuTurn = false;

  void reset() { *this = Toe(); }
  // giliran dalam mode berdua: X selalu mulai
  int turn() const {
    int n = 0; for (int i = 0; i < 9; i++) n += c[i] == 1 ? 1 : c[i] == 2 ? -1 : 0;
    return n > 0 ? 2 : 1;
  }
  int findWin(int8_t *out) const {
    static const int L[8][3] = {{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};
    for (auto &l : L)
      if (c[l[0]] && c[l[0]] == c[l[1]] && c[l[0]] == c[l[2]]) {
        if (out) for (int j = 0; j < 3; j++) out[j] = l[j];
        return c[l[0]];
      }
    return 0;
  }
  bool full() const { for (int i = 0; i < 9; i++) if (!c[i]) return false; return true; }
  bool play(int i, int who) {
    if (winner || c[i]) return false;
    c[i] = who;
    winner = findWin(line);
    if (!winner && full()) winner = 3;
    cpuTurn = !winner && who == 1;
    return true;
  }
  int search(int who) {
    int best = -100;
    for (int i = 0; i < 9; i++) {
      if (c[i]) continue;
      c[i] = who;
      int v = findWin(nullptr) ? 10 : full() ? 0 : -search(3 - who);
      c[i] = 0;
      if (v > best) best = v;
    }
    return best;
  }
  int cpuMove(bool hard, GameRng rnd) {
    for (int who : {2, 1}) {
      if (!hard && who == 1 && rnd() % 2) continue;   // Easy kadang lupa menghalangi
      for (int i = 0; i < 9; i++) {
        if (c[i]) continue;
        c[i] = who; bool w = findWin(nullptr) == who; c[i] = 0;
        if (w) return i;
      }
    }
    int best = -100, n = 0, pick[9];
    for (int i = 0; i < 9; i++) {
      if (c[i]) continue;
      int v = 0;
      if (hard) { c[i] = 2; v = findWin(nullptr) ? 10 : full() ? 0 : -search(1); c[i] = 0; }
      if (v > best) { best = v; n = 0; }
      if (v == best) pick[n++] = i;
    }
    return n ? pick[rnd() % n] : -1;
  }
};
