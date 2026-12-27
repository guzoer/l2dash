#pragma once
// Jalannya permainan catur. Tanpa Arduino agar bisa dites.
#include <string.h>
#include "chess/ChessCore.h"
#include "chess/ChessEngine.h"

enum ChessResult { CH_PLAYING, CH_WHITE, CH_BLACK, CH_STALEMATE, CH_REPEAT, CH_FIFTY, CH_MATERIAL };

struct ChessGame {
  chess::Position pos;
  uint64_t keys[128];          // posisi sejak makan / gerak pion terakhir
  int nkeys = 0;
  int result = CH_PLAYING;
  int sel = -1, from = -1, to = -1;
  int promoFrom = -1, promoTo = -1;   // menunggu pilihan promosi
  bool playerWhite = true;
  bool picking = false;        // dialog game baru terbuka

  ChessGame() { reset(true); }
  void reset(bool white) {
    chess::setStartPosition(pos);
    playerWhite = white; nkeys = 0; result = CH_PLAYING; picking = false;
    sel = from = to = promoFrom = promoTo = -1;
    keys[nkeys++] = chess::positionKey(pos);
  }
  bool cpuTurn(bool duo) const { return !duo && !result && pos.whiteToMove != playerWhite; }

  static chess::MoveList &moves() { static chess::MoveList m; return m; }

  void apply(const chess::Move &m) {
    chess::Undo u;
    chess::makeMove(pos, m, u);
    from = m.from; to = m.to; sel = promoFrom = promoTo = -1;
    if (pos.halfmoveClock == 0) nkeys = 0;
    if (nkeys < 128) keys[nkeys++] = chess::positionKey(pos);
    chess::MoveList &l = moves();
    l.clear();
    chess::generateLegalMoves(pos, l);
    if (!l.count) result = !chess::isInCheck(pos) ? CH_STALEMATE : pos.whiteToMove ? CH_BLACK : CH_WHITE;
    else if (bareMaterial()) result = CH_MATERIAL;
    else if (pos.halfmoveClock >= 100) result = CH_FIFTY;
    else if (chess::repetitionCount(keys, nkeys, nkeys) >= 3) result = CH_REPEAT;
  }
  // Raja lawan raja, atau ditambah satu kuda/gajah saja
  bool bareMaterial() const {
    int minor = 0;
    for (int i = 0; i < 64; i++) {
      int t = chess::pieceType(pos.squares[i]);
      if (t == chess::Pawn || t == chess::Rook || t == chess::Queen) return false;
      if (t == chess::Knight || t == chess::Bishop) minor++;
    }
    return minor <= 1;
  }
  // Kotak diketuk pemain yang sedang jalan; true bila ada langkah
  bool touch(int sq) {
    if (result) return false;
    if (sel >= 0) {
      chess::MoveList &l = moves();
      l.clear();
      chess::generateLegalMoves(pos, l);
      for (int i = 0; i < l.count; i++) {
        const chess::Move m = l.moves[i];
        if (m.from != sel || m.to != sq) continue;
        if (m.flags & chess::FlagPromotion) { promoFrom = sel; promoTo = sq; return false; }
        apply(m);
        return true;
      }
    }
    sel = chess::isColour(pos.squares[sq], pos.whiteToMove) && sel != sq ? sq : -1;
    return false;
  }
  bool promote(int piece) {
    chess::MoveList &l = moves();
    l.clear();
    chess::generateLegalMoves(pos, l);
    for (int i = 0; i < l.count; i++) {
      const chess::Move m = l.moves[i];
      if (m.from == promoFrom && m.to == promoTo && m.promotion == piece) { apply(m); return true; }
    }
    return false;
  }
  // level 0 = Easy, 1 = Medium, 2 = Hard
  bool cpuMove(int level, uint32_t (*rng)(), void (*tick)() = nullptr, bool (*timeUp)() = nullptr,
               chess::SearchResult *info = nullptr) {
    static chess::SearchBuffers buf;
    chess::SearchOptions o;
    o.depth = level == 0 ? 1 : level == 1 ? 2 : 4;
    o.captureDepth = level == 0 ? 0 : level == 1 ? 4 : chess::kMaxCaptureDepth;
    o.margin = level == 0 ? 80 : level == 1 ? 30 : 10;
    o.nodeBudget = level == 2 ? 40000 : 0;
    o.rng = rng; o.tick = tick; o.timeUp = timeUp;
    o.history = keys; o.historyCount = nkeys;
    chess::Position scratch = pos;
    chess::SearchResult r = chess::search(scratch, o, buf);
    if (info) *info = r;
    if (r.hasMove) apply(r.best);
    return r.hasMove;
  }
};
