#include "qol_features.h"

#include <algorithm>
#include <cctype>
#include <chrono>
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
  std::vector<std::string> tokens;
  size_t i = 0;
  const size_t n = line.size();
  while (i < n) {
    while (i < n && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
    if (i >= n) break;
    if (line[i] == '"' || line[i] == '\'') {
      char quote = line[i++];
      size_t start = i;
      while (i < n && line[i] != quote) ++i;
      tokens.push_back(line.substr(start, i - start));
      if (i < n && line[i] == quote) ++i;
    } else {
      size_t start = i;
      while (i < n && !std::isspace(static_cast<unsigned char>(line[i]))) ++i;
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
  g_cfg.wasd = EnvFlag("MFMTW_WASD");
  g_cfg.cmd_drag = EnvFlag("MFMTW_CMD_DRAG");
  g_cfg.expanded_console = EnvFlag("MFMTW_EXPANDED_CONSOLE");
  g_cfg.fps_overlay = EnvFlag("MFMTW_FPS_OVERLAY");
  g_cfg.garrisons = EnvFlag("MFMTW_GARRISONS");
  if (const char* v = std::getenv("MFMTW_HEALTH_BARS")) g_cfg.health_bars = std::string(v) != "0";
  g_cfg.owned_territory_vision = EnvFlag("MFMTW_OWNED_TERRITORY_VISION");
  g_cfg.improved_camera = EnvFlag("MFMTW_IMPROVED_CAMERA");
  g_cfg.improved_campaign_ai = EnvFlag("MFMTW_IMPROVED_CAMPAIGN_AI");
  if (const char* p = std::getenv("MFMTW_CAMPAIGN_AI_XML"); p && *p) {
    g_cfg.campaign_ai_xml = p;
  } else {
    g_cfg.campaign_ai_xml.clear();
  }
  g_cfg.improved_battle_ai = EnvFlag("MFMTW_IMPROVED_BATTLE_AI");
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
  g_cfg.easy_nightfight = EnvFlag("MFMTW_EASY_NIGHTFIGHT");
  g_cfg.campaign_rotate_camera = EnvFlag("MFMTW_CAMPAIGN_ROTATE_CAMERA");
  g_cfg.universal_armour = EnvFlag("MFMTW_UNIVERSAL_ARMOUR");
  g_cfg.pop_on_disband = EnvFlag("MFMTW_POP_ON_DISBAND");
  g_cfg.no_event_cutscenes = EnvFlag("MFMTW_NO_EVENT_CUTSCENES");
  g_cfg.unlimited_men = EnvFlag("MFMTW_UNLIMITED_MEN");
  g_cfg.battle_speed_12x = EnvFlag("MFMTW_BATTLE_SPEED_12X");
  g_cfg.clear_formation_markers = EnvFlag("MFMTW_CLEAR_FORMATION_MARKERS");
  g_cfg.drag_rotate_option = EnvFlag("MFMTW_DRAG_ROTATE_OPTION");
  g_cfg.run_by_default = EnvFlag("MFMTW_RUN_DEFAULT");
  g_cfg.diagnostic_log = EnvFlag("MFMTW_DIAGNOSTIC_LOG");
  if (const char* cm = std::getenv("MFMTW_COMPAT_MODE"); cm && *cm) {
    const std::string lower = ToLower(cm);
    if (lower == "standard" || lower == "0" || lower == "off" || lower == "safe") {
      g_cfg.extended_compat = false;
    } else if (lower == "extended" || lower == "1" || lower == "on") {
      g_cfg.extended_compat = true;
    }
  } else {
    g_cfg.extended_compat = true;
  }
  {
    const char* scope = std::getenv("MFMTW_GARRISON_SCOPE");
    g_cfg.garrison_all = scope && std::strcmp(scope, "all") == 0;
  }
  if (const char* r = std::getenv("MFMTW_REPLENISH"); r && *r >= '0' && *r <= '3')
    g_cfg.replenish = *r - '0';
  {
    const char* scope = std::getenv("MFMTW_REPLENISH_SCOPE");
    g_cfg.replenish_all = scope && std::strcmp(scope, "all") == 0;
  }
  std::fprintf(stderr, "qol: garrisons=%s (%s) replenish=%d (%s) diagnostic_log=%s\n",
               g_cfg.garrisons ? "on" : "off",
               g_cfg.garrison_all ? "all factions" : "player only", g_cfg.replenish,
               g_cfg.replenish_all ? "all factions" : "player only",
               g_cfg.diagnostic_log ? "on" : "off");
  std::fprintf(stderr, "qol: wasd=%s cmd_drag=%s expanded_console=%s fps_overlay=%s owned_vision=%s improved_cam=%s improved_ai=%s battle_ai=%s nightfight=%s\n",
               g_cfg.wasd ? "on" : "off",
               g_cfg.cmd_drag ? "on" : "off",
               g_cfg.expanded_console ? "on" : "off",
               g_cfg.fps_overlay ? "on" : "off",
               g_cfg.owned_territory_vision ? "on" : "off",
               g_cfg.improved_camera ? "on" : "off",
               g_cfg.improved_campaign_ai ? "on" : "off",
               g_cfg.improved_battle_ai ? "on" : "off",
               g_cfg.easy_nightfight ? "on" : "off");
  std::fprintf(stderr, "qol: campaign_rotate=%s universal_armour=%s pop_disband=%s no_cutscenes=%s unlimited_men=%s\n",
               g_cfg.campaign_rotate_camera ? "on" : "off",
               g_cfg.universal_armour ? "on" : "off",
               g_cfg.pop_on_disband ? "on" : "off",
               g_cfg.no_event_cutscenes ? "on" : "off",
               g_cfg.unlimited_men ? "on" : "off");
  std::fprintf(stderr, "qol: battle_speed_12x=%s clear_markers=%s run_by_default=%s drag_rotate_key=%s compat_mode=%s\n",
               g_cfg.battle_speed_12x ? "on" : "off",
               g_cfg.clear_formation_markers ? "on" : "off",
               g_cfg.run_by_default ? "on" : "off",
               g_cfg.drag_rotate_option ? "option" : "control",
               g_cfg.extended_compat ? "extended" : "standard");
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
  if (in_battle) {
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
                         bool option_rotates) {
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
          if (ev.battle_camera_active && !ev.strat_camera_active && !ev.battle_fps_keyset &&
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
          state.battle_drag_mode != FormationDragMode::None) {
        state.battle_drag_mode = FormationDragMode::None;
        state.battle_drag_release_pending = false;
        state.battle_drag_cancel_pending = true;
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
          state.battle_drag_rot_dx += static_cast<float>(ev.motion_xrel);
        }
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

float ExtendedBattleSpeedRequest(float requested, float current, bool paused) {
  if (!paused && requested == kStockMaxBattleSpeed &&
      current >= kStockMaxBattleSpeed - 1e-3f)
    return kExtendedMaxBattleSpeed;
  return requested;
}

float ExtendedBattleSpeedAccel(float current, bool fine_step) {
  if (current < kStockMaxBattleSpeed - 1e-3f || current >= kExtendedMaxBattleSpeed - 1e-3f)
    return -1.0f;
  if (!fine_step) return kExtendedMaxBattleSpeed;
  return std::min(current + kBattleSpeedFineStep, kExtendedMaxBattleSpeed);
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
    out.target = toks.size() > 1 ? ToLower(toks[1]) : "on";
    out.valid = toks.size() <= 2 && (out.target == "on" || out.target == "off");
    if (!out.valid) out.error = "err: usage: unlimited_movement [on|off]";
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
    const std::string mult = toks.size() > 1 ? toks[1] : "64";
    return forward("ai_turn_speed " + mult);
  }
  if (cmd == "yesman") {
    out.kind = K::Yesman;
    const std::string arg = toks.size() > 1 ? ToLower(toks[1]) : "on";
    const bool off = arg == "off" || arg == "0" || arg == "false" || arg == "no";
    out.vanilla = off ? "force_diplomacy off" : "force_diplomacy accept";
    out.valid = true;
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

const std::vector<std::string>& ExtraHelpLines() {
  static const std::vector<std::string> lines = {
      "-- Mod for Mac TW: expanded console --",
      "Treasury: add_money [faction] <amt> | set_money [faction] <amt> (no 40k cap)",
      "Settlements: build_all <sett> | recruit_all <sett> | finish_queues <sett>",
      "Realm-wide: finish_all_buildings [faction] | finish_all_recruitment [faction]",
      "People: add_population <sett> <amt> | max_population [faction] | refill_pools [faction]",
      "Movement: refill_mp [faction] | unlimited_movement [on|off] | movement_status",
      "Diplomacy: force_ally | force_peace | force_war <faction> [other]",
      "Diplomacy: ally_all | peace_all | war_all [faction] | yesman [on|off]",
      "Conquest: annex <settlement> (it becomes yours)",
      "World: reveal_map | master_spies | fast_ai [x] | list_factions",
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
    roots.push_back(fs::path(home) / "Library/Application Support/ironcrown-tw/install");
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


}  // namespace mfmtw::qol
