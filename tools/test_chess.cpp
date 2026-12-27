// g++ -O2 -std=gnu++17 tools/test_chess.cpp src/chess/*.cpp -o /tmp/test_chess && /tmp/test_chess
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <chrono>
#include "../src/chess_game.h"
static uint32_t rng() { return rand(); }
static int sq(const char *s) { return (s[1] - '1') * 8 + s[0] - 'a'; }
static void load(ChessGame &c, const char *fen) {
  c.reset(true); assert(chess::parseFen(fen, c.pos));
  c.nkeys = 0; c.keys[c.nkeys++] = chess::positionKey(c.pos);
}
static bool mv(ChessGame &c, const char *a, const char *b) { c.sel = -1; c.touch(sq(a)); return c.touch(sq(b)); }
int main() {
  chess::Position p; chess::setStartPosition(p);
  assert(chess::perft(p, 4) == 197281);
  ChessGame c;
  // skakmat empat langkah
  assert(mv(c, "f2", "f3") && mv(c, "e7", "e5") && mv(c, "g2", "g4") && mv(c, "d8", "h4") && c.result == CH_BLACK);
  c.reset(false); assert(c.cpuTurn(false) && !c.cpuTurn(true));
  // pengulangan tiga kali
  c.reset(true);
  for (int i = 0; i < 2; i++) { mv(c, "g1", "f3"); mv(c, "g8", "f6"); mv(c, "f3", "g1"); mv(c, "f6", "g8"); }
  assert(c.result == CH_REPEAT);
  // promosi, dan raja lawan raja
  load(c, "8/1P3k2/8/8/7p/8/5K2/8 w - - 0 50");
  assert(!mv(c, "b7", "b8") && c.promoTo == sq("b8") && c.promote(chess::Knight));
  load(c, "8/8/8/3k4/3p4/3K4/8/8 w - - 0 1");
  assert(mv(c, "d3", "d4") == false);   // pion dijaga raja: tidak sah
  for (int level = 0; level < 3; level++) {
    // skak mat dalam satu harus diambil
    load(c, "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1");
    assert(c.cpuMove(level, rng) && c.result == CH_WHITE);
  }
  // Medium/Hard tidak menukar menteri dengan pion yang dijaga
  for (int level = 1; level < 3; level++) for (int s = 0; s < 20; s++) {
    srand(s); load(c, "4k3/8/4p3/3p4/8/8/8/3QK3 w - - 0 1");
    c.cpuMove(level, rng); assert(c.to != sq("d5"));
  }
  // anggaran habis: tetap langkah dari kedalaman yang selesai
  { static chess::SearchBuffers b; chess::Position q; chess::setStartPosition(q);
    chess::SearchOptions o; o.depth = 4; o.nodeBudget = 500; auto r = chess::search(q, o, b);
    assert(r.hasMove && r.depth >= 1 && r.depth < 4); }
  // permainan penuh antar level, sekaligus ukur waktu
  int win[3] = {0};
  double worst[3] = {0};
  for (int g = 0; g < 12; g++) {
    srand(g); c.reset(true);
    int strong = g < 6 ? 1 : 2, weak = strong - 1;
    bool strongWhite = g & 1;
    for (int n = 0; n < 300 && !c.result; n++) {
      int level = c.pos.whiteToMove == strongWhite ? strong : weak;
      auto t = std::chrono::steady_clock::now();
      assert(c.cpuMove(level, rng));
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
      if (ms > worst[level]) worst[level] = ms;
    }
    if (c.result == CH_WHITE || c.result == CH_BLACK) win[(c.result == CH_WHITE) == strongWhite ? strong : weak]++;
    printf("game %d: level %d vs %d -> hasil %d\n", g, strong, weak, c.result);
  }
  printf("menang Easy %d Medium %d Hard %d; terlama di PC (ms) %.1f %.1f %.1f\n", win[0], win[1], win[2], worst[0], worst[1], worst[2]);
  puts("OK");
}
