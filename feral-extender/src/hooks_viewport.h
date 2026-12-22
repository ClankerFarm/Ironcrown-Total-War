#pragma once

#include <cstdint>

#include "hook_engine.h"

namespace mfmtw::feral {

// Fixes the "shrinking picture" bug: Feral's rectangle transform at 0x10155cac0 insets the
// presentation rectangle, so the frame is drawn centred and slightly too small in the window.
//
//   Fix:    the transform returns its input unchanged (10 bytes, nothing else is touched).
//   Backup: installed only if the fix cannot be applied. Restores a shrunken presentation
//           viewport to the full-size viewport set immediately before it.
//
// Both check the game's bytes before writing anything.

enum class ViewportPatchResult {
  kApplied,
  kAlreadyApplied,
  kMismatch,     // Different code at the address (e.g. a new Feral build); nothing written.
  kWriteFailed,  // The write or its read-back failed.
};

struct ViewportRect {
  double x = 0;
  double y = 0;
  double w = 0;
  double h = 0;
};

// Backup decision logic, free of game state so it can be unit tested.
class ViewportGuard {
 public:
  // Call for every viewport in submission order. Returns true if *vp was a shrunken copy of the
  // preceding full-size viewport and has been restored.
  bool Filter(ViewportRect* vp);

 private:
  double full_w_ = 0;
  double full_h_ = 0;
  bool prev_was_full_ = false;
};

ViewportPatchResult ApplyViewportPassthrough();

// Applies the fix (or the backup) and logs one machine-readable line that the launcher reads back:
//   [ironcrown-feral][viewport-fix] status=ok|partial|failed|unsupported|off ...
HookStats InstallViewportFix();

}  // namespace mfmtw::feral
