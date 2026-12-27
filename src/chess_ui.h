#pragma once
// Tampilan catur (320x240): papan 240x240 dan panel samping
// Buah catur: set "celtic" oleh Maurizio Monge (MIT), lihat chess/ChessPieces.h
#include "games_ui.h"
#include "chess_game.h"
#include "chess/ChessPieces.h"

// gambar 48x48 1bit diperkecil ke 30x30 dengan tepi halus
template <class G> void chessInk(G &g, const uint8_t *bm, int ox, int oy, int cr, int cg, int cb) {
  for (int y = 0; y < 30; y++) for (int x = 0; x < 30; x++) {
    int n = 0;
    for (int sy = 0; sy < 4; sy++) {
      int v = (y * 4 + sy) * 48 / 120;
      for (int sx = 0; sx < 4; sx++) {
        int u = (x * 4 + sx) * 48 / 120;
        if (bm[v * 6 + u / 8] & (0x80 >> (u % 8))) n++;
      }
    }
    if (!n) continue;
    auto c = g.readPixelRGB(ox + x, oy + y);
    g.drawPixel(ox + x, oy + y, lgfx::color565((c.r * (16 - n) + cr * n) / 16, (c.g * (16 - n) + cg * n) / 16,
                                               (c.b * (16 - n) + cb * n) / 16));
  }
}
template <class G> void chessPiece(G &g, int p, int x, int y) {
  using namespace chessart;
  static const uint8_t *const so[] = {0, kPawnSolid, kKnightSolid, kBishopSolid, kRookSolid, kQueenSolid, kKingSolid};
  static const uint8_t *const li[] = {0, kPawnLight, kKnightLight, kBishopLight, kRookLight, kQueenLight, kKingLight};
  int t = chess::pieceType(p);
  if (chess::isBlack(p)) chessInk(g, so[t], x, y, 20, 20, 24);
  else { chessInk(g, so[t], x, y, 255, 255, 250); chessInk(g, li[t], x, y, 30, 30, 30); }
}

// Posisi papan: pemegang hitam melihat papan terbalik (hanya lawan CPU atau bila dipilih)
static inline int chessSquareAt(const ChessGame &c, int x, int y) {
  int f = x / 30, r = 7 - y / 30;
  return c.playerWhite ? r * 8 + f : (7 - r) * 8 + (7 - f);
}
static inline void chessXY(const ChessGame &c, int sq, int &x, int &y) {
  int f = sq % 8, r = sq / 8;
  if (!c.playerWhite) { f = 7 - f; r = 7 - r; }
  x = f * 30; y = (7 - r) * 30;
}

template <class G> void renderChess(G &g, const ChessGame &c, const Tally &t, int level, bool duo) {
  const lgfx::IFont *b9 = &fonts::FreeSansBold9pt7b, *s = &fonts::DejaVu12;
  bool check = chess::isInCheck(c.pos);
  for (int i = 0; i < 64; i++) {
    int x, y; chessXY(c, i, x, y);
    bool light = (i % 8 + i / 8) & 1;
    uint16_t col = light ? lgfx::color565(232, 214, 178) : lgfx::color565(160, 118, 82);
    if (i == c.from || i == c.to) col = light ? lgfx::color565(240, 224, 110) : lgfx::color565(190, 164, 60);
    if (i == c.sel) col = lgfx::color565(90, 170, 100);
    int p = c.pos.squares[i];
    if (check && chess::pieceType(p) == chess::King && chess::isBlack(p) != c.pos.whiteToMove) col = lgfx::color565(220, 60, 50);
    g.fillRect(x, y, 30, 30, col);
    if (p) chessPiece(g, p, x, y);
  }
  if (c.sel >= 0) {
    chess::MoveList &l = ChessGame::moves();
    l.clear();
    chess::generateLegalMoves(c.pos, l);
    uint16_t dot = lgfx::color565(40, 130, 60);
    for (int k = 0; k < l.count; k++) {
      if (l.moves[k].from != c.sel) continue;
      int x, y; chessXY(c, l.moves[k].to, x, y);
      if (c.pos.squares[l.moves[k].to]) for (int r = 12; r <= 14; r++) g.drawCircle(x + 15, y + 15, r, dot);
      else g.fillCircle(x + 15, y + 15, 5, dot);
    }
  }

  aButton(g, 242, 4, 75, 32, "Back");
  const char *a = "Your", *b = "turn";
  uint16_t col = A_YEL;
  if (c.result == CH_WHITE || c.result == CH_BLACK) {
    bool white = c.result == CH_WHITE;
    if (duo) { a = white ? "White" : "Black"; b = "wins!"; col = A_TXT; }
    else if (white == c.playerWhite) { a = "You"; b = "win!"; }
    else { a = "CPU"; b = "wins"; col = A_BLUE; }
  } else if (c.result) {
    a = "Draw"; col = A_TXT;
    b = c.result == CH_STALEMATE ? "stale" : c.result == CH_REPEAT ? "repeat" : c.result == CH_FIFTY ? "50 move" : "material";
  } else if (c.cpuTurn(duo)) { a = check ? "Check!" : "CPU..."; b = check ? "CPU..." : ""; col = check ? 0xF800 : A_DIM; }
  else {
    if (duo) { a = c.pos.whiteToMove ? "White" : "Black"; col = A_TXT; }
    if (check) { b = "check!"; col = 0xF800; }
  }
  aText(g, a, 279, 60, b9, col);
  aText(g, b, 279, 80, b9, col);
  char m[20];
  snprintf(m, sizeof m, "%s  %d", duo ? "White" : "You", t.you); aText(g, m, 279, 112, s, A_TXT);
  snprintf(m, sizeof m, "%s  %d", duo ? "Black" : "CPU", t.cpu); aText(g, m, 279, 132, s, A_TXT);
  snprintf(m, sizeof m, "Draw %d", t.draw); aText(g, m, 279, 150, s, A_DIM);
  aButton(g, 242, 164, 75, 34, duo ? "2 Players" : level == 0 ? "Easy" : level == 1 ? "Medium" : "Hard");
  aButton(g, 242, 204, 75, 32, "New", A_ACC);

  bool promo = c.promoFrom >= 0;
  if (!promo && !c.picking) return;
  g.fillRoundRect(28, 76, 184, 88, 8, A_CARD);
  g.drawRoundRect(28, 76, 184, 88, 8, A_YEL);
  aText(g, promo ? "Promote to" : duo ? "New game: bottom" : "New game: play as", 120, 93, b9, A_TXT);
  uint16_t tile = lgfx::color565(160, 118, 82);
  if (promo) {
    static const int P[4] = {chess::Queen, chess::Rook, chess::Bishop, chess::Knight};
    for (int i = 0; i < 4; i++) {
      int x = 36 + i * 43;
      g.fillRoundRect(x, 110, 39, 44, 6, tile);
      chessPiece(g, P[i] | (c.pos.whiteToMove ? 0 : chess::BlackFlag), x + 4, 117);
    }
  } else {
    for (int i = 0; i < 2; i++) {
      int x = 36 + i * 86;
      g.fillRoundRect(x, 110, 82, 44, 6, tile);
      chessPiece(g, chess::King | (i ? chess::BlackFlag : 0), x + 4, 117);
      aText(g, i ? "Black" : "White", x + 57, 132, s, A_TXT);
    }
  }
}
