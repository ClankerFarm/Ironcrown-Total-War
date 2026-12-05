// Windows cursor files; see cursor_files.h.
//
// .cur/.ico: ICONDIR {reserved, type (1 icon, 2 cursor), count} then
// 16-byte entries {width, height, colours, reserved, hotspot x (planes for
// icons), hotspot y (bit count for icons), bytes, offset}. Each image is a
// DIB (BITMAPINFOHEADER with the height doubled: the XOR colour bitmap,
// then the 1-bit AND mask, rows bottom-up) or a PNG (not decoded here).
// .ani: RIFF "ACON" with "anih" {cbSize, nFrames, nSteps, cx, cy, bits,
// planes, jifRate, flags}, optional "rate" (jiffies per step) and "seq "
// (frame per step), and LIST "fram" of "icon" chunks (each a .cur/.ico).
// A jiffy is 1/60 s.

#include "cursor_files.h"

#include <algorithm>
#include <cstring>

namespace mfmtw {
namespace {

uint32_t U16(const std::vector<uint8_t>& b, size_t o) { return b[o] | uint32_t(b[o + 1]) << 8; }
uint32_t U32(const std::vector<uint8_t>& b, size_t o) {
  return b[o] | uint32_t(b[o + 1]) << 8 | uint32_t(b[o + 2]) << 16 | uint32_t(b[o + 3]) << 24;
}

// A DIB-format icon/cursor image at [offset, offset + size).
bool DecodeDib(const std::vector<uint8_t>& b, size_t offset, size_t size, CursorFrame* out,
               std::string* error) {
  if (size < 40 || offset + size > b.size()) {
    *error = "image outside the file";
    return false;
  }
  if (!std::memcmp(b.data() + offset, "\x89PNG", 4)) {
    *error = "PNG cursor images are not supported";
    return false;
  }
  const uint32_t header = U32(b, offset);
  const int32_t width = int32_t(U32(b, offset + 4));
  const int32_t height2 = int32_t(U32(b, offset + 8));
  const uint32_t bpp = U16(b, offset + 14);
  const uint32_t compression = U32(b, offset + 16);
  if (header < 40 || width <= 0 || width > 512 || height2 <= 0 || height2 > 1024 ||
      compression != 0 || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32)) {
    *error = "unsupported DIB (" + std::to_string(width) + "x" + std::to_string(height2 / 2) +
             ", " + std::to_string(bpp) + " bpp, compression " + std::to_string(compression) + ")";
    return false;
  }
  const uint32_t w = uint32_t(width), h = uint32_t(height2) / 2;
  size_t at = offset + header;
  std::vector<uint32_t> palette;  // BGRA
  if (bpp <= 8) {
    uint32_t colours = U32(b, offset + 32);
    if (!colours || colours > (1u << bpp)) colours = 1u << bpp;
    if (at + colours * 4 > offset + size) {
      *error = "truncated palette";
      return false;
    }
    for (uint32_t i = 0; i < colours; ++i) palette.push_back(U32(b, at + i * 4));
    at += colours * 4;
  }
  const size_t stride = ((size_t(w) * bpp + 31) / 32) * 4;
  const size_t mask_stride = ((size_t(w) + 31) / 32) * 4;
  const size_t xor_at = at, mask_at = at + stride * h;
  const bool has_mask = mask_at + mask_stride * h <= offset + size;
  if (xor_at + stride * h > offset + size) {
    *error = "truncated image";
    return false;
  }
  out->width = w;
  out->height = h;
  out->rgba.assign(size_t(w) * h * 4, 0);
  bool any_alpha = false;
  if (bpp == 32)
    for (uint32_t y = 0; y < h && !any_alpha; ++y)
      for (uint32_t x = 0; x < w; ++x)
        if (b[xor_at + y * stride + x * 4 + 3]) any_alpha = true;
  for (uint32_t y = 0; y < h; ++y) {
    const uint32_t sy = h - 1 - y;  // bottom-up
    for (uint32_t x = 0; x < w; ++x) {
      uint8_t r, g, bl, a = 255;
      const size_t px = xor_at + sy * stride;
      if (bpp == 32) {
        bl = b[px + x * 4];
        g = b[px + x * 4 + 1];
        r = b[px + x * 4 + 2];
        a = any_alpha ? b[px + x * 4 + 3] : 255;
      } else if (bpp == 24) {
        bl = b[px + x * 3];
        g = b[px + x * 3 + 1];
        r = b[px + x * 3 + 2];
      } else {
        const size_t bit = size_t(x) * bpp;
        const uint32_t index = (b[px + bit / 8] >> (8 - bpp - bit % 8)) & ((1u << bpp) - 1);
        const uint32_t c = index < palette.size() ? palette[index] : 0;
        bl = uint8_t(c);
        g = uint8_t(c >> 8);
        r = uint8_t(c >> 16);
      }
      // The AND mask makes a pixel transparent (with 32-bit alpha the
      // alpha channel already says so).
      if (has_mask && !(bpp == 32 && any_alpha)) {
        const bool transparent = (b[mask_at + sy * mask_stride + x / 8] >> (7 - x % 8)) & 1;
        if (transparent) {
          // AND 1 + XOR non-black inverts the screen on Windows; show it
          // as opaque black there (a host cursor cannot invert).
          a = (r | g | bl) ? 255 : 0;
          if (a) r = g = bl = 0;
        }
      }
      uint8_t* d = &out->rgba[(size_t(y) * w + x) * 4];
      d[0] = r;
      d[1] = g;
      d[2] = bl;
      d[3] = a;
    }
  }
  return true;
}

// A .cur/.ico at [offset, offset + size): its largest image.
bool DecodeIco(const std::vector<uint8_t>& b, size_t offset, size_t size, CursorImage* out,
               std::string* error) {
  if (size < 6 + 16 || offset + size > b.size() || U16(b, offset) != 0 ||
      (U16(b, offset + 2) != 1 && U16(b, offset + 2) != 2)) {
    *error = "not a cursor or icon file";
    return false;
  }
  const bool cursor = U16(b, offset + 2) == 2;
  const uint32_t count = U16(b, offset + 4);
  if (!count || 6 + size_t(count) * 16 > size) {
    *error = "bad image directory";
    return false;
  }
  size_t best = 0;
  uint32_t best_area = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const size_t e = offset + 6 + size_t(i) * 16;
    const uint32_t w = b[e] ? b[e] : 256, h = b[e + 1] ? b[e + 1] : 256;
    if (w * h > best_area) {
      best_area = w * h;
      best = e;
    }
  }
  const size_t image_size = U32(b, best + 8), image_offset = U32(b, best + 12);
  if (image_offset + image_size > size) {
    *error = "image outside the file";
    return false;
  }
  CursorFrame frame;
  if (!DecodeDib(b, offset + image_offset, image_size, &frame, error)) return false;
  out->hot_x = cursor ? U16(b, best + 4) : frame.width / 2;
  out->hot_y = cursor ? U16(b, best + 6) : frame.height / 2;
  out->frames.push_back(std::move(frame));
  return true;
}

bool DecodeAni(const std::vector<uint8_t>& b, CursorImage* out, std::string* error) {
  std::vector<CursorImage> icons;
  std::vector<uint32_t> rates, sequence;
  uint32_t steps = 0, jif_rate = 0;
  // Chunks in [begin, end), descending into LISTs.
  bool ok = true;
  auto walk = [&](auto&& self, size_t begin, size_t end) -> void {
    for (size_t at = begin; ok && at + 8 <= end;) {
      const uint32_t length = U32(b, at + 4);
      if (at + 8 + length > end) break;
      const char* id = reinterpret_cast<const char*>(b.data() + at);
      if (!std::memcmp(id, "LIST", 4) && length >= 4) {
        self(self, at + 12, at + 8 + length);
      } else if (!std::memcmp(id, "icon", 4)) {
        CursorImage icon;
        if (!DecodeIco(b, at + 8, length, &icon, error)) {
          ok = false;
          return;
        }
        icons.push_back(std::move(icon));
      } else if (!std::memcmp(id, "anih", 4) && length >= 36) {
        steps = U32(b, at + 8 + 8);
        jif_rate = U32(b, at + 8 + 28);
      } else if (!std::memcmp(id, "rate", 4)) {
        for (uint32_t i = 0; i + 4 <= length; i += 4) rates.push_back(U32(b, at + 8 + i));
      } else if (!std::memcmp(id, "seq ", 4)) {
        for (uint32_t i = 0; i + 4 <= length; i += 4) sequence.push_back(U32(b, at + 8 + i));
      }
      at += 8 + length + (length & 1);
    }
  };
  walk(walk, 12, b.size());
  if (!ok) return false;
  if (icons.empty()) {
    *error = "animated cursor without frames";
    return false;
  }
  if (!steps) steps = uint32_t(sequence.empty() ? icons.size() : sequence.size());
  out->hot_x = icons[0].hot_x;
  out->hot_y = icons[0].hot_y;
  for (uint32_t step = 0; step < steps; ++step) {
    uint32_t index = step < sequence.size() ? sequence[step] : step;
    if (index >= icons.size()) index = uint32_t(icons.size() - 1);
    CursorFrame frame = icons[index].frames[0];
    const uint32_t jiffies = step < rates.size() ? rates[step] : (jif_rate ? jif_rate : 1);
    frame.duration_ms = icons.size() > 1 || steps > 1 ? std::max(1u, jiffies * 1000 / 60) : 0;
    out->frames.push_back(std::move(frame));
  }
  return true;
}

}  // namespace

bool DecodeCursorFile(const std::vector<uint8_t>& file, CursorImage* out, std::string* error) {
  *out = {};
  if (file.size() >= 12 && !std::memcmp(file.data(), "RIFF", 4) && !std::memcmp(file.data() + 8, "ACON", 4))
    return DecodeAni(file, out, error);
  return DecodeIco(file, 0, file.size(), out, error);
}

}  // namespace mfmtw
