#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mfmtw::qol {

struct Config {
  bool m2ex_mode = false;      // MFMTW_M2EX_MODE: master gate for all M2EX patches & engine hooks
  bool wasd = false;
  bool cmd_drag = false;
  // MFMTW_DRAG_ROTATE_OPTION: Option (Alt) is the formation rotate modifier and
  // Control stays the game's normal Control; otherwise Control rotates and
  // Option takes over the game's Control actions.
  bool drag_rotate_option = false;
  bool expanded_console = false;
  bool fps_overlay = false;
  bool session_timer = false;  // MFMTW_SESSION_TIMER: show elapsed session timer overlay
  int fps_limit = 0;           // MFMTW_FPS_LIMIT: frame rate cap (0 = off/uncapped, else 30/60/120)
  bool group_army_cards = false;  // MFMTW_GROUP_ARMY_CARDS: sort the player's army strip, like troops together
  bool reshape_groups = false;    // MFMTW_RESHAPE_GROUPS: right-drag redraws grouped units without ungrouping
  bool health_bars = false;    // MFMTW_HEALTH_BARS=1 turns on unit card health bars
  bool unit_kill_counts = false;  // MFMTW_UNIT_KILL_COUNTS: live kills & prisoners on battle unit cards
  bool no_heavy_fog = false;      // MFMTW_NO_HEAVY_FOG: replace heavy fog with other season/climate weather
  bool owned_territory_vision = false;
  bool no_adoption_offers = false;  // MFMTW_NO_ADOPTION_OFFERS: never offer the player an adoption
  bool improved_camera = false;
  bool no_camera_tilt = false;      // MFMTW_NO_CAMERA_TILT: keep battle RTS camera pitch steady while zooming
  bool unlock_all_factions = false; // MFMTW_UNLOCK_ALL_FACTIONS: unlock base-game playable factions under M2EX Mode
  bool improved_campaign_ai = false;
  std::string campaign_ai_xml;
  bool improved_battle_ai = false;
  std::string formations_ai_txt;
  std::string pathfinding_txt;
  bool easy_nightfight = false;
  bool campaign_rotate_camera = false;
  bool universal_armour = false;
  bool pop_on_disband = false;
  bool no_event_cutscenes = false;
  bool always_allow_deployment = false;  // MFMTW_ALWAYS_ALLOW_DEPLOYMENT: always allow pre-battle deployment phase
  bool tactical_zoom = false;            // MFMTW_TACTICAL_ZOOM: N key in-place optical zoom in battle
  bool free_battle_camera = false;       // MFMTW_FREE_BATTLE_CAMERA: disable wall/gate/building camera collision
  bool free_look = false;                // MFMTW_FREE_LOOK: hold the middle mouse button to turn and tilt the camera
  bool hide_battle_hud = false;          // MFMTW_HIDE_BATTLE_HUD: K key toggles battle HUD visibility
  bool battle_ai_control = false;        // MFMTW_BATTLE_AI_CONTROL: Command+U toggles AI control of player army in battle
  bool ai_always_attacks = false;        // MFMTW_AI_ALWAYS_ATTACKS: the enemy AI attacks in open battles instead of defending
  bool skip_intro_movies = false;  // MFMTW_SKIP_INTRO_MOVIES: skip startup splash/intro only, keep event popups
  bool unlimited_men = false;
  bool battle_speed_12x = false;  // MFMTW_BATTLE_SPEED_12X: battle fast-forward steps on to 12x
  bool clear_formation_markers = false;  // MFMTW_CLEAR_FORMATION_MARKERS: solid bright non-flickering Spacebar/drag markers
  bool run_by_default = false;    // MFMTW_RUN_DEFAULT: battle move orders run (hold Ctrl to walk)
  bool garrisons = false;      // MFMTW_GARRISONS: automatic settlement garrisons
  bool garrison_all = false;   // MFMTW_GARRISON_SCOPE=all: every faction, not just the player
  int replenish = 0;           // MFMTW_REPLENISH: 0 off, 1 slow, 2 normal, 3 fast
  bool replenish_all = false;  // MFMTW_REPLENISH_SCOPE=all
  bool diagnostic_log = false; // MFMTW_DIAGNOSTIC_LOG: verbose structured diagnostics for issue reports
  bool extended_compat = false; // MFMTW_COMPAT_MODE=standard disables binary limit extenders
  bool extended_limits = false;// MFMTW_EXTENDED_LIMITS: Phase 5A 64-bit database limit extenders
  bool extended_regions = false; // MFMTW_EXTENDED_REGIONS: Phase 5B >199 regions (512)
  bool extended_factions = false;// MFMTW_EXTENDED_FACTIONS: Phase 5B >31 factions (64)
  bool fix_pikemen = false;    // MFMTW_FIX_PIKEMEN=0 disables pikemen secondary/rank fix (under M2EX Mode)
  bool fix_two_handers = false; // MFMTW_FIX_TWO_HANDERS=0 disables two-handed melee fix (under M2EX Mode)
  bool fix_gunpowder = false;     // MFMTW_FIX_GUNPOWDER=0 disables fire-by-rank/aim fix (under M2EX Mode)
  bool enhanced_graphics = false; // MFMTW_ENHANCED_GRAPHICS: master toggle for non-AI graphics upgrades
  bool blood_pools = false;       // MFMTW_BLOOD_POOLS: native Metal deferred battlefield blood pools
  bool viewport_fix = true;       // MFMTW_VIEWPORT_FIX=0 leaves Feral's presentation viewport alone
  bool viewport_only = false;  // MFMTW_VIEWPORT_ONLY: install the viewport fix and nothing else
  bool windowed = false;       // MFMTW_WINDOWED: free mouse cursor outside game window
};

void InitFromEnv();
const Config& GetConfig();
void SetConfigForTest(const Config& cfg);

// Emits a timestamped [diag +<ms>ms][<category>] line to stderr and flushes
// immediately when MFMTW_DIAGNOSTIC_LOG=1 is active. Safe no-op otherwise.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 2, 3)))
#endif
void DiagLog(const char* category, const char* fmt, ...);

// Filters a 256-byte DirectInput8 keyboard state buffer (DIK_* scancodes).
// Kept as a safety net; primary WASD remapping happens in TransformInputEvent
// so both Win32 (hotkeys like Diplomacy 'D') and DirectInput8 see arrow keys.
// battle_camera_active: a battle is on screen; Q/E then rotate its camera
// (they are sent as the Left/Right rot_l/rot_r keys of the default keyset),
// while A/D strafe via Numpad 1/3 unless the FPS keyset is active.
void FilterDInputKeyboardState(uint8_t keys[256], bool text_input_active,
                               bool strat_camera_active = false,
                               bool battle_camera_active = false,
                               bool battle_fps_keyset = false);

// Lightweight, SDL-header-free representation of the subset of SDL_Event
// fields used by input QoL transformation so unit tests run without SDL3.
enum class EventKind : uint8_t {
  Other = 0,
  FocusLost,
  KeyDown,
  KeyUp,
  MouseButtonDown,
  MouseButtonUp,
  MouseMotion,
  TextInput,
};

struct InputEvent {
  EventKind kind = EventKind::Other;
  uint32_t scancode = 0;  // SDL_Scancode
  uint32_t keycode = 0;   // SDL_Keycode
  uint8_t button = 0;     // 1 = left, 2 = middle, 3 = right
  uint32_t state = 0;     // SDL_MouseButtonFlags bitmask (bit 0 = L, bit 2 = R)
  uint32_t text_char = 0; // TextInput: the character, if the text is exactly one ASCII one
  int32_t motion_xrel = 0;
  float motion_frac = 0.0f;  // Sub-point remainder of motion_xrel, so slow rotation is not lost.
  float motion_dy = 0.0f;    // Vertical motion in points, positive when the mouse moves down.
  uint64_t time_ms = 0;      // Mouse buttons: when the event arrived. Free look tells a tap by it.
  // Modifier state the host reports at the time of the event (SDL_GetModState):
  // reliable even when a modifier's own key event was missed (focus changes).
  // Cocoa mouse buttons carry authoritative modifier flags even after
  // a lost key-up. Other event providers can use the tracked keys.
  bool has_button_modifiers = false;
  bool mod_cmd = false;
  bool mod_ctrl = false;
  bool mod_alt = false;
  bool mod_shift = false;
  // Context flags supplied by the runtime bridge:
  bool can_start_battle_drag = false;
  bool strat_camera_active = false;
  bool battle_camera_active = false;
  bool battle_fps_keyset = false;
  // The camera on screen is one free look can turn: campaign map, RTS or Total War battle camera.
  bool free_look_camera = false;
};

// SDL3 scancode/button constants used by TransformInputEvent (verified via static_assert).
inline constexpr uint32_t kScancodeA = 4;
inline constexpr uint32_t kScancodeD = 7;
inline constexpr uint32_t kScancodeE = 8;
inline constexpr uint32_t kScancodeQ = 20;
inline constexpr uint32_t kScancodeS = 22;
inline constexpr uint32_t kScancodeW = 26;
inline constexpr uint32_t kScancodeEscape = 41;
inline constexpr uint32_t kScancodeHome = 74;
inline constexpr uint32_t kScancodeRight = 79;
inline constexpr uint32_t kScancodeLeft = 80;
inline constexpr uint32_t kScancodeDown = 81;
inline constexpr uint32_t kScancodeUp = 82;
inline constexpr uint32_t kScancodeKp1 = 89;
inline constexpr uint32_t kScancodeKp3 = 91;
inline constexpr uint32_t kScancodeLCtrl = 224;
inline constexpr uint32_t kScancodeLAlt = 226;
inline constexpr uint32_t kScancodeLGui = 227;
inline constexpr uint32_t kScancodeRCtrl = 228;
inline constexpr uint32_t kScancodeRAlt = 230;
inline constexpr uint32_t kScancodeRGui = 231;

inline constexpr uint8_t kMouseButtonLeft = 1;
inline constexpr uint8_t kMouseButtonMiddle = 2;
inline constexpr uint8_t kMouseButtonRight = 3;
inline constexpr uint32_t kMouseMaskLeft = 1u << 0;
inline constexpr uint32_t kMouseMaskRight = 1u << 2;

enum class FormationDragMode : uint8_t {
  None = 0,
  Translate = 1,
  Rotate = 2,
};

struct InputFilterState {
  bool ctrl_left_down = false;
  bool ctrl_right_down = false;
  bool alt_left_down = false;
  bool alt_right_down = false;
  bool cmd_left_down = false;
  bool cmd_right_down = false;

  FormationDragMode battle_drag_mode = FormationDragMode::None;
  bool battle_drag_release_pending = false;
  bool battle_drag_cancel_pending = false;
  bool battle_drag_shift = false;
  float battle_drag_rot_dx = 0.0f;

  bool strat_q_down = false;
  bool strat_e_down = false;
  bool strat_mmb_down = false;
  float strat_mmb_dx = 0.0f;
  bool strat_reset_yaw = false;

  // Free look (middle mouse button held).
  bool free_look_held = false;
  float free_look_dx = 0.0f;
  float free_look_dy = 0.0f;
  bool free_look_reset = false;       // Double-click: back to the normal view.
  uint64_t free_look_press_ms = 0;
  uint64_t free_look_tap_ms = 0;      // End of the last press that was a tap, 0 if none.
  float free_look_travel = 0.0f;      // Motion since the press.

  uint8_t wasd_remapped_mask = 0;  // bit 0=W, 1=A, 2=S, 3=D
  uint32_t wasd_remapped_scancode[4] = {};  // exact scancode emitted on key-down for stuck-free key-up
  uint8_t battle_qe_mask = 0;      // bit 0=Q, 1=E sent as Left/Right (battle camera rotate)

  bool ctrl_down() const { return ctrl_left_down || ctrl_right_down; }
  bool alt_down() const { return alt_left_down || alt_right_down; }
  bool cmd_down() const { return cmd_left_down || cmd_right_down; }
  // The physical modifier that rotates formations: Option when
  // option_rotates, otherwise Control.
  bool rotate_mod_down(bool option_rotates) const {
    return option_rotates ? alt_down() : ctrl_down();
  }
};

// Transforms WASD -> Arrow keys (blocking conflicting Win32 letter hotkeys
// like Diplomacy 'D' / Withdraw 'W'), tracks Command/Option battle formation
// drag/rotate, captures Q/E/Middle-Mouse for 360° campaign camera rotation,
// and in battle sends Q/E as Left/Right (the default keyset's rot_l/rot_r).
// Returns true if the caller should consume the event.
bool TransformInputEvent(InputEvent& ev, InputFilterState& state,
                         bool wasd_enabled, bool cmd_drag_enabled,
                         bool campaign_rotate_enabled, bool text_input_active,
                         bool option_rotates = false, bool m2ex_mode = false,
                         bool free_look_enabled = false);

// A middle press this short and still is a tap, not a look around. Two taps this close together
// restore the normal view. The pointer is frozen while looking, so clickCount cannot tell.
inline constexpr uint64_t kFreeLookTapMs = 250;
inline constexpr uint64_t kFreeLookDoubleTapMs = 400;
inline constexpr float kFreeLookTapTravel = 4.0f;

// Ends a free look whose release never arrived. The view keeps its direction.
void EndFreeLook(InputFilterState& state);

// A formation drag whose button is up with no release event has lost that event. It must be
// cancelled, never committed. `up_since_ms` is caller-owned state, 0 while nothing is wrong.
inline constexpr uint64_t kDragReleaseLostMs = 500;
bool IsDragReleaseLost(bool left_button_down, uint64_t now_ms, uint64_t last_drag_event_ms,
                       uint64_t* up_since_ms);

struct DragSpot {
  float x = 0.0f;
  float z = 0.0f;
};

// The dragged formation does not fit at `to`. Finds a spot that does, close to it: along the line
// from `from`, then sliding along whichever axis is free, then (only if the formation no longer
// fits at `from` either) around `from`. `fits` may draw each spot it accepts. False if none found.
template <typename Fits>
bool FindNearestDragSpot(const DragSpot& from, const DragSpot& to, bool fits_at_from, Fits&& fits,
                         DragSpot* out) {
  bool found = false;
  DragSpot best = from;
  auto advance = [&](const DragSpot& goal, bool try_goal) {
    const DragSpot start = best;
    const float dx = goal.x - start.x;
    const float dz = goal.z - start.z;
    if (dx * dx + dz * dz < 0.01f) return;
    auto at = [&](float t) { return DragSpot{start.x + dx * t, start.z + dz * t}; };
    constexpr float kStep = 0.125f;
    for (float t = try_goal ? 1.0f : 1.0f - kStep; t > 0.0f; t -= kStep) {
      if (!fits(at(t))) continue;
      float good = t;
      float bad = t + kStep;
      if (t < 1.0f) {
        for (int i = 0; i < 3; ++i) {
          const float mid = 0.5f * (good + bad);
          if (fits(at(mid))) good = mid;
          else bad = mid;
        }
      }
      best = at(good);
      found = true;
      return;
    }
  };
  advance(to, false);
  if (found || fits_at_from) {
    const float ax = to.x > best.x ? to.x - best.x : best.x - to.x;
    const float az = to.z > best.z ? to.z - best.z : best.z - to.z;
    const DragSpot along_x{to.x, best.z};
    const DragSpot along_z{best.x, to.z};
    const float x_before = best.x;
    const float z_before = best.z;
    advance(ax >= az ? along_x : along_z, true);
    if (best.x == x_before && best.z == z_before) advance(ax >= az ? along_z : along_x, true);
  } else {
    constexpr float kDiag = 0.70710678f;
    constexpr float kDirs[8][2] = {{1, 0},  {-1, 0},         {0, 1},          {0, -1},
                                   {kDiag, kDiag}, {-kDiag, kDiag}, {kDiag, -kDiag}, {-kDiag, -kDiag}};
    for (float radius = 5.0f; !found && radius <= 20.0f; radius *= 2.0f) {
      for (const auto& d : kDirs) {
        const DragSpot p{from.x + d[0] * radius, from.z + d[1] * radius};
        if (!fits(p)) continue;
        best = p;
        found = true;
        break;
      }
    }
  }
  if (found) *out = best;
  return found;
}

// The heading closest to `wanted`, on the short way round from `start`, that `fits` accepts.
template <typename Fits>
bool FindNearestDragAngle(uint16_t start, uint16_t wanted, Fits&& fits, uint16_t* out) {
  const int32_t turn = static_cast<int16_t>(static_cast<uint16_t>(wanted - start));
  for (int32_t step = 8; step > 0; --step) {
    const auto angle = static_cast<uint16_t>(start + turn * step / 8);
    if (fits(angle)) {
      *out = angle;
      return true;
    }
    if (turn == 0) break;
  }
  return false;
}

// Why a formation ghost is not following the pointer.
enum class DragStall : uint8_t {
  None = 0,
  NoGround,           // The engine's ground pick misses (sky, off the map).
  PickNotFollowing,   // The pointer moves but the engine's ground position does not.
  PlacementRejected,  // The engine refuses the formation at the picked spot.
  RotateModifier,     // Position is locked while the rotate modifier is held.
};
const char* DragStallName(DragStall s);

struct DragStallSample {
  uint64_t now_ms = 0;
  int32_t pointer_x = 0;
  int32_t pointer_y = 0;
  bool ground_hit = false;
  bool accepted = false;
  bool position_locked = false;
  float ground_x = 0.0f;
  float ground_z = 0.0f;
};

// Reports a stall once it has lasted kDragStallMs while the pointer moved, at most once per
// kDragStallLogMs.
inline constexpr uint64_t kDragStallMs = 500;
inline constexpr uint64_t kDragStallLogMs = 1000;
inline constexpr int32_t kDragStallPointerPx = 16;
class DragStallDetector {
 public:
  void Reset() { *this = DragStallDetector{}; }
  DragStall Update(const DragStallSample& s);

 private:
  DragStall current_ = DragStall::None;
  DragStallSample since_{};
  uint64_t last_report_ms_ = 0;
};

struct ParsedExtraCommand {
  enum class Kind {
    None,
    AddMoney,
    SetMoney,
    AddPopulation,
    RemoveUnitCaps,
    FinishAllBuildings,
    FinishAllRecruitment,
    RefillMp,
    UnlimitedMovement,
    MovementStatus,
    AlwaysWin,            // always_win [on|off]: the player wins every auto battle (target: on, off, toggle)
    MaxPopulation,
    FinishBuildings,      // <settlement>: the whole construction queue (vanilla process_cq)
    FinishRecruitment,    // <settlement>: the whole recruitment queue (vanilla process_rq)
    FinishQueues,         // <settlement>: both queues
    BuildEverything,      // <settlement>: whatever it can build, level after level
    RecruitEverything,    // <settlement>: one of whatever it can recruit
    Diplomacy,            // stance (a, b): allied / neutral / war (vanilla diplomatic_stance)
    StanceAll,            // stance [faction] with every other faction
    Yesman,               // AI always accepts the player's proposals (vanilla force_diplomacy)
    ForwardVanilla,       // `vanilla`: another command line, run as typed (annex, reveal_map, ...)
    ListFactions,
    GarrisonInfo,         // garrison_info <settlement>: its garrison now and planned
    Tdebug,               // tdebug [on|off]: describe what is under the mouse (target: on, off or empty)
    Help,
  };
  Kind kind = Kind::None;
  std::string target;
  std::string target2;   // Diplomacy: the second faction (empty: the player)
  std::string stance;    // Diplomacy: allied, neutral or war
  std::string vanilla;   // ForwardVanilla / Yesman: the vanilla command line
  int64_t amount = 0;
  bool valid = false;
  std::string error;
};

// Who must win an auto battle under always_win: 1 attacker, 0 defender, -1 leave it to the game
// (no human in it, humans on both sides, or a winner already chosen with auto_win).
int AlwaysWinSide(bool attacker_human, bool defender_human, bool already_forced);

ParsedExtraCommand ParseExtraConsoleCommand(const std::string& cmdline);

// The text extra_help prints (one console line per entry).
const std::vector<std::string>& ExtraHelpLines();

// Faction type names from a descr_sm_factions.txt (lines `faction <name>[, ...]`),
// in file order, without `slave`.
std::vector<std::string> ParseFactionNames(const std::string& descr_sm_factions);
void SetFactionNames(std::vector<std::string> names);
const std::vector<std::string>& FactionNames();
// Finds the mod's (else the base game's) descr_sm_factions.txt from the
// install folder and the game's arguments, and loads its faction names.
void LoadFactionNames(const std::string& install_dir, const std::vector<std::string>& game_args);


// Battle speed (12x option). The stock battle speeds are 0, 1, 2 and 6.
inline constexpr float kStockMaxBattleSpeed = 6.0f;
inline constexpr float kExtendedMaxBattleSpeed = 12.0f;
inline constexpr float kBattleSpeedFineStep = 0.1f;
// The speed a set request becomes: a 6x request while already at 6x or
// faster (and not paused) is 12x, so Ultra Fast-Forward steps 1 -> 6 -> 12.
// Clamps cleanly to [0.0f, 12.0f].
float ExtendedBattleSpeedRequest(float requested, float current, bool paused);
// 9-point M2EX preset table: {0, 0.5, 1, 2, 4, 6, 8, 10, 12}.
// When fine_step is true, steps by +0.1x clamped to [0.1f, 12.0f].
float ExtendedBattleSpeedAccel(float current_speed, bool paused, bool fine_step);
// Steps down through {12, 10, 8, 6, 4, 2, 1, 0.5, 0}.
// When paused, returns 0.0f. When fine_step is true, steps by -0.1x snapping < 0.05f to 0.0f.
float ExtendedBattleSpeedDecel(float current_speed, bool paused, bool fine_step);

// Computes clamped positive Z-bias for campaign map overlays (green movement
// extents, borders, arrows) across the extended camera zoom range [0.20, 1.80].
int32_t ComputeStratOverlayZBias(float zoom_dist, int32_t near_bias, int32_t far_bias);

struct StratCullingRadii {
  int32_t half_width_far = 0;   // STRAT_MAP_VIEW + 0x10
  int32_t half_width_near = 0;  // STRAT_MAP_VIEW + 0x14
  int32_t depth_far = 0;        // STRAT_MAP_VIEW + 0x18
  int32_t depth_near = 0;       // STRAT_MAP_VIEW + 0x1C
  int32_t ring_w = 0;           // STRAT_MAP_VIEW + 0x20
  int32_t ring_h = 0;           // STRAT_MAP_VIEW + 0x24
};
StratCullingRadii ComputeStratCullingRadii(int32_t hw_far, int32_t hw_near,
                                           int32_t d_far, int32_t d_near,
                                           bool improved_camera, bool rotate_camera);

// Rotates a formation-local front-left offset by a 16-bit engine heading
// (0..65535 -> 0..2pi) around (anchor_x, anchor_z), matching SelMgr::OrderMoveDrag's
// atan2(-dz, dx) basis.
void ComputeRotatedFormationFrontLeft(float anchor_x, float anchor_z,
                                      float off_x, float off_z,
                                      uint16_t heading,
                                      float* out_x, float* out_z);

// Clamps the battle RTS camera look-at Y coordinate slightly below the eye
// when zoomed very close to the ground (height < 3.0f) so the horizon stays visible.
void ClampBattleRtsCloseZoomLookAt(const float eye[3], float look[3], float height);

// No Camera Tilt: compute constant-pitch eye XZ pullback behind out_look from camera height
// (returns true if out_eye_xz was computed), and apply constant pitch to out_look[1] after
// ground height at out_eye_xz is resolved.
bool ComputeBattleRtsNoTiltEyeXz(const float orig_eye[3], const float look[3], float height,
                                 float out_eye_xz[2]);
void ApplyBattleRtsNoTiltLookY(const float eye[3], float look[3]);

// Where a panel of panel_w x panel_h goes beside the pointer: right and below it, on the other side
// where that would leave the view, always fully inside if it fits. The origin of the view and of
// the panel is the bottom left, as in AppKit.
struct PanelSpot {
  float x = 0.0f;
  float y = 0.0f;
};
PanelSpot PlacePanelAtPointer(float pointer_x, float pointer_y, float panel_w, float panel_h,
                              float view_w, float view_h);

// ---- Free look ----
// Angles are radians. Pitch is negative looking down. Yaw turns right as it grows, for both the
// battle cameras and the campaign map.
inline constexpr float kFreeLookMinPitch = -1.40f;  // about 80 degrees down
inline constexpr float kFreeLookMaxPitch = 0.44f;   // about 25 degrees up

// How much closer the battle camera's near cut-off (1 m in the engine, made for a camera that stays
// 3 m up) has to be so the ground in view is not cut away, which shows as black. 1 at normal heights;
// goes down in halves, so it does not change a little every frame, to kBattleNearScaleMin.
inline constexpr float kBattleNearScaleMin = 1.0f / 32.0f;
float BattleNearScale(const float eye[3], const float look[3], float vertical_fov, float aspect,
                      float ground_y);

float WrapAngle(float rad);  // to [-pi, pi]
float ViewPitch(const float eye[3], const float look[3]);

// Adds dyaw/dpitch to the view direction, keeping the eye and the look distance.
void RotateView(const float eye[3], float look[3], float dyaw, float dpitch);
// Tilts the view to an absolute pitch, keeping heading and look distance.
void SetViewPitch(const float eye[3], float look[3], float pitch);

// Ground distance from the RTS battle camera to its focus, as the engine computes it from the
// camera height, or as No Camera Tilt does.
float BattleRtsFocusDistance(float height, bool no_tilt);
// Moves the RTS focus so that turning from one engine heading to another keeps the eye in place.
void PivotBattleRtsFocus(float target_xyz[3], uint16_t from_yaw, uint16_t to_yaw, float distance);

// One frame of easing back to the normal view. Returns true once it has arrived.
bool EaseFreeLookHome(float* yaw_left, float* pitch_left, float dt);

// Campaign map: the lowest camera elevation (radians above the horizon) that shows no ground
// farther than `radius` tiles from the map focus. eye_z / look_z are relative to that focus.
// Never above the elevation the game itself uses.
float CampaignMinElevation(float eye_y, float eye_z, float look_z, float fov_y, float aspect,
                           float radius);
// Tilts the campaign camera around the point it looks at, limited by CampaignMinElevation.
// *offset is the wanted change of elevation and is written back limited when `store` is set.
void TiltCampaignView(float* eye_y, float* eye_z, float look_z, float fov_y, float aspect,
                      float radius, bool store, float* offset);

// Tactical Zoom (`N`): validate and clamp a cursor ground point relative to the current RTS
// camera target so off-map or extreme horizon raycasts never fling the camera away.
// Pure optical FOV target for modern Total War-style N tactical zoom (~2x magnification,
// clamped cleanly to [0.35, 0.55] rad; falls back to M2TW's 45-degree default FOV if invalid).
float ComputeTacticalZoomTargetFov(float base_fov);

bool ClampTacticalZoomCursorTarget(const float base_target[3], const float cursor_xyz[3],
                                   float out_aim[3]);

// "AI always attacks": the battle AI's reading of the battle (BattleSituation, feral code 0x1003b17e0)
// decides its plan. Returns the reading to use instead of `situation`: attack, when the AI would hold
// its ground, lie in wait or withdraw in an open battle. Sieges and sallies stay as they are, and so
// does the first reading (`deployed` false), which places the army.
enum BattleSituation : uint32_t {
  kSituationNone = 0,
  kSituationWithdraw = 1,
  kSituationAmbush = 2,
  kSituationDefendSettlement = 3,
  kSituationDefend = 4,
  kSituationAttack = 5,  // 6 and 7 attack too
  kSituationAttackSettlement = 8,
  kSituationDefendLine = 9,
  kSituationSallyOut = 10,
};
inline constexpr uint32_t kBattleTypeSiege = 3;
inline constexpr uint32_t kBattleTypeSally = 4;
uint32_t AlwaysAttackSituation(uint32_t situation, uint32_t battle_type, bool deployed,
                               bool human_side);

// An attacking AI army lines up first, and the game sets no limit on that: it stands still for as long
// as too few soldiers are in their places. With "AI always attacks" on, this decides when it has to go.
enum AttackStep : uint32_t {  // feral AI_TACTIC_ATTACK_BATTLEGROUP +0x2770
  kStepChangeFormation = 0,
  kStepReform = 1,
  kStepMoveToFormUp = 2,
  kStepMoveToTarget = 3,
  kStepShootout = 4,
  kStepFight = 5,
};
struct AttackProgress {
  bool seen = false;
  uint32_t tick = 0;      // when it was last looked at
  uint32_t waiting = 0;   // ticks spent lining up since the last fight
  uint32_t shooting = 0;  // ticks spent exchanging missiles since the last fight
  bool march = false;     // go without waiting for the formation
  bool charge = false;    // stop exchanging missiles and close in
};
inline constexpr uint32_t kAttackMaxWaitTicks = 300;    // 30 seconds of battle time
inline constexpr uint32_t kAttackMaxShootTicks = 1200;  // two minutes
inline constexpr uint32_t kAttackGapTicks = 100;        // longer unseen: another army or battle
void TrackAttack(AttackProgress& p, uint32_t step, uint32_t tick);
// Is this side one that "AI always attacks" may push on? The AI's, attacking, in an open battle.
bool AlwaysAttackMayPush(uint32_t battle_type, uint32_t plan, bool human_side);
// Campaign scripts can fix the AI's plan (ai_gta_plan_set), and the game then ignores its own reading of
// the battle. True when that plan keeps an enemy army from attacking in an open battle.
bool AlwaysAttackDropsScriptedPlan(uint32_t battle_type, uint32_t plan, bool deployed, bool human_side);

// The plan the game's battle AI follows (feral GTA +0xc).
enum BattlePlan : uint32_t {
  kPlanAttack = 1,
  kPlanDefend = 2,
  kPlanDefendCrossing = 3,  // DEFEND_FEATURE in scripts
  kPlanHide = 4,
  kPlanAmbush = 5,
  kPlanScout = 6,
  kPlanWithdraw = 7,
  kPlanAttackSettlement = 8,
  kPlanDefendSettlement = 9,
  kPlanSallyOut = 10,
};
// Command+U: an army handed to the AI must fight, so a plan to withdraw, hide or only scout becomes the
// plain task of its side. Every other plan, a defender's decision to attack included, stays the AI's own.
uint32_t HandedOverPlan(uint32_t plan, uint32_t battle_type, bool defender);

// No Heavy Fog: returns true for heavy/dense/thick fog pattern IDs (case-insensitive) while
// leaving light fog, rain, storm, snow, blizzard, dusty, cloudy, and clear untouched.
bool IsHeavyFogWeatherName(const char* name);

// Computes squared pixel drag threshold for right-click formation drags,
// clamping logical threshold to [10, 200] px and backing scale to [1, 4].
float ComputeRmbDragThresholdSq(float logical_px, float backing_scale);

enum class ClickButton : uint8_t { Left = 0, Right = 1 };

// Left/right-button edges that Cocoa delivered to the game window but Feral's Win32 layer
// intermittently never turned into WM_LBUTTON* / WM_RBUTTON* (see HANDOVER, 2026-12-19 click trace:
// whole clicks vanish, then delivery resumes with no backlog). Each edge Cocoa passes on
// is queued per button; a core message of the same button and kind consumes it. An edge still
// unconsumed after two game frames and kRescueDelayMs is delivered directly, in order. A late
// real message for an already-rescued edge is dropped so a click never lands twice.
struct ClickEdge {
  ClickButton button = ClickButton::Left;
  bool down = false;
  bool double_click = false;
  int32_t x = 0;  // client pixels, as in WM_LBUTTON* / WM_RBUTTON* lParam
  int32_t y = 0;
  uint32_t mk = 0;  // MK_* flags for wParam
  uint64_t t_ms = 0;
  uint32_t ticks = 0;
  int32_t view_w = 0;  // Cocoa content size in backing pixels when x/y were read (0 = unknown)
  int32_t view_h = 0;
};

// Maps a coordinate in a view `src` pixels wide to a client area `dst` pixels wide, so a rescued
// click lands where the player pointed when the two sizes differ. Unusable sizes return v as is.
int32_t ClientPixel(int32_t v, int32_t src, int32_t dst);

class ClickRescue {
 public:
  static constexpr uint64_t kRescueDelayMs = 60;
  static constexpr uint64_t kSuppressMs = 3000;
  static constexpr size_t kMaxPending = 16;

  void NoteCocoa(const ClickEdge& edge);
  // A real WM_*BUTTONDOWN/DBLCLK (down=true) or WM_*BUTTONUP reached the game. Older edges of
  // the other kind for the same button that never arrived are appended to `deliver_first`, to be
  // sent before it. Returns false when the message duplicates an edge already rescued and must
  // be dropped.
  bool OnCoreMessage(ClickButton button, bool down, uint64_t now_ms,
                     std::vector<ClickEdge>* deliver_first);
  bool OnCoreMessage(bool down, uint64_t now_ms, std::vector<ClickEdge>* deliver_first) {
    return OnCoreMessage(ClickButton::Left, down, now_ms, deliver_first);
  }
  // Once per game frame: appends overdue edges from both buttons to `deliver`.
  void Tick(uint64_t now_ms, std::vector<ClickEdge>* deliver);
  // Pointer position Cocoa reported with no button held. It is handed out by TakeHover only when
  // the game received no mouse move of its own (ClearHover) and no click edge is waiting.
  static constexpr uint64_t kHoverSettleMs = 33;
  static constexpr uint64_t kHoverRepeatMs = 100;
  static constexpr uint64_t kHoverMaxAgeMs = 250;
  void NoteHover(const ClickEdge& edge);
  bool TakeHover(uint64_t now_ms, ClickEdge* out);
  void ClearHover();
  // Drops every button press that has not reached the game, with the edges queued after it.
  // Releases of presses the game already saw stay queued.
  void CancelPendingPresses();
  void Reset();
  size_t pending() const { return queues_[0].pending.size() + queues_[1].pending.size(); }

 private:
  struct ButtonQueue {
    std::vector<ClickEdge> pending;
    uint32_t suppress_down = 0;
    uint32_t suppress_up = 0;
    uint64_t suppress_until = 0;
  };
  void MarkRescued(ButtonQueue& q, const ClickEdge& e, uint64_t now_ms);
  ButtonQueue queues_[2];
  ClickEdge hover_{};
  bool has_hover_ = false;
  uint64_t hover_since_ms_ = 0;
  uint64_t last_hover_ms_ = 0;
};

// The battle pause key (P) toggles, so a rescued press must never land twice. Same idea as
// ClickRescue: a press the game has not seen after kDelayMs is delivered once, and a real
// message that turns up shortly after is dropped.
class PauseKeyRescue {
 public:
  static constexpr uint64_t kDelayMs = 90;
  static constexpr uint64_t kMaxAgeMs = 1000;
  static constexpr uint64_t kSuppressMs = 600;

  void NoteCocoa(uint64_t now_ms) { pending_ms_ = now_ms; }
  // A real key-down reached the game. False: duplicate of a rescued press, drop it.
  bool OnCoreKeyDown(uint64_t now_ms);
  // Once per game frame. True: deliver the press now; *late_ms is how long it was missing.
  bool Tick(uint64_t now_ms, uint64_t* late_ms);
  void Reset() { pending_ms_ = suppress_until_ms_ = 0; }

 private:
  uint64_t pending_ms_ = 0;
  uint64_t suppress_until_ms_ = 0;
};

// Breaks a resize loop: the game window repeatedly shrunk from one size to a much smaller one and
// restored. The third shrink between the same two sizes within kLoopSeconds is refused, and so
// are further ones for kSuppressSeconds.
class WindowResizeGuard {
 public:
  struct Size {
    int w = 0;
    int h = 0;
    bool operator==(const Size& o) const { return w == o.w && h == o.h; }
  };
  static constexpr double kLoopSeconds = 2.0;
  static constexpr double kSuppressSeconds = 1.5;
  static constexpr int kLoopSteps = 5;  // shrink, grow, shrink, grow, shrink

  // True: skip this frame change. `eligible` is false whenever the player or macOS may
  // legitimately be resizing (live resize, mouse held, full screen, inactive window).
  bool ShouldSuppress(Size current, Size next, double now_s, bool eligible);
  void Reset() { *this = WindowResizeGuard{}; }

 private:
  Size large_{};
  Size small_{};
  double since_s_ = 0.0;
  double suppress_until_s_ = 0.0;
  int steps_ = 0;
};

// CFeralNSWindow.mFrameState: 1 = live resize, 2 = live drag. If the matching end event is lost
// the window stays in that state and ignores input.
inline constexpr int kFrameStateIdle = 0;
inline constexpr int kFrameStateLiveResize = 1;
inline constexpr int kFrameStateLiveDrag = 2;

class StuckFrameStateGuard {
 public:
  static constexpr double kStuckSeconds = 0.35;
  // True once the state has contradicted the mouse for kStuckSeconds.
  bool Update(int state, bool left_button_down, bool in_live_resize, double now_s);

 private:
  int last_state_ = kFrameStateIdle;
  double stale_since_s_ = 0.0;
};

// Battle::SetPlayerPaused leaves the battle-wide pause flag out of step with the per-player ones.
// Sets it to "any player paused" when `player` belongs to the battle. Returns true if it changed
// something; *previous then holds the old value.
bool ReconcileBattlePauseFlag(void* battle, const void* player, uint8_t* previous);

// True for a keyboard shortcut action that is not allowed to run: "toggle_sound" (Alt+S), which
// ordinary camera movement with Option held could trigger.
bool IsBlockedShortcutAction(const char* action);

// Tracks which settlement/army and tab mode each scrollable settlement/mercenary UI card frame
// last displayed, so repopulating the same list (after queuing or cancelling a unit or building)
// keeps the player's scroll row instead of snapping back to row 0, while switching settlements,
// changing tabs, or closing the scroll resets cleanly to the top.
class ScrollPreserveTracker {
 public:
  static constexpr size_t kMaxFrames = 8;

  struct Decision {
    bool preserve = false;
    int32_t saved_row = 0;
  };

  Decision BeginPopulate(const void* frame, const void* entity, int32_t mode,
                         uint32_t card_count_before, int32_t current_row);
  // Clamped row to apply after repopulation, or -1 if no SetValue call is needed.
  static int32_t TargetRowAfterPopulate(const Decision& decision, bool slider_visible,
                                        int32_t slider_max, bool zeroed_before_orig);
  void Invalidate(const void* frame);
  void Reset();

 private:
  struct Entry {
    const void* frame = nullptr;
    const void* entity = nullptr;
    int32_t mode = 0;
    bool valid = false;
  };
  Entry entries_[kMaxFrames]{};
  size_t next_evict_ = 0;
};

}  // namespace mfmtw::qol
