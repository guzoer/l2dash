#include "ChessEngine.h"

namespace chess {
namespace {

// Centipawns. The king's value only has to dominate every other term; mate is
// scored separately, so its exact size does not matter.
constexpr int kPieceValue[7] = {0, 100, 320, 330, 500, 900, 20000};

// Piece-square tables, written from White's point of view with rank 1 first, so
// index == square index. They are what stop the engine playing aimlessly at
// this depth: without them it shuffles, because material is equal in most
// early positions.
// clang-format off
constexpr int8_t kPawnTable[64] = {
   0,  0,  0,  0,  0,  0,  0,  0,
   5, 10, 10,-20,-20, 10, 10,  5,
   5, -5,-10,  0,  0,-10, -5,  5,
   0,  0,  0, 20, 20,  0,  0,  0,
   5,  5, 10, 25, 25, 10,  5,  5,
  10, 10, 20, 30, 30, 20, 10, 10,
  50, 50, 50, 50, 50, 50, 50, 50,
   0,  0,  0,  0,  0,  0,  0,  0,
};
constexpr int8_t kKnightTable[64] = {
 -50,-40,-30,-30,-30,-30,-40,-50,
 -40,-20,  0,  5,  5,  0,-20,-40,
 -30,  5, 10, 15, 15, 10,  5,-30,
 -30,  0, 15, 20, 20, 15,  0,-30,
 -30,  5, 15, 20, 20, 15,  5,-30,
 -30,  0, 10, 15, 15, 10,  0,-30,
 -40,-20,  0,  0,  0,  0,-20,-40,
 -50,-40,-30,-30,-30,-30,-40,-50,
};
constexpr int8_t kBishopTable[64] = {
 -20,-10,-10,-10,-10,-10,-10,-20,
 -10,  5,  0,  0,  0,  0,  5,-10,
 -10, 10, 10, 10, 10, 10, 10,-10,
 -10,  0, 10, 10, 10, 10,  0,-10,
 -10,  5,  5, 10, 10,  5,  5,-10,
 -10,  0,  5, 10, 10,  5,  0,-10,
 -10,  0,  0,  0,  0,  0,  0,-10,
 -20,-10,-10,-10,-10,-10,-10,-20,
};
constexpr int8_t kRookTable[64] = {
   0,  0,  0,  5,  5,  0,  0,  0,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
   5, 10, 10, 10, 10, 10, 10,  5,
   0,  0,  0,  0,  0,  0,  0,  0,
};
constexpr int8_t kQueenTable[64] = {
 -20,-10,-10, -5, -5,-10,-10,-20,
 -10,  0,  5,  0,  0,  0,  0,-10,
 -10,  5,  5,  5,  5,  5,  0,-10,
   0,  0,  5,  5,  5,  5,  0, -5,
  -5,  0,  5,  5,  5,  5,  0, -5,
 -10,  0,  5,  5,  5,  5,  0,-10,
 -10,  0,  0,  0,  0,  0,  0,-10,
 -20,-10,-10, -5, -5,-10,-10,-20,
};
// Midgame king table: rewards castling and staying behind pawns. An endgame
// table would want the opposite, but at this depth it is not worth the phase
// detection.
constexpr int8_t kKingTable[64] = {
  20, 30, 10,  0,  0, 10, 30, 20,
  20, 20,  0,  0,  0,  0, 20, 20,
 -10,-20,-20,-20,-20,-20,-20,-10,
 -20,-30,-30,-40,-40,-30,-30,-20,
 -30,-40,-40,-50,-50,-40,-40,-30,
 -30,-40,-40,-50,-50,-40,-40,-30,
 -30,-40,-40,-50,-50,-40,-40,-30,
 -30,-40,-40,-50,-50,-40,-40,-30,
};
// clang-format on

const int8_t* tableFor(const uint8_t type) {
  switch (type) {
    case Pawn:
      return kPawnTable;
    case Knight:
      return kKnightTable;
    case Bishop:
      return kBishopTable;
    case Rook:
      return kRookTable;
    case Queen:
      return kQueenTable;
    case King:
      return kKingTable;
    default:
      return nullptr;
  }
}

// Most Valuable Victim minus Least Valuable Attacker. Trying PxQ before QxP
// prunes far more of the tree, which matters much more than the ordering being
// clever: alpha-beta's whole benefit depends on searching good moves first.
int moveScore(const Position& position, const Move& move) {
  int score = 0;
  if ((move.flags & FlagCapture) != 0) {
    // static_cast keeps both arms uint8_t: Piece is an enum and pieceType()
    // returns the plain type, which -Wextra flags as a mixed conditional.
    const uint8_t victim =
        (move.flags & FlagEnPassant) != 0 ? static_cast<uint8_t>(Pawn) : pieceType(position.squares[move.to]);
    const uint8_t attacker = pieceType(position.squares[move.from]);
    score += 10000 + kPieceValue[victim] * 10 - kPieceValue[attacker];
  }
  if ((move.flags & FlagPromotion) != 0) score += 9000 + kPieceValue[move.promotion];
  return score;
}

// Selection sort of the single best remaining move. Cheaper than sorting the
// whole list, because a beta cutoff usually happens in the first few moves.
void pickBestMoveTo(const Position& position, MoveList& list, const int index) {
  int bestIndex = index;
  int bestScore = moveScore(position, list.moves[index]);
  for (int i = index + 1; i < list.count; ++i) {
    const int score = moveScore(position, list.moves[i]);
    if (score > bestScore) {
      bestScore = score;
      bestIndex = i;
    }
  }
  if (bestIndex != index) {
    const Move temp = list.moves[index];
    list.moves[index] = list.moves[bestIndex];
    list.moves[bestIndex] = temp;
  }
}

struct SearchContext {
  SearchBuffers* buffers;
  const SearchOptions* options;
  uint32_t nodes;
  bool canAbort;
  bool aborted;
};

constexpr int kInfinity = kMateScore * 2;

bool countNode(SearchContext& c) {
  const SearchOptions& o = *c.options;
  ++c.nodes;
  if ((c.nodes & 63) == 0) {
    if (o.tick) o.tick();
    if (c.canAbort && o.timeUp && o.timeUp()) c.aborted = true;
  }
  if (c.canAbort && o.nodeBudget != 0 && c.nodes >= o.nodeBudget) c.aborted = true;
  return !c.aborted;
}

// Di ujung pencarian, teruskan rangkaian saling makan sampai posisi tenang
int quiesce(Position& position, int alpha, const int beta, const int ply, const int left, SearchContext& context) {
  if (!countNode(context)) return 0;
  MoveList& list = context.buffers->plies[ply];
  const bool check = isInCheck(position);
  if (check) {
    generateLegalMoves(position, list);
    if (list.count == 0) return -kMateScore + ply;
  }
  if (left <= 0) return evaluate(position);
  int best = -kInfinity;
  if (!check) {
    best = evaluate(position);
    if (best >= beta) return best;
    if (best > alpha) alpha = best;
    generateLegalMoves(position, list);
  }
  for (int i = 0; i < list.count; ++i) {
    pickBestMoveTo(position, list, i);
    const Move move = list.moves[i];
    if (!check && (move.flags & (FlagCapture | FlagPromotion)) == 0) continue;
    Undo undo;
    makeMove(position, move, undo);
    const int score = -quiesce(position, -beta, -alpha, ply + 1, left - 1, context);
    unmakeMove(position, move, undo);
    if (context.aborted) return 0;
    if (score > best) best = score;
    if (best > alpha) alpha = best;
    if (alpha >= beta) break;
  }
  return best;
}

int negamax(Position& position, const int depth, int alpha, const int beta, const int ply, SearchContext& context) {
  if (depth <= 0) return quiesce(position, alpha, beta, ply, context.options->captureDepth, context);
  if (!countNode(context)) return 0;
  MoveList& list = context.buffers->plies[ply];
  generateLegalMoves(position, list);
  if (list.count == 0) return isInCheck(position) ? -kMateScore + ply : 0;

  int best = -kInfinity;
  for (int i = 0; i < list.count; ++i) {
    pickBestMoveTo(position, list, i);
    const Move move = list.moves[i];
    Undo undo;
    makeMove(position, move, undo);
    const int score = -negamax(position, depth - 1, -beta, -alpha, ply + 1, context);
    unmakeMove(position, move, undo);
    if (context.aborted) return 0;
    if (score > best) best = score;
    if (best > alpha) alpha = best;
    if (alpha >= beta) break;
  }
  return best;
}

}  // namespace

int evaluate(const Position& position) {
  int score = 0;
  int material[2] = {0, 0}, king[2] = {0, 0};
  for (int square = 0; square < 64; ++square) {
    const uint8_t piece = position.squares[square];
    if (piece == Empty) continue;
    const uint8_t type = pieceType(piece);
    const bool white = !isBlack(piece);
    // Black reads the same table from the mirrored square.
    const int tableIndex = white ? square : ((7 - (square >> 3)) * 8 + (square & 7));
    const int8_t* table = tableFor(type);
    if (type == King) king[white ? 0 : 1] = square;
    else material[white ? 0 : 1] += kPieceValue[type];
    const int value = kPieceValue[type] + (table != nullptr ? table[tableIndex] : 0);
    score += white ? value : -value;
  }
  // Tinggal raja: giring ke tepi dan dekatkan raja sendiri, agar CPU bisa mematikan
  for (int lone = 0; lone < 2; ++lone) {
    if (material[lone] != 0 || material[1 - lone] < 500) continue;
    const int k = king[lone], o = king[1 - lone];
    const int f = k & 7, r = k >> 3;
    const int edge = (f < 4 ? 3 - f : f - 4) + (r < 4 ? 3 - r : r - 4);
    const int df = f - (o & 7), dr = r - (o >> 3);
    const int bonus = edge * 30 + (14 - (df < 0 ? -df : df) - (dr < 0 ? -dr : dr)) * 10;
    // batalkan tabel raja tengah permainan
    score -= kKingTable[king[0]] - kKingTable[(7 - (king[1] >> 3)) * 8 + (king[1] & 7)];
    score += lone == 0 ? -bonus : bonus;
  }
  return position.whiteToMove ? score : -score;
}

SearchResult search(Position& position, const SearchOptions& options, SearchBuffers& buffers) {
  SearchResult result{};
  const int depth = options.depth < 1 ? 1 : options.depth > kMaxSearchDepth ? kMaxSearchDepth : options.depth;

  MoveList& root = buffers.plies[0];
  generateLegalMoves(position, root);
  if (root.count == 0) return result;
  for (int i = 0; i < root.count; ++i) pickBestMoveTo(position, root, i);

  SearchContext context{&buffers, &options, 0, false, false};
  static int scores[kMaxMoves];
  for (int d = 1; d <= depth; ++d) {
    // kedalaman 1 selalu diselesaikan, jadi selalu ada langkah yang utuh
    context.canAbort = d > 1;
    int best = -kInfinity, bestIndex = 0;
    for (int i = 0; i < root.count && !context.aborted; ++i) {
      const Move move = root.moves[i];
      Undo undo;
      makeMove(position, move, undo);
      const uint64_t key = positionKey(position);
      bool repeated = false;
      for (int k = 0; k < options.historyCount; ++k) repeated |= options.history[k] == key;
      const int floor = best == -kInfinity ? -kInfinity : best - options.margin - 1;
      const int score = repeated ? 0 : -negamax(position, d - 1, -kInfinity, -floor, 1, context);
      unmakeMove(position, move, undo);
      scores[i] = score;
      if (score > best) {
        best = score;
        bestIndex = i;
      }
    }
    if (context.aborted) break;  // hasil setengah jadi dibuang

    const int margin = best > kMateThreshold || !options.rng ? 0 : options.margin;
    int candidates = 0;
    for (int i = 0; i < root.count; ++i) candidates += scores[i] >= best - margin;
    int pick = margin > 0 ? static_cast<int>(options.rng() % candidates) : -1;
    result.best = root.moves[bestIndex];
    for (int i = 0; pick >= 0 && i < root.count; ++i)
      if (scores[i] >= best - margin && pick-- == 0) result.best = root.moves[i];
    result.score = best;
    result.depth = d;
    result.hasMove = true;

    // langkah terbaik dicoba lebih dulu pada putaran berikutnya
    for (int i = bestIndex; i > 0; --i) {
      const Move t = root.moves[i];
      root.moves[i] = root.moves[i - 1];
      root.moves[i - 1] = t;
    }
  }
  result.nodes = context.nodes;
  return result;
}

}  // namespace chess
