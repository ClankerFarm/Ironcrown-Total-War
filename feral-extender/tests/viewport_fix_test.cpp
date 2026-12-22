// Runs the real patch and detours against a synthetic game image that has Feral's bytes at the
// real addresses, then calls the patched functions.
#include "hooks_viewport.h"

#include <sys/mman.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>

#include "feral_addresses.h"
#include "qol_features.h"

namespace {

using namespace mfmtw::feral;

#define CHECK(cond)                                                             \
  do {                                                                          \
    if (!(cond)) {                                                              \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      std::exit(1);                                                             \
    }                                                                           \
  } while (0)

struct Rect16 {
  float v[4];
};
using TransformFn = Rect16 (*)(void*, const Rect16*);
using SetViewport1Fn = uint64_t (*)(void*, void*, void*);
using SetViewport2Fn = uint64_t (*)(void*, void*, void*, void*);

constexpr uint64_t kBase = 0x100000000ULL;
constexpr size_t kImageSize = 0x1560000;

void Put(uint8_t* image, uint64_t va, std::initializer_list<int> bytes) {
  uint8_t* p = image + (va - kBase);
  for (int b : bytes) *p++ = static_cast<uint8_t>(b);
}

uint8_t* MakeImage(bool known, bool transform_matches) {
  void* mem = ::mmap(nullptr, kImageSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  CHECK(mem != MAP_FAILED);
  auto* image = static_cast<uint8_t*>(mem);
  if (known) {
    Put(image, 0x1008af450ULL, {0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x87, 0xc0, 0, 0, 0, 0x83});
    Put(image, 0x100508250ULL,
        {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89, 0xfb, 0x0f, 0x57, 0xc9});
  }
  // Stand-in transform with Feral's prologue; returns an all-zero rect, i.e. a wrong size.
  Put(image, addr::kFnViewportTransform,
      {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48, 0x83, 0xec, 0x10,
       0x0f, 0x57, 0xc0, 0x0f, 0x57, 0xc9,                                // xorps xmm0 / xmm1
       0x48, 0x83, 0xc4, 0x10, 0x5b, 0x41, 0x5e, 0x41, 0x5f, 0x5d, 0xc3});
  if (!transform_matches) image[addr::kFnViewportTransform - kBase + 8] = 0x90;
  // Returns *(self + 0x88).
  Put(image, addr::kFnMetalSetViewport1,
      {0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8b, 0x87, 0x88, 0, 0, 0,
       0x48, 0x83, 0xc4, 0x30, 0x5d, 0xc3});
  // Loads *(a + 0x20) and returns packet & 7.
  Put(image, addr::kFnMetalSetViewport2,
      {0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8b, 0x7e, 0x20, 0x89, 0xc8,
       0x83, 0xe0, 0x07, 0x48, 0x83, 0xc4, 0x30, 0x5d, 0xc3});
  CHECK(::mprotect(mem, kImageSize, PROT_READ | PROT_EXEC) == 0);
  const auto start = reinterpret_cast<uintptr_t>(image);
  InitHookEngine(start - kBase, start, start + kImageSize);
  return image;
}

bool Same(const ViewportRect& a, double x, double y, double w, double h) {
  return a.x == x && a.y == y && a.w == w && a.h == h;
}

void TestGuardLogic() {
  // Full frame, then a centred 95% copy: restored.
  {
    ViewportGuard g;
    ViewportRect full{0, 0, 2560, 1440};
    CHECK(!g.Filter(&full));
    ViewportRect vp{64, 36, 2432, 1368};
    CHECK(g.Filter(&vp));
    CHECK(Same(vp, 0, 0, 2560, 1440));
    // Only the viewport right after the full one is a candidate.
    ViewportRect again{64, 36, 2432, 1368};
    CHECK(!g.Filter(&again));
  }
  // Viewports that must be left alone, each directly after a full frame.
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const ViewportRect untouched[] = {
      {0, 0, 512, 512},            // small render target at the origin
      {0, 180, 2560, 1080},        // letterbox bars
      {320, 0, 1920, 1440},        // pillarbox bars
      {100, 36, 2432, 1368},       // off centre
      {640, 360, 1280, 640},       // not centred vertically
      {780, 220, 1000, 1000},      // centred, different aspect
      {2, 1.125, 2556, 1437.75},   // under 0.5% smaller
      {1200, 675, 160, 90},        // tiny
      {64, 36, 2432, 0},           // empty
      {nan, 36, 2432, 1368},
      {64, 36, 2432, nan},
  };
  for (const ViewportRect& c : untouched) {
    ViewportGuard g;
    ViewportRect full{0, 0, 2560, 1440};
    CHECK(!g.Filter(&full));
    ViewportRect vp = c;
    CHECK(!g.Filter(&vp));
    CHECK(std::memcmp(&vp, &c, sizeof(vp)) == 0);
  }
  // No full frame seen yet: nothing to restore to.
  {
    ViewportGuard g;
    ViewportRect vp{64, 36, 2432, 1368};
    CHECK(!g.Filter(&vp));
  }
  // A real window resize moves the reference size, it is never pinned to the old one.
  {
    ViewportGuard g;
    ViewportRect big{0, 0, 2560, 1440};
    CHECK(!g.Filter(&big));
    ViewportRect small{0, 0, 1280, 720};
    CHECK(!g.Filter(&small));
    CHECK(Same(small, 0, 0, 1280, 720));
    ViewportRect vp{32, 18, 1216, 684};
    CHECK(g.Filter(&vp));
    CHECK(Same(vp, 0, 0, 1280, 720));
  }
}

struct alignas(16) Packet {
  uint8_t bytes[96] = {};
  // Viewport slot for a packet pointer of bytes + skew.
  uint8_t* Slot(size_t skew) { return bytes + ((skew + 7u) & ~size_t{7}) + 0x10; }
  void Set(size_t skew, const ViewportRect& r) { std::memcpy(Slot(skew), &r, sizeof(r)); }
  ViewportRect Get(size_t skew) {
    ViewportRect r;
    std::memcpy(&r, Slot(skew), sizeof(r));
    return r;
  }
};

void TestMetalGuards(uint8_t* image) {
  auto set1 = reinterpret_cast<SetViewport1Fn>(image + (addr::kFnMetalSetViewport1 - kBase));
  auto set2 = reinterpret_cast<SetViewport2Fn>(image + (addr::kFnMetalSetViewport2 - kBase));
  alignas(16) uint8_t object[256] = {};
  const uint64_t marker = 0x1122334455667788ULL;
  std::memcpy(object + 0x88, &marker, sizeof(marker));

  for (size_t skew : {size_t{0}, size_t{3}}) {
    Packet full, shrunk;
    full.Set(skew, {0, 0, 2560, 1440});
    shrunk.Set(skew, {64, 36, 2432, 1368});
    CHECK(set1(object, nullptr, full.bytes + skew) == marker);  // original still runs
    CHECK(set1(object, nullptr, shrunk.bytes + skew) == marker);
    CHECK(Same(full.Get(skew), 0, 0, 2560, 1440));
    CHECK(Same(shrunk.Get(skew), 0, 0, 2560, 1440));

    shrunk.Set(skew, {64, 36, 2432, 1368});
    CHECK(set2(nullptr, object, nullptr, full.bytes + skew) == skew);
    CHECK(set2(nullptr, object, nullptr, shrunk.bytes + skew) == skew);
    CHECK(Same(shrunk.Get(skew), 0, 0, 2560, 1440));
  }
}

}  // namespace

int main() {
  ::unsetenv("MFMTW_VIEWPORT_FIX");
  mfmtw::qol::InitFromEnv();
  CHECK(mfmtw::qol::GetConfig().viewport_fix);  // on unless turned off
  CHECK(!mfmtw::qol::GetConfig().viewport_only);

  TestGuardLogic();

  const Rect16 in{{1.5f, -2.0f, 2560.0f, 1440.0f}};
  const auto transform_of = [](uint8_t* image) {
    return reinterpret_cast<TransformFn>(image + (addr::kFnViewportTransform - kBase));
  };

  // Matching game: the transform returns its input and no other byte of the game changes.
  {
    uint8_t* image = MakeImage(true, true);
    CHECK(transform_of(image)(nullptr, &in).v[2] == 0.0f);
    auto* expected = static_cast<uint8_t*>(std::malloc(kImageSize));
    CHECK(expected != nullptr);
    std::memcpy(expected, image, kImageSize);
    Put(expected, addr::kFnViewportTransform,
        {0xf2, 0x0f, 0x10, 0x06, 0xf2, 0x0f, 0x10, 0x4e, 0x08, 0xc3});
    const HookStats s = InstallViewportFix();
    CHECK(s.installed == 1 && s.failed == 0);
    CHECK(std::memcmp(expected, image, kImageSize) == 0);
    std::free(expected);
    const Rect16 out = transform_of(image)(nullptr, &in);
    CHECK(std::memcmp(&out, &in, sizeof(in)) == 0);
    CHECK(ApplyViewportPassthrough() == ViewportPatchResult::kAlreadyApplied);
  }
  // Transform changed: it is left untouched and the backup covers the bug.
  {
    uint8_t* image = MakeImage(true, false);
    uint8_t before[16];
    std::memcpy(before, image + (addr::kFnViewportTransform - kBase), sizeof(before));
    const HookStats s = InstallViewportFix();
    CHECK(s.installed == 2 && s.failed == 1);
    CHECK(std::memcmp(before, image + (addr::kFnViewportTransform - kBase), sizeof(before)) == 0);
    TestMetalGuards(image);
  }
  // Unknown game build, and the off switch: not a single byte changes.
  for (const bool known : {false, true}) {
    uint8_t* image = MakeImage(known, true);
    auto* copy = static_cast<uint8_t*>(std::malloc(kImageSize));
    CHECK(copy != nullptr);
    std::memcpy(copy, image, kImageSize);
    if (known) {
      ::setenv("MFMTW_VIEWPORT_FIX", "0", 1);
      mfmtw::qol::InitFromEnv();
    }
    const HookStats s = InstallViewportFix();
    CHECK(s.installed == 0 && s.failed == 0);
    CHECK(std::memcmp(copy, image, kImageSize) == 0);
    std::free(copy);
  }

  std::puts("viewport_fix_test: all assertions passed");
  return 0;
}
