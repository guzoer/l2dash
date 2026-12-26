// Tes logika: g++ -O2 -std=gnu++17 tools/test_apps.cpp -o /tmp/test_apps && /tmp/test_apps
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/calc.h"
#include "../src/sudoku.h"

static const char *run(const char *keys) {
  static Calc c; c.clear();
  for (const char *k = keys; *k; k++) c.key(*k);
  return c.entry;
}
static uint32_t rng() { return (uint32_t)rand(); }

int main() {
  struct { const char *in, *out; } T[] = {
    {"2+3*4=", "20"}, {".1+.2-.3=", "0"}, {"1/3*3=", "1"}, {"5/0=", "Error"}, {"5/0=C7", "7"},
    {"200+10%=", "220"}, {"50%", "0.5"}, {"9N+4=", "-5"}, {"8*N2=", "-16"}, {"123D", "12"},
    {"12345678901", "1234567890"}, {"99999*999999=", "Error"}, {"7+=", "14"}, {"6+*2=", "12"}, {"1.5.2", "1.52"},
  };
  for (auto &t : T)
    if (strcmp(run(t.in), t.out)) { printf("FAIL %s -> %s (harap %s)\n", t.in, run(t.in), t.out); return 1; }
  for (int n = 0; n < 300; n++) {
    srand(n);
    Sudoku s; sdkNew(s, n % 3, rng);
    int clues = 0;
    uint8_t tmp[81];
    for (int i = 0; i < 81; i++) {
      clues += s.given[i] != 0;
      assert(s.sol[i] >= 1 && s.sol[i] <= 9);
      assert(!s.given[i] || s.given[i] == s.sol[i]);
    }
    memcpy(tmp, s.given, 81);
    assert(sdkSolve(tmp, 2, nullptr) == 1);
    assert(!sdkSolved(s));
    memcpy(s.cell, s.sol, 81);
    assert(sdkSolved(s));
    for (int i = 0; i < 81; i++) assert(!sdkConflict(s, i));
    if (n < 3) printf("level %d: %d angka awal\n", n, clues);
  }
  puts("OK");
}
