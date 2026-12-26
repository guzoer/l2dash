#pragma once
// Pembuat teka-teki Sudoku dengan satu solusi. Tanpa Arduino agar bisa dites.
#include <stdint.h>
#include <string.h>

struct Sudoku {
  uint8_t given[81] = {0};   // angka bawaan
  uint8_t cell[81] = {0};    // isi papan sekarang
  uint8_t sol[81] = {0};     // solusi
  uint8_t level = 0;         // 0 mudah, 1 sedang, 2 sulit
  uint8_t ready = 0;
};

typedef uint32_t (*SudokuRng)();

// Kandidat angka (bit 1..9) untuk kotak i
static inline uint16_t sdkCandidates(const uint8_t *g, int i) {
  int r = i / 9, c = i % 9, br = r / 3 * 3, bc = c / 3 * 3;
  uint16_t used = 0;
  for (int k = 0; k < 9; k++)
    used |= 1 << g[r * 9 + k] | 1 << g[k * 9 + c] | 1 << g[(br + k / 3) * 9 + bc + k % 3];
  return 0x3FE & ~used;
}

// Backtracking, mulai dari kotak dengan kandidat paling sedikit.
// Menghitung solusi sampai `limit`. Bila rnd diisi, urutan angka diacak.
static int sdkSolve(uint8_t *g, int limit, SudokuRng rnd) {
  int best = -1, bestN = 10;
  uint16_t bestM = 0;
  for (int i = 0; i < 81 && bestN > 1; i++) {
    if (g[i]) continue;
    uint16_t m = sdkCandidates(g, i);
    int n = __builtin_popcount(m);
    if (n < bestN) { best = i; bestN = n; bestM = m; }
  }
  if (best < 0) return 1;
  uint8_t d[9]; int n = 0;
  for (int v = 1; v <= 9; v++) if (bestM & 1 << v) d[n++] = v;
  if (rnd)
    for (int i = n - 1; i > 0; i--) { int j = rnd() % (i + 1); uint8_t t = d[i]; d[i] = d[j]; d[j] = t; }
  int found = 0;
  for (int i = 0; i < n && found < limit; i++) {
    g[best] = d[i];
    found += sdkSolve(g, limit - found, rnd);
    if (rnd && found >= limit) return found;   // simpan isi papan untuk pembuatan solusi
  }
  g[best] = 0;
  return found;
}

static void sdkNew(Sudoku &s, int level, SudokuRng rnd) {
  static const int CLUES[3] = {42, 33, 27};
  memset(s.sol, 0, 81);
  sdkSolve(s.sol, 1, rnd);
  memcpy(s.given, s.sol, 81);
  uint8_t order[81];
  for (int i = 0; i < 81; i++) order[i] = i;
  for (int i = 80; i > 0; i--) { int j = rnd() % (i + 1); uint8_t t = order[i]; order[i] = order[j]; order[j] = t; }
  int left = 81;
  for (int k = 0; k < 81 && left > CLUES[level]; k++) {
    int i = order[k];
    s.given[i] = 0;
    uint8_t tmp[81]; memcpy(tmp, s.given, 81);
    if (sdkSolve(tmp, 2, nullptr) != 1) s.given[i] = s.sol[i]; else left--;
  }
  memcpy(s.cell, s.given, 81);
  s.level = level; s.ready = 1;
}

// Apakah angka di kotak i bentrok dengan baris, kolom, atau kotak 3x3
static inline bool sdkConflict(const Sudoku &s, int i) {
  if (!s.cell[i]) return false;
  uint8_t tmp[81]; memcpy(tmp, s.cell, 81); tmp[i] = 0;
  return !(sdkCandidates(tmp, i) & 1 << s.cell[i]);
}

static inline bool sdkSolved(const Sudoku &s) { return s.ready && !memcmp(s.cell, s.sol, 81); }
