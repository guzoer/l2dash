// g++ -O2 -std=gnu++17 tools/test_games.cpp -o /tmp/test_games && /tmp/test_games
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/games.h"
static uint32_t rng() { return rand(); }
static int toeGames, toeLost;
static void toeAll(Toe z) {   // semua kemungkinan langkah pemain melawan Hard
  for (int i = 0; i < 9; i++) {
    Toe n = z;
    if (!n.play(i, 1)) continue;
    if (!n.winner) n.play(n.cpuMove(true, rng), 2);
    if (n.winner) { toeGames++; toeLost += n.winner == 1; } else toeAll(n);
  }
}
int main() {
  for (int s = 0; s < 2000; s++) {
    srand(s);
    Mines m; int first = rng() % 81; m.tap(first, rng);
    int mines = 0; for (int i = 0; i < 81; i++) mines += m.mine[i];
    assert(mines == MINE_COUNT && !m.lost && m.count(first) == 0);
    for (int i = 0; i < 81; i++) if (!m.mine[i]) m.tap(i, rng);
    assert(m.won && !m.lost);
  }
  { Mines m; m.tap(0, rng); for (int i = 0; i < 81; i++) if (m.mine[i]) { m.tap(i, rng); break; } assert(m.lost); }
  toeAll(Toe());
  printf("Tic-Tac-Toe Hard: %d permainan, pemain menang %d\n", toeGames, toeLost);
  assert(!toeLost);
  { Four f; for (int k = 0; k < 3; k++) f.drop(k, 1); assert(f.cpuMove(true, rng) == 3 && f.cpuMove(false, rng) == 3); }
  { Four f; for (int k = 0; k < 3; k++) f.drop(6, 2); assert(f.cpuMove(true, rng) == 6); }
  int win = 0; double worst = 0;
  for (int s = 0; s < 40; s++) {   // Hard melawan pemain acak
    srand(s); Four f;
    while (!f.winner) {
      int col; do col = rng() % 7; while (f.c[col]);
      f.play(col, 1);
      if (f.winner) break;
      clock_t t0 = clock(); int c = f.cpuMove(true, rng); double ms = (clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
      if (ms > worst) worst = ms;
      assert(f.play(c, 2));
    }
    win += f.winner == 2;
  }
  printf("Connect Four Hard menang %d/40, langkah terlama %.0f ms di komputer\n", win, worst);
  puts("OK");
}
