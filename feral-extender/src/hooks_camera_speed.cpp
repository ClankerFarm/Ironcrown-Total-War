#include "hooks_modules.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "input_cocoa.h"
#include "feralex_config.h"
#include "qol_features.h"

namespace mfmtw::feral {

namespace {

// ============================================================================
// 360-Degree Rotatable Campaign Map Camera
// ============================================================================

using InitCullingRadiiFn = void (*)(void* view, const float dir[3], float height);
using ComputeCameraEyeLookFn = void (*)(void* view, float out_eye[3], float out_look[3],
                                        float dist, uint8_t add_terrain_y, uint8_t use_zoom_curve);
using RtsCamComputeEyeAndLookFn = uint8_t (*)(const float target_xyz[3], uint16_t yaw_u16,
                                              float out_eye[3], float out_look[3], float height);

InitCullingRadiiFn g_orig_init_culling = nullptr;
ComputeCameraEyeLookFn g_orig_compute_eye_look = nullptr;
RtsCamComputeEyeAndLookFn g_orig_rts_compute_eye_look = nullptr;

float g_strat_yaw = 0.0f;
// Free look on the campaign map: change of camera elevation from the one the zoom level gives.
float g_strat_tilt = 0.0f;
bool g_strat_returning = false;     // Easing back to the normal view.
float g_strat_draw_radius = 54.0f;  // Tiles drawn around the map focus.
float g_pan_acc_x = 0.0f;
float g_pan_acc_y = 0.0f;
std::chrono::steady_clock::time_point g_last_cam_tick{};
std::chrono::steady_clock::time_point g_last_pan_tick{};

void HookedInitCullingRadii(void* view, const float dir[3], float height) {
  g_strat_yaw = 0.0f;
  g_strat_tilt = 0.0f;
  g_strat_returning = false;
  g_pan_acc_x = 0.0f;
  g_pan_acc_y = 0.0f;
  g_orig_init_culling(view, dir, height);
  const auto& cfg = mfmtw::qol::GetConfig();
  const bool turns = cfg.campaign_rotate_camera || cfg.free_look;
  if ((cfg.improved_camera || turns) && view) {
    auto* v = static_cast<char*>(view);
    const int32_t hw_far = *reinterpret_cast<const int32_t*>(v + 0x10);
    const int32_t hw_near = *reinterpret_cast<const int32_t*>(v + 0x14);
    const int32_t d_far = *reinterpret_cast<const int32_t*>(v + 0x18);
    const int32_t d_near = *reinterpret_cast<const int32_t*>(v + 0x1C);
    const auto r = mfmtw::qol::ComputeStratCullingRadii(
        hw_far, hw_near, d_far, d_near, cfg.improved_camera, turns);
    g_strat_draw_radius = static_cast<float>(
        std::min({r.half_width_far, r.half_width_near, r.depth_far, r.depth_near}));
    *reinterpret_cast<int32_t*>(v + 0x10) = r.half_width_far;
    *reinterpret_cast<int32_t*>(v + 0x14) = r.half_width_near;
    *reinterpret_cast<int32_t*>(v + 0x18) = r.depth_far;
    *reinterpret_cast<int32_t*>(v + 0x1C) = r.depth_near;
    *reinterpret_cast<int32_t*>(v + 0x20) = r.ring_w;
    *reinterpret_cast<int32_t*>(v + 0x24) = r.ring_h;
  }
}

void HookedComputeCameraEyeLook(void* view, float out_eye[3], float out_look[3],
                                float dist, uint8_t add_terrain_y, uint8_t use_zoom_curve) {
  const auto now = std::chrono::steady_clock::now();
  float dt = 0.016f;
  if (g_last_cam_tick.time_since_epoch().count() != 0) {
    dt = std::clamp(std::chrono::duration<float>(now - g_last_cam_tick).count(), 0.0f, 0.1f);
  }
  g_last_cam_tick = now;

  bool q_down = false;
  bool e_down = false;
  bool reset_yaw = false;
  float mmb_dx = 0.0f;
  ConsumeStratCameraInput(&q_down, &e_down, &mmb_dx, &reset_yaw);
  const bool frozen = IsEscapeMenuOpen();
  if (frozen) {
    q_down = e_down = reset_yaw = false;
    mmb_dx = 0.0f;
  }

  const auto& cfg = mfmtw::qol::GetConfig();
  const bool enabled = cfg.campaign_rotate_camera || cfg.free_look;
  bool look_moved = false;
  if (cfg.free_look) {
    FreeLookInput look = ConsumeFreeLookInput();
    if (frozen) look = {};
    if (look.reset || reset_yaw) g_strat_returning = true;
    reset_yaw = false;  // Ease back instead of jumping.
    look_moved = look.dx != 0.0f || look.dy != 0.0f;
    if (look_moved || q_down || e_down) g_strat_returning = false;
    mmb_dx += look.dx;
    // Pushing the mouse forward looks up, toward the horizon: a lower camera.
    g_strat_tilt += look.dy * 0.004f;
    if (g_strat_returning &&
        mfmtw::qol::EaseFreeLookHome(&g_strat_yaw, &g_strat_tilt, dt)) {
      g_strat_yaw = 0.0f;
      g_strat_tilt = 0.0f;
      g_strat_returning = false;
    }
  }
  if (!enabled || reset_yaw) {
    g_strat_yaw = 0.0f;
  } else {
    constexpr float kKeyRotSpeed = 1.8f;
    constexpr float kMouseRotSpeed = 0.0055f;
    constexpr float kPi = 3.14159265358979323846f;
    const float key_dir = (e_down ? 1.0f : 0.0f) - (q_down ? 1.0f : 0.0f);
    g_strat_yaw += key_dir * kKeyRotSpeed * dt + mmb_dx * kMouseRotSpeed;
    while (g_strat_yaw > kPi) g_strat_yaw -= 2.0f * kPi;
    while (g_strat_yaw < -kPi) g_strat_yaw += 2.0f * kPi;
  }

  // Must capture override flag BEFORE calling original (original clears +0x7811).
  const bool was_override =
      view && *reinterpret_cast<const uint8_t*>(static_cast<const char*>(view) + 0x7811) != 0;

  g_orig_compute_eye_look(view, out_eye, out_look, dist, add_terrain_y, use_zoom_curve);

  if (!enabled || !use_zoom_curve || !view || !out_eye || !out_look || was_override) return;
  const bool tilted = cfg.free_look && std::fabs(g_strat_tilt) > 1e-6f;
  if (std::fabs(g_strat_yaw) <= 1e-6f && !tilted) return;

  auto* v = static_cast<char*>(view);
  const float t = *reinterpret_cast<const float*>(v + 0x7848);
  const float tx = *reinterpret_cast<const float*>(v + 0x7170) * t +
                   *reinterpret_cast<const float*>(v + 0x717C) * (1.0f - t);
  const float tz = *reinterpret_cast<const float*>(v + 0x7178) * t +
                   *reinterpret_cast<const float*>(v + 0x7184) * (1.0f - t);
  const float s = std::sin(g_strat_yaw);
  const float co = std::cos(g_strat_yaw);

  float d_eye = out_eye[2] - tz;
  const float d_look = out_look[2] - tz;
  if (tilted) {
    const auto* cam_mgr = *GamePtr<const uint8_t*>(addr::kCameraManagerPtr);
    const float fov = cam_mgr ? *reinterpret_cast<const float*>(cam_mgr + 0x10c) : 0.7853982f;
    float height = out_eye[1] - out_look[1];
    // Two tiles of margin: the drawn square is centred on a whole tile, not on the exact focus.
    mfmtw::qol::TiltCampaignView(&height, &d_eye, d_look, fov,
                                 std::clamp(GetGameViewAspect(), 1.0f, 4.0f),
                                 g_strat_draw_radius - 2.0f, look_moved, &g_strat_tilt);
    out_eye[1] = out_look[1] + height;
    *reinterpret_cast<float*>(v + 0x7220) = out_eye[1];
  }
  const float ex = tx + s * d_eye;
  const float ez = tz + co * d_eye;
  const float lx = tx + s * d_look;
  const float lz = tz + co * d_look;

  out_eye[0] = ex;
  out_eye[2] = ez;
  out_look[0] = lx;
  out_look[2] = lz;
  *reinterpret_cast<float*>(v + 0x721C) = ex;
  *reinterpret_cast<float*>(v + 0x7224) = ez;
  *reinterpret_cast<float*>(v + 0x7228) = lx;
  *reinterpret_cast<float*>(v + 0x7230) = lz;
}

void HookedStratMapPanWrapper(int32_t dx, int32_t dy) {
  int32_t out_dx = dx;
  int32_t out_dy = dy;
  const auto& cfg = mfmtw::qol::GetConfig();
  if ((cfg.campaign_rotate_camera || cfg.free_look) && std::fabs(g_strat_yaw) > 1e-6f) {
    const auto now = std::chrono::steady_clock::now();
    if (g_last_pan_tick.time_since_epoch().count() != 0 &&
        std::chrono::duration<float>(now - g_last_pan_tick).count() > 0.15f) {
      g_pan_acc_x = 0.0f;
      g_pan_acc_y = 0.0f;
    }
    g_last_pan_tick = now;

    const float fdx = static_cast<float>(dx);
    const float fdy = static_cast<float>(dy);
    const float s = std::sin(g_strat_yaw);
    const float co = std::cos(g_strat_yaw);
    g_pan_acc_x += fdx * co + fdy * s;
    g_pan_acc_y += -fdx * s + fdy * co;
    out_dx = static_cast<int32_t>(std::trunc(g_pan_acc_x));
    out_dy = static_cast<int32_t>(std::trunc(g_pan_acc_y));
    g_pan_acc_x -= static_cast<float>(out_dx);
    g_pan_acc_y -= static_cast<float>(out_dy);
    if (out_dx == 0 && out_dy == 0) return;
  }

  void* view = *GamePtr<void*>(addr::kStratMapViewPtr);
  if (view) {
    GameFn<void (*)(void*, int32_t, int32_t)>(addr::kFnStratMapPanInner)(view, out_dx, out_dy);
  }
}

// ============================================================================
// Battle Speed up to 12x
// ============================================================================

using SetBattleSpeedFn = void (*)(void* clock, float speed);
using BattleSpeedStepFn = void (*)(void* self);
using MovieQueuePushFn = void (*)(void* mgr, void* std_str_path, uint8_t flag, int32_t fac);
using StratOverlaySetZBiasFn = void (*)();

SetBattleSpeedFn g_orig_set_battle_speed = nullptr;
BattleSpeedStepFn g_orig_battle_accel = nullptr;
BattleSpeedStepFn g_orig_battle_decel = nullptr;
MovieQueuePushFn g_orig_movie_queue_push = nullptr;
StratOverlaySetZBiasFn g_orig_strat_overlay_zbias = nullptr;

void HookedStratOverlaySetZBias() {
  void* view = *GamePtr<void*>(addr::kStratMapViewPtr);
  void* ctx = *GamePtr<void*>(addr::kD3dRendererCtxPtr);
  if (!view || !ctx) return;
  const float zoom = *reinterpret_cast<const float*>(static_cast<const char*>(view) + 0x7240);
  const int32_t near_bias = *GamePtr<int32_t>(addr::kStratOverlayNearZBias);
  const int32_t far_bias = *GamePtr<int32_t>(addr::kStratOverlayFarZBias);
  const int32_t zbias = mfmtw::qol::ComputeStratOverlayZBias(zoom, near_bias, far_bias);
  GameFn<void (*)(void*, int32_t)>(addr::kFnSetZBias)(ctx, zbias);
}

thread_local bool g_in_decelerate = false;

bool ReadBattleSpeed(void* clock, float* out) {
  if (!clock) return false;
  void* inner = *reinterpret_cast<void**>(clock);
  if (!inner) return false;
  *out = *reinterpret_cast<const float*>(static_cast<const char*>(inner) + 0x54);
  return true;
}

bool BattleClockPaused(void* clock) {
  return clock && GameFn<uint8_t (*)(void*)>(addr::kFnClockIsPaused)(clock) != 0;
}

void HookedSetBattleSpeed(void* clock, float speed) {
  if (mfmtw::qol::GetConfig().battle_speed_12x && clock && !g_in_decelerate) {
    float current = 0.0f;
    if (ReadBattleSpeed(clock, &current)) {
      const bool paused = BattleClockPaused(clock);
      const float adjusted = mfmtw::qol::ExtendedBattleSpeedRequest(speed, current, paused);
      mfmtw::qol::DiagLog("battle", "SetBattleSpeed req=%.2f cur=%.2f paused=%d -> %.2f", speed,
                          current, paused ? 1 : 0, adjusted);
      speed = adjusted;
    }
  }
  g_orig_set_battle_speed(clock, speed);
}

// The game pauses per player and keeps one battle-wide flag that its pause button and clock read.
// Its toggle can leave that flag behind, so the battle stays paused (or running) with the button
// showing the opposite.
using SetPlayerPausedFn = void (*)(void* battle, void* player, uint8_t paused);

void HookedSetPlayerPaused(void* battle, void* player, uint8_t paused) {
  GameFn<SetPlayerPausedFn>(addr::kFnBattleSetPlayerPaused)(battle, player, paused);
  uint8_t previous = 0;
  if (mfmtw::qol::ReconcileBattlePauseFlag(battle, player, &previous)) {
    mfmtw::qol::DiagLog("battle", "SetPlayerPaused(%u): corrected battle pause flag %u -> %u",
                        static_cast<unsigned>(paused), static_cast<unsigned>(previous),
                        previous ? 0u : 1u);
  }
}

// ---- Pause and speed diagnostics (MFMTW_DIAGNOSTIC_LOG only) ----
using SetBattlePausedFn = void (*)(void* clock, uint8_t paused);
using PauseBtnSetToggledFn = void (*)(void* button, uint8_t toggled);
SetBattlePausedFn g_orig_set_battle_paused = nullptr;
PauseBtnSetToggledFn g_orig_pause_btn_set_toggled = nullptr;

uint64_t GameCallerVa(const void* return_address) {
  const uintptr_t ret = reinterpret_cast<uintptr_t>(return_address);
  return (ret >= TextStart() && ret < TextEnd()) ? ret - MainSlide() : 0u;
}

void LogBattleClockDiag(const char* tag, uint64_t caller_va, const char* detail) {
  void* clock = *GamePtr<void*>(addr::kBattleClockPtr);
  const auto* inner = clock ? *reinterpret_cast<const char* const*>(clock) : nullptr;
  float speed = 0.0f;
  ReadBattleSpeed(clock, &speed);
  const float effective =
      clock ? GameFn<float (*)(void*)>(addr::kFnGetBattleTimeScale)(clock) : -1.0f;
  const char* camera = *GamePtr<const char*>(addr::kCameraManagerPtr);
  mfmtw::qol::DiagLog(
      "battle",
      "%s %s raw_p=%u speed=%.1f np=%u clock_p=%d eff2=%.1f cam244=%.1f caller=0x%llx", tag, detail,
      inner ? static_cast<unsigned>(static_cast<uint8_t>(inner[0x50])) : 0u, speed,
      inner ? *reinterpret_cast<const uint32_t*>(inner + 0x11420) : 0u,
      BattleClockPaused(clock) ? 1 : 0, effective,
      camera ? *reinterpret_cast<const float*>(camera + 0x244) : -1.0f,
      static_cast<unsigned long long>(caller_va));
}

void HookedSetBattlePaused(void* clock, uint8_t paused) {
  char detail[32];
  std::snprintf(detail, sizeof(detail), "(%u)", static_cast<unsigned>(paused));
  LogBattleClockDiag("SetPaused", GameCallerVa(__builtin_return_address(0)), detail);
  g_orig_set_battle_paused(clock, paused);
}

void HookedPauseBtnSetToggled(void* button, uint8_t toggled) {
  const uint8_t current = button ? static_cast<const uint8_t*>(button)[0x114] : toggled;
  if (current != toggled) {
    char detail[32];
    std::snprintf(detail, sizeof(detail), "%u->%u", static_cast<unsigned>(current),
                  static_cast<unsigned>(toggled));
    LogBattleClockDiag("PauseBtn", GameCallerVa(__builtin_return_address(0)), detail);
  }
  g_orig_pause_btn_set_toggled(button, toggled);
}

bool StepBattleSpeedM2ex(bool accel, bool fine_step) {
  void* clock = *GamePtr<void*>(addr::kBattleClockPtr);
  float current = 0.0f;
  if (!clock || !ReadBattleSpeed(clock, &current)) return false;
  bool allowed = true;
  auto* state = *GamePtr<const int32_t*>(addr::kBattleStatePtr);
  if (state && *state <= 4) {
    allowed = GameFn<uint8_t (*)(void*)>(addr::kFnClockSpeedAllowed)(clock) != 0;
  }
  if (allowed) {
    allowed = GameFn<void* (*)()>(addr::kFnBattleSpeedBlocked)() == nullptr;
  }
  if (!allowed) return false;
  const bool paused = BattleClockPaused(clock);
  const float next = accel
      ? mfmtw::qol::ExtendedBattleSpeedAccel(current, paused, fine_step)
      : mfmtw::qol::ExtendedBattleSpeedDecel(current, paused, fine_step);
  if (g_orig_set_battle_speed) {
    g_orig_set_battle_speed(clock, next);
  } else {
    GameFn<SetBattleSpeedFn>(addr::kFnSetBattleSpeed)(clock, next);
  }
  mfmtw::qol::DiagLog("battle", "battle speed %.1fx -> %.1fx (%s%s, was_paused=%d)",
                      current, next, accel ? "accel" : "decel",
                      fine_step ? " fine" : "", paused ? 1 : 0);
  return true;
}

void HookedBattleSpeedAccel(void* self) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (cfg.m2ex_mode && cfg.battle_speed_12x) {
    void* ks = reinterpret_cast<void*>(GameAddr(addr::kKeyState));
    const bool fine = GameFn<uint8_t (*)(void*, uint32_t)>(addr::kFnKeyStateIsModDown)(ks, 2) != 0;
    if (StepBattleSpeedM2ex(true, fine)) return;
  }
  g_orig_battle_accel(self);
}

void HookedBattleSpeedDecel(void* self) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (cfg.m2ex_mode && cfg.battle_speed_12x) {
    void* ks = reinterpret_cast<void*>(GameAddr(addr::kKeyState));
    const bool fine = GameFn<uint8_t (*)(void*, uint32_t)>(addr::kFnKeyStateIsModDown)(ks, 2) != 0;
    if (StepBattleSpeedM2ex(false, fine)) return;
  }
  const bool prev = g_in_decelerate;
  g_in_decelerate = true;
  g_orig_battle_decel(self);
  g_in_decelerate = prev;
}

// ============================================================================
// Night Attacks for Any General
// ============================================================================

uint8_t HookedCanFightAtNight(const void* character) {
  if (!character) return 0;
  const void* rec = *reinterpret_cast<const void* const*>(static_cast<const char*>(character) + 0xC0);
  if (!rec) return 0;
  const auto& cfg = mfmtw::qol::GetConfig();
  if (cfg.m2ex_mode) {
    const auto& m2 = mfmtw::qol::GetM2exConfig();
    if (m2.easy_nightfight_set ? m2.easy_nightfight : cfg.easy_nightfight) return 1;
  }
  return *reinterpret_cast<const int32_t*>(static_cast<const char*>(rec) + 0x100) != 0 ? 1u : 0u;
}

// ============================================================================
// 3D Audio Parity (rolloff_factor, stratmap_rolloff_factor, doppler_factor)
// ============================================================================

using ParseDescrSoundsFn = int32_t (*)(void* self, uint32_t flag);
ParseDescrSoundsFn g_orig_parse_descr_sounds = nullptr;
bool g_audio_parity_logged = false;

int32_t HookedParseDescrSounds(void* self, uint32_t flag) {
  const int32_t ret = g_orig_parse_descr_sounds(self, flag);
  const auto& m2 = mfmtw::qol::GetM2exConfig();
  *GamePtr<float>(addr::kAudioRolloffFactor) = m2.rolloff_factor;
  *GamePtr<float>(addr::kAudioStratRolloffFactor) = m2.stratmap_rolloff_factor;
  *GamePtr<float>(addr::kAudioDopplerFactor) = m2.doppler_factor;
  if (void* mgr = *GamePtr<void*>(addr::kAudioManagerPtr)) {
    GameFn<void (*)(void*)>(addr::kFnAudioApplyRolloff)(mgr);
    GameFn<void (*)(void*)>(addr::kFnAudioApplyDoppler)(mgr);
  }
  if (!g_audio_parity_logged) {
    g_audio_parity_logged = true;
    std::fprintf(stderr, "[m2ex-audio] applied rolloff=%.2f strat_rolloff=%.2f doppler=%.2f\n",
                 m2.rolloff_factor, m2.stratmap_rolloff_factor, m2.doppler_factor);
  }
  return ret;
}

void HookedMovieQueuePush(void* mgr, void* std_str_path, uint8_t flag, int32_t fac) {
  if (mfmtw::qol::GetConfig().skip_intro_movies) {
    const auto ret = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    if (ret == GameAddr(addr::kRetStartupSplashMovie) ||
        ret == GameAddr(addr::kRetStartupIntroMovie)) {
      mfmtw::qol::DiagLog("movies", "skipped startup splash/intro movie (ret=0x%lx)",
                          static_cast<unsigned long>(ret));
      return;
    }
  }
  g_orig_movie_queue_push(mgr, std_str_path, flag, fac);
}

// ============================================================================
// Improved Camera Patch Table
// ============================================================================

// Battle camera height limits {min, max} read by the patched CAM_* instructions.
constexpr float kImprovedCamMinHeight = 0.1f;
constexpr float kImprovedCamMaxHeight = 100.0f;
float* g_cam_height_slab = nullptr;

void SyncBattleCameraHeightLimits() {
  if (!g_cam_height_slab) return;
  const auto& m2 = mfmtw::qol::GetM2exConfig();
  float lo = kImprovedCamMinHeight;
  float hi = kImprovedCamMaxHeight;
  if (m2.loaded_from_data) {
    lo = m2.camera_min_height;
    hi = m2.camera_max_height;
  }
  if (!(lo >= 0.1f)) lo = 0.1f;          // M2EX floor; also rejects NaN
  if (lo > 100.0f) lo = 100.0f;
  if (!(hi >= 1.0f)) hi = 1.0f;
  if (hi > 500.0f) hi = 500.0f;
  if (hi < lo + 0.5f) hi = lo + 0.5f;
  if (g_cam_height_slab[0] != lo) g_cam_height_slab[0] = lo;
  if (g_cam_height_slab[1] != hi) g_cam_height_slab[1] = hi;
}

// ============================================================================
// Free look in battle (hold the middle mouse button)
// ============================================================================

struct BattleFreeLook {
  bool active = false;     // The player has turned the view; home_* is the one to go back to.
  bool pitch_set = false;  // RTS camera: `pitch` replaces the game's own tilt.
  bool returning = false;
  bool rts = false;        // Which camera home_* and pitch belong to.
  float pitch = 0.0f;
  float home_yaw = 0.0f;
  float home_pitch = 0.0f;  // Total War camera only; the RTS camera goes back to the game's tilt.
  float yaw_carry = 0.0f;   // Turn smaller than one engine heading step.
};
BattleFreeLook g_look{};
float g_rts_normal_pitch = -0.5235988f;  // Tilt the RTS camera has without free look.
std::chrono::steady_clock::time_point g_last_look_tick{};

using RtsCamHandleInputFn = void (*)(void* cam, int32_t cmd, float amount);
RtsCamHandleInputFn g_orig_rts_handle_input = nullptr;

// The RTS camera moves by the view direction flattened to the ground, so a steep tilt would make
// it crawl. Moves are given the direction of the normal tilt instead.
void HookedRtsHandleInput(void* cam, int32_t cmd, float amount) {
  if (IsEscapeMenuOpen()) return;
  auto* mgr = *GamePtr<uint8_t*>(addr::kCameraManagerPtr);
  if (!g_look.pitch_set || !mgr) {
    g_orig_rts_handle_input(cam, cmd, amount);
    return;
  }
  auto* dir = reinterpret_cast<float*>(mgr + 0x120);
  const float saved_x = dir[0];
  const float saved_z = dir[2];
  const float length = std::hypot(saved_x, saved_z);
  if (length > 1e-3f) {
    const float scale = std::cos(g_rts_normal_pitch) / length;
    dir[0] = saved_x * scale;
    dir[2] = saved_z * scale;
  }
  g_orig_rts_handle_input(cam, cmd, amount);
  dir[0] = saved_x;
  dir[2] = saved_z;
}

// Every other camera the player steers, by vtable: no moving while the Escape menu is open.
template <int kCamera>
RtsCamHandleInputFn g_orig_cam_input = nullptr;
template <int kCamera>
void HookedCamInput(void* cam, int32_t cmd, float amount) {
  if (!IsEscapeMenuOpen()) g_orig_cam_input<kCamera>(cam, cmd, amount);
}

void TurnRtsCamera(float dyaw) {
  constexpr float kStepsPerRad = 65536.0f / 6.28318530717958647692f;
  auto* yaw = GamePtr<uint16_t>(addr::kBattleRtsYaw);
  auto* target = GamePtr<float>(addr::kBattleRtsTargetXyz);
  g_look.yaw_carry += dyaw * kStepsPerRad;
  const auto steps = static_cast<int32_t>(std::lround(g_look.yaw_carry));
  if (steps == 0) return;
  g_look.yaw_carry -= static_cast<float>(steps);
  const auto& cfg = mfmtw::qol::GetConfig();
  const auto turned = static_cast<uint16_t>(*yaw + steps);
  mfmtw::qol::PivotBattleRtsFocus(
      target, *yaw, turned,
      mfmtw::qol::BattleRtsFocusDistance(*GamePtr<float>(addr::kBattleCamHeight),
                                         cfg.no_camera_tilt));
  *yaw = turned;
  float xz[2] = {target[0], target[2]};
  GameFn<void (*)(float*)>(addr::kFnBattleClampMapXz)(xz);
  target[0] = xz[0];
  target[2] = xz[1];
}

// Once per frame before the camera manager reads the active camera. Returns true if the player
// is turning the view this frame.
bool TickBattleFreeLook(void* cam_mgr, float dt) {
  const auto now = std::chrono::steady_clock::now();
  const bool gap = now - g_last_look_tick > std::chrono::seconds(3);
  g_last_look_tick = now;
  if (IsStratCameraActive()) {  // The campaign map takes the input itself.
    g_look = {};
    return false;
  }
  if (gap || !IsBattleCameraActive()) g_look = {};  // A new battle starts with the normal view.

  const FreeLookInput in = ConsumeFreeLookInput();
  if (IsEscapeMenuOpen()) return false;
  const bool rts = IsRtsBattleCameraActive();
  if (!rts && !IsTotalWarBattleCameraActive()) return false;
  if (g_look.active && g_look.rts != rts) g_look = {};

  auto* mgr = static_cast<uint8_t*>(cam_mgr);
  float eye[3];
  float look[3];
  std::memcpy(eye, mgr + 0x18, sizeof(eye));
  std::memcpy(look, mgr + 0x5c, sizeof(look));
  constexpr float kRadPerStep = 6.28318530717958647692f / 65536.0f;
  const float yaw_now = rts ? static_cast<float>(*GamePtr<uint16_t>(addr::kBattleRtsYaw)) * kRadPerStep
                            : std::atan2(look[0] - eye[0], look[2] - eye[2]);
  const float pitch_now = !rts               ? mfmtw::qol::ViewPitch(eye, look)
                          : g_look.pitch_set ? g_look.pitch
                                             : g_rts_normal_pitch;

  const bool moved = in.dx != 0.0f || in.dy != 0.0f;
  float dyaw = 0.0f;
  float dpitch = 0.0f;
  bool arrived = false;
  if (moved) {
    if (!g_look.active) {
      g_look = {};
      g_look.active = true;
      g_look.rts = rts;
      g_look.home_yaw = yaw_now;
      g_look.home_pitch = pitch_now;
    }
    g_look.returning = false;
    // Slower while zoomed in, so the picture moves with the hand at any zoom.
    const float fov = *reinterpret_cast<const float*>(mgr + 0x10c);
    const float zoom = std::isfinite(fov) ? std::clamp(fov / 1.3089969f, 0.2f, 1.0f) : 1.0f;
    constexpr float kRadPerPoint = 0.0035f;
    dyaw = in.dx * kRadPerPoint * zoom;
    dpitch = -in.dy * kRadPerPoint * zoom;
  } else {
    if (in.reset && g_look.active) {
      g_look.returning = true;
      mfmtw::qol::DiagLog("camera", "free look: back to the normal view");
    }
    if (!g_look.returning) return false;
    float yaw_left = mfmtw::qol::WrapAngle(g_look.home_yaw - yaw_now);
    float pitch_left = (rts ? g_rts_normal_pitch : g_look.home_pitch) - pitch_now;
    dyaw = yaw_left;
    dpitch = pitch_left;
    arrived = mfmtw::qol::EaseFreeLookHome(&yaw_left, &pitch_left, dt);
    if (!arrived) {
      dyaw -= yaw_left;
      dpitch -= pitch_left;
    }
  }

  if (rts) {
    TurnRtsCamera(dyaw);
    g_look.pitch = std::clamp(pitch_now + dpitch, mfmtw::qol::kFreeLookMinPitch,
                              mfmtw::qol::kFreeLookMaxPitch);
    g_look.pitch_set = true;
  } else {
    mfmtw::qol::RotateView(eye, look, dyaw, dpitch);
    GameFn<void (*)(void*, const float*, const float*, uint8_t)>(addr::kFnCamMgrSetEyeLook)(
        cam_mgr, eye, look, 1u);
  }
  if (arrived) g_look = {};
  return moved;
}

uint8_t HookedRtsComputeEyeAndLook(const float target_xyz[3], uint16_t yaw_u16,
                                   float out_eye[3], float out_look[3], float height) {
  const uint8_t clamped =
      g_orig_rts_compute_eye_look(target_xyz, yaw_u16, out_eye, out_look, height);
  const auto& cfg = mfmtw::qol::GetConfig();
  if (cfg.no_camera_tilt && out_eye && out_look) {
    float eye_xz[2] = {};
    if (mfmtw::qol::ComputeBattleRtsNoTiltEyeXz(out_eye, out_look, height, eye_xz)) {
      auto clamp_xz = GameFn<void (*)(float*)>(addr::kFnBattleClampMapXz);
      auto get_ground_y =
          GameFn<float (*)(uint32_t, float, float)>(addr::kFnBattleGetGroundHeight);
      clamp_xz(eye_xz);
      const float ground_y =
          get_ground_y(cfg.free_battle_camera ? 0u : 1u, eye_xz[0], eye_xz[1]);
      if (std::isfinite(ground_y)) {
        out_eye[0] = eye_xz[0];
        out_eye[1] = ground_y + std::max(0.1f, height);
        out_eye[2] = eye_xz[1];
        mfmtw::qol::ApplyBattleRtsNoTiltLookY(out_eye, out_look);
      }
    }
  }
  if ((cfg.m2ex_mode && cfg.improved_camera) || cfg.no_camera_tilt) {
    mfmtw::qol::ClampBattleRtsCloseZoomLookAt(out_eye, out_look, height);
  }
  if (cfg.free_look && out_eye && out_look) {
    if (target_xyz == GamePtr<float>(addr::kBattleRtsTargetXyz)) {
      const float pitch = mfmtw::qol::ViewPitch(out_eye, out_look);
      if (std::isfinite(pitch)) g_rts_normal_pitch = pitch;
    }
    if (g_look.pitch_set) mfmtw::qol::SetViewPitch(out_eye, out_look, g_look.pitch);
  }
  return clamped;
}

bool InstallImprovedCameraPatches(HookStats* stats) {
  auto record = [&](bool ok) {
    if (ok) ++stats->installed;
    else ++stats->failed;
  };

  static constexpr uint8_t kMovssPfx[4] = {0xf3, 0x0f, 0x10, 0x05};   // movss disp(%rip), %xmm0
  static constexpr uint8_t kMovss1Pfx[4] = {0xf3, 0x0f, 0x10, 0x0d};  // movss disp(%rip), %xmm1
  static constexpr uint8_t kMovss2Pfx[4] = {0xf3, 0x0f, 0x10, 0x15};  // movss disp(%rip), %xmm2
  static constexpr uint8_t kMinss0Pfx[4] = {0xf3, 0x0f, 0x5d, 0x05};  // minss disp(%rip), %xmm0
  static constexpr uint8_t kMinss1Pfx[4] = {0xf3, 0x0f, 0x5d, 0x0d};  // minss disp(%rip), %xmm1
  static constexpr uint8_t kMinss2Pfx[4] = {0xf3, 0x0f, 0x5d, 0x15};  // minss disp(%rip), %xmm2
  static constexpr uint8_t kUcomiss2Pfx[3] = {0x0f, 0x2e, 0x15};      // ucomiss disp(%rip), %xmm2

  // Battle camera height limits (CAM_CONTROL_TW / CAM_CONTROLLER_RTS / ZOOM_TO / TRACK_GENERAL).
  // Stock reads the shared __const literals 3.0f (min) and 40.0f (max). M2EX Mode redirects
  // every one of those reads to a near data slab {min, max} so descr_ex.txt
  // camera_min_height / camera_max_height apply at runtime (SyncBattleCameraHeightLimits);
  // without descr_ex.txt the slab keeps the M2EX fallback values 0.1f / 100.0f.
  g_cam_height_slab = static_cast<float*>(AllocNearDataSlab(2u * sizeof(float)));
  if (!g_cam_height_slab) {
    std::fprintf(stderr, "[ironcrown-feral] camera height slab allocation failed\n");
    ++stats->failed;
  } else {
    g_cam_height_slab[0] = kImprovedCamMinHeight;
    g_cam_height_slab[1] = kImprovedCamMaxHeight;
    SyncBattleCameraHeightLimits();
    const uintptr_t min_addr = reinterpret_cast<uintptr_t>(&g_cam_height_slab[0]);
    const uintptr_t max_addr = reinterpret_cast<uintptr_t>(&g_cam_height_slab[1]);

    record(PatchRipDisp32ToAddr(0x100391866ULL, 4, 8, kMovssPfx, 4, addr::kConst3_0f, min_addr, "tw_in_min"));
    record(PatchRipDisp32ToAddr(0x100391872ULL, 4, 8, kMinss0Pfx, 4, addr::kConst40_0f, max_addr, "tw_in_max"));
    record(PatchRipDisp32ToAddr(0x1003919dfULL, 4, 8, kMovss1Pfx, 4, addr::kConst3_0f, min_addr, "tw_out_min"));
    record(PatchRipDisp32ToAddr(0x1003919ebULL, 4, 8, kMinss1Pfx, 4, addr::kConst40_0f, max_addr, "tw_out_max"));
    record(PatchRipDisp32ToAddr(0x100391a7cULL, 4, 8, kMovssPfx, 4, addr::kConst3_0f, min_addr, "tw_m2_min0"));
    record(PatchRipDisp32ToAddr(0x100391a9dULL, 4, 8, kMovss1Pfx, 4, addr::kConst3_0f, min_addr, "tw_m2_min1"));

    // CAM_CONTROLLER_RTS
    record(PatchRipDisp32ToAddr(0x100391ca0ULL, 4, 8, kMovss2Pfx, 4, addr::kConst3_0f, min_addr, "rts_act_min"));
    record(PatchRipDisp32ToAddr(0x100391cacULL, 4, 8, kMinss2Pfx, 4, addr::kConst40_0f, max_addr, "rts_act_max"));
    record(PatchRipDisp32ToAddr(0x10039232cULL, 3, 7, kUcomiss2Pfx, 3, addr::kConst40_0f, max_addr, "rts_cmp_max"));
    record(PatchRipDisp32ToAddr(0x100392389ULL, 4, 8, kMovssPfx, 4, addr::kConst3_0f, min_addr, "rts_zoomin_min"));

    // 0x100392339: `movl $40.0f, height(%rip)` (10B) runs when height > max. Replace it with
    // `minss max(%rip), %xmm2; jmp 0x100392324` (8B + 2B): xmm2 holds the new height, the
    // jump re-stores min(height, max) at 0x100392324, and the re-test at 0x10039232c
    // (now equal) takes the jbe out to 0x1003924c5. No branch targets 0x10039233a..0x100392342.
    static constexpr uint8_t kExpectedRtsStoreMax[10] = {
        0xc7, 0x05, 0x59, 0xcf, 0xc1, 0x01, 0x00, 0x00, 0x20, 0x42};
    uint8_t rts_clamp_max[10] = {0xf3, 0x0f, 0x5d, 0x15, 0x00, 0x00, 0x00, 0x00, 0xeb, 0xe1};
    const int64_t rts_disp64 = static_cast<int64_t>(max_addr) -
                               static_cast<int64_t>(GameAddr(addr::kInsnRtsStoreMaxHeight) + 8u);
    const int32_t rts_disp = static_cast<int32_t>(rts_disp64);
    if (static_cast<int64_t>(rts_disp) == rts_disp64) {
      std::memcpy(rts_clamp_max + 4, &rts_disp, sizeof(rts_disp));
      record(PatchBytes(addr::kInsnRtsStoreMaxHeight, kExpectedRtsStoreMax, rts_clamp_max,
                        sizeof(kExpectedRtsStoreMax), "rts_store_max_cfg"));
    } else {
      ++stats->failed;
    }

    // ZOOM_TO & TRACK_GENERAL
    record(PatchRipDisp32ToAddr(0x10078d082ULL, 4, 8, kMinss0Pfx, 4, addr::kConst40_0f, max_addr, "zoomto_max"));
    record(PatchRipDisp32ToAddr(0x10078d08aULL, 4, 8, kMovss1Pfx, 4, addr::kConst3_0f, min_addr, "zoomto_min"));
    record(PatchRipDisp32ToAddr(0x10078e042ULL, 4, 8, kMinss1Pfx, 4, addr::kConst40_0f, max_addr, "trackgen_max"));
  }

  // RTM_CAM max height (40.0f -> 100.0f)
  record(PatchRipDisp32(0x1005bac02ULL, 4, 8, kMinss1Pfx, 4, addr::kConst40_0f, addr::kConst100_0f, "rtm_max0"));
  record(PatchRipDisp32(0x1005bac6cULL, 4, 8, kMinss1Pfx, 4, addr::kConst40_0f, addr::kConst100_0f, "rtm_max1"));

  // Campaign map max zoom (STRAT_MAP_VIEW): 1.08f -> 1.8f (4 sites)
  static constexpr uint64_t kStratZoomMaxSites[4] = {
      0x100b1a1a0ULL, 0x100b1a210ULL, 0x100b1a290ULL, 0x100b1a310ULL};
  for (int i = 0; i < 4; ++i) {
    char label[32];
    std::snprintf(label, sizeof(label), "strat_zoom_max_%d", i);
    record(PatchRipDisp32(kStratZoomMaxSites[i], 4, 8, kMinss1Pfx, 4,
                          addr::kConst1_08f, addr::kConst1_8f, label));
  }

  // Clamp campaign overlay Z-bias across the extended zoom range [0.20, 1.80]
  // so green movement range, borders, and arrows stay above terrain.
  static constexpr uint8_t kPreStratOverlayZBias[19] = {
      0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x05, 0x2d, 0xdc, 0x31, 0x03,
      0xf3, 0x0f, 0x10, 0x80, 0x40, 0x72, 0x00, 0x00};
  static constexpr RipRelFixup kStratOverlayZBiasFixup{7, 11};
  record(InstallDetourRelocated(addr::kFnStratOverlaySetZBias, 19,
                                kPreStratOverlayZBias, 19,
                                &kStratOverlayZBiasFixup, 1,
                                reinterpret_cast<void*>(&HookedStratOverlaySetZBias),
                                reinterpret_cast<void**>(&g_orig_strat_overlay_zbias),
                                "StratOverlaySetZBias"));
  return true;
}

void InstallAlwaysOnCameraAndCapPatches(HookStats* stats) {
  auto record = [&](bool ok) {
    if (ok) ++stats->installed;
    else ++stats->failed;
  };
  static constexpr uint8_t kMovss1Pfx[4] = {0xf3, 0x0f, 0x10, 0x0d};  // movss disp(%rip), %xmm1

  // Always-on unit far-cull distance (8 sites: 400.0f -> 2000.0f)
  static constexpr uint64_t kCullSites[8] = {
      0x100a9061bULL, 0x100a90968ULL, 0x100a90cceULL, 0x100a91018ULL,
      0x100a9138bULL, 0x100a916d8ULL, 0x100a91a7bULL, 0x100a91dd8ULL};
  for (int i = 0; i < 8; ++i) {
    char label[32];
    std::snprintf(label, sizeof(label), "unit_cull_%d", i);
    record(PatchRipDisp32(kCullSites[i], 4, 8, kMovss1Pfx, 4, addr::kConst400_0f,
                          addr::kConst2000_0f, label));
  }

  // Per-unit EDU max soldier clamp: 300 (0x12c) -> 512 (0x200)
  static constexpr uint8_t kExpectedMax300[11] = {
      0x3d, 0x2c, 0x01, 0x00, 0x00, 0x41, 0xbf, 0x2c, 0x01, 0x00, 0x00};
  static constexpr uint8_t kReplaceMax512[11] = {
      0x3d, 0x00, 0x02, 0x00, 0x00, 0x41, 0xbf, 0x00, 0x02, 0x00, 0x00};
  record(PatchBytes(addr::kPatchEduUnitMaxSoldiers, kExpectedMax300, kReplaceMax512,
                    sizeof(kExpectedMax300), "EDU_CreateUnit_max_soldiers_512"));
}

}  // namespace

void TriggerBattleSpeedStep(bool accel, bool fine_step) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode || !cfg.battle_speed_12x) return;
  auto* state = *GamePtr<const int32_t*>(addr::kBattleStatePtr);
  if (!state) return;
  StepBattleSpeedM2ex(accel, fine_step);
}

using BattleStartBattleFn = void (*)(uint8_t*);
BattleStartBattleFn g_orig_battle_start_battle = nullptr;

using SpatialRepGetTileHeightFn = uint8_t (*)(void*, int32_t, int32_t, float*);
SpatialRepGetTileHeightFn g_orig_spatial_rep_get_tile_height = nullptr;

using CamRaySegmentFn = uint8_t (*)(const float*, const float*, float*);
CamRaySegmentFn g_orig_cam_ray_segment = nullptr;

using CamRayVerticalFn = uint8_t (*)(const float*, float*);
CamRayVerticalFn g_orig_cam_ray_vertical = nullptr;

using CamRtsGetWallHeightAtFn = uint8_t (*)(const float*, float*);
CamRtsGetWallHeightAtFn g_orig_cam_rts_get_wall_height = nullptr;

using HeightMapGetHeightFn = float (*)(void*, uint8_t, float, float);
HeightMapGetHeightFn g_orig_heightmap_get_height = nullptr;

using CamMgrUpdateFn = void (*)(void*, float);
CamMgrUpdateFn g_orig_cam_mgr_update = nullptr;

uint8_t HookedSpatialRepGetTileHeight(void* self, int32_t tx, int32_t tz, float* out_y) {
  void* inst = *GamePtr<void*>(addr::kSpatialRepSingletonPtr);
  const uint8_t guard = *GamePtr<uint8_t>(addr::kSpatialRepGuardByte);
  // Guard against shutdown race where exit() destroyed SpatialRepresentation while WinMain ticks.
  if (!inst && guard != 0u) return 0u;
  return g_orig_spatial_rep_get_tile_height(self, tx, tz, out_y);
}

uint8_t HookedCamRaySegment(const float* start_xyz, const float* dir_xyz, float* out_hit_xyz) {
  if (mfmtw::qol::GetConfig().free_battle_camera) return 0u;
  return g_orig_cam_ray_segment(start_xyz, dir_xyz, out_hit_xyz);
}

uint8_t HookedCamRayVertical(const float* xz, float* out_y) {
  if (mfmtw::qol::GetConfig().free_battle_camera) return 0u;
  return g_orig_cam_ray_vertical(xz, out_y);
}

uint8_t HookedCamRtsGetWallHeightAt(const float* xz, float* out_y) {
  if (mfmtw::qol::GetConfig().free_battle_camera) return 0u;
  return g_orig_cam_rts_get_wall_height(xz, out_y);
}

float HookedHeightMapGetHeight(void* hm, uint8_t include_buildings, float x, float z) {
  if (mfmtw::qol::GetConfig().free_battle_camera && include_buildings != 0u) {
    const uint64_t ret_va = static_cast<uint64_t>(
        reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide());
    // Only strip building height for battle camera obstacle checks; leave formation markers intact.
    if (ret_va == 0x100505f44ULL || ret_va == 0x100504eabULL) {
      include_buildings = 0u;
    }
  }
  return g_orig_heightmap_get_height(hm, include_buildings, x, z);
}

struct TacticalZoomState {
  bool zoomed = false;
  bool interp_active = false;
  float base_fov = 0.7853982f;  // 45 degrees (M2TW battle default)
  float cur_fov = 0.7853982f;
  std::chrono::steady_clock::time_point last_tick{};
  bool has_last_tick = false;
};
TacticalZoomState g_tactical_zoom{};
std::atomic<bool> g_tactical_zoom_reset_req{false};

// The terrain object kFnBattleGetGroundHeight reads; null until the battlefield is loaded.
constexpr uint64_t kAddrBattleTerrain = 0x103a1fd80ULL;
float g_battle_near_scale = 1.0f;

// Once per frame, after the camera has moved and before anything is drawn: every layer of a frame
// must use the same near cut-off or their depths do not match.
void UpdateBattleNearScale(const void* cam_mgr) {
  float scale = 1.0f;
  if (cam_mgr && IsBattleCameraActive() && !IsStratCameraActive() &&
      *GamePtr<void*>(addr::kBattleStatePtr) && *GamePtr<void*>(kAddrBattleTerrain)) {
    const auto* mgr = static_cast<const uint8_t*>(cam_mgr);
    float eye[3];
    float look[3];
    std::memcpy(eye, mgr, sizeof(eye));
    std::memcpy(look, mgr + 0x44, sizeof(look));
    if (std::isfinite(eye[0]) && std::isfinite(eye[1]) && std::isfinite(eye[2])) {
      auto get_ground_y =
          GameFn<float (*)(uint32_t, float, float)>(addr::kFnBattleGetGroundHeight);
      float ground_y = get_ground_y(0u, eye[0], eye[2]);
      const float with_buildings = get_ground_y(1u, eye[0], eye[2]);
      if (with_buildings > ground_y && with_buildings <= eye[1]) ground_y = with_buildings;
      scale = mfmtw::qol::BattleNearScale(
          eye, look, *reinterpret_cast<const float*>(mgr + 0x10c),
          *reinterpret_cast<const float*>(mgr + 0x118), ground_y);
    }
  }
  if (scale < 1.0f && g_battle_near_scale == 1.0f) {
    mfmtw::qol::DiagLog("camera", "close to the ground: near cut-off x%.3f", scale);
  }
  g_battle_near_scale = scale;
}

void HookedCamMgrUpdate(void* cam_mgr, float dt) {
  if (cam_mgr && mfmtw::qol::GetConfig().free_look) {
    (void)TickBattleFreeLook(cam_mgr, dt);
  }
  g_orig_cam_mgr_update(cam_mgr, dt);
  UpdateBattleNearScale(cam_mgr);
  if (!cam_mgr || !mfmtw::qol::GetConfig().tactical_zoom) return;

  const bool in_battle = IsBattleCameraActive() && !IsStratCameraActive();
  auto set_fov = GameFn<void (*)(void*, float)>(addr::kFnCamMgrSetFov);
  auto* fov_ptr = reinterpret_cast<float*>(static_cast<uint8_t*>(cam_mgr) + 0x10cu);

  if (g_tactical_zoom_reset_req.exchange(false, std::memory_order_relaxed) || !in_battle) {
    (void)ConsumeTacticalZoomToggle();
    (void)ConsumeTacticalZoomCancel();
    SetTacticalZoomActive(false);
    if (g_tactical_zoom.zoomed || g_tactical_zoom.interp_active) {
      if (g_tactical_zoom.base_fov >= 0.40f && g_tactical_zoom.base_fov <= 1.80f) {
        set_fov(cam_mgr, g_tactical_zoom.base_fov);
      }
      g_tactical_zoom = {};
    }
    return;
  }

  // Modern Total War-style N tactical zoom: pure in-place optical telephoto FOV zoom.
  // Never moves kBattleRtsTargetXyz (no camera teleporting) and never hides the HUD (K does that).
  if (ConsumeTacticalZoomToggle()) {
    if (!g_tactical_zoom.zoomed) {
      if (!g_tactical_zoom.interp_active) {
        float cur = *fov_ptr;
        if (!std::isfinite(cur) || cur < 0.40f || cur > 1.80f) cur = 0.7853982f;
        g_tactical_zoom.base_fov = cur;
        g_tactical_zoom.cur_fov = cur;
      }
      g_tactical_zoom.zoomed = true;
      g_tactical_zoom.interp_active = true;
      g_tactical_zoom.has_last_tick = false;
      SetTacticalZoomActive(true);
      mfmtw::qol::DiagLog("camera", "tactical zoom ON (base_fov=%.3f target_fov=%.3f)",
                          g_tactical_zoom.base_fov,
                          mfmtw::qol::ComputeTacticalZoomTargetFov(g_tactical_zoom.base_fov));
    } else {
      g_tactical_zoom.zoomed = false;
      g_tactical_zoom.interp_active = true;
      g_tactical_zoom.has_last_tick = false;
      SetTacticalZoomActive(false);
      mfmtw::qol::DiagLog("camera", "tactical zoom OFF (N)");
    }
  }

  if (ConsumeTacticalZoomCancel() && g_tactical_zoom.zoomed) {
    g_tactical_zoom.zoomed = false;
    g_tactical_zoom.interp_active = true;
    g_tactical_zoom.has_last_tick = false;
    SetTacticalZoomActive(false);
    mfmtw::qol::DiagLog("camera", "tactical zoom OFF (Escape)");
  }

  if (g_tactical_zoom.interp_active) {
    const float target = g_tactical_zoom.zoomed
                             ? mfmtw::qol::ComputeTacticalZoomTargetFov(g_tactical_zoom.base_fov)
                             : g_tactical_zoom.base_fov;
    const auto now = std::chrono::steady_clock::now();
    float step_dt = 0.016f;
    if (g_tactical_zoom.has_last_tick) {
      const float elapsed =
          std::chrono::duration<float>(now - g_tactical_zoom.last_tick).count();
      if (elapsed > 0.0005f && elapsed < 0.05f) {
        step_dt = elapsed;
      }
    }
    g_tactical_zoom.last_tick = now;
    g_tactical_zoom.has_last_tick = true;

    const float alpha = 1.0f - std::exp(-12.0f * step_dt);
    g_tactical_zoom.cur_fov += (target - g_tactical_zoom.cur_fov) * alpha;
    if (std::fabs(g_tactical_zoom.cur_fov - target) < 0.0015f) {
      g_tactical_zoom.cur_fov = target;
      g_tactical_zoom.interp_active = false;
      g_tactical_zoom.has_last_tick = false;
    }
    set_fov(cam_mgr, g_tactical_zoom.cur_fov);
  } else if (g_tactical_zoom.zoomed) {
    // Keep the zoomed lens locked if the engine resets FOV on a camera mode or event update.
    if (std::fabs(*fov_ptr - g_tactical_zoom.cur_fov) > 0.002f) {
      set_fov(cam_mgr, g_tactical_zoom.cur_fov);
    }
  }
}

float BattleCameraNearScale() { return g_battle_near_scale; }

void ResetTacticalZoomState() {
  SetTacticalZoomActive(false);
  g_tactical_zoom_reset_req.store(true, std::memory_order_relaxed);
}

void HookedBattleStartBattle(uint8_t* battle) {
  if (battle && mfmtw::qol::GetConfig().always_allow_deployment) {
    const uint32_t num_alliances = *reinterpret_cast<const uint32_t*>(battle + 0x1101cu);
    const uint32_t count = num_alliances < 8u ? num_alliances : 8u;
    for (uint32_t a = 0u; a < count; ++a) {
      uint8_t* alliance = battle + 0xa0u + static_cast<size_t>(a) * 0x21e0u;
      if (alliance[0x79u] == 0u) {
        alliance[0x79u] = 1u;
        auto* deploy_phase = reinterpret_cast<uint32_t*>(alliance + 0x7cu);
        if (*deploy_phase != 3u && *deploy_phase != 4u) {
          *deploy_phase = 3u;
        }
        mfmtw::qol::DiagLog("battle", "always_allow_deployment: enabled deployment for alliance %u (phase=%u)",
                            a, *deploy_phase);
      }
    }
  }
  g_orig_battle_start_battle(battle);
}

void RefreshCameraAndCutsceneFlags() {
  const auto& cfg = mfmtw::qol::GetConfig();
  if ((cfg.m2ex_mode && cfg.improved_camera) || cfg.free_battle_camera) {
    if (cfg.m2ex_mode && cfg.improved_camera) {
      SyncBattleCameraHeightLimits();
    }
    *GamePtr<uint8_t>(addr::kCameraRestrictCfg) = 0;
    *GamePtr<uint8_t>(addr::kLiveRestrictCam) = 0;
    *GamePtr<int32_t>(addr::kLiveRestrictCamMode) = 0;
    *GamePtr<uint8_t>(addr::kLockCamRestrict) = 0;
    if (auto* camp = *GamePtr<uint8_t*>(addr::kCampaignOptionsPtr)) {
      camp[0x4960] = 0;
    }
  }
  if (cfg.no_event_cutscenes) {
    *GamePtr<uint8_t>(addr::kEventCutscenesCfg) = 0;
  }
  if (cfg.unlimited_men) {
    *GamePtr<uint8_t>(addr::kUnlimitedMenOnBattlefield) = 1u;
    *GamePtr<uint32_t>(addr::kMaxSoldiersOnBattlefield) = 100000u;
  }
}

HookStats InstallCameraSpeedHooks() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  const auto& cfg = mfmtw::qol::GetConfig();
  RefreshCameraAndCutsceneFlags();
  if (cfg.m2ex_mode) {
    InstallAlwaysOnCameraAndCapPatches(&stats);
  }

  if (cfg.m2ex_mode && cfg.improved_camera) {
    InstallImprovedCameraPatches(&stats);
  }

  if ((cfg.m2ex_mode && cfg.improved_camera) || cfg.no_camera_tilt || cfg.free_look) {
    static constexpr uint8_t kPreRtsComputeEyeAndLook[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x50};
    record(InstallDetour(addr::kFnRtsCamComputeEyeAndLook, 15,
                         kPreRtsComputeEyeAndLook, sizeof(kPreRtsComputeEyeAndLook),
                         reinterpret_cast<void*>(&HookedRtsComputeEyeAndLook),
                         reinterpret_cast<void**>(&g_orig_rts_compute_eye_look),
                         "CAM_CONTROLLER_RTS::ComputeEyeAndLook"));
  }

  static constexpr uint8_t kExpSetPlayerPausedCall[5] = {0xe8, 0xda, 0x46, 0xc3, 0xff};
  uint8_t set_player_paused_stub[12] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
  const uintptr_t set_player_paused = reinterpret_cast<uintptr_t>(&HookedSetPlayerPaused);
  std::memcpy(set_player_paused_stub + 2, &set_player_paused, sizeof(set_player_paused));
  record(InstallCallPatch(addr::kCallSetPlayerPaused, sizeof(kExpSetPlayerPausedCall),
                          kExpSetPlayerPausedCall, set_player_paused_stub,
                          sizeof(set_player_paused_stub), "Battle::SetPlayerPaused_fix_toggle"));

  if (cfg.diagnostic_log) {
    static constexpr uint8_t kPreSetBattlePaused[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53,
        0x48, 0x83, 0xec, 0x48, 0x48, 0x83, 0x3f, 0x00};
    record(InstallDetour(addr::kFnSetBattlePaused, 17, kPreSetBattlePaused,
                         sizeof(kPreSetBattlePaused),
                         reinterpret_cast<void*>(&HookedSetBattlePaused),
                         reinterpret_cast<void**>(&g_orig_set_battle_paused), "SetBattlePaused"));
    record(PatchVtableSlot(addr::kVtPauseBtnSetToggledSlot, addr::kFnPauseBtnSetToggledExpected,
                           reinterpret_cast<void*>(&HookedPauseBtnSetToggled),
                           reinterpret_cast<void**>(&g_orig_pause_btn_set_toggled),
                           "PauseBtnSetToggled"));
  }

  if ((cfg.m2ex_mode && (cfg.improved_camera || cfg.campaign_rotate_camera)) || cfg.free_look) {
    static constexpr uint8_t kPreInitCulling[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x68};
    record(InstallDetour(addr::kFnStratMapInitCulling, 17, kPreInitCulling, sizeof(kPreInitCulling),
                         reinterpret_cast<void*>(&HookedInitCullingRadii),
                         reinterpret_cast<void**>(&g_orig_init_culling),
                         "STRAT_MAP_VIEW::init_culling_radii"));

    static constexpr uint8_t kExpStratTerrainDraw[40] = {
        0x43, 0x8b, 0x74, 0x34, 0xf0,
        0x43, 0x8b, 0x54, 0x34, 0xf4,
        0x48, 0x8b, 0xbb, 0xe8, 0x11, 0x00, 0x00,
        0x48, 0x8b, 0x8b, 0xf0, 0x11, 0x00, 0x00,
        0x47, 0x8b, 0x44, 0x34, 0xf8,
        0x47, 0x8b, 0x4c, 0x34, 0xfc,
        0x48, 0x83, 0xec, 0x08,
        0x6a, 0x00,
    };
    static constexpr uint8_t kRepStratTerrainDraw[40] = {
        0x43, 0x8b, 0x44, 0x34, 0xf0,
        0x43, 0x8b, 0x54, 0x34, 0xf4,
        0x48, 0x8b, 0xbb, 0xe8, 0x11, 0x00, 0x00,
        0x48, 0x8b, 0x8b, 0xf0, 0x11, 0x00, 0x00,
        0x31, 0xf6,
        0x45, 0x31, 0xc0,
        0x47, 0x8b, 0x4c, 0x34, 0xfc,
        0x48, 0x83, 0xec, 0x08,
        0x50,
        0x90,
    };
    record(PatchBytes(addr::kPatchStratTerrainBaseVert, kExpStratTerrainDraw,
                      kRepStratTerrainDraw, sizeof(kExpStratTerrainDraw),
                      "STRAT_MAP_VIEW::render_terrain_base_vertex"));
  }

  if ((cfg.m2ex_mode && cfg.campaign_rotate_camera) || cfg.free_look) {
    static constexpr uint8_t kPreComputeEye[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x80, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnStratMapComputeEyeLook, 18, kPreComputeEye, sizeof(kPreComputeEye),
                         reinterpret_cast<void*>(&HookedComputeCameraEyeLook),
                         reinterpret_cast<void**>(&g_orig_compute_eye_look),
                         "STRAT_MAP_VIEW::compute_camera_eye_look"));

    static constexpr uint8_t kPrePanWrapper[8] = {0x55, 0x48, 0x89, 0xe5, 0x89, 0xf2, 0x89, 0xfe};
    record(InstallDetour(addr::kFnStratMapPanWrapper, 15, kPrePanWrapper, sizeof(kPrePanWrapper),
                         reinterpret_cast<void*>(&HookedStratMapPanWrapper), nullptr,
                         "StratMapPan_wrapper"));
  }

  if (cfg.m2ex_mode && cfg.battle_speed_12x) {
    static constexpr uint8_t kPreSetBattleSpeed[9] = {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnSetBattleSpeed, 15, kPreSetBattleSpeed, sizeof(kPreSetBattleSpeed),
                         reinterpret_cast<void*>(&HookedSetBattleSpeed),
                         reinterpret_cast<void**>(&g_orig_set_battle_speed), "SetBattleSpeed"));

    record(PatchVtableSlot(addr::kVtBattleSpeedAccelSlot, addr::kFnBattleSpeedAccelExpected,
                           reinterpret_cast<void*>(&HookedBattleSpeedAccel),
                           reinterpret_cast<void**>(&g_orig_battle_accel),
                           "BattleSpeedAccelerate"));
    record(PatchVtableSlot(addr::kVtBattleSpeedDecelSlot, addr::kFnBattleSpeedDecelExpected,
                           reinterpret_cast<void*>(&HookedBattleSpeedDecel),
                           reinterpret_cast<void**>(&g_orig_battle_decel),
                           "BattleSpeedDecelerate"));

    static constexpr uint8_t kMovss2Pfx[4] = {0xf3, 0x0f, 0x10, 0x15};
    record(PatchRipDisp32(addr::kInsnSetPlayerSpeedClamp10, 4, 8, kMovss2Pfx, 4,
                          addr::kConst10_0f, addr::kConst12_0f, "Battle::SetPlayerSpeed_12x"));

    static constexpr uint8_t kExpCamSpeedThrottle[6] = {0x0f, 0x84, 0xc3, 0x00, 0x00, 0x00};
    static constexpr uint8_t kRepCamSpeedThrottle[6] = {0xe9, 0xc4, 0x00, 0x00, 0x00, 0x90};
    record(PatchBytes(addr::kPatchCamMgrSpeedThrottle, kExpCamSpeedThrottle, kRepCamSpeedThrottle,
                      sizeof(kExpCamSpeedThrottle), "CAM_MGR::Update_keep_battle_speed"));
  }

  if (cfg.m2ex_mode) {
    static constexpr uint8_t kPreNightFight[11] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x87, 0xc0, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnCanFightAtNight, 18, kPreNightFight, sizeof(kPreNightFight),
                         reinterpret_cast<void*>(&HookedCanFightAtNight), nullptr,
                         "CHARACTER::can_fight_at_night"));

    static constexpr uint8_t kPreParseDescrSounds[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xb8, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnParseDescrSounds, 20, kPreParseDescrSounds,
                         sizeof(kPreParseDescrSounds),
                         reinterpret_cast<void*>(&HookedParseDescrSounds),
                         reinterpret_cast<void**>(&g_orig_parse_descr_sounds),
                         "Audio::ParseDescrSounds"));
  }

  if (cfg.m2ex_mode || cfg.skip_intro_movies) {
    static constexpr uint8_t kPreMovieQueuePush[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x89, 0xcb, 0x41, 0x89, 0xd6};
    record(InstallDetour(addr::kFnMovieQueuePush, 16, kPreMovieQueuePush,
                         sizeof(kPreMovieQueuePush),
                         reinterpret_cast<void*>(&HookedMovieQueuePush),
                         reinterpret_cast<void**>(&g_orig_movie_queue_push),
                         "MovieQueue_Push"));
  }

  if (cfg.always_allow_deployment) {
    static constexpr uint8_t kPreBattleStartBattle[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnBattleStartBattle, 14, kPreBattleStartBattle,
                         sizeof(kPreBattleStartBattle),
                         reinterpret_cast<void*>(&HookedBattleStartBattle),
                         reinterpret_cast<void**>(&g_orig_battle_start_battle),
                         "BATTLE::StartBattle_always_deploy"));
  }

  // Always guard SpatialRepresentation::GetTileOverrideHeight against exit() teardown races.
  {
    static constexpr uint8_t kPreSpatialRepTileHeight[19] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x50,
        0x48, 0x89, 0xcb, 0x41, 0x89, 0xd6, 0x41, 0x89, 0xf7};
    record(InstallDetour(addr::kFnSpatialRepGetTileHeight, 19, kPreSpatialRepTileHeight,
                         sizeof(kPreSpatialRepTileHeight),
                         reinterpret_cast<void*>(&HookedSpatialRepGetTileHeight),
                         reinterpret_cast<void**>(&g_orig_spatial_rep_get_tile_height),
                         "SpatialRep::GetTileOverrideHeight_shutdown_guard"));
  }

  if (cfg.free_battle_camera) {
    static constexpr uint8_t kPreCamRaySegment[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48,
        0x83, 0xec, 0x70, 0x48, 0x89, 0xd3, 0x49, 0x89, 0xfe};
    record(InstallDetour(addr::kFnCamRaySegment, 17, kPreCamRaySegment,
                         sizeof(kPreCamRaySegment),
                         reinterpret_cast<void*>(&HookedCamRaySegment),
                         reinterpret_cast<void**>(&g_orig_cam_ray_segment),
                         "CAM::RaySegment_free_cam"));

    static constexpr uint8_t kPreCamRayVertical[19] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x48, 0x83, 0xec, 0x68,
        0x48, 0x89, 0xf3, 0xc7, 0x45, 0xb4, 0xff, 0xff, 0xff, 0xff};
    record(InstallDetour(addr::kFnCamRayVertical, 19, kPreCamRayVertical,
                         sizeof(kPreCamRayVertical),
                         reinterpret_cast<void*>(&HookedCamRayVertical),
                         reinterpret_cast<void**>(&g_orig_cam_ray_vertical),
                         "CAM::RayVertical_free_cam"));

    static constexpr uint8_t kPreCamRtsWallHeight[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xf3};
    record(InstallDetour(addr::kFnCamRtsGetWallHeightAt, 17, kPreCamRtsWallHeight,
                         sizeof(kPreCamRtsWallHeight),
                         reinterpret_cast<void*>(&HookedCamRtsGetWallHeightAt),
                         reinterpret_cast<void**>(&g_orig_cam_rts_get_wall_height),
                         "CAM_RTS::GetWallHeightAt_free_cam"));

    static constexpr uint8_t kPreHeightMapGetHeight[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x20};
    record(InstallDetour(addr::kFnHeightMapGetHeight, 15, kPreHeightMapGetHeight,
                         sizeof(kPreHeightMapGetHeight),
                         reinterpret_cast<void*>(&HookedHeightMapGetHeight),
                         reinterpret_cast<void**>(&g_orig_heightmap_get_height),
                         "HeightMap::GetHeight_free_cam"));

    static constexpr uint8_t kExpPushAboveType16[9] = {
        0x4d, 0x85, 0xed, 0x0f, 0x84, 0x9b, 0x02, 0x00, 0x00};
    static constexpr uint8_t kRepPushAboveType16[9] = {
        0xe9, 0x9f, 0x02, 0x00, 0x00, 0x90, 0x90, 0x90, 0x90};
    record(PatchBytes(addr::kPatchCamPushAboveType16, kExpPushAboveType16,
                      kRepPushAboveType16, sizeof(kExpPushAboveType16),
                      "CAM_MGR::PushAboveObstacles_skip_buildings"));
  }

  record(PatchVtableSlot(addr::kVtRtsCamHandleInputSlot, addr::kFnRtsCamHandleInputExpected,
                         reinterpret_cast<void*>(&HookedRtsHandleInput),
                         reinterpret_cast<void**>(&g_orig_rts_handle_input),
                         "CAM_CONTROLLER_RTS::HandleInput"));
  record(PatchVtableSlot(addr::kVtTwCamHandleInputSlot, addr::kFnTwCamHandleInputExpected,
                         reinterpret_cast<void*>(&HookedCamInput<0>),
                         reinterpret_cast<void**>(&g_orig_cam_input<0>), "CAM_CONTROL_TW::HandleInput"));
  record(PatchVtableSlot(addr::kVtRtmCamHandleInputSlot, addr::kFnRtmCamHandleInputExpected,
                         reinterpret_cast<void*>(&HookedCamInput<1>),
                         reinterpret_cast<void**>(&g_orig_cam_input<1>), "RTM_CAM::HandleInput"));
  record(PatchVtableSlot(addr::kVtTrackUnitCamHandleInputSlot, addr::kFnTrackCamHandleInputExpected,
                         reinterpret_cast<void*>(&HookedCamInput<2>),
                         reinterpret_cast<void**>(&g_orig_cam_input<2>),
                         "CAM_CONTROL_TRACK_UNIT::HandleInput"));
  record(PatchVtableSlot(addr::kVtTrackGeneralCamHandleInputSlot, addr::kFnTrackCamHandleInputExpected,
                         reinterpret_cast<void*>(&HookedCamInput<3>),
                         reinterpret_cast<void**>(&g_orig_cam_input<3>),
                         "CAM_CONTROL_TRACK_GENERAL::HandleInput"));
  record(PatchVtableSlot(addr::kVtTrackProjectileCamHandleInputSlot,
                         addr::kFnTrackProjectileCamHandleInputExpected,
                         reinterpret_cast<void*>(&HookedCamInput<4>),
                         reinterpret_cast<void**>(&g_orig_cam_input<4>),
                         "CAM_CONTROL_TRACK_PROJECTILE::HandleInput"));
  record(PatchVtableSlot(addr::kVtStratCamHandleInputSlot, addr::kFnStratCamHandleInputExpected,
                         reinterpret_cast<void*>(&HookedCamInput<5>),
                         reinterpret_cast<void**>(&g_orig_cam_input<5>),
                         "CAM_CONTROL_STRATMAP::HandleInput"));

  if (cfg.tactical_zoom || cfg.free_look || (cfg.m2ex_mode && cfg.improved_camera)) {
    static constexpr uint8_t kPreCamMgrUpdate[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnCamMgrUpdate, 20, kPreCamMgrUpdate,
                         sizeof(kPreCamMgrUpdate),
                         reinterpret_cast<void*>(&HookedCamMgrUpdate),
                         reinterpret_cast<void**>(&g_orig_cam_mgr_update),
                         "CAM_MGR::Update_tactical_zoom"));
  }

  return stats;
}

}  // namespace mfmtw::feral
