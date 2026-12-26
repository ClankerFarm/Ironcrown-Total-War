#include "hooks_modules.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>

#include "blood_pools.h"
#include "feral_addresses.h"
#include "input_cocoa.h"
#include "qol_features.h"

// Native macOS Metal battlefield blood pool collector & camera tracker, gated by
// MFMTW_BLOOD_POOLS (reversible self-contained module):
//  - Hooks SOLDIER::BecomeCorpse (0x10064cf80) to capture exact resting ground (x, y, z)
//    when any soldier or mount finishes dying on the battlefield.
//  - Hooks Camera::ApplyToDevice (0x100503740) to snapshot Feral's live 3D battle camera
//    View matrix (0x103f84478), Projection matrix (0x103f84540), and 3D Viewport (0x103f84500)
//    before 2D UI resets the view matrix to identity.

namespace mfmtw::feral {
namespace {

constexpr uint64_t kAddrBattleCameraPtr = 0x101dcfbe0ULL;
constexpr uint64_t kAddrMountVtable = 0x101df5540ULL;
constexpr uint64_t kAddrHorseVtable = 0x101e903a8ULL;
constexpr uint64_t kAddrCachedViewMatrix = 0x103f84478ULL;
constexpr uint64_t kAddrCachedProjMatrix = 0x103f84540ULL;
constexpr uint64_t kAddrCached3dViewport = 0x103f84500ULL;
constexpr uint64_t kAddrCached2dViewport = 0x103f845a0ULL;

struct D3dViewport9 {
  uint32_t x;
  uint32_t y;
  uint32_t width;
  uint32_t height;
  float min_z;
  float max_z;
};

using SoldierBecomeCorpseFn = void (*)(void* soldier, uint32_t anim_id);
// SysV x86-64 ABI: apply_to_d3d and use_crop are 1-byte booleans tested via cmpb $0.
using ApplyCameraFn = uint8_t (*)(void* cam, uint8_t apply_to_d3d, uint8_t use_crop,
                                  uint32_t top_crop, uint32_t bottom_crop,
                                  float z_near, float z_far, float min_z, float max_z);
using UiManagerRenderFn = void (*)(void* ui_mgr);

SoldierBecomeCorpseFn g_orig_soldier_become_corpse = nullptr;
ApplyCameraFn g_orig_apply_camera = nullptr;
UiManagerRenderFn g_orig_ui_manager_render = nullptr;
std::atomic<uintptr_t> g_last_battle_state{0};
std::atomic<uint32_t> g_last_battle_phase{0};

void SyncBattleLifecycleLocked() {
  if (IsStratCameraActive()) {
    if (g_last_battle_state.exchange(0, std::memory_order_relaxed) != 0) {
      g_last_battle_phase.store(0, std::memory_order_relaxed);
      mfmtw::blood::ClearBloodPools();
    } else {
      mfmtw::blood::InvalidateCamera();
    }
    return;
  }

  auto* const* battle_slot = GamePtr<void*>(addr::kBattleStatePtr);
  void* const battle = battle_slot ? *battle_slot : nullptr;
  const uintptr_t battle_addr = reinterpret_cast<uintptr_t>(battle);
  const uint32_t phase = battle ? *reinterpret_cast<const uint32_t*>(battle) : 0u;

  const uintptr_t prev_addr = g_last_battle_state.load(std::memory_order_relaxed);
  const uint32_t prev_phase = g_last_battle_phase.load(std::memory_order_relaxed);

  // Clear pools whenever a battle ends, a new battle/rematch starts, or phase resets from active
  // combat (>= 5) back into pre-battle/deployment (< 5). Works in both viewport_only and full mode.
  if (battle_addr == 0u || (prev_addr != 0u && battle_addr != prev_addr) ||
      (prev_phase >= 5u && phase < 5u)) {
    if (prev_addr != 0u || mfmtw::blood::ActiveBloodPoolCount() > 0u) {
      mfmtw::blood::ClearBloodPools();
    } else {
      mfmtw::blood::InvalidateCamera();
    }
  }
  g_last_battle_state.store(battle_addr, std::memory_order_relaxed);
  g_last_battle_phase.store(phase, std::memory_order_relaxed);
}

// SOLDIER+0x6a0: the rider's horse. Riders and horses share the SOLDIER layout. The engine makes
// the horse a corpse inside its rider's BecomeCorpse and never calls BecomeCorpse for it.
constexpr size_t kOffRiderMount = 0x6a0u;

bool IsMountObject(const void* obj) {
  if (!obj) return false;
  void* const vtable = *static_cast<void* const*>(obj);
  return vtable == GamePtr<void>(kAddrHorseVtable) || vtable == GamePtr<void>(kAddrMountVtable);
}

void RecordCorpseBlood(const void* body, bool is_mount) {
  // SOLDIER+0x20/+0x24/+0x28: world (x, y_feet, z), verified from SND_SOLDIER_POSITIONER
  // (0x10003b84e) and SOLDIER::SnapshotCorpseTransform (0x10064b3a9).
  const auto* s = static_cast<const uint8_t*>(body);
  const float x = *reinterpret_cast<const float*>(s + 0x20u);
  const float y = *reinterpret_cast<const float*>(s + 0x24u);
  const float z = *reinterpret_cast<const float*>(s + 0x28u);
  const uint16_t heading_u16 = *reinterpret_cast<const uint16_t*>(s + 0x58u);
  constexpr float kRadPerStep = 6.28318530717958647692f / 65536.0f;
  mfmtw::blood::RecordSoldierDeath(x, y, z, is_mount, mfmtw::blood::MonotonicSeconds(),
                                   static_cast<float>(heading_u16) * kRadPerStep);
  static std::atomic<bool> logged[2] = {false, false};
  if (!logged[is_mount ? 1 : 0].exchange(true, std::memory_order_relaxed)) {
    std::fprintf(stderr, "[ironcrown-feral][blood] first %s death recorded pos=(%.1f, %.1f, %.1f)\n",
                 is_mount ? "horse" : "soldier", x, y, z);
    std::fflush(stderr);
  }
}

void HookedSoldierBecomeCorpse(void* soldier, uint32_t anim_id) {
  const void* mount =
      soldier ? *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(soldier) + kOffRiderMount)
              : nullptr;
  if (g_orig_soldier_become_corpse) {
    g_orig_soldier_become_corpse(soldier, anim_id);
  }
  if (!soldier || !mfmtw::qol::GetConfig().blood_pools) return;
  if (IsStratCameraActive()) return;

  RecordCorpseBlood(soldier, IsMountObject(soldier));
  if (IsMountObject(mount)) RecordCorpseBlood(mount, true);
}

uint8_t HookedApplyCamera(void* cam, uint8_t apply_to_d3d, uint8_t use_crop, uint32_t top_crop,
                          uint32_t bottom_crop, float z_near, float z_far, float min_z,
                          float max_z) {
  auto* const* battle_cam_slot = GamePtr<void*>(kAddrBattleCameraPtr);
  const bool is_battle_cam = cam && battle_cam_slot && *battle_cam_slot == cam;
  // The one place that sets both the picture and what counts as visible, for every battle layer.
  if (is_battle_cam && !IsStratCameraActive()) z_near *= BattleCameraNearScale();

  const uint8_t ok = g_orig_apply_camera
                         ? g_orig_apply_camera(cam, apply_to_d3d, use_crop, top_crop, bottom_crop,
                                               z_near, z_far, min_z, max_z)
                         : 0u;

  if (!mfmtw::qol::GetConfig().blood_pools) return ok;

  SyncBattleLifecycleLocked();

  if (IsStratCameraActive() || g_last_battle_state.load(std::memory_order_relaxed) == 0u) {
    mfmtw::blood::InvalidateCamera();
    return ok;
  }
  if (!IsBattleCameraActive()) {
    // Keep the last valid battle camera snapshot across transient battle controllers
    // (e.g. meteor/event shake or modal overlays) so blood never flickers off;
    // SnapshotForRender's 1.0s timeout handles genuine non-battle transitions cleanly.
    return ok;
  }

  if (ok == 0u || apply_to_d3d == 0u || !cam) return ok;
  // Skip matrix reads and 4x4 inversion until at least one corpse exists.
  if (mfmtw::blood::ActiveBloodPoolCount() == 0u) return ok;

  if (!is_battle_cam) return ok;

  const float* view = GamePtr<float>(kAddrCachedViewMatrix);
  const float* proj = GamePtr<float>(kAddrCachedProjMatrix);
  const auto* vp3d = GamePtr<D3dViewport9>(kAddrCached3dViewport);
  const auto* vp2d = GamePtr<D3dViewport9>(kAddrCached2dViewport);
  if (!view || !proj || !vp3d) return ok;

  // Reject offscreen render-target camera passes (e.g. 1024x1024 water reflection or 4096x4096
  // shadow passes with use_crop=0 or inverted up.y) so they never overwrite the main 3D battle
  // camera and cause single-frame blood flickering on the Metal thread.
  if (view[5] <= 0.0f || z_far < 400.0f) return ok;
  if (vp2d && vp2d->width > 0u && vp2d->height > 0u && vp3d->width > 0u && vp3d->height > 0u) {
    if (vp3d->width != vp2d->width || vp3d->height > vp2d->height ||
        vp3d->height < vp2d->height / 2u) {
      return ok;
    }
    // Reject auxiliary uncropped camera calls (use_crop=0) when the active 3D battle viewport is
    // cropped above the HUD so they never overwrite vp_norm and stretch/flicker blood for 1 frame.
    if (use_crop == 0u && vp3d->height < vp2d->height) {
      return ok;
    }
  }

  float vp_norm[4] = {0.0f, 0.0f, 1.0f, 1.0f};
  float slice_min_z = min_z;
  float slice_max_z = max_z;

  if (use_crop != 0u && vp3d->width > 0u && vp3d->height > 0u) {
    const uint32_t full_w =
        (vp2d && vp2d->width >= vp3d->x + vp3d->width) ? vp2d->width : (vp3d->x + vp3d->width);
    const uint32_t full_h =
        (vp2d && vp2d->height >= vp3d->y + vp3d->height) ? vp2d->height : (vp3d->y + vp3d->height);
    if (full_w > 0u && full_h > 0u) {
      vp_norm[0] = static_cast<float>(vp3d->x) / static_cast<float>(full_w);
      vp_norm[1] = static_cast<float>(vp3d->y) / static_cast<float>(full_h);
      vp_norm[2] = static_cast<float>(vp3d->width) / static_cast<float>(full_w);
      vp_norm[3] = static_cast<float>(vp3d->height) / static_cast<float>(full_h);
    }
    slice_min_z = vp3d->min_z;
    slice_max_z = vp3d->max_z;
  }
  // Skip degenerate skybox slices (e.g. Layer 4 min_z=1.0, max_z=1.0) before locking or inverting.
  if (slice_max_z <= slice_min_z + 1e-5f) return ok;

  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, slice_min_z, slice_max_z, z_near, z_far,
                                  mfmtw::blood::MonotonicSeconds());
  static std::atomic<bool> logged_cam{false};
  if (!logged_cam.exchange(true, std::memory_order_relaxed)) {
    float eye[3] = {};
    mfmtw::blood::ExtractEyeFromLookAtLH(view, eye);
    std::fprintf(
        stderr,
        "[ironcrown-feral][blood] first battle camera slice vp=(%.2f,%.2f,%.2f,%.2f) z=[%.2f,%.2f] near=%.2f far=%.0f eye=(%.1f,%.1f,%.1f)\n",
        vp_norm[0], vp_norm[1], vp_norm[2], vp_norm[3], slice_min_z, slice_max_z, z_near, z_far,
        eye[0], eye[1], eye[2]);
    std::fflush(stderr);
  }
  return ok;
}

// Detach the D3D9 depth-stencil surface around UI_MANAGER::Render() during battles with active
// blood pools. Medieval II's 2D UI (hover unit names, tooltips, HUD cards, Escape pause menu)
// never uses the Z-buffer, and detaching it forces Feral's IndirectX to close the 3D Metal render
// pass and open a clean depthless 2D UI render pass — giving Metal blood pools an exact pre-UI
// injection boundary so all tooltips and menus always render cleanly ABOVE the blood.
void HookedBloodUiManagerRender(void* ui_mgr) {
  if (!g_orig_ui_manager_render) return;
  // Gate on active battle pools rather than IsBattleCameraActive() so transient cameras (meteors,
  // cutscenes, modals) never skip the 3D/2D UI split and let Escape menus draw into the 3D pass.
  if (!mfmtw::qol::GetConfig().blood_pools || mfmtw::blood::ActiveBloodPoolCount() == 0u ||
      IsStratCameraActive()) {
    g_orig_ui_manager_render(ui_mgr);
    return;
  }

  // Hand this frame's camera and pools to the encoder now: by the time it encodes this frame, the
  // game thread is already moving the camera for a later one.
  QueueBloodForFrame();

  auto* const* dev_slot = GamePtr<void*>(addr::kD3dDevicePtr);
  void* dev = dev_slot ? *dev_slot : nullptr;
  void* saved_ds = nullptr;
  bool detached = false;

  if (dev) {
    auto* vtbl = *reinterpret_cast<void* const* const*>(dev);
    if (vtbl) {
      // Standard x86-64 IDirect3DDevice9 vtable: slot 39 (0x138) SetDepthStencilSurface,
      // slot 40 (0x140) GetDepthStencilSurface.
      using SetDsFn = int32_t (*)(void*, void*);
      using GetDsFn = int32_t (*)(void*, void**);
      auto get_ds = reinterpret_cast<GetDsFn>(vtbl[40]);
      auto set_ds = reinterpret_cast<SetDsFn>(vtbl[39]);
      if (get_ds && set_ds && get_ds(dev, &saved_ds) == 0 && saved_ds != nullptr) {
        if (set_ds(dev, nullptr) == 0) {
          detached = true;
          static std::atomic<bool> logged_split{false};
          if (!logged_split.exchange(true, std::memory_order_relaxed)) {
            std::fprintf(stderr,
                         "[ironcrown-feral][blood] split 3D/2D UI render pass for pre-UI blood injection\n");
            std::fflush(stderr);
          }
        }
      }
    }
  }

  g_orig_ui_manager_render(ui_mgr);

  if (saved_ds) {
    if (detached && dev) {
      auto* vtbl = *reinterpret_cast<void* const* const*>(dev);
      if (vtbl) {
        using SetDsFn = int32_t (*)(void*, void*);
        auto set_ds = reinterpret_cast<SetDsFn>(vtbl[39]);
        if (set_ds) set_ds(dev, saved_ds);
      }
    }
    // Balance GetDepthStencilSurface's AddRef (IUnknown::Release = vtable slot 2 / 0x10).
    auto* ds_vtbl = *reinterpret_cast<void* const* const*>(saved_ds);
    if (ds_vtbl) {
      using ReleaseFn = uint32_t (*)(void*);
      auto rel = reinterpret_cast<ReleaseFn>(ds_vtbl[2]);
      if (rel) rel(saved_ds);
    }
  }
}

}  // namespace

void ResetBloodPoolsForBattleExit() {
  g_last_battle_state.store(0, std::memory_order_relaxed);
  g_last_battle_phase.store(0, std::memory_order_relaxed);
  mfmtw::blood::ClearBloodPools();
}

HookStats InstallBloodPoolHooks() {
  HookStats stats{};
  const auto& cfg = mfmtw::qol::GetConfig();
  const bool low_camera = cfg.m2ex_mode && cfg.improved_camera && !cfg.viewport_only;
  if (!cfg.blood_pools && !low_camera) return stats;

  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  {
    static constexpr uint8_t kPreApplyCamera[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x78};
    record(InstallDetour(0x100503740ULL, 17, kPreApplyCamera, sizeof(kPreApplyCamera),
                         reinterpret_cast<void*>(&HookedApplyCamera),
                         reinterpret_cast<void**>(&g_orig_apply_camera),
                         "BloodPools_CameraApplyToDevice"));
  }

  if (!cfg.blood_pools) return stats;

  {
    static constexpr uint8_t kPreSoldierBecomeCorpse[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89,
        0xfb, 0x80, 0x8f, 0xaf, 0x06, 0x00, 0x00, 0x80};
    record(InstallDetour(0x10064cf80ULL, 16, kPreSoldierBecomeCorpse,
                         sizeof(kPreSoldierBecomeCorpse),
                         reinterpret_cast<void*>(&HookedSoldierBecomeCorpse),
                         reinterpret_cast<void**>(&g_orig_soldier_become_corpse),
                         "BloodPools_SoldierBecomeCorpse"));
  }

  {
    static constexpr uint8_t kPreUiManagerRender[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x83, 0x7f, 0x74, 0xff};
    record(InstallDetour(addr::kFnUiManagerRenderExpected, 18, kPreUiManagerRender,
                         sizeof(kPreUiManagerRender),
                         reinterpret_cast<void*>(&HookedBloodUiManagerRender),
                         reinterpret_cast<void**>(&g_orig_ui_manager_render),
                         "BloodPools_UiManagerRender"));
  }

  if (stats.installed == 3) {
    std::fprintf(stderr, "[ironcrown-feral][blood] battlefield blood pool hooks installed\n");
  }
  return stats;
}

}  // namespace mfmtw::feral
