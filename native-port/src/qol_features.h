#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mfmtw::qol {

struct Config {
  bool wasd = false;
  bool cmd_drag = false;
  bool expanded_console = false;
  bool fps_overlay = false;
  bool health_bars = true;     // MFMTW_HEALTH_BARS=0 turns off unit card health bars
  bool fast_campaign_turns = false;
  bool owned_territory_vision = false;
  bool improved_camera = false;
  bool improved_campaign_ai = false;
  std::string campaign_ai_xml;
  bool improved_battle_ai = false;
  std::string formations_ai_txt;
  std::string pathfinding_txt;
  bool easy_nightfight = false;
  bool garrisons = false;      // MFMTW_GARRISONS: automatic settlement garrisons
  bool garrison_all = false;   // MFMTW_GARRISON_SCOPE=all: every faction, not just the player
  int replenish = 0;           // MFMTW_REPLENISH: 0 off, 1 slow, 2 normal, 3 fast
  bool replenish_all = false;  // MFMTW_REPLENISH_SCOPE=all
};

void InitFromEnv();
const Config& GetConfig();
void SetConfigForTest(const Config& cfg);

// Filters a 256-byte DirectInput8 keyboard state buffer (DIK_* scancodes).
// Kept as a safety net; primary WASD remapping happens in TransformInputEvent
// so both Win32 (hotkeys like Diplomacy 'D') and DirectInput8 see arrow keys.
void FilterDInputKeyboardState(uint8_t keys[256], bool text_input_active);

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
  // Modifier state the host reports at the time of the event (SDL_GetModState):
  // reliable even when a modifier's own key event was missed (focus changes).
  bool mod_cmd = false;
  bool mod_alt = false;
};

// SDL3 scancode/button constants used by TransformInputEvent (verified via static_assert).
inline constexpr uint32_t kScancodeA = 4;
inline constexpr uint32_t kScancodeD = 7;
inline constexpr uint32_t kScancodeS = 22;
inline constexpr uint32_t kScancodeW = 26;
inline constexpr uint32_t kScancodeRight = 79;
inline constexpr uint32_t kScancodeLeft = 80;
inline constexpr uint32_t kScancodeDown = 81;
inline constexpr uint32_t kScancodeUp = 82;
inline constexpr uint32_t kScancodeLCtrl = 224;
inline constexpr uint32_t kScancodeLAlt = 226;
inline constexpr uint32_t kScancodeLGui = 227;
inline constexpr uint32_t kScancodeRCtrl = 228;
inline constexpr uint32_t kScancodeRAlt = 230;
inline constexpr uint32_t kScancodeRGui = 231;

inline constexpr uint8_t kMouseButtonLeft = 1;
inline constexpr uint8_t kMouseButtonRight = 3;
inline constexpr uint32_t kMouseMaskLeft = 1u << 0;
inline constexpr uint32_t kMouseMaskRight = 1u << 2;

struct InputFilterState {
  bool ctrl_left_down = false;
  bool ctrl_right_down = false;
  bool alt_left_down = false;
  bool alt_right_down = false;
  bool cmd_left_down = false;
  bool cmd_right_down = false;
  bool left_as_right_active = false;
  // Command + left drag: the press is held back and the release becomes a
  // right-button press at the release point (the bridge sends the matching
  // right-button release a couple of frames later).
  bool cmd_move_active = false;
  bool pending_right_up = false;
  uint8_t wasd_remapped_mask = 0;  // bit 0=W, 1=A, 2=S, 3=D

  bool ctrl_down() const { return ctrl_left_down || ctrl_right_down; }
  bool alt_down() const { return alt_left_down || alt_right_down; }
  bool cmd_down() const { return cmd_left_down || cmd_right_down; }
};

// Transforms WASD -> Arrow keys (blocking conflicting Win32 letter hotkeys
// like Diplomacy 'D' / Withdraw 'W') and Command/Option + Left-Drag ->
// Right-Drag (Medieval II moves and turns formations with the right button).
// Command key events are consumed while the drag remap is on (they would reach
// the game as Windows keys); while a remapped drag is held the game must see
// no Alt (left_as_right_active: the bridge hides it). Returns true if the
// caller should consume the event.
bool TransformInputEvent(InputEvent& ev, InputFilterState& state,
                         bool wasd_enabled, bool cmd_drag_enabled,
                         bool text_input_active);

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

}  // namespace mfmtw::qol
