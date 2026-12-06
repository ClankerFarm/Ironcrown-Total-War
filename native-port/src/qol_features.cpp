#include "qol_features.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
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
constexpr uint8_t kDikW = 0x11;
constexpr uint8_t kDikLCtrl = 0x1D;
constexpr uint8_t kDikA = 0x1E;
constexpr uint8_t kDikS = 0x1F;
constexpr uint8_t kDikD = 0x20;
constexpr uint8_t kDikLAlt = 0x38;
constexpr uint8_t kDikRCtrl = 0x9D;
constexpr uint8_t kDikRAlt = 0xB8;
constexpr uint8_t kDikUp = 0xC8;
constexpr uint8_t kDikLeft = 0xCB;
constexpr uint8_t kDikRight = 0xCD;
constexpr uint8_t kDikDown = 0xD0;

bool MapWasdScancode(uint32_t scancode, uint32_t* out_arrow, uint8_t* out_bit) {
  switch (scancode) {
    case kScancodeW: *out_arrow = kScancodeUp; *out_bit = 1u << 0; return true;
    case kScancodeA: *out_arrow = kScancodeLeft; *out_bit = 1u << 1; return true;
    case kScancodeS: *out_arrow = kScancodeDown; *out_bit = 1u << 2; return true;
    case kScancodeD: *out_arrow = kScancodeRight; *out_bit = 1u << 3; return true;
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
  g_cfg.fast_campaign_turns = EnvFlag("MFMTW_FAST_CAMPAIGN_TURNS");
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
  std::fprintf(stderr, "qol: garrisons=%s (%s) replenish=%d (%s)\n", g_cfg.garrisons ? "on" : "off",
               g_cfg.garrison_all ? "all factions" : "player only", g_cfg.replenish,
               g_cfg.replenish_all ? "all factions" : "player only");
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
}

const Config& GetConfig() { return g_cfg; }

void SetConfigForTest(const Config& cfg) { g_cfg = cfg; }

void FilterDInputKeyboardState(uint8_t keys[256], bool text_input_active) {
  if (!g_cfg.wasd || text_input_active) return;
  const bool ctrl = (keys[kDikLCtrl] & 0x80) != 0 || (keys[kDikRCtrl] & 0x80) != 0;
  const bool alt = (keys[kDikLAlt] & 0x80) != 0 || (keys[kDikRAlt] & 0x80) != 0;
  if (ctrl || alt) return;

  auto remap = [&](uint8_t src, uint8_t dst) {
    if (keys[src] & 0x80) {
      keys[dst] |= 0x80;
      keys[src] = 0;
    }
  };
  remap(kDikW, kDikUp);
  remap(kDikS, kDikDown);
  remap(kDikA, kDikLeft);
  remap(kDikD, kDikRight);
}

bool TransformInputEvent(InputEvent& ev, InputFilterState& state,
                         bool wasd_enabled, bool cmd_drag_enabled,
                         bool text_input_active) {
  switch (ev.kind) {
    case EventKind::FocusLost:
      state = {};
      break;
    case EventKind::KeyDown:
    case EventKind::KeyUp: {
      const bool down = (ev.kind == EventKind::KeyDown);
      if (ev.scancode == kScancodeLCtrl) state.ctrl_left_down = down;
      else if (ev.scancode == kScancodeRCtrl) state.ctrl_right_down = down;
      else if (ev.scancode == kScancodeLAlt) state.alt_left_down = down;
      else if (ev.scancode == kScancodeRAlt) state.alt_right_down = down;
      else if (ev.scancode == kScancodeLGui) {
        state.cmd_left_down = down;
        // Command reaches the game as Alt: Command + drag is then Alt + right
        // drag, Medieval II's "move the group keeping its formation" drag (a
        // plain right drag redraws the units as one line).
        if (cmd_drag_enabled) ev.scancode = kScancodeLAlt;
      } else if (ev.scancode == kScancodeRGui) {
        state.cmd_right_down = down;
        if (cmd_drag_enabled) ev.scancode = kScancodeRAlt;
      } else {
        uint32_t arrow = 0;
        uint8_t bit = 0;
        if (MapWasdScancode(ev.scancode, &arrow, &bit)) {
          if (down) {
            if (wasd_enabled && !text_input_active &&
                !state.ctrl_down() && !state.alt_down() && !state.cmd_down()) {
              state.wasd_remapped_mask |= bit;
              ev.scancode = arrow;
            }
          } else {
            if (state.wasd_remapped_mask & bit) {
              state.wasd_remapped_mask &= static_cast<uint8_t>(~bit);
              ev.scancode = arrow;
            }
          }
        }
      }
      break;
    }
    case EventKind::MouseButtonDown:
      // Command + left drag moves the selected group: nothing reaches the game
      // while dragging; on release the game gets Alt (Command) + right click
      // at the release point, which moves the group there keeping its
      // formation and facing.
      if (cmd_drag_enabled && ev.button == kMouseButtonLeft &&
          (state.cmd_down() || ev.mod_cmd)) {
        state.cmd_move_active = true;
        return true;
      }
      // Option + left button becomes the right button: Alt + right drag places
      // the group at the press point keeping its formation and turns it.
      // (Option + right button alone stays Alt + right button, force melee.)
      if (cmd_drag_enabled && ev.button == kMouseButtonLeft &&
          (state.alt_down() || ev.mod_alt)) {
        state.left_as_right_active = true;
        ev.button = kMouseButtonRight;
      }
      break;
    case EventKind::MouseButtonUp:
      if (state.cmd_move_active && ev.button == kMouseButtonLeft) {
        state.cmd_move_active = false;
        state.pending_right_up = true;
        ev.kind = EventKind::MouseButtonDown;
        ev.button = kMouseButtonRight;
        break;
      }
      if (state.left_as_right_active && ev.button == kMouseButtonLeft) {
        state.left_as_right_active = false;
        ev.button = kMouseButtonRight;
      }
      break;
    case EventKind::MouseMotion:
      if (state.cmd_move_active) ev.state &= ~kMouseMaskLeft;
      if (state.left_as_right_active) {
        ev.state = (ev.state & ~kMouseMaskLeft) | kMouseMaskRight;
      }
      break;
    case EventKind::TextInput:
      // WASD turned into arrows must not also type w/a/s/d (WM_CHAR).
      if (wasd_enabled && !text_input_active && state.wasd_remapped_mask != 0 &&
          (ev.text_char == 'w' || ev.text_char == 'a' || ev.text_char == 's' ||
           ev.text_char == 'd' || ev.text_char == 'W' || ev.text_char == 'A' ||
           ev.text_char == 'S' || ev.text_char == 'D'))
        return true;
      break;
    case EventKind::Other:
      break;
  }
  return false;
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
    roots.push_back(fs::path(home) / "Library/Application Support/mod-for-mac-tw/install");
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
