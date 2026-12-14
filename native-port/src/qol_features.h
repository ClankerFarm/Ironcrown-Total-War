#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mfmtw::qol {

struct Config {
  bool wasd = false;
  bool cmd_drag = false;
  // MFMTW_DRAG_ROTATE_OPTION: Option (Alt) is the formation rotate modifier and
  // Control stays the game's normal Control; otherwise Control rotates and
  // Option takes over the game's Control actions.
  bool drag_rotate_option = false;
  bool expanded_console = false;
  bool fps_overlay = false;
  bool health_bars = true;     // MFMTW_HEALTH_BARS=0 turns off unit card health bars
  bool owned_territory_vision = false;
  bool improved_camera = false;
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
  bool unlimited_men = false;
  bool battle_speed_12x = false;  // MFMTW_BATTLE_SPEED_12X: battle fast-forward steps on to 12x
  bool clear_formation_markers = false;  // MFMTW_CLEAR_FORMATION_MARKERS: solid bright non-flickering Spacebar/drag markers
  bool run_by_default = false;    // MFMTW_RUN_DEFAULT: battle move orders run (hold Ctrl to walk)
  bool garrisons = false;      // MFMTW_GARRISONS: automatic settlement garrisons
  bool garrison_all = false;   // MFMTW_GARRISON_SCOPE=all: every faction, not just the player
  int replenish = 0;           // MFMTW_REPLENISH: 0 off, 1 slow, 2 normal, 3 fast
  bool replenish_all = false;  // MFMTW_REPLENISH_SCOPE=all
  bool diagnostic_log = false; // MFMTW_DIAGNOSTIC_LOG: verbose structured diagnostics for issue reports
  bool extended_compat = true; // MFMTW_COMPAT_MODE=standard disables binary limit extenders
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
  // Modifier state the host reports at the time of the event (SDL_GetModState):
  // reliable even when a modifier's own key event was missed (focus changes).
  bool mod_cmd = false;
  bool mod_ctrl = false;
  bool mod_alt = false;
  bool mod_shift = false;
  // Context flags supplied by the runtime bridge:
  bool can_start_battle_drag = false;
  bool strat_camera_active = false;
  bool battle_camera_active = false;
  bool battle_fps_keyset = false;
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
                         bool option_rotates = false);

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
    MaxPopulation,
    FinishBuildings,      // <settlement>: the whole construction queue (vanilla process_cq)
    FinishRecruitment,    // <settlement>: the whole recruitment queue (vanilla process_rq)
    FinishQueues,         // <settlement>: both queues
    Diplomacy,            // stance (a, b): allied / neutral / war (vanilla diplomatic_stance)
    StanceAll,            // stance [faction] with every other faction
    Yesman,               // AI always accepts the player's proposals (vanilla force_diplomacy)
    ForwardVanilla,       // `vanilla`: another command line, run as typed (annex, reveal_map, ...)
    ListFactions,
    GarrisonInfo,         // garrison_info <settlement>: its garrison now and planned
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


// Runtime callbacks wired into recomp::GameConfig (implemented in qol_runtime_bridge.cpp).
void FilterDInputKeyboard(uint8_t keys[256]);

bool FilterSdlEvent(void* sdl_event);
// Called by the runtime every 250 ms of presented frames: sends delayed synthetic input.
void OnFrame();

struct FormationDragSnapshot {
  FormationDragMode mode = FormationDragMode::None;
  bool release_pending = false;
  bool cancel_pending = false;
  bool shift_down = false;
  bool option_rotate_held = false;
  float rotate_dx = 0.0f;
};

// Implemented in qol_runtime_bridge.cpp, consumed by battle hooks in qol_console_hook.cpp.
FormationDragSnapshot ConsumeFormationDragInput();
void ConsumeStratCameraInput(bool* q_down, bool* e_down, float* mmb_dx, bool* reset_yaw);

// Implemented in qol_runtime_bridge.cpp: Control is held (walk instead of the default run).
bool IsWalkModifierHeld();

// Implemented in qol_runtime_bridge.cpp: Space is physically held (the battle
// "show destinations" view; also reset when the window loses focus).
bool IsSpaceHeld();

// Battle speed (12x option). The stock battle speeds are 0, 1, 2 and 6.
inline constexpr float kStockMaxBattleSpeed = 6.0f;
inline constexpr float kExtendedMaxBattleSpeed = 12.0f;
inline constexpr float kBattleSpeedFineStep = 0.1f;
// The speed a set request becomes: a 6x request while already at 6x or
// faster (and not paused) is 12x, so Ultra Fast-Forward steps 1 -> 6 -> 12.
float ExtendedBattleSpeedRequest(float requested, float current, bool paused);
// The speed Accelerate (Page Up) moves to from `current` once the stock
// table (max 6x) is exhausted, or a negative value to leave it to the game.
float ExtendedBattleSpeedAccel(float current, bool fine_step);

// Implemented in qol_console_hook.cpp, queried by qol_runtime_bridge.cpp.
bool CanStartBattleFormationDrag();
bool IsBattleActive();

}  // namespace mfmtw::qol
