// Unit test for src/cursor_files.cpp with cursor files built here (no game
// data): a 32-bit .cur, a 1-bit .cur with an AND mask, a two-frame .ani.
// With an argument (a directory), also decodes every .cur/.ani in it.
#include "cursor_files.h"

#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Put16(std::vector<uint8_t>* b, uint32_t v) { b->push_back(uint8_t(v)); b->push_back(uint8_t(v >> 8)); }
void Put32(std::vector<uint8_t>* b, uint32_t v) { Put16(b, v & 0xFFFF); Put16(b, v >> 16); }

// A 2x2 cursor image (DIB) with the given bit depth; pixel (0,0) top-left.
std::vector<uint8_t> Dib(uint32_t bpp) {
  std::vector<uint8_t> d;
  Put32(&d, 40); Put32(&d, 2); Put32(&d, 4); Put16(&d, 1); Put16(&d, uint16_t(bpp));
  Put32(&d, 0); Put32(&d, 0); Put32(&d, 0); Put32(&d, 0); Put32(&d, bpp == 1 ? 2 : 0); Put32(&d, 0);
  if (bpp == 32) {
    // Rows bottom-up: bottom row blue (opaque), half-transparent green;
    // top row red (opaque), fully transparent.
    const uint8_t rows[2][8] = {{255, 0, 0, 255, 0, 255, 0, 128}, {0, 0, 255, 255, 0, 0, 0, 0}};
    for (const auto& r : rows) d.insert(d.end(), r, r + 8);
    for (int i = 0; i < 2; ++i) Put32(&d, 0);  // AND mask (ignored: alpha present)
  } else {
    Put32(&d, 0x00000000); Put32(&d, 0x00FFFFFF);  // palette: black, white
    Put32(&d, 0x00000040);  // bottom row: first byte 0x40: 0, 1 (white at x=1)
    Put32(&d, 0x00000000);  // top row: 0, 0
    Put32(&d, 0x00000000);  // AND bottom row: opaque
    Put32(&d, 0x00000080);  // AND top row: first byte 0x80: x=0 transparent
  }
  return d;
}

std::vector<uint8_t> Cur(uint32_t bpp, uint16_t hx, uint16_t hy) {
  const std::vector<uint8_t> dib = Dib(bpp);
  std::vector<uint8_t> f;
  Put16(&f, 0); Put16(&f, 2); Put16(&f, 1);
  f.push_back(2); f.push_back(2); f.push_back(0); f.push_back(0);
  Put16(&f, hx); Put16(&f, hy); Put32(&f, uint32_t(dib.size())); Put32(&f, 22);
  f.insert(f.end(), dib.begin(), dib.end());
  return f;
}

void Chunk(std::vector<uint8_t>* b, const char* id, const std::vector<uint8_t>& data) {
  b->insert(b->end(), id, id + 4);
  Put32(b, uint32_t(data.size()));
  b->insert(b->end(), data.begin(), data.end());
  if (data.size() & 1) b->push_back(0);
}

void Check(const char* what, bool ok) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  failures += ok ? 0 : 1;
}

bool Pixel(const mfmtw::CursorFrame& f, uint32_t x, uint32_t y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  const uint8_t* p = &f.rgba[(y * f.width + x) * 4];
  return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

}  // namespace

int main(int argc, char** argv) {
  mfmtw::CursorImage image;
  std::string error;

  bool ok = mfmtw::DecodeCursorFile(Cur(32, 1, 0), &image, &error);
  Check("32-bit .cur decodes", ok && image.frames.size() == 1);
  if (ok) {
    const auto& f = image.frames[0];
    Check("32-bit size and hotspot", f.width == 2 && f.height == 2 && image.hot_x == 1 && image.hot_y == 0);
    Check("32-bit pixels and alpha (rows top-down)",
          Pixel(f, 0, 0, 255, 0, 0, 255) && Pixel(f, 1, 0, 0, 0, 0, 0) &&
          Pixel(f, 0, 1, 0, 0, 255, 255) && Pixel(f, 1, 1, 0, 255, 0, 128));
    Check("single frame has no duration", f.duration_ms == 0);
  }

  ok = mfmtw::DecodeCursorFile(Cur(1, 0, 1), &image, &error);
  Check("1-bit .cur decodes", ok);
  if (ok) {
    const auto& f = image.frames[0];
    Check("1-bit palette and AND mask",
          Pixel(f, 0, 0, 0, 0, 0, 0) && Pixel(f, 1, 0, 0, 0, 0, 255) &&
          Pixel(f, 0, 1, 0, 0, 0, 255) && Pixel(f, 1, 1, 255, 255, 255, 255));
  }

  // .ani: two frames, three steps played as frames 1, 0, 1, rates 6/3/12 jiffies.
  std::vector<uint8_t> body = {'A', 'C', 'O', 'N'};
  std::vector<uint8_t> anih;
  for (uint32_t v : {36u, 2u, 3u, 0u, 0u, 0u, 0u, 10u, 3u}) Put32(&anih, v);
  Chunk(&body, "anih", anih);
  std::vector<uint8_t> rate, seq;
  for (uint32_t v : {6u, 3u, 12u}) Put32(&rate, v);
  for (uint32_t v : {1u, 0u, 1u}) Put32(&seq, v);
  Chunk(&body, "rate", rate);
  Chunk(&body, "seq ", seq);
  std::vector<uint8_t> fram = {'f', 'r', 'a', 'm'};
  Chunk(&fram, "icon", Cur(32, 0, 0));
  Chunk(&fram, "icon", Cur(1, 0, 0));
  Chunk(&body, "LIST", fram);
  std::vector<uint8_t> ani = {'R', 'I', 'F', 'F'};
  Put32(&ani, uint32_t(body.size()));
  ani.insert(ani.end(), body.begin(), body.end());
  ok = mfmtw::DecodeCursorFile(ani, &image, &error);
  Check(".ani decodes into its three steps", ok && image.frames.size() == 3);
  if (ok && image.frames.size() == 3) {
    Check(".ani sequence order", Pixel(image.frames[0], 1, 1, 255, 255, 255, 255) &&
                                     Pixel(image.frames[1], 0, 0, 255, 0, 0, 255));
    Check(".ani durations from rate (jiffies)", image.frames[0].duration_ms == 100 &&
                                                    image.frames[1].duration_ms == 50 &&
                                                    image.frames[2].duration_ms == 200);
  }
  Check("garbage is rejected", !mfmtw::DecodeCursorFile({1, 2, 3, 4, 5, 6, 7}, &image, &error));

  if (argc > 1) {  // local check against real cursor folders
    for (int a = 1; a < argc; ++a) {
      DIR* dir = opendir(argv[a]);
      if (!dir) continue;
      while (dirent* e = readdir(dir)) {
        std::string name = e->d_name;
        if (name.size() < 5 || (name.substr(name.size() - 4) != ".cur" && name.substr(name.size() - 4) != ".ani"))
          continue;
        std::ifstream in(std::string(argv[a]) + "/" + name, std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (mfmtw::DecodeCursorFile(bytes, &image, &error))
          std::printf("     %s: %ux%u, %zu frame(s), hotspot %u,%u\n", name.c_str(), image.frames[0].width,
                      image.frames[0].height, image.frames.size(), image.hot_x, image.hot_y);
        else
          std::printf("FAIL %s: %s\n", name.c_str(), error.c_str()), ++failures;
      }
      closedir(dir);
    }
  }
  std::printf(failures ? "%d failure(s)\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
