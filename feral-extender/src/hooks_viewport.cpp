#include "stability.h"
#include "hooks_viewport.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "feral_addresses.h"
#include "qol_features.h"

namespace mfmtw::feral {

namespace {

using MetalSetViewport1Fn = void* (*)(void*, void*, void*);
using MetalSetViewport2Fn = void* (*)(void*, void*, void*, void*);
MetalSetViewport1Fn g_orig_set_viewport1 = nullptr;
MetalSetViewport2Fn g_orig_set_viewport2 = nullptr;

std::mutex g_guard_mu;
ViewportGuard g_guard;
uint64_t g_restored_frames = 0;
std::chrono::steady_clock::time_point g_last_report{};

// Command packets hold an MTLViewport (six doubles, x/y/w/h first) 16 bytes past the packet
// pointer rounded up to 8 bytes.
void RestorePacketViewport(void* packet) {
  if (!packet) return;
  const uintptr_t aligned = (reinterpret_cast<uintptr_t>(packet) + 7u) & ~static_cast<uintptr_t>(7u);
  auto* raw = reinterpret_cast<uint8_t*>(aligned + 0x10u);
  ViewportRect vp;
  std::memcpy(&vp, raw, sizeof(vp));
  const ViewportRect before = vp;

  uint64_t total = 0;
  {
    std::lock_guard<std::mutex> lock(g_guard_mu);
    if (!g_guard.Filter(&vp)) return;
    ironstats::Record(ironstats::ViewportRestored);
    ++g_restored_frames;
    const auto now = std::chrono::steady_clock::now();
    if (g_restored_frames == 1 || now - g_last_report > std::chrono::seconds(5)) {
      g_last_report = now;
      total = g_restored_frames;
    }
  }
  std::memcpy(raw, &vp, sizeof(vp));
  if (total != 0) {
    std::fprintf(stderr,
                 "[ironcrown-feral][display] restored shrunken presentation viewport "
                 "%.0fx%.0f@(%.0f,%.0f) -> %.0fx%.0f (total %llu frames)\n",
                 before.w, before.h, before.x, before.y, vp.w, vp.h,
                 static_cast<unsigned long long>(total));
  }
}

void* HookedMetalSetViewport1(void* self, void* a, void* packet) {
  RestorePacketViewport(packet);
  return g_orig_set_viewport1(self, a, packet);
}

void* HookedMetalSetViewport2(void* self, void* a, void* b, void* packet) {
  RestorePacketViewport(packet);
  return g_orig_set_viewport2(self, a, b, packet);
}

bool InText(uint64_t static_va, size_t len) {
  const uintptr_t addr = GameAddr(static_va);
  return addr >= TextStart() && addr < TextEnd() && len <= TextEnd() - addr;
}

int InstallMetalGuards() {
  static constexpr uint8_t kPreSetViewport1[15] = {
      0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8b, 0x87, 0x88, 0x00, 0x00, 0x00};
  static constexpr uint8_t kPreSetViewport2[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x30, 0x48,
      0x8b, 0x7e, 0x20, 0x89, 0xc8, 0x83, 0xe0, 0x07};
  int installed = 0;
  if (InText(addr::kFnMetalSetViewport1, sizeof(kPreSetViewport1)) &&
      InstallDetour(addr::kFnMetalSetViewport1, 15, kPreSetViewport1, sizeof(kPreSetViewport1),
                    reinterpret_cast<void*>(&HookedMetalSetViewport1),
                    reinterpret_cast<void**>(&g_orig_set_viewport1), "MetalSetViewport1")) {
    ++installed;
  }
  if (InText(addr::kFnMetalSetViewport2, sizeof(kPreSetViewport2)) &&
      InstallDetour(addr::kFnMetalSetViewport2, 17, kPreSetViewport2, sizeof(kPreSetViewport2),
                    reinterpret_cast<void*>(&HookedMetalSetViewport2),
                    reinterpret_cast<void**>(&g_orig_set_viewport2), "MetalSetViewport2")) {
    ++installed;
  }
  return installed;
}

const char* ResultName(ViewportPatchResult r) {
  switch (r) {
    case ViewportPatchResult::kApplied: return "applied";
    case ViewportPatchResult::kAlreadyApplied: return "already_applied";
    case ViewportPatchResult::kMismatch: return "mismatch";
    case ViewportPatchResult::kWriteFailed: return "write_failed";
  }
  return "unknown";
}

void Report(const char* status, const char* root, int guards) {
  // The launcher parses this line (app/ViewportFixReport.swift); keep the two in step.
  std::fprintf(stderr, "[ironcrown-feral][viewport-fix] status=%s root=%s guard=%d/2\n", status,
               root, guards);
  std::fflush(stderr);
}

}  // namespace

bool ViewportGuard::Filter(ViewportRect* vp) {
  constexpr double kMinFullW = 1024.0;
  constexpr double kMinFullH = 640.0;
  constexpr double kMinScale = 0.08;
  constexpr double kMaxScale = 0.995;
  constexpr double kMinInset = 0.5;
  constexpr double kCentreTolerance = 3.0;
  constexpr double kAspectTolerance = 0.01;

  const bool prev_was_full = prev_was_full_;
  prev_was_full_ = false;
  if (vp->x == 0.0 && vp->y == 0.0 && vp->w >= kMinFullW && vp->h >= kMinFullH) {
    full_w_ = vp->w;
    full_h_ = vp->h;
    prev_was_full_ = true;
    return false;
  }
  // Written so that a NaN in any field fails the test.
  const double full_aspect = prev_was_full ? full_w_ / full_h_ : 0.0;
  const bool shrunken =
      prev_was_full && vp->h > 0.0 && vp->x > kMinInset && vp->y > kMinInset &&
      vp->w >= kMinScale * full_w_ && vp->w <= kMaxScale * full_w_ &&
      std::fabs(2.0 * vp->x + vp->w - full_w_) <= kCentreTolerance &&
      std::fabs(2.0 * vp->y + vp->h - full_h_) <= kCentreTolerance &&
      std::fabs(vp->w / vp->h - full_aspect) <= kAspectTolerance * full_aspect;
  if (!shrunken) return false;
  *vp = ViewportRect{0.0, 0.0, full_w_, full_h_};
  return true;
}

ViewportPatchResult ApplyViewportPassthrough() {
  static constexpr uint8_t kExpected[10] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48};
  static constexpr uint8_t kPassthrough[10] = {
      0xf2, 0x0f, 0x10, 0x06,        // movsd (%rsi), %xmm0
      0xf2, 0x0f, 0x10, 0x4e, 0x08,  // movsd 8(%rsi), %xmm1
      0xc3};                         // retq
  if (!InText(addr::kFnViewportTransform, sizeof(kPassthrough))) {
    return ViewportPatchResult::kMismatch;
  }
  const auto* cur = GamePtr<const uint8_t>(addr::kFnViewportTransform);
  if (std::memcmp(cur, kPassthrough, sizeof(kPassthrough)) == 0) {
    return ViewportPatchResult::kAlreadyApplied;
  }
  if (std::memcmp(cur, kExpected, sizeof(kExpected)) != 0) return ViewportPatchResult::kMismatch;
  if (!PatchBytes(addr::kFnViewportTransform, kExpected, kPassthrough, sizeof(kPassthrough),
                  "ViewportShrinkFix") ||
      std::memcmp(cur, kPassthrough, sizeof(kPassthrough)) != 0) {
    return ViewportPatchResult::kWriteFailed;
  }
  return ViewportPatchResult::kApplied;
}

HookStats InstallViewportFix() {
  HookStats stats{};
  if (!mfmtw::qol::GetConfig().viewport_fix) {
    Report("off", "skipped", 0);
    return stats;
  }
  if (!IsKnownFeralBinary()) {
    Report("unsupported", "skipped", 0);
    return stats;
  }
  const ViewportPatchResult root = ApplyViewportPassthrough();
  const bool root_ok = root == ViewportPatchResult::kApplied ||
                       root == ViewportPatchResult::kAlreadyApplied;
  if (root_ok) {
    stats.installed = 1;
    Report("ok", ResultName(root), 0);
    return stats;
  }
  const int guards = InstallMetalGuards();
  stats.installed = guards;
  stats.failed = 1 + (2 - guards);
  Report(guards == 2 ? "partial" : "failed", ResultName(root), guards);
  return stats;
}

}  // namespace mfmtw::feral
