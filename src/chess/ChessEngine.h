#pragma once
// Lawan komputer: alpha-beta di atas ChessCore.
// Diturunkan dari ChessEngine milik CrossPlay (https://github.com/ma-r-s/crossplay),
// MIT, lihat LICENSE-CrossPlay.txt. Diubah untuk L2 Dash: pendalaman bertahap,
// pencarian tangkapan di ujung, variasi langkah, hindari pengulangan, raja di akhir permainan.
#include <cstdint>
#include "ChessCore.h"

namespace chess {

constexpr int kMateScore = 30000;
constexpr int kMateThreshold = kMateScore - 1000;
constexpr int kMaxSearchDepth = 4;
constexpr int kMaxCaptureDepth = 6;

// Satu MoveList (~1KB) per ply; simpan sebagai static, jangan di stack.
struct SearchBuffers { MoveList plies[kMaxSearchDepth + kMaxCaptureDepth + 1]; };

struct SearchOptions {
  int depth = 3;
  int captureDepth = kMaxCaptureDepth;
  int margin = 0;                  // pilih acak di antara langkah yang selisihnya <= margin
  uint32_t nodeBudget = 0;         // 0 = tanpa batas
  uint32_t (*rng)() = nullptr;
  void (*tick)() = nullptr;        // dipanggil berkala (agar musik tidak putus)
  bool (*timeUp)() = nullptr;
  const uint64_t* history = nullptr;  // posisi yang sudah pernah terjadi
  int historyCount = 0;
};

struct SearchResult {
  Move best{};
  int score = 0;
  uint32_t nodes = 0;
  int depth = 0;                   // kedalaman terakhir yang selesai penuh
  bool hasMove = false;
};

int evaluate(const Position& position);
SearchResult search(Position& position, const SearchOptions& options, SearchBuffers& buffers);

}  // namespace chess
