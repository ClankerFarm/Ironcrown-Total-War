#include "hooks_modules.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "feral_addresses.h"
#include "formation_markers.h"
#include "fps_overlay.h"
#include "hook_engine.h"
#include "input_cocoa.h"
#include "feralex_config.h"
#include "qol_features.h"

namespace mfmtw::feral {

namespace {

// Win32 Virtual-Key codes used in Doze GetKeyboardState[256] & WndProc.
constexpr uint8_t kVkLButton = 0x01;
constexpr uint8_t kVkRButton = 0x02;
constexpr uint8_t kVkMButton = 0x04;
constexpr uint8_t kVkShift = 0x10;
constexpr uint8_t kVkControl = 0x11;
constexpr uint8_t kVkMenu = 0x12;
constexpr uint8_t kVkSpace = 0x20;
constexpr uint8_t kVkHome = 0x24;
constexpr uint8_t kVkLeft = 0x25;
constexpr uint8_t kVkUp = 0x26;
constexpr uint8_t kVkRight = 0x27;
constexpr uint8_t kVkDown = 0x28;
constexpr uint8_t kVkA = 0x41;
constexpr uint8_t kVkD = 0x44;
constexpr uint8_t kVkE = 0x45;
constexpr uint8_t kVkP = 0x50;
constexpr uint8_t kVkQ = 0x51;
constexpr uint8_t kVkS = 0x53;
constexpr uint8_t kVkW = 0x57;
constexpr uint8_t kVkNumpad1 = 0x61;
constexpr uint8_t kVkNumpad3 = 0x63;
constexpr uint8_t kVkLShift = 0xA0;
constexpr uint8_t kVkRShift = 0xA1;
constexpr uint8_t kVkLControl = 0xA2;
constexpr uint8_t kVkRControl = 0xA3;
constexpr uint8_t kVkLMenu = 0xA4;
constexpr uint8_t kVkRMenu = 0xA5;
constexpr uint8_t kVkOem4 = 0xDB;  // [
constexpr uint8_t kVkOem6 = 0xDD;  // ]

// Win32 Window Messages in Core::Input::WndProc.
constexpr uint32_t kWmKeyDown = 0x0100u;
constexpr uint32_t kWmKeyUp = 0x0101u;
constexpr uint32_t kWmChar = 0x0102u;
constexpr uint32_t kWmSysKeyDown = 0x0104u;
constexpr uint32_t kWmSysKeyUp = 0x0105u;
constexpr uint32_t kWmSysChar = 0x0106u;
constexpr uint32_t kWmMouseMove = 0x0200u;
constexpr uint32_t kWmLButtonDown = 0x0201u;
constexpr uint32_t kWmLButtonUp = 0x0202u;
constexpr uint32_t kWmLButtonDblClk = 0x0203u;
constexpr uint32_t kWmRButtonDown = 0x0204u;
constexpr uint32_t kWmRButtonUp = 0x0205u;
constexpr uint32_t kWmRButtonDblClk = 0x0206u;
constexpr uint32_t kWmMButtonDown = 0x0207u;
constexpr uint32_t kWmMButtonUp = 0x0208u;

// Mouse message wParam flags.
constexpr uint32_t kMkLButton = 0x0001u;
constexpr uint32_t kMkRButton = 0x0002u;
constexpr uint32_t kMkControl = 0x0008u;

std::atomic<void*> g_active_battle_menu{nullptr};
std::atomic<uint32_t> g_battle_selected_count{0};
std::atomic<bool> g_battle_cursor_on_field{false};

// Function pointer typedefs for hooked targets.
using GetKeyboardStateFn = uint32_t (*)(uint8_t* lpKeyState);
using GetAsyncKeyStateFn = uint16_t (*)(int32_t vKey);
using WndProcFn = int64_t (*)(void* hWnd, uint32_t msg, uint64_t wParam, int64_t lParam);
using OrderMoveGroundFn = void (*)(void* sel_mgr, const float* pos_xyz, int32_t area_id, uint8_t run);
using OrderMoveDragFn = void (*)(void* sel_mgr, const float* pos1_xyz, const float* pos2_xyz,
                                 int32_t area_id_1, int32_t area_id_2, uint8_t run);
using BattleMenuDtorFn = void (*)(void* menu);
using BattleMenuUpdateDragFn = void (*)(void* menu);
using BattleMenuOnLeftClickFn = uint8_t (*)(void* menu);
using DrawDestGhostsFn = void (*)(void* highlight_display);
using WaypointsKeyFn = void (*)(void* waypoints_display, const void* action);
using EmitMarkerQuadFn = uint32_t (*)(void* highlight_display, void* vb_lock, uint32_t vert_idx,
                                      uint32_t* colour, const float* pos_xyz, uint16_t heading,
                                      float size, uint8_t on_terrain, int32_t flag);
using SetRenderStateFlagsFn = void (*)(uint32_t* flags);
using ApplyMouseAssociatedFn = void (*)(void* mouse_mgr);
using WarpCursorFn = void (*)(void* mouse_mgr, const void* pt);

GetKeyboardStateFn g_orig_get_keyboard_state = nullptr;
GetAsyncKeyStateFn g_orig_get_async_key_state = nullptr;
WndProcFn g_orig_wndproc = nullptr;
OrderMoveGroundFn g_orig_order_move_ground = nullptr;
OrderMoveDragFn g_orig_order_move_drag = nullptr;
BattleMenuDtorFn g_orig_battle_menu_dtor0 = nullptr;
BattleMenuDtorFn g_orig_battle_menu_dtor1 = nullptr;
BattleMenuUpdateDragFn g_orig_update_drag = nullptr;
BattleMenuOnLeftClickFn g_orig_on_left_click = nullptr;
DrawDestGhostsFn g_orig_draw_dest_ghosts = nullptr;
WaypointsKeyFn g_orig_show_waypoints = nullptr;
WaypointsKeyFn g_orig_hide_waypoints = nullptr;
EmitMarkerQuadFn g_orig_emit_marker_quad = nullptr;
SetRenderStateFlagsFn g_orig_set_render_state_flags = nullptr;
ApplyMouseAssociatedFn g_orig_apply_mouse_associated = nullptr;
WarpCursorFn g_orig_warp_cursor = nullptr;

// ============================================================================
// Battle Formation Drag Session
// ============================================================================

struct RotatedUnitTarget {
  void* card = nullptr;
  float x = 0.0f;
  float z = 0.0f;
  uint16_t heading = 0;
  float width = 0.0f;
};

struct BattleDragSession {
  bool active = false;
  bool just_finished = false;
  mfmtw::qol::FormationDragMode mode = mfmtw::qol::FormationDragMode::None;
  bool ghosts_active = false;
  uint16_t saved_angle_i16 = 0;
  uint16_t current_angle_i16 = 0;
  float rot_angle_accum = 0.0f;
  float centroid_x = 0.0f;
  float centroid_z = 0.0f;
  float last_x = 0.0f;
  float last_z = 0.0f;
  int32_t last_area_id = -1;
  void* rmb_tuned_menu = nullptr;
  std::vector<void*> cards;
  std::vector<RotatedUnitTarget> rotated_targets;
  mfmtw::qol::DragStallDetector stall;
  std::vector<void*> units;  // The units behind `cards`; stays comparable if a card dies.
  uint32_t pointer_events_at_start = 0;
  uint32_t ghost_changes = 0;
  // Where the ghost was last drawn. The order goes here, never to a spot the engine refused.
  bool shown = false;
  mfmtw::qol::DragSpot shown_spot;
  uint16_t shown_angle = 0;
  int32_t shown_area_id = -1;
  bool blocked = false;  // The formation does not fit under the pointer.
  mfmtw::qol::DragSpot tried_spot;
  uint16_t tried_angle = 0;
};

BattleDragSession g_drag_session{};

// Latest pointer position of a formation drag, written by the Cocoa event handler.
std::mutex g_drag_pointer_mu;
mfmtw::qol::ClickEdge g_drag_pointer;  // Guarded by g_drag_pointer_mu, as are the two below.
bool g_drag_pointer_pending = false;
uint32_t g_drag_pointer_events = 0;

uint64_t RescueNowMs();

constexpr float kRadToAngleI16 = 10430.3779296875f;

void ResetBattleDragSession() {
  g_drag_session.active = false;
  g_drag_session.mode = mfmtw::qol::FormationDragMode::None;
  g_drag_session.ghosts_active = false;
  g_drag_session.rot_angle_accum = 0.0f;
  g_drag_session.cards.clear();
  g_drag_session.rotated_targets.clear();
  g_drag_session.stall.Reset();
  g_drag_session.ghost_changes = 0;
  g_drag_session.shown = false;
  g_drag_session.blocked = false;
  g_drag_session.units.clear();
  ClearCocoaBattleDragState();
}

void ClearMultiGhosts(void* menu) {
  if (!g_drag_session.ghosts_active || !menu) return;
  void* multi_drag = static_cast<char*>(menu) + 0x750;
  void* ghost_list = reinterpret_cast<void*>(GameAddr(addr::kGhostList));
  GameFn<void (*)(void*, void*)>(addr::kFnGhostRemoveMulti)(ghost_list, multi_drag);
  GameFn<void (*)(void*)>(addr::kFnMultiDragClear)(multi_drag);
  g_drag_session.ghosts_active = false;
}

bool SelMgrIsRunning64(void* sel_mgr) {
  if (!sel_mgr) return false;
  const uint32_t count = *reinterpret_cast<const uint32_t*>(static_cast<const char*>(sel_mgr) + 0x64);
  auto** cards = *reinterpret_cast<void** const*>(static_cast<const char*>(sel_mgr) + 0x58);
  if (!cards) return false;
  auto resolve_unit = GameFn<void* (*)(void*)>(addr::kFnResolveUnitHandle);
  for (uint32_t i = 0; i < count && i < 256u; ++i) {
    void* card = cards[i];
    if (!card) continue;
    auto** vtable = *reinterpret_cast<void***>(card);
    auto is_selected = reinterpret_cast<uint8_t (*)(void*)>(vtable[0x1a0 / 8]);
    if (!is_selected(card)) continue;
    void* unit = resolve_unit(static_cast<char*>(card) + 0x458);
    if (unit && (*reinterpret_cast<const uint8_t*>(static_cast<const char*>(unit) + 0x3b41) & 1u)) {
      return true;
    }
  }
  return false;
}

// Set while a rescued right click is delivered: Ctrl was down when it was made, but the player may
// have let go since.
thread_local bool g_rescued_walk_mod = false;

// Run flag of a move order with "Units run by default" on.
uint8_t ResolveRunByDefaultFlag(void* sel_mgr) {
  if (!IsWalkModifierHeld() && !g_rescued_walk_mod) return 1u;
  // The order only makes units run, never stop running, so a walk order for units that already
  // run has to clear their run state first.
  if (SelMgrIsRunning64(sel_mgr)) {
    GameFn<void (*)(void*, uint8_t)>(addr::kFnSelMgrSetRunning)(sel_mgr, 0u);
  }
  return 0u;
}

std::vector<void*> CollectSelectedUnitCards() {
  std::vector<void*> cards;
  void* sel_mgr = *GamePtr<void*>(addr::kUiManagerPtr);
  if (!sel_mgr) return cards;
  *reinterpret_cast<uint32_t*>(static_cast<char*>(sel_mgr) + 0x248) = 0;
  auto next_selected = GameFn<void* (*)(void*, uint32_t)>(addr::kFnSelMgrNextSelected);
  auto resolve_unit = GameFn<void* (*)(void*)>(addr::kFnResolveUnitHandle);
  while (cards.size() < 64u) {
    void* card = next_selected(sel_mgr, 0);
    if (!card) break;
    void* unit = resolve_unit(static_cast<char*>(card) + 0x458);
    if (unit && *reinterpret_cast<const uint32_t*>(static_cast<const char*>(unit) + 0x490) != 0x0Du) {
      cards.push_back(card);
    }
  }
  return cards;
}

bool InitMultiDragFromCards(void* menu, const std::vector<void*>& cards) {
  if (!menu || cards.empty()) return false;
  alignas(16) uint8_t temp_group[0xC0] = {};
  GameFn<void (*)(void*)>(addr::kFnTempGroupCtor)(temp_group);
  *reinterpret_cast<uint64_t*>(temp_group) = GameAddr(addr::kVtTempGroup);

  auto group_add = GameFn<void (*)(void*, void*)>(addr::kFnTempGroupAdd);
  for (void* card : cards) {
    group_add(temp_group, static_cast<char*>(card) + 0x458);
  }
  GameFn<void (*)(void*)>(addr::kFnTempGroupFinalize)(temp_group);

  const float cx = *reinterpret_cast<const float*>(temp_group + 0x98);
  const float cz = *reinterpret_cast<const float*>(temp_group + 0x9C);
  const uint16_t heading = *reinterpret_cast<const uint16_t*>(temp_group + 0xA0);

  void* multi_drag = static_cast<char*>(menu) + 0x750;
  void* ghost_list = reinterpret_cast<void*>(GameAddr(addr::kGhostList));
  GameFn<void (*)(void*, void*)>(addr::kFnMultiDragInit)(multi_drag, temp_group);
  GameFn<void (*)(void*, void*)>(addr::kFnGhostAddMulti)(ghost_list, multi_drag);
  GameFn<void (*)(void*)>(addr::kFnTempGroupDtor)(temp_group);

  *reinterpret_cast<float*>(static_cast<char*>(menu) + 0x45C) = cx;
  *reinterpret_cast<float*>(static_cast<char*>(menu) + 0x460) = cz;
  *reinterpret_cast<uint16_t*>(static_cast<char*>(menu) + 0x7FE) = heading;

  g_drag_session.centroid_x = cx;
  g_drag_session.centroid_z = cz;
  g_drag_session.last_x = cx;
  g_drag_session.last_z = cz;
  g_drag_session.last_area_id = *reinterpret_cast<const int32_t*>(static_cast<const char*>(menu) + 0x3E8);
  g_drag_session.saved_angle_i16 = heading;
  g_drag_session.current_angle_i16 = heading;
  g_drag_session.rot_angle_accum = static_cast<float>(heading);
  g_drag_session.ghosts_active = true;
  return true;
}

bool UpdateMultiDragGhost(void* menu, float x, float z, uint16_t angle_i16,
                          int32_t area_id, bool rotate_around_centroid) {
  float xz[2] = {x, z};
  void* multi_drag = static_cast<char*>(menu) + 0x750;
  auto fn = GameFn<uint8_t (*)(void*, const float*, uint16_t, int32_t, uint8_t)>(
      addr::kFnMultiDragUpdate);
  return fn(multi_drag, xz, angle_i16, area_id, rotate_around_centroid ? 1u : 0u) != 0;
}

void CaptureRotatedUnitTargets(void* menu) {
  g_drag_session.rotated_targets.clear();
  if (!menu) return;
  const char* multi_drag = static_cast<const char*>(menu) + 0x750;

  struct BlockUnitInfo {
    uint32_t men_per_row = 0;
    uint16_t heading = 0;
  };
  std::map<void*, BlockUnitInfo> block_info;
  const char* blocks = *reinterpret_cast<const char* const*>(multi_drag + 0x28);
  const uint32_t block_count =
      std::min<uint32_t>(*reinterpret_cast<const uint32_t*>(multi_drag + 0x34), 64u);
  for (uint32_t b = 0; b < block_count && blocks; ++b) {
    const char* block = blocks + b * 0xE8u;
    const char* entries = *reinterpret_cast<const char* const*>(block + 0x00);
    const uint32_t entry_count =
        std::min<uint32_t>(*reinterpret_cast<const uint32_t*>(block + 0x0C), 128u);
    const uint16_t rel_heading = *reinterpret_cast<const uint16_t*>(block + 0x24);
    const uint16_t heading =
        static_cast<uint16_t>(g_drag_session.current_angle_i16 + rel_heading);
    for (uint32_t e = 0; e < entry_count && entries; ++e) {
      const char* entry = entries + e * 0x28u;
      void* unit = *reinterpret_cast<void* const*>(entry + 0x00);
      const uint32_t men_per_row = *reinterpret_cast<const uint32_t*>(entry + 0x08);
      if (unit) block_info[unit] = {men_per_row, heading};
    }
  }

  std::map<void*, const char*> ghost_elem;
  const char* ghosts = *reinterpret_cast<const char* const*>(multi_drag + 0x80);
  const uint32_t ghost_count =
      std::min<uint32_t>(*reinterpret_cast<const uint32_t*>(multi_drag + 0x88), 128u);
  for (uint32_t k = 0; k < ghost_count && ghosts; ++k) {
    const char* elem = ghosts + k * 0x2E8u;
    void* unit = *reinterpret_cast<void* const*>(elem + 0x08);
    if (unit) ghost_elem[unit] = elem;
  }

  using GetFormationFn = void* (*)(void*);
  using GetWidthFn = float (*)(void*, const void*);
  using GetFrontLeftOffFn = void (*)(void*, const void*, float*);

  auto resolve_unit = GameFn<void* (*)(void*)>(addr::kFnResolveUnitHandle);
  for (void* card : g_drag_session.cards) {
    void* unit = resolve_unit(static_cast<char*>(card) + 0x458);
    if (!unit) continue;
    const auto bi = block_info.find(unit);
    const auto ge = ghost_elem.find(unit);
    if (bi == block_info.end() || ge == ghost_elem.end()) continue;

    const char* elem = ge->second;
    const float anchor_x = *reinterpret_cast<const float*>(elem + 0x2A0);
    const float anchor_z = *reinterpret_cast<const float*>(elem + 0x2A4);
    const uint8_t has_open_spec = *reinterpret_cast<const uint8_t*>(elem + 0x2E2);

    float width_m = 0.0f;
    float off[2] = {0.0f, 0.0f};
    bool got_exact = false;

    void* formation = nullptr;
    auto* uvt = *reinterpret_cast<void* const* const*>(unit);
    if (uvt && uvt[0x500 / 8]) {
      formation = reinterpret_cast<GetFormationFn>(uvt[0x500 / 8])(unit);
    }

    if (formation && has_open_spec) {
      auto* fvt = *reinterpret_cast<void* const* const*>(formation);
      if (fvt && fvt[0x170 / 8] && fvt[0x1D8 / 8]) {
        width_m = reinterpret_cast<GetWidthFn>(fvt[0x170 / 8])(formation, elem + 0x18);
        reinterpret_cast<GetFrontLeftOffFn>(fvt[0x1D8 / 8])(formation, elem + 0x18, off);
        if (std::isfinite(width_m) && width_m > 0.0f &&
            std::isfinite(off[0]) && std::isfinite(off[1])) {
          got_exact = true;
        }
      }
    }

    float target_width = width_m;
    if (got_exact) {
      float spec_spacing = *reinterpret_cast<const float*>(elem + 0x18 + 0x14);
      if (!(spec_spacing >= 0.4f && spec_spacing <= 6.0f)) spec_spacing = 0.4f;
      target_width = std::max(width_m + 0.25f * spec_spacing, 0.5f);
    } else {
      float spacing = *reinterpret_cast<const float*>(static_cast<const char*>(unit) + 0x3914);
      if (!(spacing >= 0.4f && spacing <= 6.0f)) spacing = 1.2f;
      width_m = std::max(
          1.0f, static_cast<float>(std::max<uint32_t>(bi->second.men_per_row, 1u)) * spacing);
      target_width = width_m;
      off[0] = 0.0f;
      off[1] = 0.0f;
    }

    float fl_x = anchor_x;
    float fl_z = anchor_z;
    mfmtw::qol::ComputeRotatedFormationFrontLeft(
        anchor_x, anchor_z, off[0], off[1], bi->second.heading, &fl_x, &fl_z);
    g_drag_session.rotated_targets.push_back(
        {card, fl_x, fl_z, bi->second.heading, target_width});
  }
}

bool CheckDeploymentValid(float x, float z) {
  void* battle_state = *GamePtr<void*>(addr::kBattleStatePtr);
  if (!battle_state) return true;
  float xyz[3] = {x, 0.0f, z};
  return GameFn<uint8_t (*)(void*, const float*)>(addr::kFnDeploymentZoneCheck)(battle_state, xyz) == 0;
}

// Moves the ghost to the pointer. The engine refuses the whole formation, leaving the ghost where it
// was, when any one unit does not fit or the pointer is on a wall (area id > 0). In that case show
// the closest spot that fits, so the ghost keeps following instead of freezing.
void MoveFormationGhost(void* menu, float x, float z, int32_t area_id) {
  auto& s = g_drag_session;
  const uint16_t angle = s.current_angle_i16;
  const mfmtw::qol::DragSpot target{x, z};
  // The search costs up to a few dozen engine checks, so repeat it only for a real movement.
  if (s.blocked && angle == s.tried_angle && std::hypot(x - s.tried_spot.x, z - s.tried_spot.z) < 1.0f) {
    return;
  }
  s.tried_spot = target;
  s.tried_angle = angle;
  auto show = [&](const mfmtw::qol::DragSpot& p, int32_t area) {
    if (!CheckDeploymentValid(p.x, p.z) || !UpdateMultiDragGhost(menu, p.x, p.z, angle, area, false)) {
      return false;
    }
    s.shown = true;
    s.shown_spot = p;
    s.shown_angle = angle;
    s.shown_area_id = area;
    return true;
  };
  s.blocked = !show(target, area_id);
  if (!s.blocked) return;
  const mfmtw::qol::DragSpot from =
      s.shown ? s.shown_spot : mfmtw::qol::DragSpot{s.centroid_x, s.centroid_z};
  const int32_t ground = s.shown ? s.shown_area_id : (area_id > 0 ? -1 : area_id);
  mfmtw::qol::DragSpot best;
  if (mfmtw::qol::FindNearestDragSpot(
          from, target, s.shown && s.shown_angle == angle, [&](const mfmtw::qol::DragSpot& p) { return show(p, ground); }, &best)) {
    // The search may have ended on a refused spot; leave the ghost drawn on the chosen one.
    if (s.shown_spot.x != best.x || s.shown_spot.z != best.z) show(best, ground);
  }
}

void CommitBattleFormationOrder(bool shift_down) {
  void* sel_mgr = *GamePtr<void*>(addr::kUiManagerPtr);
  if (!sel_mgr || g_drag_session.cards.empty()) {
    mfmtw::qol::DiagLog("battle", "formation drag not committed: no dragged unit still selected");
    return;
  }

  if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Translate) {
    const bool deploy_valid =
        CheckDeploymentValid(g_drag_session.shown_spot.x, g_drag_session.shown_spot.z);
    if (!g_drag_session.shown || !deploy_valid) {
      mfmtw::qol::DiagLog("battle", "formation drag not committed: %s",
                          deploy_valid ? "no accepted position was shown"
                                       : "outside deployment zone");
      return;
    }

    uint8_t run = SelMgrIsRunning64(sel_mgr) ? 1u : 0u;
    if (mfmtw::qol::GetConfig().run_by_default) run = ResolveRunByDefaultFlag(sel_mgr);

    if (!g_drag_session.rotated_targets.empty()) {
      auto order_with_angle = GameFn<void (*)(void*, uint8_t, const float*, int32_t, uint16_t,
                                              float, uint8_t)>(addr::kFnSingleOrderMoveWithAngle);
      for (const auto& t : g_drag_session.rotated_targets) {
        float xz[2] = {t.x, t.z};
        order_with_angle(static_cast<char*>(t.card) + 0x458, shift_down ? 1u : 0u, xz,
                         g_drag_session.shown_area_id, t.heading, t.width, run);
      }
      mfmtw::qol::DiagLog("battle", "formation drag translate+rotate committed cards=%zu angle=%u",
                          g_drag_session.rotated_targets.size(),
                          static_cast<unsigned>(g_drag_session.current_angle_i16));
    } else {
      float xz[2] = {g_drag_session.shown_spot.x, g_drag_session.shown_spot.z};
      if (g_drag_session.cards.size() == 1) {
        GameFn<void (*)(void*, uint8_t, const float*, int32_t, uint8_t)>(
            addr::kFnSingleOrderMoveKeepFacing)(
            static_cast<char*>(g_drag_session.cards[0]) + 0x458, shift_down ? 1u : 0u, xz,
            g_drag_session.shown_area_id, run);
      } else {
        alignas(16) uint8_t temp_group[0xC0] = {};
        GameFn<void (*)(void*)>(addr::kFnTempGroupCtor)(temp_group);
        *reinterpret_cast<uint64_t*>(temp_group) = GameAddr(addr::kVtTempGroup);
        auto group_add = GameFn<void (*)(void*, void*)>(addr::kFnTempGroupAdd);
        for (void* card : g_drag_session.cards) {
          group_add(temp_group, static_cast<char*>(card) + 0x458);
        }
        GameFn<void (*)(void*)>(addr::kFnTempGroupFinalize)(temp_group);
        GameFn<void (*)(void*, uint8_t, const float*, int32_t, uint8_t)>(
            addr::kFnOrderMoveKeepForm)(temp_group, shift_down ? 1u : 0u, xz,
                                        g_drag_session.shown_area_id, run);
        GameFn<void (*)(void*)>(addr::kFnTempGroupDtor)(temp_group);
      }
      mfmtw::qol::DiagLog("battle", "formation drag translate committed cards=%zu",
                          g_drag_session.cards.size());
    }
  } else if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Rotate) {
    if (!g_drag_session.shown) {
      mfmtw::qol::DiagLog("battle", "formation drag not committed: no rotation was shown");
      return;
    }
    uint16_t angle = g_drag_session.shown_angle;
    GameFn<void (*)(void*, const uint16_t*)>(addr::kFnOrderRotateInPlace)(sel_mgr, &angle);
    mfmtw::qol::DiagLog("battle", "formation drag rotate committed cards=%zu angle=%u",
                        g_drag_session.cards.size(), static_cast<unsigned>(angle));
  }
}

using BattleHudRenderFn = void (*)(void*);
BattleHudRenderFn g_orig_battle_hud_render = nullptr;
BattleHudRenderFn g_orig_minimal_hud_render = nullptr;
BattleHudRenderFn g_orig_ui_mgr_render = nullptr;

using BattleMenuGetBottomHudCropFn = int32_t (*)(void*);
BattleMenuGetBottomHudCropFn g_orig_get_bottom_hud_crop = nullptr;

using GtaUpdatePlansFn = void (*)(uint8_t*);
GtaUpdatePlansFn g_orig_gta_update_plans = nullptr;
void (*g_orig_battle_analyser_update)(uint8_t*) = nullptr;

bool g_player_ai_control_active = false;
std::vector<void*> g_ai_toggled_units;
std::vector<void*> g_ai_toggled_gtas;
uint32_t g_ai_sweep_frames = 0;

void HookedBattleHudRender(void* hud) {
  if (IsBattleHudHidden() && IsBattleCameraActive()) return;
  g_orig_battle_hud_render(hud);
}

void HookedMinimalHudRender(void* hud) {
  if (IsBattleHudHidden() && IsBattleCameraActive()) return;
  g_orig_minimal_hud_render(hud);
}

int32_t HookedBattleMenuGetBottomHudCrop(void* menu) {
  if (IsBattleHudHidden() && IsBattleCameraActive()) return 0;
  return g_orig_get_bottom_hud_crop(menu);
}

// The drag-select box is one of the panels a hidden HUD skips, so draw that single widget here.
void DrawSelectionBoxWhileHudHidden() {
  auto* menu = static_cast<uint8_t*>(g_active_battle_menu.load(std::memory_order_relaxed));
  if (!menu) return;
  uint8_t* box = menu + addr::kBattleMenuSelectionBoxOffset;
  if (*reinterpret_cast<const uint64_t*>(box) != GameAddr(addr::kVtSelectionBox)) return;
  if ((box[0x3bu] & 0x08u) == 0u || (box[0x3cu] & 0x01u) == 0u) return;  // No drag running.

  GameFn<void (*)(uint32_t)>(addr::kFnUiSetSrgbWrite)(0u);
  if (GameFn<uint8_t (*)()>(addr::kFnUiBatchBegin)() == 0u) return;
  GameFn<void (*)(void*)>(addr::kFnSelectionBoxRender)(box);
  GameFn<void (*)()>(addr::kFnUiBatchFlush)();
  GameFn<void (*)()>(addr::kFnUiBatchEnd)();
}

}  // namespace

std::atomic<bool> g_escape_menu_open{false};

bool IsEscapeMenuOpen() { return g_escape_menu_open.load(std::memory_order_relaxed); }

void UpdateEscapeMenuState(const void* ui_mgr) {
  static std::chrono::steady_clock::time_point last_apply{};
  bool open = false;
  if (ui_mgr) {
    const auto* u = static_cast<const uint8_t*>(ui_mgr);
    const void* modal = *reinterpret_cast<void* const*>(u + 0x88u);
    const auto* widgets = *reinterpret_cast<void* const* const*>(u + 0x30u);
    const uint16_t count = *reinterpret_cast<const uint16_t*>(u + 0x3au);
    // Only a listed widget is certain to be alive.
    if (modal && widgets && count <= 4096u && std::find(widgets, widgets + count, modal) != widgets + count) {
      open = IsEscapeMenuOpen();  // Its own dialogs (save, options, are you sure) keep it open.
      const uint64_t vt = *static_cast<const uint64_t*>(modal);
      for (const uint64_t menu : addr::kVtEscapeMenus) open = open || vt == GameAddr(menu);
    }
  }
  const auto now = std::chrono::steady_clock::now();
  const bool changed = g_escape_menu_open.exchange(open) != open;
  // Repeated while open: the game takes the screen back when it is switched to again.
  if (!changed && (!open || now - last_apply < std::chrono::milliseconds(500))) return;
  last_apply = now;
  if (changed) mfmtw::qol::DiagLog("input", "Escape menu %s", open ? "open" : "closed");
  SetPointerFreeForMenu(open);
}

namespace {

void HookedUiManagerRender(void* ui_mgr) {
  UpdateEscapeMenuState(ui_mgr);
  if (ui_mgr && IsBattleHudHidden() && IsBattleCameraActive()) {
    auto* b = static_cast<uint8_t*>(ui_mgr);
    auto* mode = reinterpret_cast<int32_t*>(b + 0x74u);
    const int32_t saved_mode = *mode;
    const uint8_t saved_c8 = b[0xc8u];
    const uint8_t saved_c9 = b[0xc9u];
    if (saved_mode == 2) DrawSelectionBoxWhileHudHidden();
    if (saved_mode == 2) *mode = 1;  // Skip all HUD/top-bar/tooltip panels while keeping cleanup epilogue.
    b[0xc8u] = 0u;                   // Suppress cinema black letterbox bars.
    b[0xc9u] = 0u;
    g_orig_ui_mgr_render(ui_mgr);
    *mode = saved_mode;
    b[0xc8u] = saved_c8;
    b[0xc9u] = saved_c9;
    return;
  }
  g_orig_ui_mgr_render(ui_mgr);
}

void HookedGtaUpdatePlans(uint8_t* gta) {
  if (gta && g_player_ai_control_active &&
      std::find(g_ai_toggled_gtas.begin(), g_ai_toggled_gtas.end(), static_cast<void*>(gta)) !=
          g_ai_toggled_gtas.end()) {
    const uint8_t* battle = *GamePtr<const uint8_t*>(addr::kBattleStatePtr);
    auto* plan = reinterpret_cast<uint32_t*>(gta + 0x0cu);
    const bool defender = gta[0x860u] != 0u;
    const uint32_t wanted = mfmtw::qol::HandedOverPlan(
        *plan, battle ? *reinterpret_cast<const uint32_t*>(battle + 4u) : 0u, defender);
    if (wanted != *plan) {
      mfmtw::qol::DiagLog("battle", "AI control %s plan %u -> %u", defender ? "defender" : "attacker",
                          *plan, wanted);
      *plan = wanted;
    }
  }
  g_orig_gta_update_plans(gta);
}

// Is a human's own army in this alliance? Offsets as in ApplyBattleAiControl.
bool AllianceHasHuman(const uint8_t* alliance) {
  const uint32_t n_primary = *reinterpret_cast<const uint32_t*>(alliance + 0x2080u);
  const uint32_t n_reinf = *reinterpret_cast<const uint32_t*>(alliance + 0x21b0u);
  const uint32_t total = std::min(n_primary + n_reinf, 64u);
  for (uint32_t j = 0u; j < total; ++j) {
    const auto* army = *reinterpret_cast<const uint8_t* const*>(alliance + 0x88u + j * 0x80u);
    if (!army) continue;
    const auto* faction = *reinterpret_cast<const uint8_t* const*>(army + 0x70u);
    if (faction && *reinterpret_cast<const uint32_t*>(faction + 0x1a0u) != 0u) return true;
  }
  return false;
}

void LogEnemyPlan(const uint8_t* gta);

// "AI always attacks": the game reads the battle as usual, then an AI side that would hold, hide or
// withdraw in the open is told to attack. The game's own code turns that into orders.
void HookedBattleAnalyserUpdate(uint8_t* analyser) {
  g_orig_battle_analyser_update(analyser);
  uint8_t* gta = *reinterpret_cast<uint8_t**>(analyser);
  const uint8_t* battle = *GamePtr<const uint8_t*>(addr::kBattleStatePtr);
  if (!gta || !battle) return;
  const uint8_t* alliance = *reinterpret_cast<const uint8_t* const*>(gta);
  if (!alliance) return;
  auto* situation = reinterpret_cast<uint32_t*>(analyser + 8u);
  const uint32_t before = *situation;
  const bool human = AllianceHasHuman(alliance);
  if (!human && gta[0x863u] != 0u) LogEnemyPlan(gta);
  // gta+8: a script fixed the plan. The caller looks at it right after this.
  const uint32_t plan = *reinterpret_cast<const uint32_t*>(gta + 0x0cu);
  if (gta[8] != 0u &&
      mfmtw::qol::AlwaysAttackDropsScriptedPlan(*reinterpret_cast<const uint32_t*>(battle + 4u), plan,
                                                gta[0x863u] != 0u, human)) {
    gta[8] = 0u;
    std::fprintf(stderr, "[ironcrown-feral][ai] always attack: the campaign script told the enemy to hold back "
                 "(plan %u), told to attack instead\n", plan);
  }
  const uint32_t after = mfmtw::qol::AlwaysAttackSituation(
      before, *reinterpret_cast<const uint32_t*>(battle + 4u), gta[0x863u] != 0u, human);
  if (after == before) return;
  *situation = after;
  static const uint8_t* logged_gta = nullptr;
  static uint32_t logged_situation = 0u;
  if (logged_gta != gta || logged_situation != before) {
    logged_gta = gta;
    logged_situation = before;
    std::fprintf(stderr, "[ironcrown-feral][ai] always attack: enemy AI wanted to %s, told to attack\n",
                 before == mfmtw::qol::kSituationWithdraw ? "withdraw"
                 : before == mfmtw::qol::kSituationAmbush ? "lie in wait"
                                                          : "hold its ground");
  }
}

// "AI always attacks", second half: told to attack, the army still lines up before it marches, and the
// game waits for that without a limit. Past the limit it goes on to the game's own "move to target" step.
void (*g_orig_attack_set_flags)(uint8_t*, uint32_t) = nullptr;
void* (*g_orig_attack_change_formation_next)(void*) = nullptr;
void* (*g_orig_attack_reform_next)(void*) = nullptr;
struct TrackedAttack {
  mfmtw::qol::AttackProgress progress;
  uint32_t logged_step = ~0u;
};
std::unordered_map<const uint8_t*, TrackedAttack> g_attacks;  // Battle AI runs on the game thread only.

const uint8_t* AttackTacticGta(const uint8_t* tactic) {
  const uint8_t* p = tactic;
  for (int i = 0; i < 3 && p; ++i) p = *reinterpret_cast<const uint8_t* const*>(p + 8u);
  return p;  // tactic -> detachment -> objective -> GTA
}

bool AttackMayBePushed(const uint8_t* gta) {
  const uint8_t* battle = *GamePtr<const uint8_t*>(addr::kBattleStatePtr);
  const uint8_t* alliance = gta ? *reinterpret_cast<const uint8_t* const*>(gta) : nullptr;
  return battle && alliance &&
         mfmtw::qol::AlwaysAttackMayPush(*reinterpret_cast<const uint32_t*>(battle + 4u),
                                         *reinterpret_cast<const uint32_t*>(gta + 0x0cu),
                                         AllianceHasHuman(alliance));
}

// Runs once per tactic update, right before its step is chosen.
void HookedAttackSetFlags(uint8_t* tactic, uint32_t percent) {
  g_orig_attack_set_flags(tactic, percent);
  const uint8_t* gta = AttackTacticGta(tactic);
  if (!AttackMayBePushed(gta)) {
    g_attacks.erase(tactic);
    return;
  }
  if (g_attacks.size() > 256u) g_attacks.clear();
  TrackedAttack& t = g_attacks[tactic];
  const uint32_t step = *reinterpret_cast<const uint32_t*>(tactic + 0x2770u);
  const uint32_t tick = *reinterpret_cast<const uint32_t*>(gta + 0x858u);
  const bool marched = t.progress.march, charged = t.progress.charge;
  mfmtw::qol::TrackAttack(t.progress, step, tick);
  const uint32_t formed = *reinterpret_cast<const uint32_t*>(tactic + 0x2700u);
  const uint32_t units = *reinterpret_cast<const uint32_t*>(tactic + 0x54u);
  if (t.logged_step != step) {
    static constexpr const char* kNames[] = {"change formation", "line up",  "move to line-up",
                                             "march",            "shoot out", "fight"};
    t.logged_step = step;
    mfmtw::qol::DiagLog("ai", "attack step: %s (tick %u, %u units, %u%% in place, %.0f m away)",
                        step < 6u ? kNames[step] : "?", tick, units, formed,
                        static_cast<double>(*reinterpret_cast<const float*>(tactic + 0x2720u)));
  }
  if (t.progress.march && !marched) {
    std::fprintf(stderr, "[ironcrown-feral][ai] always attack: %u units stood %s too long (%u%% in place), "
                 "sent forward\n", units, t.progress.charge ? "shooting" : "lining up", formed);
  } else if (t.progress.charge && !charged) {
    std::fprintf(stderr, "[ironcrown-feral][ai] always attack: %u units stood shooting too long, "
                 "sent forward\n", units);
  }
  if (t.progress.march) tactic[0x2751u] = tactic[0x2752u] = 0u;  // The formation is not needed.
  if (t.progress.charge) tactic[0x2756u] = 0u;                   // No missile exchange first.
}

void* PushedAttackStep(void* next) {
  auto* at = *GamePtr<uint8_t*>(addr::kAttackTacticCurrent);
  if (!at) return next;
  const auto it = g_attacks.find(at - 0x60);
  if (it == g_attacks.end() || !it->second.progress.march) return next;
  return GamePtr<void>(addr::kAttackStepMoveToTarget);
}

void* HookedAttackChangeFormationNext(void* step) {
  return PushedAttackStep(g_orig_attack_change_formation_next(step));
}

void* HookedAttackReformNext(void* step) { return PushedAttackStep(g_orig_attack_reform_next(step)); }

// What the enemy AI is busy with, once a minute, for issue reports.
void LogEnemyPlan(const uint8_t* gta) {
  if (!mfmtw::qol::GetConfig().diagnostic_log) return;
  static std::unordered_map<const uint8_t*, uint32_t> next_log;
  const uint32_t tick = *reinterpret_cast<const uint32_t*>(gta + 0x858u);
  uint32_t& next = next_log[gta];
  if (tick < next && next - tick <= 600u) return;
  next = tick + 600u;
  auto* const* list = *reinterpret_cast<uint8_t* const* const*>(gta + 0x7c0u);
  const uint32_t count = *reinterpret_cast<const uint32_t*>(gta + 0x7ccu);
  char goals[160] = "";
  size_t used = 0u;
  for (uint32_t i = 0u; list && i < count && i < 12u; ++i) {
    uint8_t* goal = list[i];
    if (!goal) continue;
    auto type = (*reinterpret_cast<uint32_t (***)(void*)>(goal))[8];
    used += static_cast<size_t>(std::snprintf(goals + used, sizeof(goals) - used, " %u:%u", type(goal),
                                              *reinterpret_cast<const uint32_t*>(goal + 0x2cu)));
    if (used >= sizeof(goals)) break;
  }
  mfmtw::qol::DiagLog("ai", "enemy tick %u plan %u, sees %u groups, strength %d against %d, goals (type:units)%s",
                      tick, *reinterpret_cast<const uint32_t*>(gta + 0x0cu),
                      *reinterpret_cast<const uint32_t*>(gta + 0x1b4u),
                      *reinterpret_cast<const int32_t*>(gta + 0x8d4u),
                      *reinterpret_cast<const int32_t*>(gta + 0x90cu), goals);
}

void ResetBattleAiControlState() {
  g_player_ai_control_active = false;
  g_ai_toggled_units.clear();
  g_ai_toggled_gtas.clear();
  g_ai_sweep_frames = 0;
  (void)ConsumeBattleAiControlToggle();
}

struct AiControlStats {
  uint32_t alliances = 0;
  uint32_t no_gta = 0;
  uint32_t armies = 0;
  uint32_t player_armies = 0;
  uint32_t ai_ally_armies = 0;
  uint32_t bad_armies = 0;
  uint32_t units = 0;
  uint32_t flipped = 0;
  uint32_t already_ai = 0;
  uint32_t inactive = 0;
};

// target_on hands every player-controlled unit to its alliance's AI; otherwise it returns exactly
// the units handed over earlier. Offsets follow ARMY's own AI takeover code at 0x100bc7b70.
AiControlStats ApplyBattleAiControl(uint8_t* battle, bool target_on) {
  AiControlStats st;
  const uint32_t num_alliances = *reinterpret_cast<const uint32_t*>(battle + 0x1101cu);
  st.alliances = num_alliances < 8u ? num_alliances : 8u;

  auto is_active = GameFn<uint8_t (*)(void*)>(addr::kFnUnitIsActive);
  auto is_routing = GameFn<uint8_t (*)(void*)>(addr::kFnUnitIsRoutingOrWithdrawing);
  auto reset_ai_state = GameFn<void (*)(void*)>(addr::kFnUnitResetAiOrderState);
  auto gta_update_units = GameFn<void (*)(void*)>(addr::kFnGtaUpdateUnits);

  for (uint32_t a = 0u; a < st.alliances; ++a) {
    uint8_t* alliance = battle + 0xa0u + static_cast<size_t>(a) * 0x21e0u;
    void* gta = *reinterpret_cast<void**>(alliance + 0x70u);
    if (!gta) {
      ++st.no_gta;
      continue;
    }

    const uint32_t n_primary = *reinterpret_cast<const uint32_t*>(alliance + 0x2080u);
    const uint32_t n_reinf = *reinterpret_cast<const uint32_t*>(alliance + 0x21b0u);
    const uint32_t total = (n_primary + n_reinf < 64u) ? (n_primary + n_reinf) : 64u;
    bool touched_alliance = false;

    for (uint32_t j = 0u; j < total; ++j) {
      uint8_t* entry = alliance + 0x80u + static_cast<size_t>(j) * 0x80u;
      void* army = *reinterpret_cast<void**>(entry + 0x08u);
      if (!army) continue;
      ++st.armies;
      auto* army_bytes = static_cast<uint8_t*>(army);
      void* faction = *reinterpret_cast<void**>(army_bytes + 0x70u);
      if (!faction || *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(faction) + 0x1a0u) == 0u) {
        continue;  // Player faction only.
      }
      ++st.player_armies;
      // A reinforcement army the game itself runs by AI (same test as 0x10013a060). entry+0x1d is
      // NOT that: add_army sets it from ARMY status 0x100bc7f50, and a normal player army has it.
      if (target_on && entry[0x14u] != 0u && *reinterpret_cast<const uint32_t*>(entry + 0x18u) == 1u) {
        ++st.ai_ally_armies;
        continue;
      }

      void** units = *reinterpret_cast<void***>(army_bytes + 0x80u);
      const uint32_t unit_count = *reinterpret_cast<const uint32_t*>(army_bytes + 0x8cu);
      if (!units || unit_count == 0u || unit_count > 64u) {
        ++st.bad_armies;
        continue;
      }

      for (uint32_t u = 0u; u < unit_count; ++u) {
        void* unit = units[u];
        if (!unit) continue;
        ++st.units;
        auto* ai_flag = reinterpret_cast<int32_t*>(static_cast<uint8_t*>(unit) + 0x50u);
        const auto known = std::find(g_ai_toggled_units.begin(), g_ai_toggled_units.end(), unit);
        if (target_on) {
          if (*ai_flag != 0) {
            ++st.already_ai;
            continue;
          }
          if (!is_active(unit) || is_routing(unit)) {
            ++st.inactive;
            continue;
          }
          *ai_flag = 1;
          if (known == g_ai_toggled_units.end()) g_ai_toggled_units.push_back(unit);
        } else {
          // Routing units are returned too, so they are not left with the AI after rallying.
          if (known == g_ai_toggled_units.end() || *ai_flag != 1) continue;
          *ai_flag = 0;
        }
        reset_ai_state(unit);
        ++st.flipped;
        touched_alliance = true;
      }
    }

    if (touched_alliance) {
      if (target_on) {
        if (std::find(g_ai_toggled_gtas.begin(), g_ai_toggled_gtas.end(), gta) ==
            g_ai_toggled_gtas.end()) {
          g_ai_toggled_gtas.push_back(gta);
        }
        static_cast<uint8_t*>(gta)[0x862u] = 1u;  // Trigger immediate replan on next GTA::Update.
      }
      gta_update_units(gta);
    }
  }
  return st;
}

void LogBattleAiControl(const char* result, uint32_t phase, const AiControlStats& st) {
  std::fprintf(stderr,
               "[ironcrown-feral][ai] %s: phase=%u alliances=%u no_gta=%u armies=%u player=%u "
               "ai_ally=%u bad_army=%u units=%u flipped=%u already_ai=%u inactive=%u\n",
               result, phase, st.alliances, st.no_gta, st.armies, st.player_armies,
               st.ai_ally_armies, st.bad_armies, st.units, st.flipped, st.already_ai, st.inactive);
}

void TickBattleAiControlToggle() {
  if (!mfmtw::qol::GetConfig().battle_ai_control) return;
  const bool pressed = ConsumeBattleAiControlToggle();
  if (!pressed && !g_player_ai_control_active) return;

  uint8_t* battle = *GamePtr<uint8_t*>(addr::kBattleStatePtr);
  if (!battle) {
    if (pressed) std::fprintf(stderr, "[ironcrown-feral][ai] Command+U refused: no battle\n");
    return;
  }
  const uint32_t phase = *reinterpret_cast<const uint32_t*>(battle);
  if (phase != 5u) {  // Active battle phase only.
    if (pressed) {
      std::fprintf(stderr, "[ironcrown-feral][ai] Command+U refused: phase=%u, battle not running (%s)\n",
                   phase, phase < 5u ? "press again after deployment" : "battle has ended");
    }
    if (phase < 5u) ResetBattleAiControlState();  // A new battle never inherits AI control.
    return;
  }

  if (!pressed) {
    // Reinforcements deploy, and routed units rally, as player-controlled: hand them over too.
    if (++g_ai_sweep_frames < 60u) return;
    g_ai_sweep_frames = 0;
    const AiControlStats st = ApplyBattleAiControl(battle, true);
    if (st.flipped > 0u) LogBattleAiControl("AI control took over more units", phase, st);
    return;
  }

  const bool target_on = !g_player_ai_control_active;
  if (target_on) {
    g_ai_toggled_units.clear();
    g_ai_toggled_gtas.clear();
  }
  g_ai_sweep_frames = 0;
  const AiControlStats st = ApplyBattleAiControl(battle, target_on);
  if (target_on && st.flipped == 0u) {
    LogBattleAiControl("Command+U refused, no unit to hand over", phase, st);
    return;
  }

  g_player_ai_control_active = target_on;
  if (target_on) {
    if (void* sel_mgr = *GamePtr<void*>(addr::kUiManagerPtr)) {
      GameFn<void (*)(void*, uint32_t)>(addr::kFnSelMgrDeselect)(sel_mgr, 1u);
    }
    // Command is the drag key too, so a drag may be running.
    ClearMultiGhosts(g_active_battle_menu.load(std::memory_order_relaxed));
    ResetBattleDragSession();
  } else {
    g_ai_toggled_units.clear();
    g_ai_toggled_gtas.clear();
  }
  LogBattleAiControl(target_on ? "AI control ON" : "AI control OFF", phase, st);
}

void ForgetSpacePreview64();

void HookedBattleMenuDtor0(void* menu) {
  ForgetSpacePreview64();
  g_active_battle_menu.store(nullptr, std::memory_order_relaxed);
  g_battle_selected_count.store(0, std::memory_order_relaxed);
  g_battle_cursor_on_field.store(false, std::memory_order_relaxed);
  SetBattleHudHidden(false);
  ResetTacticalZoomState();
  ResetBloodPoolsForBattleExit();
  ResetBattleAiControlState();
  ResetBattleDragSession();
  if (g_drag_session.rmb_tuned_menu == menu) g_drag_session.rmb_tuned_menu = nullptr;
  g_orig_battle_menu_dtor0(menu);
}

void HookedBattleMenuDtor1(void* menu) {
  ForgetSpacePreview64();
  g_active_battle_menu.store(nullptr, std::memory_order_relaxed);
  g_battle_selected_count.store(0, std::memory_order_relaxed);
  g_battle_cursor_on_field.store(false, std::memory_order_relaxed);
  SetBattleHudHidden(false);
  ResetTacticalZoomState();
  ResetBloodPoolsForBattleExit();
  ResetBattleAiControlState();
  ResetBattleDragSession();
  if (g_drag_session.rmb_tuned_menu == menu) g_drag_session.rmb_tuned_menu = nullptr;
  g_orig_battle_menu_dtor1(menu);
}

uint8_t HookedBattleMenuOnLeftClick(void* menu) {
  if (g_drag_session.active || g_drag_session.just_finished) {
    g_drag_session.just_finished = false;
    return 0;
  }
  const uint8_t handled = g_orig_on_left_click(menu);
  if (handled == 0 && mfmtw::qol::GetConfig().cmd_drag && menu &&
      *reinterpret_cast<const uint8_t*>(static_cast<const char*>(menu) + 0x354) != 0) {
    void* sel_mgr = *GamePtr<void*>(addr::kUiManagerPtr);
    if (sel_mgr && GameFn<uint32_t (*)(void*)>(addr::kFnSelMgrGetCount)(sel_mgr) > 0) {
      void* special_obj = reinterpret_cast<void*>(GameAddr(addr::kSpecialMode));
      const bool special = GameFn<uint8_t (*)(void*)>(addr::kFnIsSpecialMode)(special_obj) != 0;
      const auto raw = GetRawInputSnapshot();
      void* ks = reinterpret_cast<void*>(GameAddr(addr::kKeyState));
      auto mod_down = GameFn<uint8_t (*)(void*, uint32_t)>(addr::kFnKeyStateIsModDown);
      const bool mod_ctrl = mod_down(ks, 1) != 0;
      const bool mod_shift = raw.shift || mod_down(ks, 2) != 0;
      if (!special && !mod_ctrl && !mod_shift) {
        GameFn<void (*)(void*, uint32_t)>(addr::kFnSelMgrDeselect)(sel_mgr, 1);
        return 1;
      }
    }
  }
  return handled;
}

void HookedBattleMenuUpdateDrag(void* menu) {
  g_active_battle_menu.store(menu, std::memory_order_relaxed);
  g_battle_cursor_on_field.store(
      menu != nullptr && *reinterpret_cast<const uint8_t*>(static_cast<const char*>(menu) + 0x354) != 0,
      std::memory_order_relaxed);
  uint32_t sel_count = 0;
  if (void* sel_mgr = *GamePtr<void*>(addr::kUiManagerPtr)) {
    sel_count = GameFn<uint32_t (*)(void*)>(addr::kFnSelMgrGetCount)(sel_mgr);
  }
  g_battle_selected_count.store(sel_count, std::memory_order_relaxed);
  g_drag_session.just_finished = false;

  const auto& cfg = mfmtw::qol::GetConfig();

  // M2EX min_rightclick_drag (descr_ex.txt, default 25 px; stock 100 px). The battle input
  // handler (0x10050cde4) starts an RMB formation drag when dx^2+dy^2 (pixels) exceeds the
  // float at BATTLE_MENU+0x2A4 *and* the hold time exceeds the u32 ms at +0x2A8; the ctor
  // (0x10050c3c6) stores 10000.0f (=100 px squared) and 250 ms. Applied once per battle menu.
  if (cfg.m2ex_mode && menu && g_drag_session.rmb_tuned_menu != menu) {
    g_drag_session.rmb_tuned_menu = menu;
    auto* dist_sq = reinterpret_cast<float*>(static_cast<char*>(menu) + 0x2A4);
    auto* delay_ms = reinterpret_cast<uint32_t*>(static_cast<char*>(menu) + 0x2A8);
    const float px = M2exRightClickDragPixels();
    const float scale = GetGameWindowBackingScale();
    *dist_sq = mfmtw::qol::ComputeRmbDragThresholdSq(px, scale);
    mfmtw::qol::DiagLog("battle", "rmb drag threshold %.1f px (scale %.2f, %.0f px^2), hold %u ms",
                        px, scale, *dist_sq, *delay_ms);
  }

  if (!cfg.cmd_drag) {
    if (g_drag_session.active) {
      ClearMultiGhosts(menu);
      ResetBattleDragSession();
    }
    g_orig_update_drag(menu);
    return;
  }

  mfmtw::qol::FormationDragMode cocoa_mode = mfmtw::qol::FormationDragMode::None;
  bool release_pending = false;
  bool cancel_pending = false;
  bool shift_down = false;
  float rot_dx = 0.0f;
  ConsumeBattleDragState(&cocoa_mode, &release_pending, &cancel_pending, &shift_down, &rot_dx);

  if (cancel_pending) {
    ClearMultiGhosts(menu);
    ResetBattleDragSession();
    g_orig_update_drag(menu);
    return;
  }

  if (cocoa_mode == mfmtw::qol::FormationDragMode::None && !g_drag_session.active) {
    g_orig_update_drag(menu);
    return;
  }

  // Suppress native LMB selection box while formation drag is active.
  *reinterpret_cast<uint8_t*>(static_cast<char*>(menu) + 0x298) = 0;
  *reinterpret_cast<uint8_t*>(static_cast<char*>(menu) + 0x2A0) = 0;

  const bool first_frame = !g_drag_session.active;
  if (first_frame) {
    auto cards = CollectSelectedUnitCards();
    if (cards.empty() || !InitMultiDragFromCards(menu, cards)) {
      mfmtw::qol::DiagLog("battle", "formation drag cancelled: no movable unit selected");
      ResetBattleDragSession();
      return;
    }
    g_drag_session.active = true;
    g_drag_session.mode = cocoa_mode;
    g_drag_session.cards = std::move(cards);
    for (void* card : g_drag_session.cards) {
      g_drag_session.units.push_back(GameFn<void* (*)(void*)>(addr::kFnResolveUnitHandle)(
          static_cast<char*>(card) + 0x458));
    }
    std::lock_guard<std::mutex> lock(g_drag_pointer_mu);
    g_drag_session.pointer_events_at_start = g_drag_pointer_events;
  }

  const auto raw = GetRawInputSnapshot();
  const bool rotate_mod_held = cfg.drag_rotate_option ? raw.opt : raw.ctrl;
  const bool ground_hit = *reinterpret_cast<const uint8_t*>(static_cast<const char*>(menu) + 0x354) != 0;

  // On release the order goes where the ghost was last drawn, not to a newer pick that was
  // never on screen.
  const bool update_ghost = first_frame || !release_pending;
  const auto prev_spot = g_drag_session.shown_spot;
  const uint16_t prev_angle = g_drag_session.shown_angle;

  if (!update_ghost) {
  } else if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Translate) {
    if (rotate_mod_held) {
      g_drag_session.rot_angle_accum += rot_dx * (0.45f * (65536.0f / 360.0f));
      g_drag_session.current_angle_i16 =
          static_cast<uint16_t>(static_cast<int32_t>(std::lround(g_drag_session.rot_angle_accum)));
      MoveFormationGhost(menu, g_drag_session.last_x, g_drag_session.last_z,
                         g_drag_session.last_area_id);
    } else if (ground_hit) {
      const float cur_x = *reinterpret_cast<const float*>(static_cast<const char*>(menu) + 0x358);
      const float cur_z = *reinterpret_cast<const float*>(static_cast<const char*>(menu) + 0x360);
      const int32_t area_id = *reinterpret_cast<const int32_t*>(static_cast<const char*>(menu) + 0x3E8);
      g_drag_session.last_x = cur_x;
      g_drag_session.last_z = cur_z;
      g_drag_session.last_area_id = area_id;
      MoveFormationGhost(menu, cur_x, cur_z, area_id);
    }
  } else if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Rotate && ground_hit) {
    const float cur_x = *reinterpret_cast<const float*>(static_cast<const char*>(menu) + 0x358);
    const float cur_z = *reinterpret_cast<const float*>(static_cast<const char*>(menu) + 0x360);
    const int32_t area_id = *reinterpret_cast<const int32_t*>(static_cast<const char*>(menu) + 0x3E8);
    const float dx = cur_x - g_drag_session.centroid_x;
    const float dz = cur_z - g_drag_session.centroid_z;
    if (dx * dx + dz * dz > 0.25f) {
      const float ang = std::atan2(dx, dz) * kRadToAngleI16;
      g_drag_session.current_angle_i16 = static_cast<uint16_t>(static_cast<int32_t>(ang));
    }
    // An angle where some unit does not fit is refused: turn as far towards it as possible.
    const uint16_t wanted = g_drag_session.current_angle_i16;
    if (!g_drag_session.blocked || wanted != g_drag_session.tried_angle) {
      g_drag_session.tried_angle = wanted;
      const uint16_t start =
          g_drag_session.shown ? g_drag_session.shown_angle : g_drag_session.saved_angle_i16;
      uint16_t turned = 0;
      const bool fits = mfmtw::qol::FindNearestDragAngle(
          start, wanted,
          [&](uint16_t angle) {
            return UpdateMultiDragGhost(menu, g_drag_session.centroid_x, g_drag_session.centroid_z,
                                        angle, area_id > 0 ? -1 : area_id, true);
          },
          &turned);
      g_drag_session.blocked = !fits || turned != wanted;
      if (fits) {
        g_drag_session.shown = true;
        g_drag_session.shown_angle = turned;
      }
    }
  }

  if (g_drag_session.shown_spot.x != prev_spot.x || g_drag_session.shown_spot.z != prev_spot.z ||
      g_drag_session.shown_angle != prev_angle) {
    ++g_drag_session.ghost_changes;
  }
  if (!release_pending) {
    mfmtw::qol::DragStallSample sample;
    sample.now_ms = RescueNowMs();
    {
      std::lock_guard<std::mutex> lock(g_drag_pointer_mu);
      sample.pointer_x = g_drag_pointer.x;
      sample.pointer_y = g_drag_pointer.y;
    }
    sample.ground_hit = ground_hit;
    sample.accepted = !g_drag_session.blocked;
    sample.position_locked =
        g_drag_session.mode == mfmtw::qol::FormationDragMode::Translate && rotate_mod_held;
    sample.ground_x = *reinterpret_cast<const float*>(static_cast<const char*>(menu) + 0x358);
    sample.ground_z = *reinterpret_cast<const float*>(static_cast<const char*>(menu) + 0x360);
    const auto stall = g_drag_session.stall.Update(sample);
    if (stall != mfmtw::qol::DragStall::None) {
      mfmtw::qol::DiagLog("battle", "formation drag stalled: %s (pointer %d,%d ground %.1f,%.1f)",
                          mfmtw::qol::DragStallName(stall), sample.pointer_x, sample.pointer_y,
                          sample.ground_x, sample.ground_z);
    }
  }

  if (release_pending) {
    // The heading ordered is the one on screen, not a newer one the engine refused.
    if (g_drag_session.shown) g_drag_session.current_angle_i16 = g_drag_session.shown_angle;
    uint32_t pointer_events = 0;
    {
      std::lock_guard<std::mutex> lock(g_drag_pointer_mu);
      pointer_events = g_drag_pointer_events - g_drag_session.pointer_events_at_start;
    }
    mfmtw::qol::DiagLog("battle", "formation drag released: pointer events=%u ghost changes=%u",
                        pointer_events, g_drag_session.ghost_changes);
    // A unit lost or deselected mid-drag leaves a stale card. Order the current cards of the
    // dragged units that are still selected.
    g_drag_session.cards = CollectSelectedUnitCards();
    std::erase_if(g_drag_session.cards, [](void* card) {
      void* unit = GameFn<void* (*)(void*)>(addr::kFnResolveUnitHandle)(
          static_cast<char*>(card) + 0x458);
      return std::find(g_drag_session.units.begin(), g_drag_session.units.end(), unit) ==
             g_drag_session.units.end();
    });
    if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Translate &&
        g_drag_session.shown &&
        // Also when a unit was lost mid-drag: a smaller group would settle around another centre.
        (g_drag_session.current_angle_i16 != g_drag_session.saved_angle_i16 ||
         g_drag_session.cards.size() != g_drag_session.units.size())) {
      CaptureRotatedUnitTargets(menu);
    }
    ClearMultiGhosts(menu);
    CommitBattleFormationOrder(shift_down);
    ResetBattleDragSession();
    g_drag_session.just_finished = true;
  }
}

// ============================================================================
// Run by Default (SelMgr::OrderMoveGround & SelMgr::OrderMoveDrag)
// ============================================================================

void HookedOrderMoveGround(void* sel_mgr, const float* pos_xyz, int32_t area_id, uint8_t run) {
  if (mfmtw::qol::GetConfig().run_by_default) {
    run = ResolveRunByDefaultFlag(sel_mgr);
  }
  g_orig_order_move_ground(sel_mgr, pos_xyz, area_id, run);
}

void HookedOrderMoveDrag(void* sel_mgr, const float* pos1_xyz, const float* pos2_xyz,
                         int32_t area_id_1, int32_t area_id_2, uint8_t run) {
  if (mfmtw::qol::GetConfig().run_by_default) {
    run = ResolveRunByDefaultFlag(sel_mgr);
  }
  g_orig_order_move_drag(sel_mgr, pos1_xyz, pos2_xyz, area_id_1, area_id_2, run);
}

// ============================================================================
// Solid Bright Formation Markers (64-bit ghost caching & unlit/no-Z draw)
// ============================================================================

thread_local bool g_in_space_preview = false;

struct ScopedSpacePreview {
  bool prev;
  ScopedSpacePreview() : prev(g_in_space_preview) { g_in_space_preview = true; }
  ~ScopedSpacePreview() { g_in_space_preview = prev; }
};

constexpr uint32_t kGhostListRoom = 0x500u;
constexpr size_t kGhostStride = 0x2E8u;
constexpr uint32_t kGhostMaxSoldiers = 4096u;
constexpr size_t kGhostMaxCopies = 64u;
constexpr uint64_t kGhostHoldMs = 700u;
constexpr uint32_t kSpacePreviewColour = 0xFFFF1EE6u;

struct GhostCopy64 {
  const void* src = nullptr;
  alignas(16) uint8_t header[kGhostStride]{};
  std::vector<uint8_t> arr1;
  std::vector<uint8_t> arr2;
  std::vector<uint8_t> arr3;
  alignas(16) uint8_t stand_a[0x30]{};
  alignas(16) uint8_t stand_b[0x190]{};
  uint64_t ms = 0;
  bool supplied = false;
  mfmtw::markers::MarkerSource source = mfmtw::markers::MarkerSource::Placing;
};

std::vector<std::unique_ptr<GhostCopy64>> g_ghost_copies;

uint64_t SteadyNowMs() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
             .count());
}

template <typename Fn>
void ForEachGhost64(Fn&& fn) {
  auto* list = reinterpret_cast<const uint8_t*>(GameAddr(addr::kGhostList));
  const uint32_t direct = std::min(*reinterpret_cast<const uint32_t*>(list + 0x2800), kGhostListRoom);
  auto* const* direct_entries = reinterpret_cast<void* const*>(list);
  for (uint32_t i = 0; i < direct; ++i) {
    fn(direct_entries[i], false);
  }
  const uint32_t pools = std::min(*reinterpret_cast<const uint32_t*>(list + 0x2858), 10u);
  auto* const* pool_ptrs = reinterpret_cast<const uint8_t* const*>(list + 0x2808);
  for (uint32_t j = 0; j < pools; ++j) {
    const uint8_t* pool = pool_ptrs[j];
    if (!pool) continue;
    const uint8_t* base = *reinterpret_cast<const uint8_t* const*>(pool + 0x80);
    const uint32_t n = std::min(*reinterpret_cast<const uint32_t*>(pool + 0x88), 1024u);
    for (uint32_t k = 0; k < n && base; ++k) {
      fn(base + k * kGhostStride, true);
    }
  }
}

// ---- Space preview refresh. The engine builds its markers once per key press, so an order given
// while Space stays down would leave the old marker up. Rebuild them whenever an order changes. ----

constexpr size_t kPreviewOffset = 0xAC30u;  // WAYPOINTS_DISPLAY's own markers
constexpr uint32_t kPreviewSlots = 20u;

void* g_waypoints_display = nullptr;
bool g_preview_shown = false;
std::vector<mfmtw::markers::OrderState> g_preview_orders;  // what the markers were built from

// Mirrors the engine's choice in kFnShowWaypoints (and 0x100337fd0) of which units get a marker.
std::vector<mfmtw::markers::OrderState> CollectPreviewOrders64() {
  std::vector<mfmtw::markers::OrderState> orders;
  void* roster = *GamePtr<void*>(addr::kBattleRosterGlobal);
  if (!roster) return orders;
  alignas(16) uint8_t army_ref[0x80] = {};
  GameFn<void (*)(void*, void*)>(addr::kFnFindPlayerArmy)(army_ref, roster);
  if (!GameFn<uint8_t (*)(void*)>(addr::kFnArmyRefValid)(army_ref)) return orders;
  const auto* army = static_cast<const uint8_t*>(
      GameFn<void* (*)(void*)>(addr::kFnArmyRefGet)(army_ref));
  if (!army) return orders;

  const uint32_t count = std::min(*reinterpret_cast<const uint32_t*>(army + 0x8c), 64u);
  auto get_unit = GameFn<uint8_t* (*)(const void*, uint32_t)>(addr::kFnArmyGetUnit);
  for (uint32_t i = 0; i < count; ++i) {
    uint8_t* unit = get_unit(army, i);
    if (!unit) continue;
    const uint8_t* path = *reinterpret_cast<const uint8_t* const*>(unit + 0x458);
    if (!path || !path[0xd54] || !*reinterpret_cast<const uint32_t*>(path + 0xd48)) continue;
    const uint32_t current = *reinterpret_cast<const uint32_t*>(path + 0xd40);
    if (current >= 16u || *reinterpret_cast<const uint32_t*>(path + 0x140 + current * 0xC0u) != 9u) {
      continue;
    }
    // Wiped-out units drop out: the three soldier counts the marker is built from.
    void* const* vtable = *reinterpret_cast<void* const* const*>(unit);
    uint32_t soldiers = 0;
    for (const size_t slot : {0x2e8u, 0x2f0u, 0x2b0u}) {
      soldiers |= reinterpret_cast<uint32_t (*)(void*)>(vtable[slot / 8])(unit);
    }
    if (!soldiers) continue;

    mfmtw::markers::OrderState order;
    order.unit = unit;
    std::memcpy(&order.dest_x, path + 0xd58, 4);
    std::memcpy(&order.dest_z, path + 0xd5c, 4);
    std::memcpy(&order.facing, path + 0xd60, 2);
    std::memcpy(&order.param_64, path + 0xd64, 4);
    std::memcpy(&order.param_68, path + 0xd68, 1);
    std::memcpy(&order.param_6c, path + 0xd6c, 4);
    std::memcpy(&order.param_70, path + 0xd70, 4);
    orders.push_back(order);
  }
  return orders;
}

void DropHeldGhosts64() {
  for (auto& cp : g_ghost_copies) cp->ms = 0;
}

// The battle's display object goes away with the battle, possibly while Space is still down.
void ForgetSpacePreview64() {
  g_preview_shown = false;
  g_waypoints_display = nullptr;
  g_preview_orders.clear();
  DropHeldGhosts64();
}

void HookedShowWaypoints(void* waypoints_display, const void* action) {
  // The engine skips the build if the last release never arrived; a press must always be current.
  if (g_orig_hide_waypoints) g_orig_hide_waypoints(waypoints_display, action);
  g_orig_show_waypoints(waypoints_display, action);
  g_waypoints_display = waypoints_display;
  g_preview_shown = true;
  auto orders = CollectPreviewOrders64();
  if (orders != g_preview_orders) DropHeldGhosts64();
  g_preview_orders = std::move(orders);
}

void HookedHideWaypoints(void* waypoints_display, const void* action) {
  g_preview_shown = false;
  g_orig_hide_waypoints(waypoints_display, action);
}

// Same as letting go of Space and pressing it again, done only when an order has changed.
void RefreshSpacePreview64() {
  if (!g_preview_shown || !g_waypoints_display || !g_orig_show_waypoints || !g_orig_hide_waypoints) return;
  auto orders = CollectPreviewOrders64();
  if (orders == g_preview_orders) return;
  auto* cursor_flag = GamePtr<uint8_t>(addr::kHighlightCursorFlag);
  auto* list_flag = GamePtr<uint8_t>(addr::kGhostList + 0x2866);
  const uint8_t saved_cursor_flag = *cursor_flag;
  const uint8_t saved_list_flag = *list_flag;
  g_orig_hide_waypoints(g_waypoints_display, nullptr);
  g_orig_show_waypoints(g_waypoints_display, nullptr);
  *cursor_flag = saved_cursor_flag;
  *list_flag = saved_list_flag;
  g_preview_orders = std::move(orders);
  DropHeldGhosts64();  // copies of the old markers; the new ones are all in the list already
}

mfmtw::markers::MarkerSource GhostSource64(const void* ghost, bool pooled) {
  using mfmtw::markers::MarkerSource;
  if (pooled) return MarkerSource::Placing;
  const auto at = reinterpret_cast<uintptr_t>(ghost);
  if (g_waypoints_display) {
    const uintptr_t first = reinterpret_cast<uintptr_t>(g_waypoints_display) + kPreviewOffset;
    if (at >= first && at < first + kPreviewSlots * kGhostStride) return MarkerSource::Preview;
  }
  return *reinterpret_cast<const uint64_t*>(at - 8) == GameAddr(addr::kVtClickMarker)
             ? MarkerSource::Feedback
             : MarkerSource::Placing;
}

bool GhostHasSoldiers64(const void* g_ptr) {
  if (!g_ptr) return false;
  const auto* g = static_cast<const uint8_t*>(g_ptr);
  if (*reinterpret_cast<const uint64_t*>(g + 0x10) == 0) return false;
  return *reinterpret_cast<const uint32_t*>(g + 0x278) != 0 ||
         *reinterpret_cast<const uint32_t*>(g + 0x27C) != 0 ||
         *reinterpret_cast<const uint32_t*>(g + 0x280) != 0;
}

void SnapshotGhosts64(uint64_t now) {
  for (auto& cp : g_ghost_copies) {
    cp->supplied = false;
    if (cp->ms && now - cp->ms > kGhostHoldMs) cp->ms = 0;
  }
  ForEachGhost64([&](const void* g_ptr, bool pooled) {
    if (!GhostHasSoldiers64(g_ptr)) return;
    GhostCopy64* slot = nullptr;
    for (auto& cp : g_ghost_copies) {
      if (cp->ms && cp->src == g_ptr) {
        slot = cp.get();
        break;
      }
    }
    if (!slot) {
      for (auto& cp : g_ghost_copies) {
        if (!cp->ms) {
          slot = cp.get();
          break;
        }
      }
    }
    if (!slot) {
      if (g_ghost_copies.size() >= kGhostMaxCopies) return;
      g_ghost_copies.push_back(std::make_unique<GhostCopy64>());
      slot = g_ghost_copies.back().get();
    }

    const auto* g = static_cast<const uint8_t*>(g_ptr);
    const uint32_t c1 = std::min(*reinterpret_cast<const uint32_t*>(g + 0x278), kGhostMaxSoldiers);
    const uint32_t c2 = std::min(*reinterpret_cast<const uint32_t*>(g + 0x27C), kGhostMaxSoldiers);
    uint32_t c3 = std::min(*reinterpret_cast<const uint32_t*>(g + 0x280), kGhostMaxSoldiers);
    const void* a1 = *reinterpret_cast<const void* const*>(g + 0x288);
    const void* a2 = *reinterpret_cast<const void* const*>(g + 0x290);
    const void* a3 = *reinterpret_cast<const void* const*>(g + 0x298);

    const uint8_t* size_obj = nullptr;
    if (c3) {
      const auto* unit_info = *reinterpret_cast<const uint8_t* const*>(g + 0x48);
      if (unit_info) size_obj = *reinterpret_cast<const uint8_t* const*>(unit_info + 0x20);
      if (!size_obj) c3 = 0;
    }

    std::memcpy(slot->header, g, kGhostStride);
    slot->arr1.resize(static_cast<size_t>(c1) * 16u);
    slot->arr2.resize(static_cast<size_t>(c2) * 16u);
    slot->arr3.resize(static_cast<size_t>(c3) * 16u);
    if (c1 && a1) std::memcpy(slot->arr1.data(), a1, slot->arr1.size());
    if (c2 && a2) std::memcpy(slot->arr2.data(), a2, slot->arr2.size());
    if (c3 && a3) std::memcpy(slot->arr3.data(), a3, slot->arr3.size());

    *reinterpret_cast<uint32_t*>(slot->header + 0x278) = a1 ? c1 : 0u;
    *reinterpret_cast<uint32_t*>(slot->header + 0x27C) = a2 ? c2 : 0u;
    *reinterpret_cast<uint32_t*>(slot->header + 0x280) = a3 ? c3 : 0u;
    *reinterpret_cast<void**>(slot->header + 0x288) = c1 && a1 ? slot->arr1.data() : nullptr;
    *reinterpret_cast<void**>(slot->header + 0x290) = c2 && a2 ? slot->arr2.data() : nullptr;
    *reinterpret_cast<void**>(slot->header + 0x298) = c3 && a3 ? slot->arr3.data() : nullptr;

    std::memset(slot->stand_a, 0, sizeof(slot->stand_a));
    std::memset(slot->stand_b, 0, sizeof(slot->stand_b));
    *reinterpret_cast<void**>(slot->stand_a + 0x20) = slot->stand_b;
    if (c3 && size_obj) {
      *reinterpret_cast<uint32_t*>(slot->stand_b + 0x184) =
          *reinterpret_cast<const uint32_t*>(size_obj + 0x184);
      *reinterpret_cast<uint32_t*>(slot->stand_b + 0x188) =
          *reinterpret_cast<const uint32_t*>(size_obj + 0x188);
    }
    *reinterpret_cast<void**>(slot->header + 0x48) = slot->stand_a;

    slot->source = GhostSource64(g_ptr, pooled);
    slot->src = g_ptr;
    slot->ms = now;
    slot->supplied = true;
  });
}

const void* GhostUnit64(const void* ghost) {
  return *reinterpret_cast<const void* const*>(static_cast<const uint8_t*>(ghost) + 0x08);
}

// While Space is down the engine draws from a list we swap in for the call: its own entries minus
// those another marker of the same unit replaces, plus (steady markers on) our held copies.
void HookedDrawDestinationGhosts(void* highlight_display) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!IsSpaceHeld()) {
    DropHeldGhosts64();
    g_orig_draw_dest_ghosts(highlight_display);
    return;
  }

  RefreshSpacePreview64();

  auto* list = reinterpret_cast<uint8_t*>(GameAddr(addr::kGhostList));
  auto** direct_entries = reinterpret_cast<void**>(list);
  auto* count_ptr = reinterpret_cast<uint32_t*>(list + 0x2800);
  const uint32_t orig_count = *count_ptr;
  if (orig_count > kGhostListRoom) {
    g_orig_draw_dest_ghosts(highlight_display);
    return;
  }

  if (cfg.clear_formation_markers) {
    SnapshotGhosts64(SteadyNowMs());
  } else {
    DropHeldGhosts64();
  }

  // Engine entries first (direct ones before pooled ones), then held copies.
  std::vector<mfmtw::markers::Marker> markers;
  std::vector<const void*> listed;
  ForEachGhost64([&](const void* g_ptr, bool pooled) {
    listed.push_back(g_ptr);
    mfmtw::markers::Marker m;
    m.registered = true;
    m.live = GhostHasSoldiers64(g_ptr);
    if (g_ptr) {
      m.unit = GhostUnit64(g_ptr);
      m.source = GhostSource64(g_ptr, pooled);
    }
    markers.push_back(m);
  });
  const size_t held_first = markers.size();
  std::vector<GhostCopy64*> held;
  for (auto& cp : g_ghost_copies) {
    if (!cp->ms || cp->supplied) continue;
    mfmtw::markers::Marker m;
    m.unit = GhostUnit64(cp->header);
    m.source = cp->source;
    m.registered = std::find(listed.begin(), listed.end(), cp->src) != listed.end();
    markers.push_back(m);
    held.push_back(cp.get());
  }
  const std::vector<bool> draw = mfmtw::markers::SelectMarkers(markers);

  std::vector<void*> entries;
  for (uint32_t i = 0; i < orig_count; ++i) {
    // An entry without soldiers draws nothing; leave it where the engine put it.
    if (!markers[i].live || draw[i]) entries.push_back(direct_entries[i]);
  }
  for (size_t i = 0; i < held.size() && entries.size() < kGhostListRoom; ++i) {
    if (draw[held_first + i]) entries.push_back(held[i]->header);
  }

  const size_t touched = std::max<size_t>(orig_count, entries.size());
  const std::vector<void*> saved(direct_entries, direct_entries + touched);
  std::copy(entries.begin(), entries.end(), direct_entries);
  *count_ptr = static_cast<uint32_t>(entries.size());

  if (cfg.clear_formation_markers) {
    ScopedSpacePreview scope;
    g_orig_draw_dest_ghosts(highlight_display);
  } else {
    g_orig_draw_dest_ghosts(highlight_display);
  }

  *count_ptr = orig_count;
  std::copy(saved.begin(), saved.end(), direct_entries);
}

uint32_t HookedEmitMarkerQuad(void* highlight_display, void* vb_lock, uint32_t vert_idx,
                              uint32_t* colour, const float* pos_xyz, uint16_t heading,
                              float size, uint8_t on_terrain, int32_t flag) {
  if (!g_in_space_preview || !colour) {
    return g_orig_emit_marker_quad(highlight_display, vb_lock, vert_idx, colour, pos_xyz, heading,
                                   size, on_terrain, flag);
  }
  const uint32_t orig_colour = *colour;
  *colour = kSpacePreviewColour;
  const uint32_t res = g_orig_emit_marker_quad(
      highlight_display, vb_lock, vert_idx, colour, pos_xyz, heading, size * 1.40f, on_terrain, flag);
  *colour = orig_colour;
  return res;
}

void HookedSetRenderStateFlags(uint32_t* flags) {
  if (g_in_space_preview && flags) {
    const uintptr_t ret = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    if (ret >= GameAddr(addr::kFnDrawDestinationGhosts) &&
        ret < GameAddr(addr::kFnDrawDestinationGhostsEnd)) {
      const uint32_t orig_flags = *flags;
      *flags = orig_flags & ~(0x08u | 0x100u);
      g_orig_set_render_state_flags(flags);
      *flags = orig_flags;
      return;
    }
  }
  g_orig_set_render_state_flags(flags);
}

// ============================================================================
// Doze KeyboardState + AsyncKeyState + Core::Input::WndProc Hooks
// ============================================================================

uint8_t MapWasdVirtualKey(uint64_t vk, bool strat_cam, bool battle_cam, bool fps_keyset,
                          const mfmtw::qol::Config& cfg) {
  if (fps_keyset || (!strat_cam && !battle_cam)) return 0;
  if (battle_cam && (cfg.m2ex_mode || cfg.wasd)) {
    if (vk == kVkQ) return kVkNumpad1;
    if (vk == kVkE) return kVkNumpad3;
  }
  if (cfg.wasd) {
    switch (vk) {
      case kVkW: return kVkUp;
      case kVkS: return kVkDown;
      case kVkA: return kVkLeft;
      case kVkD: return kVkRight;
      default: break;
    }
  }
  return 0;
}

// ---- Click rescue: see mfmtw::qol::ClickRescue. ----
std::mutex g_rescue_mu;
mfmtw::qol::ClickRescue g_rescue;
mfmtw::qol::PauseKeyRescue g_pause_rescue;
std::atomic<void*> g_last_wndproc_hwnd{nullptr};
std::atomic<int> g_rescue_depth{0};
std::atomic<uint32_t> g_rescue_logged{0};

uint64_t RescueNowMs() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool GetGameClientSize(void* hwnd, int32_t* out_w, int32_t* out_h) {
  int32_t rect[4] = {};  // Win32 RECT: left, top, right, bottom
  if (!GameFn<int32_t (*)(void*, int32_t*)>(addr::kFnDozeGetClientRect)(hwnd, rect)) return false;
  if (rect[2] < 1 || rect[2] > 32767 || rect[3] < 1 || rect[3] > 32767) return false;
  *out_w = rect[2];
  *out_h = rect[3];
  return true;
}

int64_t ClientPosLParam(const mfmtw::qol::ClickEdge& e, int32_t client_w, int32_t client_h,
                        int32_t* out_x, int32_t* out_y) {
  *out_x = mfmtw::qol::ClientPixel(e.x, e.view_w, client_w);
  *out_y = mfmtw::qol::ClientPixel(e.y, e.view_h, client_h);
  return static_cast<int64_t>((static_cast<uint32_t>(*out_y & 0xffff) << 16) |
                              static_cast<uint32_t>(*out_x & 0xffff));
}

void DeliverRescued(void* hwnd, const std::vector<mfmtw::qol::ClickEdge>& edges,
                    const char* why) {
  if (!hwnd || !g_orig_wndproc) return;
  int32_t client_w = 0;
  int32_t client_h = 0;
  if (!GetGameClientSize(hwnd, &client_w, &client_h)) return;
  for (const auto& e : edges) {
    const bool is_right = (e.button == mfmtw::qol::ClickButton::Right);
    uint32_t msg = 0;
    const char* label = "";
    if (is_right) {
      if (e.down) {
        msg = e.double_click ? kWmRButtonDblClk : kWmRButtonDown;
        label = e.double_click ? "rdblclk" : "rdown";
      } else {
        msg = kWmRButtonUp;
        label = "rup";
      }
    } else {
      if (e.down) {
        msg = e.double_click ? kWmLButtonDblClk : kWmLButtonDown;
        label = e.double_click ? "dblclk" : "down";
      } else {
        msg = kWmLButtonUp;
        label = "up";
      }
    }
    int32_t x = 0;
    int32_t y = 0;
    const int64_t lp = ClientPosLParam(e, client_w, client_h, &x, &y);
    const uint32_t n = g_rescue_logged.fetch_add(1);
    if (n < 200) {
      std::fprintf(stderr,
                   "[ironcrown-feral][click] rescued %s at %d,%d (%s, %llums late, "
                   "view=%dx%d client=%dx%d)\n",
                   label, x, y, why,
                   static_cast<unsigned long long>(RescueNowMs() - e.t_ms),
                   e.view_w, e.view_h, client_w, client_h);
    }
    const bool prev_walk_mod = g_rescued_walk_mod;
    g_rescued_walk_mod = is_right && (e.mk & kMkControl) != 0u;
    g_rescue_depth.fetch_add(1);
    // The game acts on the widget under its last mouse move, so move there before pressing.
    if (e.down) g_orig_wndproc(hwnd, kWmMouseMove, e.mk & ~(kMkLButton | kMkRButton), lp);
    g_orig_wndproc(hwnd, msg, e.mk, lp);
    g_rescue_depth.fetch_sub(1);
    g_rescued_walk_mod = prev_walk_mod;
  }
}

// Moves the game's cursor to the pointer of a formation drag, so the ground pick follows it even
// though the game never saw the button go down, and during input blackouts.
void TickFormationDragPointer() {
  void* hwnd = g_last_wndproc_hwnd.load();
  if (!hwnd || !g_orig_wndproc || g_rescue_depth.load() != 0) return;
  mfmtw::qol::ClickEdge p;
  {
    std::lock_guard<std::mutex> lock(g_drag_pointer_mu);
    if (!g_drag_pointer_pending) return;
    g_drag_pointer_pending = false;
    p = g_drag_pointer;
  }
  int32_t client_w = 0;
  int32_t client_h = 0;
  if (!GetGameClientSize(hwnd, &client_w, &client_h)) return;
  int32_t x = 0;
  int32_t y = 0;
  const int64_t lp = ClientPosLParam(p, client_w, client_h, &x, &y);
  g_rescue_depth.fetch_add(1);
  g_orig_wndproc(hwnd, kWmMouseMove, p.mk, lp);
  g_rescue_depth.fetch_sub(1);
}

void TickClickRescue() {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode && !cfg.diagnostic_log) return;
  void* hwnd = g_last_wndproc_hwnd.load();
  if (!hwnd || !g_orig_wndproc || g_rescue_depth.load() != 0) return;

  const uint64_t now = RescueNowMs();
  std::vector<mfmtw::qol::ClickEdge> due;
  mfmtw::qol::ClickEdge hover;
  bool hover_ready = false;
  uint64_t pause_late_ms = 0;
  bool pause_due = false;
  {
    std::lock_guard<std::mutex> lock(g_rescue_mu);
    pause_due = g_pause_rescue.Tick(now, &pause_late_ms);
    g_rescue.Tick(now, &due);
    hover_ready = due.empty() && g_rescue.TakeHover(now, &hover);
  }

  if (pause_due) {
    g_rescue_depth.fetch_add(1);
    g_orig_wndproc(hwnd, kWmKeyDown, kVkP, 1);
    g_orig_wndproc(hwnd, kWmKeyUp, kVkP, 0xc0000001LL);
    g_rescue_depth.fetch_sub(1);
    std::fprintf(stderr,
                 "[ironcrown-feral][click] rescued P key (missing at core input, %llums late)\n",
                 static_cast<unsigned long long>(pause_late_ms));
  }
  if (!due.empty()) DeliverRescued(hwnd, due, "missing at core input");
  if (hover_ready) {
    int32_t client_w = 0;
    int32_t client_h = 0;
    if (!GetGameClientSize(hwnd, &client_w, &client_h)) return;
    int32_t x = 0;
    int32_t y = 0;
    const int64_t lp = ClientPosLParam(hover, client_w, client_h, &x, &y);
    g_rescue_depth.fetch_add(1);
    g_orig_wndproc(hwnd, kWmMouseMove, hover.mk, lp);
    g_rescue_depth.fetch_sub(1);
    static uint64_t last_log_ms = 0;
    if (now >= last_log_ms + 1000) {
      last_log_ms = now;
      mfmtw::qol::DiagLog("click", "restored hover at %d,%d view=%dx%d client=%dx%d", x, y,
                          hover.view_w, hover.view_h, client_w, client_h);
    }
  }
}

// ---- Universal keyboard rescue: mirrors ClickRescue for dropped keys (Esc, Space, Shift, etc.). ----
struct PendingKeyEdge {
  uint16_t vk = 0;
  int64_t lparam = 0;
  bool down = false;
  bool active = false;
  uint64_t t_ms = 0;
  uint32_t ticks = 0;
};

struct SuppressedKeyEdge {
  uint16_t vk = 0;
  bool down = false;
  uint64_t until_ms = 0;
};

constexpr size_t kKeyRescueCap = 64;
constexpr size_t kKeySuppressCap = 32;
constexpr uint64_t kKeyRescueDelayMs = 90;
constexpr uint32_t kKeyRescueMinTicks = 2;
constexpr uint64_t kKeyRescueMaxAgeMs = 1000;
constexpr uint64_t kKeyRescueSuppressMs = 600;

std::mutex g_key_rescue_mu;
PendingKeyEdge g_key_rescue[kKeyRescueCap]{};
SuppressedKeyEdge g_key_suppress[kKeySuppressCap]{};

// Returns true if this native key event is a late duplicate of an edge we already rescued.
bool ConsumeKeyRescueEdge(uint16_t vk, bool down, uint64_t now_ms) {
  std::lock_guard<std::mutex> lock(g_key_rescue_mu);
  for (auto& e : g_key_rescue) {
    if (e.active && e.vk == vk && e.down == down) {
      e.active = false;
      return false;
    }
  }
  for (auto& s : g_key_suppress) {
    if (s.until_ms != 0 && now_ms <= s.until_ms && s.vk == vk && s.down == down) {
      s.until_ms = 0;
      return true;
    }
  }
  return false;
}

void RecordSuppressedKeyEdgeLocked(uint16_t vk, bool down, uint64_t now_ms) {
  size_t slot = 0;
  for (size_t i = 0; i < kKeySuppressCap; ++i) {
    if (g_key_suppress[i].until_ms == 0 || now_ms > g_key_suppress[i].until_ms) {
      slot = i;
      break;
    }
  }
  g_key_suppress[slot] = SuppressedKeyEdge{vk, down, now_ms + kKeyRescueSuppressMs};
}

int64_t HookedCoreInputWndProc(void* hWnd, uint32_t msg, uint64_t wParam, int64_t lParam);

void TickKeyRescue() {
  void* hwnd = g_last_wndproc_hwnd.load();
  if (!hwnd || !g_orig_wndproc || g_rescue_depth.load() > 0) return;
  PendingKeyEdge due[16]{};
  size_t due_count = 0;
  const uint64_t now = RescueNowMs();
  {
    std::lock_guard<std::mutex> lock(g_key_rescue_mu);
    for (auto& e : g_key_rescue) {
      if (!e.active) continue;
      ++e.ticks;
      const uint64_t age = (now >= e.t_ms) ? (now - e.t_ms) : 0;
      if (age > kKeyRescueMaxAgeMs) {
        e.active = false;
      } else if (e.ticks >= kKeyRescueMinTicks && age >= kKeyRescueDelayMs && due_count < 16) {
        due[due_count++] = e;
        e.active = false;
        RecordSuppressedKeyEdgeLocked(e.vk, e.down, now);
      }
    }
  }
  if (due_count > 0) {
    g_rescue_depth.fetch_add(1);
    for (size_t i = 0; i < due_count; ++i) {
      const uint32_t msg = due[i].down ? kWmKeyDown : kWmKeyUp;
      HookedCoreInputWndProc(hwnd, msg, static_cast<uint64_t>(due[i].vk), due[i].lparam);
    }
    g_rescue_depth.fetch_sub(1);
  }
}

uint32_t HookedDozeGetKeyboardState(uint8_t* ks) {
  TouchWatchdogHeartbeat();
  TickSoundWatch();
  TickClickRescue();
  TickFormationDragPointer();
  TickKeyRescue();
  const uint32_t res = g_orig_get_keyboard_state(ks);
  RefreshCameraAndCutsceneFlags();
  TickFrameLimiter();
  TickFpsOverlay();
  TickTdebug();
  if (!ks) return res;

  const auto& cfg = mfmtw::qol::GetConfig();
  // The only place the AI-control toggle may run: once per frame on WinMain, before the engine
  // handles input. It changes live unit state, so never call it from Cocoa or inside engine hooks.
  TickBattleAiControlToggle();
  const auto raw = GetRawInputSnapshot();

  // Keep held Shift / Space live in Doze keyboard state even if CoreInput stalls.
  if (raw.shift) {
    ks[kVkShift] |= 0x80u;
    ks[kVkLShift] |= 0x80u;
  }
  if (raw.space) {
    ks[kVkSpace] |= 0x80u;
  }

  UpdatePolledSpaceState((ks[kVkSpace] & 0x80u) != 0);

  // Bypass Feral's RemapCommandToControl=1 when Cmd-Drag is enabled so physical modifiers
  // do not fire unintended Control actions (or walk orders).
  if (cfg.cmd_drag) {
    const bool act_as_ctrl = raw.ctrl;
    const bool act_as_alt = raw.opt;
    ks[kVkLControl] = act_as_ctrl ? 0x80u : 0x00u;
    ks[kVkRControl] = 0x00u;
    ks[kVkControl] = act_as_ctrl ? 0x80u : 0x00u;
    ks[kVkLMenu] = act_as_alt ? 0x80u : 0x00u;
    ks[kVkRMenu] = 0x00u;
    ks[kVkMenu] = act_as_alt ? 0x80u : 0x00u;
  }

  const bool text_active = IsTextInputActive();
  const bool strat_cam = IsStratCameraActive();
  const bool battle_cam = IsBattleCameraActive() && !strat_cam;

  if (cfg.campaign_rotate_camera && strat_cam && !text_active) {
    ks[kVkQ] = 0;
    ks[kVkE] = 0;
    ks[kVkHome] = 0;
  }

  // Free look owns the middle button; the stock drag camera must not see it as well.
  if (cfg.free_look && IsFreeLookHeld()) ks[kVkMButton] = 0;

  if (text_active || raw.cmd || raw.ctrl || raw.opt) return res;
  // In FPS keyset (keyset = 1), W/A/S/D already pan natively in both campaign and battle while
  // arrow keys may be unbound; avoid remapping or suppressing them when keyset == 1 is active.
  if (IsBattleFpsKeysetActive() || (!strat_cam && !battle_cam)) return res;

  auto remap = [&](uint8_t src, uint8_t dst) {
    if (ks[src] & 0x80u) {
      ks[dst] |= 0x80u;
      ks[src] = 0;
    }
  };

  if (battle_cam && (cfg.m2ex_mode || cfg.wasd)) {
    remap(kVkQ, kVkNumpad1);
    remap(kVkE, kVkNumpad3);
  }
  if (cfg.wasd) {
    remap(kVkW, kVkUp);
    remap(kVkS, kVkDown);
    remap(kVkA, kVkLeft);
    remap(kVkD, kVkRight);
  }
  return res;
}

uint16_t HookedDozeGetAsyncKeyState(int32_t vKey) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (cfg.cmd_drag) {
    const auto raw = GetRawInputSnapshot();
    const bool act_as_ctrl = raw.ctrl;
    const bool act_as_alt = raw.opt;
    if (vKey == kVkLControl || vKey == kVkControl) {
      return act_as_ctrl ? 0x8000u : 0x0000u;
    }
    if (vKey == kVkRControl) {
      return 0x0000u;
    }
    if (vKey == kVkLMenu || vKey == kVkMenu) {
      return act_as_alt ? 0x8000u : 0x0000u;
    }
    if (vKey == kVkRMenu) {
      return 0x0000u;
    }
  }
  return g_orig_get_async_key_state(vKey);
}

uint8_t HookedKeyStateIsModDown(void* ks, uint32_t mod) {
  if (!ks || *reinterpret_cast<const uint8_t*>(static_cast<const char*>(ks) + 0x2c) == 0 ||
      mod > 4u) {
    return 0;
  }
  const auto* vk = GamePtr<const uint8_t>(addr::kMtwVkKeyState);
  auto down = [vk](uint8_t k) { return (vk[k] & 0x80u) != 0; };
  const bool shift = down(kVkLShift) || down(kVkRShift);
  const bool alt = down(kVkLMenu) || down(kVkRMenu);
  bool ctrl = down(kVkLControl) || down(kVkRControl);
  const auto& cfg = mfmtw::qol::GetConfig();
  if (cfg.cmd_drag && !cfg.drag_rotate_option) {
    const auto raw = GetRawInputSnapshot();
    const uintptr_t ret = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    const bool in_battle_rmb = (ret >= GameAddr(addr::kFnBattleMenuOnRightClick) &&
                                ret < GameAddr(addr::kFnBattleMenuOnRightClickEnd));
    if (raw.opt && !in_battle_rmb) {
      ctrl = true;
    }
  }
  switch (mod) {
    case 0: return (!ctrl && !shift && !alt) ? 1u : 0u;
    case 1: return ctrl ? 1u : 0u;
    case 2: return shift ? 1u : 0u;
    case 3: return alt ? 1u : 0u;
    default: return 1u;
  }
}

int64_t HookedCoreInputWndProc(void* hWnd, uint32_t msg, uint64_t wParam, int64_t lParam) {
  const auto& cfg = mfmtw::qol::GetConfig();
  const bool text_active = IsTextInputActive();
  const auto raw = GetRawInputSnapshot();

  // Cocoa owns and consumes the complete Cmd/rotate drag gesture. The
  // previous frame's battle-menu state cannot identify a queued click.
  if (hWnd) g_last_wndproc_hwnd.store(hWnd);
  if (g_rescue_depth.load() == 0) {
    if (msg == kWmKeyDown || msg == kWmSysKeyDown) {
      if (ConsumeKeyRescueEdge(static_cast<uint16_t>(wParam & 0xFFFFu), true, RescueNowMs())) {
        return 0;
      }
    } else if (msg == kWmKeyUp || msg == kWmSysKeyUp) {
      if (ConsumeKeyRescueEdge(static_cast<uint16_t>(wParam & 0xFFFFu), false, RescueNowMs())) {
        return 0;
      }
    }
    if (msg == kWmKeyDown && wParam == kVkP) {
      bool pass = true;
      {
        std::lock_guard<std::mutex> lock(g_rescue_mu);
        pass = g_pause_rescue.OnCoreKeyDown(RescueNowMs());
      }
      if (!pass) {
        mfmtw::qol::DiagLog("click", "dropped late duplicate of rescued P key");
        return 0;
      }
    } else if (msg == kWmMouseMove && cfg.m2ex_mode) {
      std::lock_guard<std::mutex> lock(g_rescue_mu);
      g_rescue.ClearHover();
    }
  }
  if ((cfg.m2ex_mode || cfg.diagnostic_log) &&
      (msg == kWmLButtonDown || msg == kWmLButtonUp || msg == kWmLButtonDblClk ||
       msg == kWmRButtonDown || msg == kWmRButtonUp || msg == kWmRButtonDblClk)) {
    mfmtw::qol::DiagLog("click", "core msg=0x%x pos=%d,%d buttons=0x%x", msg,
        static_cast<int16_t>(lParam), static_cast<int16_t>(lParam >> 16),
        static_cast<unsigned>(wParam));
    if (g_rescue_depth.load() == 0) {
      const bool is_right =
          (msg == kWmRButtonDown || msg == kWmRButtonUp || msg == kWmRButtonDblClk);
      const bool is_down = (msg != kWmLButtonUp && msg != kWmRButtonUp);
      std::vector<mfmtw::qol::ClickEdge> first;
      bool pass = true;
      {
        std::lock_guard<std::mutex> lock(g_rescue_mu);
        pass = g_rescue.OnCoreMessage(
            is_right ? mfmtw::qol::ClickButton::Right : mfmtw::qol::ClickButton::Left,
            is_down, RescueNowMs(), &first);
      }
      if (!first.empty()) DeliverRescued(hWnd, first, "missing before this edge");
      if (!pass) {
        mfmtw::qol::DiagLog("click", "dropped late duplicate of rescued msg=0x%x", msg);
        return 0;
      }
    }
  }

  if (cfg.free_look && msg == kWmMButtonDown && IsFreeLookHeld()) return 0;

  if (cfg.campaign_rotate_camera && IsStratCameraActive() && !text_active) {
    if (msg == kWmMButtonDown || msg == kWmMButtonUp) return 0;
    if (msg == kWmKeyDown || msg == kWmKeyUp || msg == kWmSysKeyDown || msg == kWmSysKeyUp) {
      if (wParam == kVkQ || wParam == kVkE || wParam == kVkHome) return 0;
    }
    if (msg == kWmChar || msg == kWmSysChar) {
      if (wParam == 'q' || wParam == 'Q' || wParam == 'e' || wParam == 'E') return 0;
    }
  }

  // Always release any key previously translated on KEYDOWN even if text/camera/mod state changed.
  static uint8_t g_remapped_keydown_target[256]{};
  const bool is_keyup = (msg == kWmKeyUp || msg == kWmSysKeyUp);
  const bool is_keydown = (msg == kWmKeyDown || msg == kWmSysKeyDown);
  if (is_keyup && wParam < 256) {
    if (const uint8_t prev_dst = g_remapped_keydown_target[wParam]) {
      g_remapped_keydown_target[wParam] = 0;
      return g_orig_wndproc(hWnd, msg, prev_dst, lParam & ~0x01FF0000LL);
    }
  }

  if (!text_active && !raw.cmd && !raw.ctrl && !raw.opt) {
    const bool strat_cam = IsStratCameraActive();
    const bool battle_cam = IsBattleCameraActive() && !strat_cam;
    const bool fps = IsBattleFpsKeysetActive();
    if (cfg.m2ex_mode && cfg.battle_speed_12x && battle_cam && !strat_cam) {
      if (is_keydown) {
        if (wParam == kVkOem4) {
          TriggerBattleSpeedStep(false, raw.shift);
          return 0;
        }
        if (wParam == kVkOem6) {
          TriggerBattleSpeedStep(true, raw.shift);
          return 0;
        }
      }
      if ((msg == kWmChar || msg == kWmSysChar) && (wParam == '[' || wParam == ']')) {
        return 0;
      }
    }
    if (is_keydown && wParam < 256) {
      if (const uint8_t dst = MapWasdVirtualKey(wParam, strat_cam, battle_cam, fps, cfg)) {
        g_remapped_keydown_target[wParam] = dst;
        // Clear Windows scancode bits (16..24) so 0x10183b110 preserves our translated wParam.
        return g_orig_wndproc(hWnd, msg, dst, lParam & ~0x01FF0000LL);
      }
    }
    if (!fps && (strat_cam || battle_cam) && (msg == kWmChar || msg == kWmSysChar)) {
      if (battle_cam && (cfg.m2ex_mode || cfg.wasd) &&
          (wParam == 'q' || wParam == 'Q' || wParam == 'e' || wParam == 'E')) {
        return 0;
      }
      if (cfg.wasd && (wParam == 'w' || wParam == 'W' || wParam == 'a' || wParam == 'A' ||
                       wParam == 's' || wParam == 'S' || wParam == 'd' || wParam == 'D')) {
        return 0;
      }
    }
  }

  (void)kVkLButton;
  (void)kVkRButton;
  (void)kVkShift;
  (void)kVkLShift;
  (void)kVkRShift;
  return g_orig_wndproc(hWnd, msg, wParam, lParam);
}

// ============================================================================
// Windowed-Mode Mouse Confinement Unlock Hooks
// ============================================================================

void HookedApplyMouseAssociated(void* mouse_mgr) {
  if (mouse_mgr) {
    *reinterpret_cast<uint8_t*>(mouse_mgr) = 1u;
  }
  g_orig_apply_mouse_associated(mouse_mgr);
}

void HookedWarpCursor(void* mouse_mgr, const void* pt) {
  // Never pull the pointer back inside in windowed mode or while the Escape menu is open.
  if (mfmtw::qol::GetConfig().windowed || IsEscapeMenuOpen()) return;
  g_orig_warp_cursor(mouse_mgr, pt);
}

// (window, wanted point, allowed point, move the pointer too): returns whether it was held back.
uint32_t (*g_orig_constrain_cursor)(void*, const float*, float*, uint32_t) = nullptr;
uint32_t HookedConstrainCursor(void* window, const float* wanted, float* allowed, uint32_t warp) {
  if (!IsEscapeMenuOpen()) return g_orig_constrain_cursor(window, wanted, allowed, warp);
  allowed[0] = wanted[0];
  allowed[1] = wanted[1];
  return 0u;
}

using UiMgrDispatchMouseFn = void (*)(void* ui_mgr, void* ev);
UiMgrDispatchMouseFn g_orig_ui_mgr_dispatch_mouse = nullptr;

// Record the widget accepting a click without retaining a potentially
// destroyed widget after the call. The native dispatcher tests only AL.
uint8_t TraceWidgetClick(void* widget, int32_t* kind, const int32_t* pos, uint32_t mods) {
  using Handler = uint8_t (*)(void*, int32_t*, const int32_t*, uint32_t);
  const auto vt = *static_cast<uintptr_t**>(widget);
  const auto handler = reinterpret_cast<Handler>(vt[0x1b8 / 8]);
  const int32_t before = *kind;
  const uintptr_t id = reinterpret_cast<uintptr_t>(vt) - MainSlide();
  const uint8_t result = handler(widget, kind, pos, mods);
  if (before >= 1 && before <= 3 && (result & 1u)) {
    mfmtw::qol::DiagLog("click", "accepted type=%d widget_vt=0x%llx", before,
                        static_cast<unsigned long long>(id));
  }
  return result;
}

void HookedUiMgrDispatchMouseEvent(void* ui_mgr, void* ev) {
  const auto* event = static_cast<const uint8_t*>(ev);
  if (ui_mgr && event && *reinterpret_cast<const int32_t*>(event) == 1) {
    auto* u = static_cast<uint8_t*>(ui_mgr);
    auto& prio = *reinterpret_cast<int32_t*>(u + 0x84);
    auto& modal = *reinterpret_cast<void**>(u + 0x88);
    const auto* widgets = *reinterpret_cast<void* const* const*>(u + 0x30);
    const uint16_t count = *reinterpret_cast<const uint16_t*>(u + 0x3a);
    const bool readable = count == 0 || (widgets && count <= 4096u);
    const bool down = (event[4] & 1u) != 0;
    // An unavailable list is not evidence of a dead dialog. Keep live
    // dialogs regardless of widget type (+8 is not a visibility flag).
    if (down && prio > -1000 && readable &&
        (!modal || !count || std::find(widgets, widgets + count, modal) == widgets + count)) {
      mfmtw::qol::DiagLog("input", "cleared unregistered modal prio=%d", prio);
      prio = -1000;
      modal = nullptr;
    }
    if (mfmtw::qol::GetConfig().diagnostic_log) {
      const auto* xy = reinterpret_cast<const int16_t*>(event + 8);
      uintptr_t vt = 0;
      if (modal && readable && count && std::find(widgets, widgets + count, modal) != widgets + count)
        vt = *static_cast<const uintptr_t*>(modal) - MainSlide();
      mfmtw::qol::DiagLog("click",
          "ui %s raw=%d,%d scaled=%d,%d flags=%x state=%d prio=%d modal_vt=0x%llx capture=%p count=%u",
          down ? "down" : "up", xy[0], xy[1], xy[2], xy[3], event[4],
          *reinterpret_cast<const int32_t*>(u + 0x74), prio, static_cast<unsigned long long>(vt),
          *reinterpret_cast<void* const*>(u + 0x90), count);
    }
  }
  g_orig_ui_mgr_dispatch_mouse(ui_mgr, ev);
}

// Extra -> Redraw grouped formations. With grouped units selected, the stock game answers a right-drag
// by moving the groups as they stand. Both checks for a grouped selection (order and preview) are made to
// take the path of ungrouped units, so the drag draws a new line and the grouping stays. Both or
// neither: a preview that disagrees with the order is worse than the stock behaviour.
bool InstallGroupDragPatches() {
  static constexpr uint8_t kPreviewTest[5] = {0x41, 0x83, 0x7e, 0x3c, 0x01};
  static constexpr uint8_t kOrderBranch[6] = {0x0f, 0x85, 0xe9, 0x00, 0x00, 0x00};
  static constexpr uint8_t kOrderJump[6] = {0xe9, 0xea, 0x00, 0x00, 0x00, 0x90};
  uint8_t preview_stub[27] = {
      0x49, 0xbb, 0, 0, 0, 0, 0, 0, 0, 0,  // movabs $ret_preview, %r11
      0x4c, 0x39, 0x5d, 0x08,              // cmp %r11, 8(%rbp)
      0x74, 0x06,                          // je  1f
      0x41, 0x83, 0x7e, 0x3c, 0x01,        // cmpl $1, 0x3c(%r14)  (the original test)
      0xc3,                                // ret
      0x48, 0x83, 0xfc, 0x00,              // 1: cmp $0, %rsp      (never equal)
      0xc3};                               // ret
  const uint64_t ret_preview = GameAddr(addr::kRetGroupDragPreview);
  std::memcpy(preview_stub + 2, &ret_preview, sizeof(ret_preview));

  auto patch_order = [&] {
    return PatchBytes(addr::kInsnGroupDragOrderBranch, kOrderBranch, kOrderJump,
                      sizeof(kOrderBranch), "BattleGroupDrag_order");
  };
  auto patch_preview = [&] {
    return InstallCallPatch(addr::kInsnGroupDragPreviewTest, sizeof(kPreviewTest), kPreviewTest,
                            preview_stub, sizeof(preview_stub), "BattleGroupDrag_preview");
  };

  {
    ScopedPatchVerifyOnly verify_only;
    if (!patch_preview() || !patch_order()) return false;
  }
  if (!patch_order()) return false;
  if (patch_preview()) return true;
  if (!WriteMemory(GameAddr(addr::kInsnGroupDragOrderBranch), kOrderBranch, sizeof(kOrderBranch),
                   true)) {
    mfmtw::qol::DiagLog("battle", "could not roll back grouped drag order patch");
  }
  return false;
}

}  // namespace

float M2exRightClickDragPixels() {
  // feralex_config clamps min_rightclick_drag to [0, 200]; keep a sane floor so a 0 in
  // descr_ex.txt cannot make every right click a drag.
  const float px = mfmtw::qol::GetM2exConfig().min_rightclick_drag;
  if (!(px >= 1.0f)) return 1.0f;
  return std::min(px, 200.0f);
}

void NoteCocoaClickEdge(const mfmtw::qol::ClickEdge& edge) {
  std::lock_guard<std::mutex> lock(g_rescue_mu);
  g_rescue.NoteCocoa(edge);
}

void NoteCocoaHover(const mfmtw::qol::ClickEdge* edge) {
  std::lock_guard<std::mutex> lock(g_rescue_mu);
  if (edge) {
    g_rescue.NoteHover(*edge);
  } else {
    g_rescue.ClearHover();
  }
}

void NoteCocoaFormationDragPointer(const mfmtw::qol::ClickEdge& edge) {
  {
    std::lock_guard<std::mutex> lock(g_drag_pointer_mu);
    g_drag_pointer = edge;
    g_drag_pointer_pending = true;
    ++g_drag_pointer_events;
  }
  std::lock_guard<std::mutex> lock(g_rescue_mu);
  g_rescue.ClearHover();  // An older hover position must not pull the cursor back.
}

void CancelPendingMousePresses() {
  std::lock_guard<std::mutex> lock(g_rescue_mu);
  g_rescue.CancelPendingPresses();
}

bool NoteCocoaPauseKey() {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode && !cfg.diagnostic_log) return false;  // TickClickRescue does not run.
  std::lock_guard<std::mutex> lock(g_rescue_mu);
  g_pause_rescue.NoteCocoa(RescueNowMs());
  return true;
}

void NoteCocoaKeyEdge(uint16_t vk, uint8_t sc, bool ext, bool down) {
  int64_t lparam = 1LL | (static_cast<int64_t>(sc) << 16) | (ext ? (1LL << 24) : 0LL);
  if (!down) {
    lparam |= (1LL << 30) | (1LL << 31);
  }
  const uint64_t now = RescueNowMs();
  std::lock_guard<std::mutex> lock(g_key_rescue_mu);
  for (auto& e : g_key_rescue) {
    if (!e.active) {
      e.vk = vk;
      e.lparam = lparam;
      e.down = down;
      e.active = true;
      e.t_ms = now;
      e.ticks = 0;
      break;
    }
  }
}

void ResetClickRescue() {
  {
    std::lock_guard<std::mutex> lock(g_rescue_mu);
    g_rescue.Reset();
    g_pause_rescue.Reset();
  }
  {
    std::lock_guard<std::mutex> lock(g_key_rescue_mu);
    for (auto& e : g_key_rescue) e.active = false;
  }
}

bool IsBattleMenuReadyForDrag() {
  return g_active_battle_menu.load(std::memory_order_relaxed) != nullptr &&
         IsBattleCameraActive() &&
         g_battle_selected_count.load(std::memory_order_relaxed) > 0 &&
         g_battle_cursor_on_field.load(std::memory_order_relaxed);
}

void* ActiveBattleMenu() { return g_active_battle_menu.load(std::memory_order_relaxed); }

bool GetBattleCursorGroundPos(float out_xyz[3]) {
  if (!out_xyz) return false;
  void* menu = g_active_battle_menu.load(std::memory_order_relaxed);
  if (!menu) return false;
  const auto* m = static_cast<const char*>(menu);
  if (*reinterpret_cast<const uint8_t*>(m + 0x354) == 0u) return false;
  const float x = *reinterpret_cast<const float*>(m + 0x358);
  const float y = *reinterpret_cast<const float*>(m + 0x35C);
  const float z = *reinterpret_cast<const float*>(m + 0x360);
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
  out_xyz[0] = x;
  out_xyz[1] = y;
  out_xyz[2] = z;
  return true;
}

HookStats InstallInputBattleHooks() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  const auto& cfg = mfmtw::qol::GetConfig();

  if (cfg.m2ex_mode || cfg.wasd || cfg.cmd_drag || cfg.fps_overlay || cfg.session_timer ||
      cfg.fps_limit > 0 || cfg.clear_formation_markers || cfg.unlimited_men ||
      cfg.no_event_cutscenes || cfg.battle_ai_control || cfg.diagnostic_log ||
      cfg.expanded_console || cfg.free_look) {
    static constexpr uint8_t kPreGetKeyboardState[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x81, 0xec, 0xd0, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnDozeGetKeyboardState, 14, kPreGetKeyboardState,
                         sizeof(kPreGetKeyboardState),
                         reinterpret_cast<void*>(&HookedDozeGetKeyboardState),
                         reinterpret_cast<void**>(&g_orig_get_keyboard_state), "Doze::GetKeyboardState"));
  }

  if (cfg.cmd_drag) {
    static constexpr uint8_t kPreGetAsyncKeyState[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x81, 0xec, 0xd0, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnDozeGetAsyncKeyState, 14, kPreGetAsyncKeyState,
                         sizeof(kPreGetAsyncKeyState),
                         reinterpret_cast<void*>(&HookedDozeGetAsyncKeyState),
                         reinterpret_cast<void**>(&g_orig_get_async_key_state), "Doze::GetAsyncKeyState"));

    static constexpr uint8_t kPreKeyStateIsModDown[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x80,
        0x7f, 0x2c, 0x00, 0x74, 0x70, 0x83, 0xfe, 0x04};
    record(InstallDetour(addr::kFnKeyStateIsModDown, 16, kPreKeyStateIsModDown,
                         sizeof(kPreKeyStateIsModDown),
                         reinterpret_cast<void*>(&HookedKeyStateIsModDown), nullptr,
                         "KeyState::IsModDown"));

    // Disable Feral's DozeTranslateModifiedLeftClick so Cmd+LeftClick is not hijacked.
    static constexpr uint8_t kExpDozeModLeftClick[4] = {0x55, 0x48, 0x89, 0xe5};
    static constexpr uint8_t kRepDozeModLeftClick[4] = {0x31, 0xc0, 0xc3, 0x90};
    record(PatchBytes(addr::kFnDozeTranslateModifiedLeftClick, kExpDozeModLeftClick,
                      kRepDozeModLeftClick, sizeof(kExpDozeModLeftClick),
                      "Doze::TranslateModifiedLeftClick_disable"));
  }

  if (cfg.m2ex_mode || cfg.wasd || cfg.cmd_drag || cfg.diagnostic_log) {
    static constexpr uint8_t kPreWndProc[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec};
    record(InstallDetour(addr::kFnCoreInputWndProc, 17, kPreWndProc, sizeof(kPreWndProc),
                         reinterpret_cast<void*>(&HookedCoreInputWndProc),
                         reinterpret_cast<void**>(&g_orig_wndproc), "Core::Input::WndProc"));
  }

  if (cfg.m2ex_mode || cfg.diagnostic_log) {
    static constexpr uint8_t kPreUiDispatchMouse[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
    record(InstallDetour(0x100813fb0ULL, 17, kPreUiDispatchMouse, sizeof(kPreUiDispatchMouse),
                         reinterpret_cast<void*>(&HookedUiMgrDispatchMouseEvent),
                         reinterpret_cast<void**>(&g_orig_ui_mgr_dispatch_mouse),
                         "UI_MANAGER::DispatchMouseEvent"));
  }

  if (cfg.diagnostic_log) {
    static constexpr uint8_t kWidgetClickCall[6] = {0xff,0x90,0xb8,0x01,0x00,0x00};
    uint8_t stub[12] = {0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    const uintptr_t fn = reinterpret_cast<uintptr_t>(&TraceWidgetClick);
    std::memcpy(stub+2, &fn, sizeof(fn));
    record(InstallCallPatch(0x100814392ULL, sizeof(kWidgetClickCall), kWidgetClickCall,
                            stub, sizeof(stub), "TraceWidgetClick"));
  }

  if (cfg.run_by_default) {
    static constexpr uint8_t kPreOrderMove[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x81, 0xec};
    record(InstallDetour(addr::kFnOrderMoveGround, 20, kPreOrderMove, sizeof(kPreOrderMove),
                         reinterpret_cast<void*>(&HookedOrderMoveGround),
                         reinterpret_cast<void**>(&g_orig_order_move_ground), "SelMgr::OrderMoveGround"));
    record(InstallDetour(addr::kFnOrderMoveDrag, 20, kPreOrderMove, sizeof(kPreOrderMove),
                         reinterpret_cast<void*>(&HookedOrderMoveDrag),
                         reinterpret_cast<void**>(&g_orig_order_move_drag), "SelMgr::OrderMoveDrag"));
  }

  if (cfg.reshape_groups) record(InstallGroupDragPatches());

  if (cfg.cmd_drag || cfg.m2ex_mode || cfg.hide_battle_hud || cfg.tactical_zoom ||
      cfg.battle_ai_control || cfg.expanded_console) {
    record(PatchVtableSlot(addr::kVtBattleMenuDtor0Slot, addr::kFnBattleMenuDtor0Expected,
                           reinterpret_cast<void*>(&HookedBattleMenuDtor0),
                           reinterpret_cast<void**>(&g_orig_battle_menu_dtor0),
                           "BATTLE_MENU::dtor0"));
    record(PatchVtableSlot(addr::kVtBattleMenuDtor1Slot, addr::kFnBattleMenuDtor1Expected,
                           reinterpret_cast<void*>(&HookedBattleMenuDtor1),
                           reinterpret_cast<void**>(&g_orig_battle_menu_dtor1),
                           "BATTLE_MENU::dtor1"));

    static constexpr uint8_t kPreUpdateDrag[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec};
    record(InstallDetour(addr::kFnBattleMenuUpdateDrag, 17, kPreUpdateDrag, sizeof(kPreUpdateDrag),
                         reinterpret_cast<void*>(&HookedBattleMenuUpdateDrag),
                         reinterpret_cast<void**>(&g_orig_update_drag), "BATTLE_MENU::UpdateDrag"));
  }

  if (cfg.hide_battle_hud) {
    record(PatchVtableSlot(addr::kVtBattleHudRenderSlot, addr::kFnBattleHudRenderExpected,
                           reinterpret_cast<void*>(&HookedBattleHudRender),
                           reinterpret_cast<void**>(&g_orig_battle_hud_render),
                           "BATTLE_HUD::Render_hide_hud"));
    record(PatchVtableSlot(addr::kVtMinimalHudRenderSlot, addr::kFnMinimalHudRenderExpected,
                           reinterpret_cast<void*>(&HookedMinimalHudRender),
                           reinterpret_cast<void**>(&g_orig_minimal_hud_render),
                           "MINIMAL_HUD::Render_hide_hud"));

    static constexpr uint8_t kPreGetBottomHudCrop[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48,
        0x83, 0xec, 0x10, 0x49, 0x89, 0xfe, 0x31, 0xdb};
    record(InstallDetour(addr::kFnBattleMenuGetBottomHudCrop, 16, kPreGetBottomHudCrop,
                         sizeof(kPreGetBottomHudCrop),
                         reinterpret_cast<void*>(&HookedBattleMenuGetBottomHudCrop),
                         reinterpret_cast<void**>(&g_orig_get_bottom_hud_crop),
                         "BATTLE_MENU::GetBottomHudCrop_hide_hud"));
  }

  if (cfg.battle_ai_control) {
    static constexpr uint8_t kPreGtaUpdatePlans[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnGtaUpdatePlans, 17, kPreGtaUpdatePlans,
                         sizeof(kPreGtaUpdatePlans),
                         reinterpret_cast<void*>(&HookedGtaUpdatePlans),
                         reinterpret_cast<void**>(&g_orig_gta_update_plans),
                         "GTA::UpdatePlans_ai_control"));
  }

  if (cfg.ai_always_attacks) {
    static constexpr uint8_t kPreBattleAnalyserUpdate[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x78};
    record(InstallDetour(addr::kFnBattleAnalyserUpdate, 17, kPreBattleAnalyserUpdate,
                         sizeof(kPreBattleAnalyserUpdate),
                         reinterpret_cast<void*>(&HookedBattleAnalyserUpdate),
                         reinterpret_cast<void**>(&g_orig_battle_analyser_update),
                         "BATTLE_ANALYSER::Update_always_attack"));
    static constexpr uint8_t kPreAttackSetFlags[16] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
                                                       0x53, 0x48, 0x81, 0xec, 0x68, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnAttackTacticSetFlags, 16, kPreAttackSetFlags,
                         sizeof(kPreAttackSetFlags), reinterpret_cast<void*>(&HookedAttackSetFlags),
                         reinterpret_cast<void**>(&g_orig_attack_set_flags),
                         "AI_TACTIC_ATTACK_BATTLEGROUP::SetFlags_always_attack"));
    static constexpr uint8_t kPreAttackChangeFormation[14] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
                                                              0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50};
    record(InstallDetour(addr::kFnAttackChangeFormationNext, 14, kPreAttackChangeFormation,
                         sizeof(kPreAttackChangeFormation),
                         reinterpret_cast<void*>(&HookedAttackChangeFormationNext),
                         reinterpret_cast<void**>(&g_orig_attack_change_formation_next),
                         "AI_TACTIC_ATTACK_BATTLEGROUP::CHANGE_FORMATION_next"));
    static constexpr uint8_t kPreAttackReform[15] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
                                                     0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x10};
    record(InstallDetour(addr::kFnAttackReformNext, 15, kPreAttackReform, sizeof(kPreAttackReform),
                         reinterpret_cast<void*>(&HookedAttackReformNext),
                         reinterpret_cast<void**>(&g_orig_attack_reform_next),
                         "AI_TACTIC_ATTACK_BATTLEGROUP::REFORM_next"));
  }

  if (cfg.cmd_drag || cfg.m2ex_mode) {

    static constexpr uint8_t kPreOnLeftClick[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x83, 0xec, 0x40, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnBattleMenuOnLeftClick, 14, kPreOnLeftClick, sizeof(kPreOnLeftClick),
                         reinterpret_cast<void*>(&HookedBattleMenuOnLeftClick),
                         reinterpret_cast<void**>(&g_orig_on_left_click), "BATTLE_MENU::OnLeftClick"));

    // Fix Feral's CURSOR_MANAGER::OnMouseMove double-scaling bug for MMB pan deltas.
    static constexpr uint8_t kExpCursorMmbScale[55] = {
        0xe8, 0x9e, 0xf2, 0x78, 0xff, 0xf3, 0x0f, 0x2a, 0x83, 0xd4, 0x00, 0x00, 0x00,
        0xf3, 0x0f, 0x59, 0x80, 0x44, 0x02, 0x00, 0x00, 0xf3, 0x44, 0x0f, 0x2c, 0xe0,
        0xe8, 0x84, 0xf2, 0x78, 0xff, 0x0f, 0x57, 0xc0, 0xf3, 0x0f, 0x2a, 0x83, 0xd8,
        0x00, 0x00, 0x00, 0xf3, 0x0f, 0x59, 0x80, 0x48, 0x02, 0x00, 0x00, 0xf3, 0x44,
        0x0f, 0x2c, 0xf8};
    static constexpr uint8_t kRepCursorMmbScale[55] = {
        0x44, 0x8b, 0xa3, 0xd4, 0x00, 0x00, 0x00,
        0x44, 0x8b, 0xbb, 0xd8, 0x00, 0x00, 0x00,
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    record(PatchBytes(addr::kPatchCursorMgrMmbDoubleScale, kExpCursorMmbScale,
                      kRepCursorMmbScale, sizeof(kExpCursorMmbScale),
                      "CURSOR_MANAGER::OnMouseMove_fix_mmb_scale"));
  }

  // Space markers follow new orders whether or not the steady-marker switch is on.
  {
    static constexpr uint8_t kPreDrawGhosts[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50};
    record(InstallDetour(addr::kFnDrawDestinationGhosts, 14, kPreDrawGhosts, sizeof(kPreDrawGhosts),
                         reinterpret_cast<void*>(&HookedDrawDestinationGhosts),
                         reinterpret_cast<void**>(&g_orig_draw_dest_ghosts),
                         "HIGHLIGHT_DISPLAY::DrawDestinationGhosts"));

    static constexpr uint8_t kPreShowWaypoints[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec,
        0x28};
    record(InstallDetour(addr::kFnShowWaypoints, 17, kPreShowWaypoints, sizeof(kPreShowWaypoints),
                         reinterpret_cast<void*>(&HookedShowWaypoints),
                         reinterpret_cast<void**>(&g_orig_show_waypoints),
                         "WAYPOINTS_DISPLAY::ShowDestinations"));

    static constexpr uint8_t kPreHideWaypoints[21] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x48, 0x89, 0xfb, 0x83, 0xbf,
        0x50, 0xe6, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnHideWaypoints, 21, kPreHideWaypoints, sizeof(kPreHideWaypoints),
                         reinterpret_cast<void*>(&HookedHideWaypoints),
                         reinterpret_cast<void**>(&g_orig_hide_waypoints),
                         "WAYPOINTS_DISPLAY::HideDestinations"));
  }

  if (cfg.clear_formation_markers) {
    static constexpr uint8_t kPreEmitQuad[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec};
    record(InstallDetour(addr::kFnEmitMarkerQuad, 17, kPreEmitQuad, sizeof(kPreEmitQuad),
                         reinterpret_cast<void*>(&HookedEmitMarkerQuad),
                         reinterpret_cast<void**>(&g_orig_emit_marker_quad),
                         "HIGHLIGHT_DISPLAY::EmitMarkerQuad"));

    static constexpr uint8_t kPreSetRsFlags[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x50, 0x48, 0x89, 0xfb, 0x44, 0x8b, 0x3f};
    record(InstallDetour(addr::kFnSetRenderStateFlags, 16, kPreSetRsFlags, sizeof(kPreSetRsFlags),
                         reinterpret_cast<void*>(&HookedSetRenderStateFlags),
                         reinterpret_cast<void**>(&g_orig_set_render_state_flags),
                         "SetRenderStateFlags"));
  }

  // Escape menu: the pointer may leave the game while it is open, in every display mode.
  record(PatchVtableSlot(addr::kVtUiManagerRenderSlot, addr::kFnUiManagerRenderExpected,
                         reinterpret_cast<void*>(&HookedUiManagerRender),
                         reinterpret_cast<void**>(&g_orig_ui_mgr_render),
                         "UI_MANAGER::Render"));
  static constexpr uint8_t kPreConstrainCursor[18] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
      0x54, 0x53, 0x48, 0x83, 0xec, 0x30, 0x41, 0x89, 0xce};
  record(InstallDetour(addr::kFnConstrainCursorToWindow, 18, kPreConstrainCursor,
                       sizeof(kPreConstrainCursor), reinterpret_cast<void*>(&HookedConstrainCursor),
                       reinterpret_cast<void**>(&g_orig_constrain_cursor), "ConstrainCursorToWindow"));
  static constexpr uint8_t kPreWarpCursor[20] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
      0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x38, 0x49, 0x89, 0xf7};
  record(InstallDetour(addr::kFnWarpCursor, 20, kPreWarpCursor, sizeof(kPreWarpCursor),
                       reinterpret_cast<void*>(&HookedWarpCursor),
                       reinterpret_cast<void**>(&g_orig_warp_cursor), "WarpCursor"));

  if (cfg.windowed) {
    // Allow SetMouseBoundsRect (0x100eb68e0) to keep mouse_mgr+0x0C updated, then jump to
    // the unconstrained exit (`xorl %r15d, %r15d; jmp 0x100e0cb31`).
    static constexpr uint8_t kExpectedConstrain[10] = {
        0x4c, 0x89, 0xff, 0xe8, 0xa8, 0x29, 0x09, 0x00, 0x84, 0xc0};
    static constexpr uint8_t kReplaceConstrain[10] = {
        0x45, 0x31, 0xff, 0xe9, 0x69, 0x02, 0x00, 0x00, 0x90, 0x90};
    record(PatchBytes(addr::kInsnConstrainCursorSkipClamp, kExpectedConstrain,
                      kReplaceConstrain, sizeof(kExpectedConstrain),
                      "ConstrainCursorToWindow_skip_clamp"));

    static constexpr uint8_t kPreApplyMouseAssociated[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x54, 0x53, 0x48, 0x83, 0xec, 0x30, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnApplyMouseAssociated, 18, kPreApplyMouseAssociated,
                         sizeof(kPreApplyMouseAssociated),
                         reinterpret_cast<void*>(&HookedApplyMouseAssociated),
                         reinterpret_cast<void**>(&g_orig_apply_mouse_associated),
                         "ApplyMouseAssociated"));
  }

  return stats;
}

}  // namespace mfmtw::feral
