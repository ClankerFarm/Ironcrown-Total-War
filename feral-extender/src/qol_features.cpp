#include "qol_features.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>

namespace mfmtw::qol {

namespace {

Config g_cfg{};

bool EnvFlag(const char* name) {
  const char* v = std::getenv(name);
  return v && (*v == '1' || *v == 'y' || *v == 'Y' || *v == 't' || *v == 'T');
}

bool EnvFlagDefault(const char* name, bool def) {
  const char* v = std::getenv(name);
  if (!v || !*v) return def;
  return *v != '0' && *v != 'n' && *v != 'N' && *v != 'f' && *v != 'F';
}

std::string ToLower(std::string s) {
  for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return s;
}

bool ParseInt64(const std::string& s, int64_t* out) {
  if (s.empty()) return false;
  char* end = nullptr;
  long long v = std::strtoll(s.c_str(), &end, 10);
  if (!end || *end != '\0') return false;
  *out = static_cast<int64_t>(v);
  return true;
}

std::vector<std::string> TokenizeCommand(const std::string& line) {
  // Commas separate arguments too, as in the stock console (add_money england, 2000).
  auto is_sep = [](char c) { return c == ',' || std::isspace(static_cast<unsigned char>(c)); };
  std::vector<std::string> tokens;
  size_t i = 0;
  const size_t n = line.size();
  while (i < n) {
    while (i < n && is_sep(line[i])) ++i;
    if (i >= n) break;
    if (line[i] == '"' || line[i] == '\'') {
      char quote = line[i++];
      size_t start = i;
      while (i < n && line[i] != quote) ++i;
      tokens.push_back(line.substr(start, i - start));
      if (i < n && line[i] == quote) ++i;
    } else {
      size_t start = i;
      while (i < n && !is_sep(line[i])) ++i;
      tokens.push_back(line.substr(start, i - start));
    }
  }
  return tokens;
}

// DIK scancodes (DirectInput8)
constexpr uint8_t kDikQ = 0x10;
constexpr uint8_t kDikW = 0x11;
constexpr uint8_t kDikE = 0x12;
constexpr uint8_t kDikLCtrl = 0x1D;
constexpr uint8_t kDikA = 0x1E;
constexpr uint8_t kDikS = 0x1F;
constexpr uint8_t kDikD = 0x20;
constexpr uint8_t kDikLAlt = 0x38;
constexpr uint8_t kDikNumpad1 = 0x4F;
constexpr uint8_t kDikNumpad3 = 0x51;
constexpr uint8_t kDikRCtrl = 0x9D;
constexpr uint8_t kDikRAlt = 0xB8;
constexpr uint8_t kDikUp = 0xC8;
constexpr uint8_t kDikLeft = 0xCB;
constexpr uint8_t kDikRight = 0xCD;
constexpr uint8_t kDikDown = 0xD0;

// Battle camera (default keyset). In play, the keys the default keyset gives
// to Left / Right move the camera sideways and Numpad 1 / 3 turn it, so Q / E
// (turn) go out as Numpad 1 / 3 and A / D (move sideways) as Left / Right.
constexpr uint32_t kBattleRotateLeft = kScancodeKp1;
constexpr uint32_t kBattleRotateRight = kScancodeKp3;
constexpr uint32_t kBattleStrafeLeft = kScancodeLeft;
constexpr uint32_t kBattleStrafeRight = kScancodeRight;
constexpr uint8_t kDikBattleRotateLeft = kDikNumpad1;
constexpr uint8_t kDikBattleRotateRight = kDikNumpad3;
constexpr uint8_t kDikBattleStrafeLeft = kDikLeft;
constexpr uint8_t kDikBattleStrafeRight = kDikRight;

bool MapWasdScancode(uint32_t scancode, bool battle_strafe,
                     uint32_t* out_scancode, uint8_t* out_bit, uint8_t* out_idx) {
  switch (scancode) {
    case kScancodeW: *out_scancode = kScancodeUp; *out_bit = 1u << 0; *out_idx = 0; return true;
    case kScancodeA:
      *out_scancode = battle_strafe ? kBattleStrafeLeft : kScancodeLeft;
      *out_bit = 1u << 1; *out_idx = 1; return true;
    case kScancodeS: *out_scancode = kScancodeDown; *out_bit = 1u << 2; *out_idx = 2; return true;
    case kScancodeD:
      *out_scancode = battle_strafe ? kBattleStrafeRight : kScancodeRight;
      *out_bit = 1u << 3; *out_idx = 3; return true;
    default: return false;
  }
}

}  // namespace

void InitFromEnv() {
  g_cfg = Config{};
  g_cfg.m2ex_mode = EnvFlag("MFMTW_M2EX_MODE");

  // Extra flags (strictly off unless explicitly requested).
  g_cfg.wasd = EnvFlag("MFMTW_WASD");
  g_cfg.cmd_drag = EnvFlag("MFMTW_CMD_DRAG");
  g_cfg.drag_rotate_option = EnvFlag("MFMTW_DRAG_ROTATE_OPTION");
  g_cfg.expanded_console = EnvFlag("MFMTW_EXPANDED_CONSOLE");
  g_cfg.fps_overlay = EnvFlag("MFMTW_FPS_OVERLAY");
  g_cfg.session_timer = EnvFlag("MFMTW_SESSION_TIMER");
  g_cfg.fps_limit = 0;
  if (const char* v = std::getenv("MFMTW_FPS_LIMIT"); v && *v) {
    const int n = std::atoi(v);
    g_cfg.fps_limit = (n >= 10 && n <= 1000) ? n : 0;
  }
  g_cfg.health_bars = false;
  if (const char* v = std::getenv("MFMTW_HEALTH_BARS")) {
    g_cfg.health_bars = (*v == '1' || *v == 'y' || *v == 'Y' || *v == 't' || *v == 'T');
  }
  g_cfg.unit_kill_counts = EnvFlag("MFMTW_UNIT_KILL_COUNTS");
  g_cfg.no_heavy_fog = EnvFlag("MFMTW_NO_HEAVY_FOG");
  g_cfg.owned_territory_vision = EnvFlag("MFMTW_OWNED_TERRITORY_VISION");
  g_cfg.group_army_cards = EnvFlag("MFMTW_GROUP_ARMY_CARDS");
  g_cfg.reshape_groups = EnvFlag("MFMTW_RESHAPE_GROUPS");
  g_cfg.run_by_default = EnvFlag("MFMTW_RUN_DEFAULT");
  g_cfg.battle_speed_12x = EnvFlag("MFMTW_BATTLE_SPEED_12X");
  g_cfg.clear_formation_markers = EnvFlag("MFMTW_CLEAR_FORMATION_MARKERS");
  g_cfg.no_event_cutscenes = EnvFlag("MFMTW_NO_EVENT_CUTSCENES");
  g_cfg.no_adoption_offers = EnvFlag("MFMTW_NO_ADOPTION_OFFERS");
  g_cfg.always_allow_deployment = EnvFlag("MFMTW_ALWAYS_ALLOW_DEPLOYMENT");
  g_cfg.tactical_zoom = EnvFlag("MFMTW_TACTICAL_ZOOM");
  g_cfg.free_battle_camera = EnvFlag("MFMTW_FREE_BATTLE_CAMERA");
  g_cfg.free_look = EnvFlag("MFMTW_FREE_LOOK");
  g_cfg.no_camera_tilt = EnvFlag("MFMTW_NO_CAMERA_TILT");
  g_cfg.hide_battle_hud = EnvFlag("MFMTW_HIDE_BATTLE_HUD");
  g_cfg.battle_ai_control = EnvFlag("MFMTW_BATTLE_AI_CONTROL");
  g_cfg.ai_always_attacks = EnvFlag("MFMTW_AI_ALWAYS_ATTACKS");
  g_cfg.skip_intro_movies = EnvFlag("MFMTW_SKIP_INTRO_MOVIES");
  g_cfg.unlimited_men = EnvFlag("MFMTW_UNLIMITED_MEN");
  g_cfg.enhanced_graphics = EnvFlag("MFMTW_ENHANCED_GRAPHICS");
  g_cfg.blood_pools = EnvFlag("MFMTW_BLOOD_POOLS");
  g_cfg.garrisons = EnvFlag("MFMTW_GARRISONS");
  {
    const char* scope = std::getenv("MFMTW_GARRISON_SCOPE");
    g_cfg.garrison_all = scope && std::strcmp(scope, "all") == 0;
  }
  g_cfg.replenish = 0;
  if (const char* r = std::getenv("MFMTW_REPLENISH"); r && *r >= '0' && *r <= '3') {
    g_cfg.replenish = *r - '0';
  }
  {
    const char* scope = std::getenv("MFMTW_REPLENISH_SCOPE");
    g_cfg.replenish_all = scope && std::strcmp(scope, "all") == 0;
  }
  g_cfg.windowed = EnvFlag("MFMTW_WINDOWED");
  g_cfg.viewport_fix = EnvFlagDefault("MFMTW_VIEWPORT_FIX", true);
  g_cfg.viewport_only = EnvFlag("MFMTW_VIEWPORT_ONLY");
  g_cfg.diagnostic_log = EnvFlag("MFMTW_DIAGNOSTIC_LOG");

  if (!g_cfg.m2ex_mode) {
    // Extras-only mode: force all M2EX-only fields strictly off.
    g_cfg.extended_compat = false;
    g_cfg.extended_limits = false;
    g_cfg.extended_regions = false;
    g_cfg.extended_factions = false;
    g_cfg.fix_pikemen = false;
    g_cfg.fix_two_handers = false;
    g_cfg.fix_gunpowder = false;
    g_cfg.improved_camera = false;
    g_cfg.unlock_all_factions = false;
    g_cfg.campaign_rotate_camera = false;
    g_cfg.improved_campaign_ai = false;
    g_cfg.improved_battle_ai = false;
    g_cfg.universal_armour = false;
    g_cfg.pop_on_disband = false;
    g_cfg.easy_nightfight = false;
    g_cfg.battle_speed_12x = false;
    g_cfg.cmd_drag = false;
    g_cfg.drag_rotate_option = false;
    g_cfg.campaign_ai_xml.clear();
    g_cfg.formations_ai_txt.clear();
    g_cfg.pathfinding_txt.clear();
  } else {
    // M2EX Mode: read MFMTW_COMPAT_MODE (default true under M2EX Mode).
    g_cfg.extended_compat = true;
    if (const char* cm = std::getenv("MFMTW_COMPAT_MODE"); cm && *cm) {
      const std::string lower = ToLower(cm);
      if (lower == "standard" || lower == "0" || lower == "off" || lower == "safe") {
        g_cfg.extended_compat = false;
      } else if (lower == "extended" || lower == "1" || lower == "on") {
        g_cfg.extended_compat = true;
      }
    }
    // M2EX baseline defaults ON (still honoring explicit =0 or =1 overrides).
    g_cfg.fix_pikemen = EnvFlagDefault("MFMTW_FIX_PIKEMEN", true);
    g_cfg.fix_two_handers = EnvFlagDefault("MFMTW_FIX_TWO_HANDERS", true);
    g_cfg.fix_gunpowder = EnvFlagDefault("MFMTW_FIX_GUNPOWDER", true);
    g_cfg.improved_camera = EnvFlagDefault("MFMTW_IMPROVED_CAMERA", true);
    g_cfg.unlock_all_factions = EnvFlagDefault("MFMTW_UNLOCK_ALL_FACTIONS", false);
    g_cfg.campaign_rotate_camera = EnvFlagDefault("MFMTW_CAMPAIGN_ROTATE_CAMERA", true);
    g_cfg.improved_campaign_ai = EnvFlagDefault("MFMTW_IMPROVED_CAMPAIGN_AI", true);
    g_cfg.improved_battle_ai = EnvFlagDefault("MFMTW_IMPROVED_BATTLE_AI", true);
    g_cfg.universal_armour = EnvFlagDefault("MFMTW_UNIVERSAL_ARMOUR", true);
    g_cfg.pop_on_disband = EnvFlagDefault("MFMTW_POP_ON_DISBAND", false);
    g_cfg.easy_nightfight = EnvFlagDefault("MFMTW_EASY_NIGHTFIGHT", false);
    g_cfg.battle_speed_12x = EnvFlagDefault("MFMTW_BATTLE_SPEED_12X", true);
    g_cfg.cmd_drag = EnvFlagDefault("MFMTW_CMD_DRAG", true);

    if (const char* p = std::getenv("MFMTW_CAMPAIGN_AI_XML"); p && *p) {
      g_cfg.campaign_ai_xml = p;
    } else {
      g_cfg.campaign_ai_xml.clear();
    }
    if (const char* p = std::getenv("MFMTW_FORMATIONS_AI_TXT"); p && *p) {
      g_cfg.formations_ai_txt = p;
    } else {
      g_cfg.formations_ai_txt.clear();
    }
    if (const char* p = std::getenv("MFMTW_PATHFINDING_TXT"); p && *p) {
      g_cfg.pathfinding_txt = p;
    } else {
      g_cfg.pathfinding_txt.clear();
    }
    g_cfg.extended_limits = EnvFlag("MFMTW_EXTENDED_LIMITS");
    g_cfg.extended_regions = EnvFlag("MFMTW_EXTENDED_REGIONS");
    g_cfg.extended_factions = EnvFlag("MFMTW_EXTENDED_FACTIONS");
  }

  std::fprintf(stderr, "qol: m2ex_mode=%s garrisons=%s (%s) replenish=%d (%s) diagnostic_log=%s\n",
               g_cfg.m2ex_mode ? "on" : "off",
               g_cfg.garrisons ? "on" : "off",
               g_cfg.garrison_all ? "all factions" : "player only", g_cfg.replenish,
               g_cfg.replenish_all ? "all factions" : "player only",
               g_cfg.diagnostic_log ? "on" : "off");
  std::fprintf(stderr, "qol: wasd=%s cmd_drag=%s expanded_console=%s fps_overlay=%s fps_limit=%d health_bars=%s owned_vision=%s improved_cam=%s improved_ai=%s battle_ai=%s nightfight=%s\n",
               g_cfg.wasd ? "on" : "off",
               g_cfg.cmd_drag ? "on" : "off",
               g_cfg.expanded_console ? "on" : "off",
               g_cfg.fps_overlay ? "on" : "off",
               g_cfg.fps_limit,
               g_cfg.health_bars ? "on" : "off",
               g_cfg.owned_territory_vision ? "on" : "off",
               g_cfg.improved_camera ? "on" : "off",
               g_cfg.improved_campaign_ai ? "on" : "off",
               g_cfg.improved_battle_ai ? "on" : "off",
               g_cfg.easy_nightfight ? "on" : "off");
  std::fprintf(stderr, "qol: campaign_rotate=%s universal_armour=%s pop_disband=%s no_cutscenes=%s always_deploy=%s tac_zoom=%s free_cam=%s hide_hud=%s ai_ctrl=%s skip_intro=%s unlimited_men=%s no_adoption=%s no_heavy_fog=%s kill_counts=%s no_cam_tilt=%s unlock_factions=%s free_look=%s ai_always_attacks=%s\n",
               g_cfg.campaign_rotate_camera ? "on" : "off",
               g_cfg.universal_armour ? "on" : "off",
               g_cfg.pop_on_disband ? "on" : "off",
               g_cfg.no_event_cutscenes ? "on" : "off",
               g_cfg.always_allow_deployment ? "on" : "off",
               g_cfg.tactical_zoom ? "on" : "off",
               g_cfg.free_battle_camera ? "on" : "off",
               g_cfg.hide_battle_hud ? "on" : "off",
               g_cfg.battle_ai_control ? "on" : "off",
               g_cfg.skip_intro_movies ? "on" : "off",
               g_cfg.unlimited_men ? "on" : "off",
               g_cfg.no_adoption_offers ? "on" : "off",
               g_cfg.no_heavy_fog ? "on" : "off",
               g_cfg.unit_kill_counts ? "on" : "off",
               g_cfg.no_camera_tilt ? "on" : "off",
               g_cfg.unlock_all_factions ? "on" : "off",
               g_cfg.free_look ? "on" : "off",
               g_cfg.ai_always_attacks ? "on" : "off");
  std::fprintf(stderr, "qol: battle_speed_12x=%s clear_markers=%s run_by_default=%s drag_rotate_key=%s compat_mode=%s extended_limits=%s ext_regions=%s ext_factions=%s fix_pike=%s fix_2h=%s fix_gun=%s\n",
               g_cfg.battle_speed_12x ? "on" : "off",
               g_cfg.clear_formation_markers ? "on" : "off",
               g_cfg.run_by_default ? "on" : "off",
               g_cfg.drag_rotate_option ? "option" : "control",
               g_cfg.extended_compat ? "extended" : "standard",
               g_cfg.extended_limits ? "on" : "off",
               g_cfg.extended_regions ? "on" : "off",
               g_cfg.extended_factions ? "on" : "off",
               g_cfg.fix_pikemen ? "on" : "off",
               g_cfg.fix_two_handers ? "on" : "off",
               g_cfg.fix_gunpowder ? "on" : "off");
  std::fprintf(stderr, "qol: enhanced_graphics=%s blood_pools=%s\n",
               g_cfg.enhanced_graphics ? "on" : "off",
               g_cfg.blood_pools ? "on" : "off");
}

const Config& GetConfig() { return g_cfg; }

void SetConfigForTest(const Config& cfg) { g_cfg = cfg; }

void DiagLog(const char* category, const char* fmt, ...) {
  if (!g_cfg.diagnostic_log) return;
  static const auto start = std::chrono::steady_clock::now();
  const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - start).count();
  char buf[1024];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  static std::mutex mu;
  std::lock_guard<std::mutex> lock(mu);
  std::fprintf(stderr, "[diag +%07lldms][%s] %s\n", static_cast<long long>(elapsed_ms),
               category ? category : "general", buf);
  std::fflush(stderr);
}

void FilterDInputKeyboardState(uint8_t keys[256], bool text_input_active,
                               bool strat_camera_active, bool battle_camera_active,
                               bool battle_fps_keyset) {
  if (text_input_active) return;
  if (g_cfg.campaign_rotate_camera && strat_camera_active) {
    keys[kDikQ] = 0;
    keys[kDikE] = 0;
  }
  const bool ctrl = (keys[kDikLCtrl] & 0x80) != 0 || (keys[kDikRCtrl] & 0x80) != 0;
  const bool alt = (keys[kDikLAlt] & 0x80) != 0 || (keys[kDikRAlt] & 0x80) != 0;
  if (ctrl || alt) return;

  const bool in_battle = battle_camera_active && !strat_camera_active;
  if (in_battle && battle_fps_keyset) return;

  auto remap = [&](uint8_t src, uint8_t dst) {
    if (keys[src] & 0x80) {
      keys[dst] |= 0x80;
      keys[src] = 0;
    }
  };
  // Q / E turn the battle camera, A / D move it sideways (see kBattleRotateLeft).
  if (in_battle && (g_cfg.m2ex_mode || g_cfg.wasd)) {
    remap(kDikQ, kDikBattleRotateLeft);
    remap(kDikE, kDikBattleRotateRight);
  }
  if (!g_cfg.wasd) return;
  remap(kDikW, kDikUp);
  remap(kDikS, kDikDown);
  remap(kDikA, in_battle ? kDikBattleStrafeLeft : kDikLeft);
  remap(kDikD, in_battle ? kDikBattleStrafeRight : kDikRight);
}

bool TransformInputEvent(InputEvent& ev, InputFilterState& state,
                         bool wasd_enabled, bool cmd_drag_enabled,
                         bool campaign_rotate_enabled, bool text_input_active,
                         bool option_rotates, bool m2ex_mode, bool free_look_enabled) {
  // With Control rotating (the default), physical Control and Option swap for
  // the guest so Option does the game's Control actions. With Option rotating,
  // both keys reach the game unchanged.
  const bool swap_ctrl_alt = cmd_drag_enabled && !option_rotates;
  switch (ev.kind) {
    case EventKind::FocusLost: {
      const bool cancel = (state.battle_drag_mode != FormationDragMode::None) ||
                          state.battle_drag_cancel_pending;
      state = {};
      state.battle_drag_cancel_pending = cancel;
      break;
    }
    case EventKind::KeyDown:
    case EventKind::KeyUp: {
      const bool down = (ev.kind == EventKind::KeyDown);
      if (ev.scancode == kScancodeLCtrl) {
        state.ctrl_left_down = down;
        if (swap_ctrl_alt) ev.scancode = kScancodeLAlt;
      } else if (ev.scancode == kScancodeRCtrl) {
        state.ctrl_right_down = down;
        if (swap_ctrl_alt) ev.scancode = kScancodeRAlt;
      } else if (ev.scancode == kScancodeLAlt) {
        state.alt_left_down = down;
        if (swap_ctrl_alt) ev.scancode = kScancodeLCtrl;
      } else if (ev.scancode == kScancodeRAlt) {
        state.alt_right_down = down;
        if (swap_ctrl_alt) ev.scancode = kScancodeRCtrl;
      } else if (ev.scancode == kScancodeLGui) {
        state.cmd_left_down = down;
        if (cmd_drag_enabled) return true;
      } else if (ev.scancode == kScancodeRGui) {
        state.cmd_right_down = down;
        if (cmd_drag_enabled) return true;
      } else if (down && ev.scancode == kScancodeEscape &&
                 state.battle_drag_mode != FormationDragMode::None) {
        state.battle_drag_mode = FormationDragMode::None;
        state.battle_drag_release_pending = false;
        state.battle_drag_cancel_pending = true;
        return true;
      } else if (ev.scancode == kScancodeQ &&
                 ((campaign_rotate_enabled && ev.strat_camera_active && !text_input_active) ||
                  (!down && state.strat_q_down))) {
        state.strat_q_down = down;
        return true;
      } else if (ev.scancode == kScancodeE &&
                 ((campaign_rotate_enabled && ev.strat_camera_active && !text_input_active) ||
                  (!down && state.strat_e_down))) {
        state.strat_e_down = down;
        return true;
      } else if (down && ev.scancode == kScancodeHome &&
                 campaign_rotate_enabled && ev.strat_camera_active && !text_input_active) {
        state.strat_reset_yaw = true;
        return true;
      } else if (ev.scancode == kScancodeQ || ev.scancode == kScancodeE) {
        // Battle camera (non-FPS keyset): Q / E are sent as the keys that turn it.
        const bool is_q = ev.scancode == kScancodeQ;
        const uint8_t bit = is_q ? 1u : 2u;
        const uint32_t arrow = is_q ? kBattleRotateLeft : kBattleRotateRight;
        if (down) {
          if ((m2ex_mode || wasd_enabled) &&
              ev.battle_camera_active && !ev.strat_camera_active && !ev.battle_fps_keyset &&
              !text_input_active && !state.ctrl_down() && !state.alt_down() && !state.cmd_down()) {
            state.battle_qe_mask |= bit;
            ev.scancode = arrow;
          }
        } else if (state.battle_qe_mask & bit) {
          state.battle_qe_mask &= static_cast<uint8_t>(~bit);
          ev.scancode = arrow;
        }
      } else {
        uint32_t mapped = 0;
        uint8_t bit = 0;
        uint8_t idx = 0;
        const bool in_battle = ev.battle_camera_active && !ev.strat_camera_active;
        if (MapWasdScancode(ev.scancode, in_battle, &mapped, &bit, &idx)) {
          if (down) {
            if (wasd_enabled && !(in_battle && ev.battle_fps_keyset) && !text_input_active &&
                !state.ctrl_down() && !state.alt_down() && !state.cmd_down()) {
              state.wasd_remapped_mask |= bit;
              state.wasd_remapped_scancode[idx] = mapped;
              ev.scancode = mapped;
            }
          } else {
            if (state.wasd_remapped_mask & bit) {
              state.wasd_remapped_mask &= static_cast<uint8_t>(~bit);
              ev.scancode = state.wasd_remapped_scancode[idx] ? state.wasd_remapped_scancode[idx]
                                                              : mapped;
              state.wasd_remapped_scancode[idx] = 0;
            }
          }
        }
      }
      break;
    }
    case EventKind::MouseButtonDown:
      if (ev.has_button_modifiers) {
        if (!ev.mod_cmd) state.cmd_left_down = state.cmd_right_down = false;
        if (!ev.mod_ctrl) state.ctrl_left_down = state.ctrl_right_down = false;
        if (!ev.mod_alt) state.alt_left_down = state.alt_right_down = false;
        // A new physical press cannot belong to the previous gesture.
        // Never eat its release as the end of an abandoned drag.
        if (ev.button == kMouseButtonLeft && state.battle_drag_mode != FormationDragMode::None &&
            !ev.mod_cmd && !(option_rotates ? ev.mod_alt : ev.mod_ctrl)) {
          state.battle_drag_mode = FormationDragMode::None;
          state.battle_drag_cancel_pending = true;
          state.battle_drag_release_pending = false;
          state.battle_drag_rot_dx = 0;
        }
      }
      if (cmd_drag_enabled && ev.button == kMouseButtonLeft &&
          !text_input_active && ev.can_start_battle_drag) {
        if (state.cmd_down() || ev.mod_cmd) {
          state.battle_drag_mode = FormationDragMode::Translate;
          state.battle_drag_release_pending = false;
          state.battle_drag_cancel_pending = false;
          state.battle_drag_shift = ev.mod_shift;
          state.battle_drag_rot_dx = 0.0f;
          return true;
        }
        if (state.rotate_mod_down(option_rotates) ||
            (option_rotates ? ev.mod_alt : ev.mod_ctrl)) {
          state.battle_drag_mode = FormationDragMode::Rotate;
          state.battle_drag_release_pending = false;
          state.battle_drag_cancel_pending = false;
          state.battle_drag_shift = ev.mod_shift;
          state.battle_drag_rot_dx = 0.0f;
          return true;
        }
      }
      if (ev.button == kMouseButtonRight &&
          state.battle_drag_mode != FormationDragMode::None &&
          !state.battle_drag_release_pending) {
        state.battle_drag_mode = FormationDragMode::None;
        state.battle_drag_release_pending = false;
        state.battle_drag_cancel_pending = true;
        return true;
      }
      if (free_look_enabled && ev.button == kMouseButtonMiddle && ev.free_look_camera &&
          !text_input_active) {
        if (state.battle_drag_mode != FormationDragMode::None) return true;
        state.free_look_held = true;
        state.free_look_press_ms = ev.time_ms;
        state.free_look_travel = 0.0f;
        return true;
      }
      if (campaign_rotate_enabled && ev.button == kMouseButtonMiddle &&
          ev.strat_camera_active && !text_input_active) {
        state.strat_mmb_down = true;
        return true;
      }
      break;
    case EventKind::MouseButtonUp:
      if (state.battle_drag_mode != FormationDragMode::None &&
          ev.button == kMouseButtonLeft) {
        state.battle_drag_release_pending = true;
        state.battle_drag_shift = ev.mod_shift;
        return true;
      }
      if (state.free_look_held && ev.button == kMouseButtonMiddle) {
        const bool tap = ev.time_ms <= state.free_look_press_ms + kFreeLookTapMs &&
                         state.free_look_travel < kFreeLookTapTravel;
        const bool second = tap && state.free_look_tap_ms != 0 &&
                            ev.time_ms <= state.free_look_tap_ms + kFreeLookDoubleTapMs;
        state.free_look_tap_ms = (tap && !second) ? ev.time_ms : 0;
        if (second) state.free_look_reset = true;
        state.free_look_held = false;
        return true;
      }
      if (state.strat_mmb_down && ev.button == kMouseButtonMiddle) {
        state.strat_mmb_down = false;
        return true;
      }
      break;
    case EventKind::MouseMotion:
      if (state.battle_drag_mode != FormationDragMode::None) {
        ev.state &= ~kMouseMaskLeft;
        if (state.battle_drag_mode == FormationDragMode::Translate &&
            (state.rotate_mod_down(option_rotates) ||
             (option_rotates ? ev.mod_alt : ev.mod_ctrl))) {
          state.battle_drag_rot_dx += static_cast<float>(ev.motion_xrel) + ev.motion_frac;
        }
      }
      if (state.free_look_held) {
        const float dx = static_cast<float>(ev.motion_xrel) + ev.motion_frac;
        state.free_look_dx += dx;
        state.free_look_dy += ev.motion_dy;
        state.free_look_travel += std::fabs(dx) + std::fabs(ev.motion_dy);
        return true;
      }
      if (state.strat_mmb_down) {
        state.strat_mmb_dx += static_cast<float>(ev.motion_xrel);
        return true;
      }
      break;
    case EventKind::TextInput:
      // WASD turned into arrows must not also type w/a/s/d (WM_CHAR).
      if (wasd_enabled && !text_input_active && state.wasd_remapped_mask != 0 &&
          (ev.text_char == 'w' || ev.text_char == 'a' || ev.text_char == 's' ||
           ev.text_char == 'd' || ev.text_char == 'W' || ev.text_char == 'A' ||
           ev.text_char == 'S' || ev.text_char == 'D'))
        return true;
      if (campaign_rotate_enabled && ev.strat_camera_active && !text_input_active &&
          (ev.text_char == 'q' || ev.text_char == 'Q' ||
           ev.text_char == 'e' || ev.text_char == 'E'))
        return true;
      // Q / E turned into battle camera rotation must not also type q / e.
      if (!text_input_active &&
          (((state.battle_qe_mask & 1u) && (ev.text_char == 'q' || ev.text_char == 'Q')) ||
           ((state.battle_qe_mask & 2u) && (ev.text_char == 'e' || ev.text_char == 'E'))))
        return true;
      break;
    case EventKind::Other:
      break;
  }
  return false;
}

void EndFreeLook(InputFilterState& state) {
  state.free_look_held = false;
  state.free_look_tap_ms = 0;
}

bool IsDragReleaseLost(bool left_button_down, uint64_t now_ms, uint64_t last_drag_event_ms,
                       uint64_t* up_since_ms) {
  if (left_button_down) {
    *up_since_ms = 0;
    return false;
  }
  if (*up_since_ms == 0) *up_since_ms = now_ms;
  return now_ms >= *up_since_ms + kDragReleaseLostMs &&
         now_ms >= last_drag_event_ms + kDragReleaseLostMs;
}

const char* DragStallName(DragStall s) {
  switch (s) {
    case DragStall::NoGround: return "no ground under pointer";
    case DragStall::PickNotFollowing: return "engine ground position not following pointer";
    case DragStall::PlacementRejected: return "formation does not fit here, held at the nearest spot that does";
    case DragStall::RotateModifier: return "rotate modifier held, position locked";
    case DragStall::None: break;
  }
  return "none";
}

DragStall DragStallDetector::Update(const DragStallSample& s) {
  DragStall cause = DragStall::None;
  if (s.position_locked) {
    cause = DragStall::RotateModifier;
  } else if (!s.ground_hit) {
    cause = DragStall::NoGround;
  } else if (!s.accepted) {
    cause = DragStall::PlacementRejected;
  } else if (current_ == DragStall::None || current_ == DragStall::PickNotFollowing) {
    // A healthy drag moves the ground position; one that stays put is only a stall if the
    // pointer keeps moving.
    if (std::fabs(s.ground_x - since_.ground_x) < 0.01f &&
        std::fabs(s.ground_z - since_.ground_z) < 0.01f)
      cause = DragStall::PickNotFollowing;
  }
  if (cause != current_) {
    current_ = cause;
    since_ = s;
    return DragStall::None;
  }
  if (cause == DragStall::None) {
    since_ = s;
    return DragStall::None;
  }
  const bool moved = std::abs(s.pointer_x - since_.pointer_x) >= kDragStallPointerPx ||
                     std::abs(s.pointer_y - since_.pointer_y) >= kDragStallPointerPx;
  if (!moved) {
    since_.now_ms = s.now_ms;  // The clock runs only once the pointer has left the spot.
    return DragStall::None;
  }
  if (s.now_ms < since_.now_ms + kDragStallMs ||
      (last_report_ms_ != 0 && s.now_ms < last_report_ms_ + kDragStallLogMs))
    return DragStall::None;
  last_report_ms_ = s.now_ms;
  return cause;
}

float ExtendedBattleSpeedRequest(float requested, float current, bool paused) {
  if (!paused && requested == kStockMaxBattleSpeed &&
      current >= kStockMaxBattleSpeed - 1e-3f)
    return kExtendedMaxBattleSpeed;
  return std::clamp(requested, 0.0f, kExtendedMaxBattleSpeed);
}

float ExtendedBattleSpeedAccel(float current_speed, bool paused, bool fine_step) {
  const float effective = paused ? 0.0f : std::max(current_speed, 0.0f);
  if (fine_step) {
    return std::clamp(effective + kBattleSpeedFineStep, kBattleSpeedFineStep,
                      kExtendedMaxBattleSpeed);
  }
  static constexpr float kPresets[] = {0.0f, 0.5f, 1.0f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 12.0f};
  for (float p : kPresets) {
    if (p > effective + 0.01f) return p;
  }
  return kExtendedMaxBattleSpeed;
}

float ExtendedBattleSpeedDecel(float current_speed, bool paused, bool fine_step) {
  if (paused) return 0.0f;
  if (fine_step) {
    const float next = current_speed - kBattleSpeedFineStep;
    return (next < 0.05f) ? 0.0f : std::clamp(next, 0.0f, kExtendedMaxBattleSpeed);
  }
  static constexpr float kPresetsDesc[] = {12.0f, 10.0f, 8.0f, 6.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.0f};
  for (float p : kPresetsDesc) {
    if (p < current_speed - 0.01f) return p;
  }
  return 0.0f;
}

namespace {

std::string Quote(const std::string& name) {
  return name.find(' ') == std::string::npos ? name : "\"" + name + "\"";
}

const char* StanceForCommand(const std::string& cmd) {
  if (cmd == "force_ally" || cmd == "make_alliance") return "allied";
  if (cmd == "force_peace" || cmd == "make_peace") return "neutral";
  if (cmd == "force_war" || cmd == "declare_war") return "war";
  return nullptr;
}

}  // namespace

ParsedExtraCommand ParseExtraConsoleCommand(const std::string& cmdline) {
  using K = ParsedExtraCommand::Kind;
  ParsedExtraCommand out;
  const std::vector<std::string> toks = TokenizeCommand(cmdline);
  if (toks.empty()) return out;

  const std::string cmd = ToLower(toks[0]);
  constexpr int64_t kMaxAmount = 2000000000LL;

  // Names with spaces (settlements) as the rest of the line.
  auto rest_of_line = [&](size_t from) {
    std::string s;
    for (size_t i = from; i < toks.size(); ++i) {
      if (!s.empty()) s += ' ';
      s += toks[i];
    }
    return s;
  };
  auto parse_opt_faction = [&](K kind, const char* usage) {
    out.kind = kind;
    if (toks.size() == 1) {
      out.valid = true;
    } else if (toks.size() == 2) {
      out.target = toks[1];
      out.valid = true;
    } else {
      out.error = usage;
    }
    return out;
  };
  auto parse_settlement = [&](K kind, const char* usage) {
    out.kind = kind;
    if (toks.size() < 2) {
      out.error = usage;
      return out;
    }
    out.target = rest_of_line(1);
    out.valid = true;
    return out;
  };
  auto forward = [&](std::string vanilla) {
    out.kind = K::ForwardVanilla;
    out.vanilla = std::move(vanilla);
    out.valid = true;
    return out;
  };

  if (cmd == "garrison_info")
    return parse_settlement(K::GarrisonInfo, "err: usage: garrison_info <settlement>");

  if (cmd == "extra_help" || cmd == "mfmtw_help") {
    out.kind = K::Help;
    out.valid = true;
    return out;
  }

  if (cmd == "add_money" || cmd == "set_money") {
    const bool is_set = (cmd == "set_money");
    out.kind = is_set ? K::SetMoney : K::AddMoney;
    if (toks.size() == 2 || toks.size() == 3) {
      int64_t val = 0;
      if (!ParseInt64(toks.back(), &val)) {
        out.error = "err: invalid amount (expected integer)";
        return out;
      }
      if (toks.size() == 3) out.target = toks[1];
      out.amount = std::clamp(val, -kMaxAmount, kMaxAmount);
      out.valid = true;
      return out;
    }
    out.error = is_set ? "err: usage: set_money [faction] <amount>"
                       : "err: usage: add_money [faction] <amount>";
    return out;
  }

  if (cmd == "add_population" || cmd == "add_pop") {
    out.kind = K::AddPopulation;
    if (toks.size() >= 3) {
      int64_t val = 0;
      if (!ParseInt64(toks.back(), &val)) {
        out.error = "err: invalid population amount (expected integer)";
        return out;
      }
      std::string settlement;
      for (size_t i = 1; i + 1 < toks.size(); ++i) {
        if (!settlement.empty()) settlement += ' ';
        settlement += toks[i];
      }
      out.target = std::move(settlement);
      out.amount = std::clamp(val, -kMaxAmount, kMaxAmount);
      out.valid = true;
      return out;
    }
    out.error = "err: usage: add_population <settlement> <amount>";
    return out;
  }

  if (cmd == "remove_unit_caps" || cmd == "refill_pools")
    return parse_opt_faction(K::RemoveUnitCaps, "err: usage: refill_pools [faction]");
  if (cmd == "finish_all_buildings" || cmd == "process_all_cq")
    return parse_opt_faction(K::FinishAllBuildings, "err: usage: finish_all_buildings [faction]");
  if (cmd == "finish_all_recruitment" || cmd == "process_all_rq")
    return parse_opt_faction(K::FinishAllRecruitment,
                             "err: usage: finish_all_recruitment [faction]");
  if (cmd == "refill_mp" || cmd == "reset_all_mp")
    return parse_opt_faction(K::RefillMp, "err: usage: refill_mp [faction]");
  if (cmd == "unlimited_movement" || cmd == "infinite_mp") {
    out.kind = K::UnlimitedMovement;
    out.target = toks.size() > 1 ? ToLower(toks[1]) : "toggle";
    out.valid = toks.size() == 1 || (toks.size() == 2 && (out.target == "on" || out.target == "off"));
    if (!out.valid) out.error = "err: usage: unlimited_movement";
    return out;
  }
  if (cmd == "always_win") {
    out.kind = K::AlwaysWin;
    out.target = toks.size() > 1 ? ToLower(toks[1]) : "toggle";
    out.valid = toks.size() == 1 || (toks.size() == 2 && (out.target == "on" || out.target == "off"));
    if (!out.valid) out.error = "err: usage: always_win";
    return out;
  }
  if (cmd == "movement_status") {
    out.kind = K::MovementStatus;
    out.valid = toks.size() == 1;
    if (!out.valid) out.error = "err: usage: movement_status";
    return out;
  }
  if (cmd == "max_population")
    return parse_opt_faction(K::MaxPopulation, "err: usage: max_population [faction]");
  if (cmd == "peace_all" || cmd == "ally_all" || cmd == "war_all") {
    parse_opt_faction(K::StanceAll, "err: usage: peace_all | ally_all | war_all [faction]");
    out.stance = cmd == "peace_all" ? "neutral" : cmd == "ally_all" ? "allied" : "war";
    return out;
  }
  if (cmd == "list_factions") {
    out.kind = K::ListFactions;
    out.valid = true;
    return out;
  }
  if (cmd == "build_all" || cmd == "finish_buildings" || cmd == "finish_cq")
    return parse_settlement(K::FinishBuildings, "err: usage: build_all <settlement>");
  if (cmd == "recruit_all" || cmd == "finish_recruitment" || cmd == "finish_rq")
    return parse_settlement(K::FinishRecruitment, "err: usage: recruit_all <settlement>");
  if (cmd == "build_everything")
    return parse_settlement(K::BuildEverything, "err: usage: build_everything <settlement>");
  if (cmd == "recruit_everything")
    return parse_settlement(K::RecruitEverything, "err: usage: recruit_everything <settlement>");
  if (cmd == "finish_queues")
    return parse_settlement(K::FinishQueues, "err: usage: finish_queues <settlement>");
  if (cmd == "annex") {
    if (toks.size() < 2) {
      out.kind = K::ForwardVanilla;
      out.error = "err: usage: annex <settlement> (it becomes yours)";
      return out;
    }
    return forward("capture_settlement " + Quote(rest_of_line(1)));
  }
  if (cmd == "reveal_map") return forward("toggle_fow");
  if (cmd == "master_spies") return forward("toggle_perfect_spy");
  if (cmd == "fast_ai") {
    // The game keeps the speed in a signed byte: 128 and up would turn negative.
    int64_t mult = 64;
    if (toks.size() > 2 || (toks.size() == 2 && !ParseInt64(toks[1], &mult)) || mult < 1 ||
        mult > 127) {
      out.kind = K::ForwardVanilla;
      out.error = "err: usage: fast_ai [1..127] (default 64)";
      return out;
    }
    return forward("ai_turn_speed " + std::to_string(mult));
  }
  if (cmd == "tdebug") {
    out.kind = K::Tdebug;
    out.target = toks.size() > 1 ? ToLower(toks[1]) : "";
    out.valid = toks.size() == 1 ||
                (toks.size() == 2 && (out.target == "on" || out.target == "off"));
    if (!out.valid) out.error = "err: usage: tdebug [on|off]";
    return out;
  }
  if (cmd == "yesman") {
    out.kind = K::Yesman;
    const std::string arg = toks.size() > 1 ? ToLower(toks[1]) : "on";
    const bool off = arg == "off" || arg == "0" || arg == "false" || arg == "no";
    const bool on = arg == "on" || arg == "1" || arg == "true" || arg == "yes";
    out.vanilla = off ? "force_diplomacy off" : "force_diplomacy accept";
    out.valid = toks.size() <= 2 && (on || off);
    if (!out.valid) out.error = "err: usage: yesman [on|off]";
    return out;
  }
  if (const char* stance = StanceForCommand(cmd)) {
    out.kind = K::Diplomacy;
    out.stance = stance;
    if (toks.size() == 2 || toks.size() == 3) {
      out.target = toks[1];
      if (toks.size() == 3) out.target2 = toks[2];
      out.valid = true;
    } else {
      out.error = "err: usage: " + cmd + " <faction> [other_faction] (default: you)";
    }
    return out;
  }

  return out;
}

int AlwaysWinSide(bool attacker_human, bool defender_human, bool already_forced) {
  if (already_forced || attacker_human == defender_human) return -1;
  return attacker_human ? 1 : 0;
}

const std::vector<std::string>& ExtraHelpLines() {
  static const std::vector<std::string> lines = {
      "-- Ironcrown Feral: expanded console --",
      "Treasury: add_money [faction] <amt> | set_money [faction] <amt> (no 40k cap)",
      "Settlements: build_all <sett> | recruit_all <sett> | finish_queues <sett>",
      "Testing: build_everything <sett> | recruit_everything <sett> (free, all it can have)",
      "Realm-wide: finish_all_buildings [faction] | finish_all_recruitment [faction]",
      "People: add_population <sett> <amt> | max_population [faction] | refill_pools [faction]",
      "Movement: refill_mp [faction] | unlimited_movement | movement_status",
      "Battles: always_win (you win every auto battle)",
      "Diplomacy: force_ally | force_peace | force_war <faction> [other]",
      "Diplomacy: ally_all | peace_all | war_all [faction] | yesman [on|off]",
      "Conquest: annex <settlement> (it becomes yours)",
      "World: reveal_map | master_spies | fast_ai [1..127] | list_factions",
      "Inspect: tdebug [on|off] (ids, owner, models and meshes under the mouse)",
      "Garrisons: garrison_info <sett> (its free garrison: units now / planned)",
      "Names with spaces: use quotes. Up / Down: earlier commands (the game's own history).",
  };
  return lines;
}

std::vector<std::string> ParseFactionNames(const std::string& text) {
  std::vector<std::string> names;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    const size_t semi = line.find(';');
    if (semi != std::string::npos) line.resize(semi);
    std::istringstream ls(line);
    std::string key, name;
    if (!(ls >> key) || key != "faction" || !(ls >> name)) continue;
    while (!name.empty() && (name.back() == ',' || name.back() == '\r')) name.pop_back();
    if (name.empty() || name == "slave") continue;
    if (std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
  }
  return names;
}

namespace {
std::vector<std::string> g_factions;
}  // namespace

void SetFactionNames(std::vector<std::string> names) { g_factions = std::move(names); }
const std::vector<std::string>& FactionNames() { return g_factions; }

void LoadFactionNames(const std::string& install_dir, const std::vector<std::string>& game_args) {
  namespace fs = std::filesystem;
  std::vector<fs::path> candidates;
  // The launcher names the real mod folder; the game sees it through a link
  // in the runtime's own install folder, not in the game install.
  if (const char* mod = std::getenv("MFMTW_MOD_DIR"); mod && *mod)
    candidates.push_back(fs::path(mod) / "data/descr_sm_factions.txt");
  std::vector<fs::path> roots = {fs::path(install_dir)};
  if (const char* home = std::getenv("HOME"))
    roots.push_back(fs::path(home) / "Library/Application Support/ironcrown-feral/staged-mods");
  for (const std::string& a : game_args) {
    std::string rel;
    if (a.rfind("@", 0) == 0) {
      rel = a.substr(1);
      const size_t slash = rel.find_last_of("/\\");
      rel = slash == std::string::npos ? "" : rel.substr(0, slash);
    } else if (a.rfind("--features.mod=", 0) == 0) {
      rel = a.substr(std::strlen("--features.mod="));
    }
    std::replace(rel.begin(), rel.end(), '\\', '/');
    if (!rel.empty())
      for (const fs::path& r : roots) candidates.push_back(r / rel / "data/descr_sm_factions.txt");
  }
  candidates.push_back(fs::path(install_dir) / "data/descr_sm_factions.txt");
  for (const fs::path& p : candidates) {
    std::ifstream f(p);
    if (!f) continue;
    std::stringstream ss;
    ss << f.rdbuf();
    auto names = ParseFactionNames(ss.str());
    if (names.empty()) continue;
    std::fprintf(stderr, "qol: %zu factions from %s\n", names.size(), p.c_str());
    SetFactionNames(std::move(names));
    return;
  }
  std::fprintf(stderr, "qol: no descr_sm_factions.txt found; *_all diplomacy commands disabled\n");
}

int32_t ClientPixel(int32_t v, int32_t src, int32_t dst) {
  if (src <= 0 || dst < 1 || dst > 32767) return v;
  const double scaled = std::floor(static_cast<double>(v) * dst / src);
  return static_cast<int32_t>(std::clamp(scaled, -32768.0, 32767.0));
}

void ClickRescue::NoteCocoa(const ClickEdge& edge) {
  ClearHover();
  ButtonQueue& q = queues_[edge.button == ClickButton::Right ? 1 : 0];
  if (q.pending.size() >= kMaxPending) q.pending.erase(q.pending.begin());
  q.pending.push_back(edge);
  q.pending.back().ticks = 0;
}

void ClickRescue::MarkRescued(ButtonQueue& q, const ClickEdge& e, uint64_t now_ms) {
  if (e.down) ++q.suppress_down; else ++q.suppress_up;
  q.suppress_until = now_ms + kSuppressMs;
}

bool ClickRescue::OnCoreMessage(ClickButton button, bool down, uint64_t now_ms,
                                std::vector<ClickEdge>* deliver_first) {
  ButtonQueue& q = queues_[button == ClickButton::Right ? 1 : 0];
  size_t match = q.pending.size();
  for (size_t i = 0; i < q.pending.size(); ++i) {
    if (q.pending[i].down == down) { match = i; break; }
  }
  if (match < q.pending.size()) {
    for (size_t i = 0; i < match; ++i) {
      if (deliver_first) deliver_first->push_back(q.pending[i]);
      MarkRescued(q, q.pending[i], now_ms);
    }
    q.pending.erase(q.pending.begin(), q.pending.begin() + static_cast<long>(match) + 1);
    return true;
  }
  if (now_ms > q.suppress_until) q.suppress_down = q.suppress_up = 0;
  uint32_t& sup = down ? q.suppress_down : q.suppress_up;
  if (sup > 0) {
    --sup;
    return false;
  }
  return true;
}

void ClickRescue::Tick(uint64_t now_ms, std::vector<ClickEdge>* deliver) {
  for (ButtonQueue& q : queues_) {
    for (auto& e : q.pending) ++e.ticks;
    size_t n = 0;
    while (n < q.pending.size() && q.pending[n].ticks >= 2 &&
           now_ms >= q.pending[n].t_ms + kRescueDelayMs) {
      if (deliver) deliver->push_back(q.pending[n]);
      MarkRescued(q, q.pending[n], now_ms);
      ++n;
    }
    q.pending.erase(q.pending.begin(), q.pending.begin() + static_cast<long>(n));
  }
}

void ClickRescue::NoteHover(const ClickEdge& edge) {
  if (!has_hover_) hover_since_ms_ = edge.t_ms;
  has_hover_ = true;
  hover_ = edge;
}

void ClickRescue::ClearHover() {
  has_hover_ = false;
  last_hover_ms_ = 0;
}

bool ClickRescue::TakeHover(uint64_t now_ms, ClickEdge* out) {
  if (!out || !has_hover_ || pending() > 0 || now_ms < hover_since_ms_) return false;
  const bool fresh = now_ms <= hover_.t_ms + kHoverMaxAgeMs;
  if (fresh && now_ms - hover_since_ms_ <= kHoverSettleMs &&
      (last_hover_ms_ == 0 || now_ms > last_hover_ms_ + kHoverRepeatMs)) {
    return false;  // The real mouse move may still arrive.
  }
  has_hover_ = false;
  if (!fresh) {
    last_hover_ms_ = 0;
    return false;
  }
  *out = hover_;
  last_hover_ms_ = now_ms;
  return true;
}

void ClickRescue::CancelPendingPresses() {
  ClearHover();
  for (ButtonQueue& q : queues_) {
    const auto first_press = std::find_if(q.pending.begin(), q.pending.end(),
                                          [](const ClickEdge& e) { return e.down; });
    q.pending.erase(first_press, q.pending.end());
  }
}

void ClickRescue::Reset() {
  ClearHover();
  for (ButtonQueue& q : queues_) {
    q.pending.clear();
    q.suppress_down = q.suppress_up = 0;
    q.suppress_until = 0;
  }
}

bool PauseKeyRescue::OnCoreKeyDown(uint64_t now_ms) {
  if (pending_ms_ != 0) {
    pending_ms_ = 0;
    return true;
  }
  const uint64_t until = suppress_until_ms_;
  suppress_until_ms_ = 0;
  return now_ms >= until;
}

bool PauseKeyRescue::Tick(uint64_t now_ms, uint64_t* late_ms) {
  if (pending_ms_ == 0 || now_ms < pending_ms_ + kDelayMs) return false;
  const uint64_t age = now_ms - pending_ms_;
  pending_ms_ = 0;
  if (age > kMaxAgeMs) return false;
  suppress_until_ms_ = now_ms + kSuppressMs;
  if (late_ms) *late_ms = age;
  return true;
}

bool WindowResizeGuard::ShouldSuppress(Size current, Size next, double now_s, bool eligible) {
  if (!eligible) {
    Reset();
    return false;
  }
  if (current == next) return false;
  const bool shrink = next.w < current.w && next.h < current.h;
  const Size large = shrink ? current : next;
  const Size small = shrink ? next : current;
  // Only a jump of at least 10 % in both dimensions between two usable sizes counts.
  if (small.w < 320 || small.h < 200 || small.w * 1.1 > large.w || small.h * 1.1 > large.h) {
    Reset();
    return false;
  }
  const bool same_pair = large_ == large && small_ == small;
  if (same_pair && shrink && suppress_until_s_ > now_s) return true;
  const bool alternates = shrink != ((steps_ & 1) != 0);
  if (same_pair && now_s - since_s_ < kLoopSeconds && alternates) {
    if (++steps_ < kLoopSteps) return false;
    suppress_until_s_ = now_s + kSuppressSeconds;
    steps_ = 0;
    return true;
  }
  Reset();
  if (shrink) {
    large_ = large;
    small_ = small;
    since_s_ = now_s;
    steps_ = 1;
  }
  return false;
}

bool StuckFrameStateGuard::Update(int state, bool left_button_down, bool in_live_resize,
                                  double now_s) {
  if (state != last_state_) {
    last_state_ = state;
    stale_since_s_ = 0.0;
  }
  const bool stale =
      !left_button_down && (state == kFrameStateLiveDrag ||
                            (state == kFrameStateLiveResize && !in_live_resize));
  if (!stale) {
    stale_since_s_ = 0.0;
    return false;
  }
  if (stale_since_s_ == 0.0) stale_since_s_ = now_s;
  if (now_s - stale_since_s_ < kStuckSeconds) return false;
  stale_since_s_ = 0.0;
  return true;
}

bool ReconcileBattlePauseFlag(void* battle, const void* player, uint8_t* previous) {
  constexpr size_t kPausedOffset = 0x50;
  constexpr size_t kPlayerPausedOffset = 0x1104c;
  constexpr size_t kPlayerPtrOffset = 0x11058;
  constexpr size_t kPlayerStride = 0x20;
  constexpr size_t kPlayerCountOffset = 0x11420;
  constexpr uint32_t kMaxPlayers = 32;
  if (!battle || !player) return false;
  auto* b = static_cast<uint8_t*>(battle);
  uint32_t count = 0;
  std::memcpy(&count, b + kPlayerCountOffset, sizeof(count));
  if (count == 0 || count > kMaxPlayers) return false;
  bool found = false;
  bool any_paused = false;
  for (uint32_t i = 0; i < count; ++i) {
    const void* entry = nullptr;
    std::memcpy(&entry, b + kPlayerPtrOffset + i * kPlayerStride, sizeof(entry));
    found = found || entry == player;
    any_paused = any_paused || b[kPlayerPausedOffset + i * kPlayerStride] != 0;
  }
  const uint8_t wanted = any_paused ? 1 : 0;
  if (!found || b[kPausedOffset] == wanted) return false;
  if (previous) *previous = b[kPausedOffset];
  b[kPausedOffset] = wanted;
  return true;
}

float ComputeRmbDragThresholdSq(float logical_px, float backing_scale) {
  const float px = (logical_px >= 10.0f) ? std::min(logical_px, 200.0f) : 10.0f;
  const float scale = (backing_scale >= 1.0f) ? std::min(backing_scale, 4.0f) : 1.0f;
  const float scaled = px * scale;
  return scaled * scaled;
}

int32_t ComputeStratOverlayZBias(float zoom_dist, int32_t near_bias, int32_t far_bias) {
  const float t = std::clamp((zoom_dist - 0.20f) / 1.60f, 0.0f, 1.0f);
  const int32_t clamped_near = std::max<int32_t>(near_bias, 2);
  const int32_t clamped_far = std::max<int32_t>(far_bias, 2);
  const float blended =
      static_cast<float>(clamped_near) * (1.0f - t) + static_cast<float>(clamped_far) * t;
  return std::max<int32_t>(2, static_cast<int32_t>(blended));
}

StratCullingRadii ComputeStratCullingRadii(int32_t hw_far, int32_t hw_near,
                                           int32_t d_far, int32_t d_near,
                                           bool improved_camera, bool rotate_camera) {
  if (rotate_camera) {
    // 62 covers the 16:9 rotated corner (57.9) at zoom=1.80f with margin and
    // keeps 2*62+1 = 125 <= 128 for the 128x128 shroud texture.
    const int32_t min_r = improved_camera ? 62 : 54;
    const int32_t r = std::clamp(std::max({hw_far, hw_near, d_far, d_near, min_r}), 1, 255);
    return {r, r, r, r, 2 * r + 2, 2 * r + 2};
  }
  if (improved_camera) {
    const int32_t wf = std::clamp(std::max(hw_far, 55), 1, 255);
    const int32_t wn = std::clamp(std::max(hw_near, 46), 1, 255);
    const int32_t df = std::clamp(std::max(d_far, 33), 1, 255);
    const int32_t dn = std::clamp(std::max(d_near, 29), 1, 255);
    return {wf, wn, df, dn, 2 * wf + 2, df + dn + 2};
  }
  return {hw_far, hw_near, d_far, d_near, 2 * hw_far + 2, d_far + d_near + 2};
}

void ComputeRotatedFormationFrontLeft(float anchor_x, float anchor_z,
                                      float off_x, float off_z,
                                      uint16_t heading,
                                      float* out_x, float* out_z) {
  if (!out_x || !out_z) return;
  constexpr float kTwoPiOver65536 = 6.28318530717958647692f / 65536.0f;
  const float rad = static_cast<float>(heading) * kTwoPiOver65536;
  const float s = std::sin(rad);
  const float c = std::cos(rad);
  *out_x = anchor_x + off_x * c + off_z * s;
  *out_z = anchor_z - off_x * s + off_z * c;
}

void ClampBattleRtsCloseZoomLookAt(const float eye[3], float look[3], float height) {
  if (!eye || !look || !(height == height)) return;
  const float dx = look[0] - eye[0];
  const float dz = look[2] - eye[2];
  const float horiz_dist = std::hypot(dx, dz);
  if (!(horiz_dist >= 0.05f)) return;
  const float max_look_y = eye[1] - horiz_dist * 0.08f;
  if (look[1] > max_look_y) look[1] = max_look_y;
}

namespace {
// Constant downward viewing slope tan(30 deg) for No Camera Tilt.
constexpr float kNoTiltTanPitch = 0.57735027f;
constexpr float kPi = 3.14159265358979323846f;
}  // namespace

bool ComputeBattleRtsNoTiltEyeXz(const float orig_eye[3], const float look[3], float height,
                                 float out_eye_xz[2]) {
  if (!orig_eye || !look || !out_eye_xz || !std::isfinite(height)) return false;
  const float dx = look[0] - orig_eye[0];
  const float dz = look[2] - orig_eye[2];
  const float orig_d = std::hypot(dx, dz);
  if (!(orig_d >= 0.05f) || !std::isfinite(orig_d)) return false;
  const float ux = dx / orig_d;
  const float uz = dz / orig_d;
  const float clamped_h = std::max(0.1f, height);
  const float target_d = std::max(1.0f, clamped_h / kNoTiltTanPitch);
  out_eye_xz[0] = look[0] - ux * target_d;
  out_eye_xz[1] = look[2] - uz * target_d;
  return std::isfinite(out_eye_xz[0]) && std::isfinite(out_eye_xz[1]);
}

void ApplyBattleRtsNoTiltLookY(const float eye[3], float look[3]) {
  if (!eye || !look) return;
  const float dx = look[0] - eye[0];
  const float dz = look[2] - eye[2];
  const float d = std::hypot(dx, dz);
  if (!(d >= 0.05f) || !std::isfinite(d) || !std::isfinite(eye[1])) return;
  look[1] = eye[1] - d * kNoTiltTanPitch;
}

PanelSpot PlacePanelAtPointer(float pointer_x, float pointer_y, float panel_w, float panel_h,
                              float view_w, float view_h) {
  constexpr float kGap = 18.0f;  // Clear of the game's own pointer picture.
  constexpr float kEdge = 4.0f;
  PanelSpot spot{pointer_x + kGap, pointer_y - kGap - panel_h};
  if (spot.x + panel_w > view_w - kEdge) spot.x = pointer_x - kGap - panel_w;
  if (spot.y < kEdge) spot.y = pointer_y + kGap;
  // Too tall or wide for either side: keep it in view, its top left corner first.
  spot.x = std::max(kEdge, std::min(spot.x, view_w - kEdge - panel_w));
  spot.y = std::min(view_h - kEdge - panel_h, std::max(spot.y, kEdge));
  return spot;
}

float WrapAngle(float rad) {
  if (!std::isfinite(rad)) return 0.0f;
  return std::remainder(rad, 2.0f * kPi);
}

float BattleNearScale(const float eye[3], const float look[3], float vertical_fov, float aspect,
                      float ground_y) {
  if (!eye || !look || !std::isfinite(vertical_fov) || !std::isfinite(aspect) ||
      !std::isfinite(ground_y) || vertical_fov <= 0.05f || vertical_fov >= 3.0f) {
    return 1.0f;
  }
  const float dx = look[0] - eye[0];
  const float dy = look[1] - eye[1];
  const float dz = look[2] - eye[2];
  const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
  const float height = eye[1] - ground_y;
  if (!std::isfinite(length) || length < 1e-4f || !std::isfinite(height)) return 1.0f;
  const float down = -dy / length;
  const float level = std::sqrt(std::max(0.0f, 1.0f - down * down));
  const float half_y = std::tan(vertical_fov * 0.5f);
  const float half_x = half_y * std::clamp(aspect, 1.0f, 4.0f);
  // Depth of flat ground at the bottom edge of the view is height / (down + half_y * level). The
  // last term allows for ground that rises toward the camera at about 20 degrees.
  const float steepest = down + half_y * level + 0.35f * std::hypot(half_x, 1.0f);
  if (steepest <= 0.05f) return 1.0f;  // Looking up: no ground close by.
  const float wanted = 0.8f * height / steepest;
  float scale = 1.0f;
  while (scale > wanted && scale > kBattleNearScaleMin) scale *= 0.5f;
  return scale;
}

float ViewPitch(const float eye[3], const float look[3]) {
  return std::atan2(look[1] - eye[1], std::hypot(look[0] - eye[0], look[2] - eye[2]));
}

namespace {
void PlaceLook(const float eye[3], float look[3], float yaw, float pitch, float distance) {
  const float horizontal = distance * std::cos(pitch);
  look[0] = eye[0] + horizontal * std::sin(yaw);
  look[1] = eye[1] + distance * std::sin(pitch);
  look[2] = eye[2] + horizontal * std::cos(yaw);
}

bool ViewDistance(const float eye[3], const float look[3], float* out) {
  *out = std::hypot(look[0] - eye[0], look[1] - eye[1], look[2] - eye[2]);
  return std::isfinite(*out) && *out >= 1e-3f;
}
}  // namespace

void RotateView(const float eye[3], float look[3], float dyaw, float dpitch) {
  float distance = 0.0f;
  if (!eye || !look || !ViewDistance(eye, look, &distance)) return;
  const float yaw = std::atan2(look[0] - eye[0], look[2] - eye[2]) + dyaw;
  const float before = ViewPitch(eye, look);
  // A view the game itself tilted past a limit may stay there, but not go farther.
  const float pitch = std::clamp(before + dpitch, std::min(before, kFreeLookMinPitch),
                                 std::max(before, kFreeLookMaxPitch));
  PlaceLook(eye, look, yaw, pitch, distance);
}

void SetViewPitch(const float eye[3], float look[3], float pitch) {
  float distance = 0.0f;
  if (!eye || !look || !std::isfinite(pitch) || !ViewDistance(eye, look, &distance)) return;
  PlaceLook(eye, look, std::atan2(look[0] - eye[0], look[2] - eye[2]), pitch, distance);
}

float BattleRtsFocusDistance(float height, bool no_tilt) {
  if (!std::isfinite(height)) return 1.0f;
  if (no_tilt) return std::max(1.0f, std::max(0.1f, height) / kNoTiltTanPitch);
  if (height <= 2.0f) return 1.0f;
  const float h = height - 2.0f;
  return 1.4f / std::sqrt(h / 38.0f) * h + 1.0f;
}

void PivotBattleRtsFocus(float target_xyz[3], uint16_t from_yaw, uint16_t to_yaw, float distance) {
  if (!target_xyz || !std::isfinite(distance)) return;
  constexpr float kUnit = 2.0f * kPi / 65536.0f;
  const float from = static_cast<float>(from_yaw) * kUnit;
  const float to = static_cast<float>(to_yaw) * kUnit;
  target_xyz[0] += distance * (std::sin(to) - std::sin(from));
  target_xyz[2] += distance * (std::cos(to) - std::cos(from));
}

bool EaseFreeLookHome(float* yaw_left, float* pitch_left, float dt) {
  if (!yaw_left || !pitch_left) return true;
  const float step = (dt > 0.0f && dt < 0.1f) ? dt : 0.016f;
  const float keep = std::exp(-10.0f * step);
  *yaw_left = WrapAngle(*yaw_left) * keep;
  *pitch_left *= keep;
  return std::fabs(*yaw_left) < 0.002f && std::fabs(*pitch_left) < 0.002f;
}

namespace {
// Distance from the map focus to the ground in the top corners of the picture, or infinity when
// they show the horizon. The camera orbits (0, look_z) at `radius_eye` and `elevation`.
float CampaignCornerDistance(float radius_eye, float elevation, float look_z, float tan_half_fov,
                             float aspect) {
  const float s = std::sin(elevation);
  const float c = std::cos(elevation);
  const float down = s - c * tan_half_fov;
  if (down <= 1e-3f) return INFINITY;
  const float k = radius_eye * s / down;
  const float z = look_z - radius_eye * c + k * (c + s * tan_half_fov);
  return std::hypot(k * tan_half_fov * aspect, z);
}
constexpr float kCampaignMaxElevation = 1.48f;  // about 85 degrees, short of straight down
}  // namespace

float CampaignMinElevation(float eye_y, float eye_z, float look_z, float fov_y, float aspect,
                           float radius) {
  const float normal = std::atan2(eye_y, look_z - eye_z);
  const float reach = std::hypot(eye_y, look_z - eye_z);
  const float t = std::tan(0.5f * fov_y);
  if (!(CampaignCornerDistance(reach, normal, look_z, t, aspect) <= radius)) return normal;
  float shows_edge = 0.0f;
  float fits = normal;
  for (int i = 0; i < 16; ++i) {
    const float mid = 0.5f * (shows_edge + fits);
    if (CampaignCornerDistance(reach, mid, look_z, t, aspect) <= radius) fits = mid;
    else shows_edge = mid;
  }
  return fits;
}

void TiltCampaignView(float* eye_y, float* eye_z, float look_z, float fov_y, float aspect,
                      float radius, bool store, float* offset) {
  if (!eye_y || !eye_z || !offset) return;
  const float back = look_z - *eye_z;
  const float reach = std::hypot(*eye_y, back);
  if (!std::isfinite(reach) || reach < 0.1f || !(*eye_y > 0.0f) || !std::isfinite(*offset)) return;
  const float normal = std::atan2(*eye_y, back);
  const float lowest = CampaignMinElevation(*eye_y, *eye_z, look_z, fov_y, aspect, radius);
  const float elevation =
      std::clamp(normal + *offset, lowest, std::max(normal, kCampaignMaxElevation));
  if (store) *offset = elevation - normal;
  *eye_y = reach * std::sin(elevation);
  *eye_z = look_z - reach * std::cos(elevation);
}

uint32_t AlwaysAttackSituation(uint32_t situation, uint32_t battle_type, bool deployed,
                               bool human_side) {
  if (human_side || !deployed) return situation;
  if (battle_type == kBattleTypeSiege || battle_type == kBattleTypeSally) return situation;
  switch (situation) {
    case kSituationWithdraw:
    case kSituationAmbush:
    case kSituationDefend:
    case kSituationDefendLine:
      return kSituationAttack;
    default:
      return situation;
  }
}

void TrackAttack(AttackProgress& p, uint32_t step, uint32_t tick) {
  if (!p.seen || tick < p.tick || tick - p.tick > kAttackGapTicks) {
    p = AttackProgress{};
    p.seen = true;
    p.tick = tick;
  }
  const uint32_t passed = tick - p.tick;
  p.tick = tick;
  if (step == kStepFight) {
    p.waiting = p.shooting = 0u;
    p.march = p.charge = false;
  } else if (step == kStepShootout) {
    p.shooting += passed;
  } else if (step != kStepMoveToTarget) {
    p.waiting += passed;
  }
  if (p.waiting >= kAttackMaxWaitTicks) p.march = true;
  if (p.shooting >= kAttackMaxShootTicks) p.march = p.charge = true;
}

bool AlwaysAttackMayPush(uint32_t battle_type, uint32_t plan, bool human_side) {
  return !human_side && plan == kPlanAttack && battle_type != kBattleTypeSiege &&
         battle_type != kBattleTypeSally;
}

bool AlwaysAttackDropsScriptedPlan(uint32_t battle_type, uint32_t plan, bool deployed, bool human_side) {
  if (human_side || !deployed) return false;
  if (battle_type == kBattleTypeSiege || battle_type == kBattleTypeSally) return false;
  return plan >= kPlanDefend && plan <= kPlanWithdraw;  // Defend, hide, lie in wait, scout, leave.
}

uint32_t HandedOverPlan(uint32_t plan, uint32_t battle_type, bool defender) {
  if (plan != kPlanWithdraw && plan != kPlanHide && plan != kPlanScout) return plan;
  if (battle_type == kBattleTypeSiege) return defender ? kPlanDefendSettlement : kPlanAttackSettlement;
  if (defender) return kPlanDefend;
  return battle_type == kBattleTypeSally ? kPlanSallyOut : kPlanAttack;
}

float ComputeTacticalZoomTargetFov(float base_fov) {
  constexpr float kDefaultFov = 0.7853982f;  // 45 degrees (M2TW battle default)
  if (!std::isfinite(base_fov) || base_fov < 0.40f || base_fov > 1.80f) {
    base_fov = kDefaultFov;
  }
  float target = base_fov * 0.50f;  // ~2x optical magnification, matching modern Total War
  if (target < 0.35f) target = 0.35f;
  if (target > 0.55f) target = 0.55f;
  return target;
}

bool ClampTacticalZoomCursorTarget(const float base_target[3], const float cursor_xyz[3],
                                   float out_aim[3]) {
  if (!base_target || !cursor_xyz || !out_aim) return false;
  for (int i = 0; i < 3; ++i) {
    if (!std::isfinite(base_target[i]) || !std::isfinite(cursor_xyz[i])) return false;
  }
  const float dx = cursor_xyz[0] - base_target[0];
  const float dz = cursor_xyz[2] - base_target[2];
  const float dist = std::hypot(dx, dz);
  constexpr float kMaxPanDist = 600.0f;
  if (!std::isfinite(dist) || dist > 2000.0f) return false;
  if (dist > kMaxPanDist) {
    const float scale = kMaxPanDist / dist;
    out_aim[0] = base_target[0] + dx * scale;
    out_aim[1] = cursor_xyz[1];
    out_aim[2] = base_target[2] + dz * scale;
  } else {
    out_aim[0] = cursor_xyz[0];
    out_aim[1] = cursor_xyz[1];
    out_aim[2] = cursor_xyz[2];
  }
  return true;
}

bool IsHeavyFogWeatherName(const char* name) {
  if (!name || !*name) return false;
  const std::string lower = ToLower(name);
  if (lower.find("fog") == std::string::npos) return false;
  return lower.find("heavy") != std::string::npos ||
         lower.find("dense") != std::string::npos ||
         lower.find("thick") != std::string::npos;
}

bool IsBlockedShortcutAction(const char* action) {
  return action && std::strcmp(action, "toggle_sound") == 0;
}

ScrollPreserveTracker::Decision ScrollPreserveTracker::BeginPopulate(const void* frame,
                                                                     const void* entity,
                                                                     int32_t mode,
                                                                     uint32_t card_count_before,
                                                                     int32_t current_row) {
  Decision out{};
  out.saved_row = current_row > 0 ? current_row : 0;
  if (!frame || !entity) {
    Invalidate(frame);
    return out;
  }

  Entry* slot = nullptr;
  for (Entry& e : entries_) {
    if (e.frame == frame) {
      slot = &e;
      break;
    }
  }
  if (!slot) {
    for (Entry& e : entries_) {
      if (!e.frame || !e.valid) {
        slot = &e;
        break;
      }
    }
  }
  if (!slot) {
    slot = &entries_[next_evict_ % kMaxFrames];
    ++next_evict_;
  }

  if (slot->frame == frame && slot->valid && slot->entity == entity && slot->mode == mode &&
      card_count_before > 0u) {
    out.preserve = true;
  }
  slot->frame = frame;
  slot->entity = entity;
  slot->mode = mode;
  slot->valid = true;
  return out;
}

int32_t ScrollPreserveTracker::TargetRowAfterPopulate(const Decision& decision, bool slider_visible,
                                                      int32_t slider_max, bool zeroed_before_orig) {
  if (!slider_visible || slider_max <= 0) return -1;
  if (decision.preserve && decision.saved_row > 0) {
    return std::clamp(decision.saved_row, 0, slider_max);
  }
  if (zeroed_before_orig && decision.saved_row > 0) {
    return 0;
  }
  return -1;
}

void ScrollPreserveTracker::Invalidate(const void* frame) {
  if (!frame) return;
  for (Entry& e : entries_) {
    if (e.frame == frame) {
      e.valid = false;
      e.entity = nullptr;
    }
  }
}

void ScrollPreserveTracker::Reset() {
  for (Entry& e : entries_) e = Entry{};
  next_evict_ = 0;
}

}  // namespace mfmtw::qol
