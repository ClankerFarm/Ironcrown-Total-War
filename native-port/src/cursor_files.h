// Windows cursor files (.cur, .ani) decoded to RGBA frames, for showing a
// game's own cursors as the host cursor. No dependencies.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mfmtw {

struct CursorFrame {
  uint32_t width = 0, height = 0;
  std::vector<uint8_t> rgba;  // width * height * 4, straight alpha, top row first
  uint32_t duration_ms = 0;   // 0: shown until changed (single-frame cursor)
};

struct CursorImage {
  uint32_t hot_x = 0, hot_y = 0;
  std::vector<CursorFrame> frames;  // in display order (an .ani's sequence)
};

// Decodes a .cur/.ico file or an .ani (RIFF ACON) animated cursor. The
// largest image of a multi-image .cur is used. On failure returns false
// with a reason in *error.
bool DecodeCursorFile(const std::vector<uint8_t>& file, CursorImage* out, std::string* error);

}  // namespace mfmtw
