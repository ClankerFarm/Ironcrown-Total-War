#include "feral_addresses.h"
#include "hook_engine.h"
#include "hooks_modules.h"
#include "feralex_config.h"
#include "qol_features.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// M2EX console commands (REX/M2EX semantics, "Source if needed for m2ex/REXX/docs-site/.../
// console_commands.mdx"). Dispatched from HookedDevconExecuteCommand (hooks_campaign_ui.cpp)
// only when M2EX Mode is on. Every engine structure is reached through functions or offsets
// that the stock DEVCON / script commands themselves use (see docs/m2ex-work/UX-02.md), and
// every pointer and argument is validated so bad input only produces an "err:" line.

namespace mfmtw::feral {

namespace {

std::string ToLowerAscii(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

// Spaces and commas both separate arguments, as in the stock console (go_to_pos 10,20).
std::vector<std::string> Tokenize(const std::string& line) {
  auto is_sep = [](char c) { return c == ',' || std::isspace(static_cast<unsigned char>(c)); };
  std::vector<std::string> out;
  size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && is_sep(line[i])) ++i;
    if (i >= line.size()) break;
    if (line[i] == '"') {
      ++i;
      std::string tok;
      while (i < line.size() && line[i] != '"') tok.push_back(line[i++]);
      if (i < line.size()) ++i;
      out.push_back(std::move(tok));
    } else {
      std::string tok;
      while (i < line.size() && !is_sep(line[i])) {
        tok.push_back(line[i++]);
      }
      out.push_back(std::move(tok));
    }
  }
  return out;
}

bool ParseInt64Strict(const std::string& s, int64_t* out) {
  if (s.empty() || !out) return false;
  errno = 0;
  char* end = nullptr;
  long long v = std::strtoll(s.c_str(), &end, 10);
  if (!end || *end != '\0' || errno == ERANGE) return false;
  *out = static_cast<int64_t>(v);
  return true;
}

bool ParseDoubleStrict(const std::string& s, double* out) {
  if (s.empty() || !out) return false;
  char* end = nullptr;
  double v = std::strtod(s.c_str(), &end);
  if (!end || *end != '\0' || !std::isfinite(v)) return false;
  *out = v;
  return true;
}

// ----------------------------------------------------------------------------
// Engine access helpers (all return nullptr / false on any missing piece).
// ----------------------------------------------------------------------------

constexpr int64_t kMaxPopulation = 2000000000LL;
constexpr int64_t kMaxTreasury = 2000000000LL;
constexpr uint32_t kMaxFactionSlots = 64u;
constexpr uint32_t kInvalidFactionSlot = 31u;  // engine INVALID sentinel (stock) / skipped (extended)
constexpr uint32_t kMaxArmyUnits = 64u;

bool CampaignActive() {
  return IsKnownFeralBinary() && *GamePtr<void*>(addr::kCampaignPtr) != nullptr;
}

// UI_MANAGER+0x2B0 == 0 while a battle is shown (same test as the health-bar HUD).
bool InBattle() {
  void* ui_mgr = *GamePtr<void*>(addr::kUiManagerPtr);
  return ui_mgr && *reinterpret_cast<const int32_t*>(static_cast<const char*>(ui_mgr) + 0x2B0) == 0;
}

bool HotseatRestricted() {
  return *GamePtr<int32_t>(addr::kHotseatActive) != 0 &&
         *GamePtr<uint8_t>(addr::kHotseatRestrict) != 0;
}

// Common gate for commands that change campaign state.
bool CheckCampaignMutable(std::string* err) {
  if (!CampaignActive()) {
    *err = "err: campaign not active";
    return false;
  }
  if (InBattle()) {
    *err = "err: not available during a battle";
    return false;
  }
  if (HotseatRestricted()) {
    *err = "err: disabled in restricted hotseat games";
    return false;
  }
  return true;
}

template <typename T>
T ReadField(const void* base, size_t off) {
  T v{};
  std::memcpy(&v, static_cast<const char*>(base) + off, sizeof(T));
  return v;
}

void* LookupSettlementByName(const std::string& name) {
  if (name.empty() || !CampaignActive()) return nullptr;
  return GameFn<void* (*)(const char*)>(addr::kFnLookupSettlement)(name.c_str());
}

template <typename T>
void WriteField(void* base, size_t off, T v) {
  std::memcpy(static_cast<char*>(base) + off, &v, sizeof(T));
}

// Strat objects (SETTLEMENT, CHARACTER, ARMY) expose vtable +0xD8 returning their
// strat-map tile {x, y} (used by 0x1006a774d and advisor "capital_zoom" 0x100976e15).
bool StratObjectTile(void* obj, int32_t* x, int32_t* y) {
  if (!obj) return false;
  void** vt = *reinterpret_cast<void***>(obj);
  if (!vt) return false;
  auto get_pos = reinterpret_cast<const addr::Pos2i* (*)(void*)>(vt[0xD8 / 8]);
  if (!get_pos) return false;
  const addr::Pos2i* pos = get_pos(obj);
  if (!pos) return false;
  *x = pos->x;
  *y = pos->y;
  return true;
}

bool SettlementTile(void* sett, int32_t* x, int32_t* y) {
  return StratObjectTile(sett, x, y);
}

bool StratMapDims(int32_t* w, int32_t* h) {
  void* map = *GamePtr<void*>(addr::kStratMapPtr);
  if (!map) return false;
  *w = ReadField<int32_t>(map, 0x40);
  *h = ReadField<int32_t>(map, 0x44);
  return *w > 0 && *h > 0 && *w <= 4096 && *h <= 4096;
}

bool SnapCampaignCamera(int64_t x, int64_t y, std::string* err) {
  if (!CampaignActive()) {
    *err = "err: campaign not active";
    return false;
  }
  if (InBattle()) {
    *err = "err: not available during a battle";
    return false;
  }
  if (*GamePtr<void*>(addr::kStratMapViewPtr) == nullptr) {
    *err = "err: campaign map view not available";
    return false;
  }
  int32_t w = 0, h = 0;
  if (!StratMapDims(&w, &h)) {
    *err = "err: campaign map not loaded";
    return false;
  }
  if (x < 0 || y < 0 || x >= w || y >= h) {
    *err = "err: position outside the map (0.." + std::to_string(w - 1) + ", 0.." +
           std::to_string(h - 1) + ")";
    return false;
  }
  GameFn<void (*)(int32_t, int32_t)>(addr::kFnSnapStratCamera)(static_cast<int32_t>(x),
                                                                 static_cast<int32_t>(y));
  return true;
}

void* FactionAtSlot(uint32_t idx) {
  if (idx >= kMaxFactionSlots || idx == kInvalidFactionSlot) return nullptr;
  if (idx >= std::min<uint32_t>(FactionCountLive(), kMaxFactionSlots)) return nullptr;
  void* campaign = *GamePtr<void*>(addr::kCampaignPtr);
  if (!campaign) return nullptr;
  return GameFn<void* (*)(void*, uint32_t)>(addr::kFnGetFactionByIdx)(campaign, idx);
}

// Same search as stock kill_character (0x1004cff70): the player's faction first, then every
// other faction, using FACTION::find_character_by_name.
void* FindCharacterByName(const std::string& name, void** out_faction) {
  if (out_faction) *out_faction = nullptr;
  if (name.empty() || name.size() > 127 || !CampaignActive()) return nullptr;
  auto find = GameFn<void* (*)(void*, const char*)>(addr::kFnFactionFindCharacter);
  void* player = LookupPlayerFaction();
  if (player) {
    if (void* ch = find(player, name.c_str())) {
      if (out_faction) *out_faction = player;
      return ch;
    }
  }
  for (uint32_t i = 0; i < kMaxFactionSlots; ++i) {
    void* fac = FactionAtSlot(i);
    if (!fac || fac == player) continue;
    if (void* ch = find(fac, name.c_str())) {
      if (out_faction) *out_faction = fac;
      return ch;
    }
  }
  return nullptr;
}

void* CharacterArmy(void* ch) {
  if (!ch) return nullptr;
  return GameFn<void* (*)(void*)>(addr::kFnCharacterGetArmy)(ch);
}

uint32_t ArmyUnitCount(void* army) {
  if (!army) return 0;
  return std::min<uint32_t>(ReadField<uint32_t>(army, 0x8C), kMaxArmyUnits);
}

void RefreshSettlementUi(void* sett) {
  if (!sett) return;
  void* strat_ui = *GamePtr<void*>(addr::kStratUiPtr);
  if (!strat_ui) return;
  GameFn<void (*)(void*, void*, int32_t)>(addr::kFnRefreshSettlementUiRq)(strat_ui, sett, 0);
}

// FACTION+0xC60 is the treasury object, +0xC68 the current money (int32). Same path as the
// Ironcrown add_money/set_money commands, including the treasury-guard bypass.
void ApplyTreasuryDelta(void* faction, int64_t delta) {
  if (!faction || delta == 0) return;
  void* treasury = static_cast<char*>(faction) + 0xC60;
  constexpr int64_t kStep = 2000000000LL;
  auto add_money = GameFn<void (*)(void*, int32_t, uint32_t)>(addr::kFnTreasuryAddMoney);
  ++g_treasury_guard_bypass;
  while (delta != 0) {
    const int64_t chunk = std::clamp(delta, -kStep, kStep);
    add_money(treasury, static_cast<int32_t>(chunk), 9u);
    delta -= chunk;
  }
  --g_treasury_guard_bypass;
}

// Script counters (set_counter / inc_counter). Read-only walk of the open-addressed table.
std::vector<std::pair<std::string, int32_t>> ReadScriptCounters(bool* table_ok) {
  std::vector<std::pair<std::string, int32_t>> out;
  *table_ok = false;
  auto* holder = *GamePtr<void**>(addr::kScriptCounterTablePtrPtr);
  if (!holder) return out;
  const char* table = static_cast<const char*>(*holder);
  if (!table) return out;
  const uint32_t buckets = ReadField<uint32_t>(table, 0x00);
  const char* entries = ReadField<const char*>(table, 0x08);
  const char* deleted_key = ReadField<const char*>(table, 0x18);
  if (!entries || buckets == 0 || buckets > (1u << 22)) return out;
  *table_ok = true;
  for (uint32_t i = 0; i < buckets; ++i) {
    const char* e = entries + static_cast<size_t>(i) * 0x18u;
    const char* key = ReadField<const char*>(e, 0x00);
    if (!key || key[0] == '\0') continue;
    if (deleted_key && deleted_key[0] != '\0' && std::strcmp(key, deleted_key) == 0) continue;
    const size_t len = strnlen(key, 256);
    if (len == 0 || len >= 256) continue;
    out.emplace_back(std::string(key, len), ReadField<int32_t>(e, 0x10));
  }
  std::sort(out.begin(), out.end());
  return out;
}

struct ReplenResult {
  int units = 0;
  int soldiers = 0;
  int skipped_generals = 0;
};

bool FindArmyByTarget(const std::string& target, void** out_army, std::string* out_what,
                      std::string* err) {
  if (void* ch = FindCharacterByName(target, nullptr)) {
    void* army = CharacterArmy(ch);
    if (!army) {
      *err = "err: " + target + " has no army";
      return false;
    }
    *out_army = army;
    *out_what = "army of " + target;
    return true;
  }
  if (void* sett = LookupSettlementByName(target)) {
    void* army = ReadField<void*>(sett, 0x68);  // SETTLEMENT+0x68 garrison army
    if (!army) {
      *err = "err: " + target + " has no garrison";
      return false;
    }
    *out_army = army;
    *out_what = "garrison of " + target;
    return true;
  }
  *err = "err: no character or settlement named '" + target + "'";
  return false;
}

ReplenResult ReplenishArmyPercent(void* army, int64_t percent) {
  ReplenResult r;
  if (!army || percent <= 0) return r;
  auto** units = ReadField<void**>(army, 0x80);
  const uint32_t n = ArmyUnitCount(army);
  if (!units) return r;
  auto full_soldiers = GameFn<int32_t (*)(void*)>(addr::kFnEduGetFullSoldiers);
  auto add_soldiers = GameFn<void (*)(void*, int32_t, uint32_t)>(addr::kFnUnitAddSoldiers);
  for (uint32_t i = 0; i < n; ++i) {
    void* unit = units[i];
    if (!unit) continue;
    // UNIT+0x718: the general riding with this unit (bodyguard). M2EX skips bodyguards.
    if (ReadField<void*>(unit, 0x718) != nullptr) {
      ++r.skipped_generals;
      continue;
    }
    void* edu = ReadField<void*>(unit, 0x480);
    if (!edu) continue;
    const int32_t full = full_soldiers(edu);
    const int32_t cur = ReadField<int32_t>(unit, 0x724);
    if (full <= 0 || full > 10000 || cur < 0 || cur >= full) continue;
    const int64_t step = (static_cast<int64_t>(full) * percent + 99) / 100;
    const int32_t add = static_cast<int32_t>(std::min<int64_t>(step, full - cur));
    if (add <= 0) continue;
    const uint32_t exp = std::min<uint32_t>(ReadField<uint32_t>(unit, 0x710), 9u);
    add_soldiers(unit, add, exp);
    ++r.units;
    r.soldiers += add;
  }
  return r;
}

}  // namespace

struct ParsedM2exConsoleCommand {
  enum class Kind {
    None = 0,
    Status,
    Help,
    SetPopulation,
    GoToCapital,
    GoToSett,
    GoToPos,
    ShowCounter,
    ShowCounters,
    GiveSettlement,
    KillArmy,
    ReplenSoldiers,
    AdjustTreasury,
    BattleTimeMultiplier,
    GoToChar,
    AddSoldiers,
    DecimationArmy,
    SetHeir,
    EnterSettlement,
  };
  Kind kind = Kind::None;
  std::string target;
  std::string target2;
  std::string target3;
  int64_t int_val = 0;
  int64_t int_val2 = 0;
  double float_val = 0.0;
  bool valid = false;
  std::string error;
};

ParsedM2exConsoleCommand ParseM2exConsoleCommand(const std::string& cmdline) {
  using K = ParsedM2exConsoleCommand::Kind;
  ParsedM2exConsoleCommand out;
  const auto toks = Tokenize(cmdline);
  if (toks.empty()) return out;

  const std::string cmd = ToLowerAscii(toks[0]);

  auto join = [&](size_t from, size_t to) {
    std::string s;
    for (size_t i = from; i < to && i < toks.size(); ++i) {
      if (!s.empty()) s += ' ';
      s += toks[i];
    }
    return s;
  };

  if (cmd == "m2ex_status") {
    out.kind = K::Status;
    out.valid = (toks.size() == 1);
    if (!out.valid) out.error = "err: usage: m2ex_status";
    return out;
  }

  if (cmd == "m2ex_help") {
    out.kind = K::Help;
    out.valid = (toks.size() == 1);
    if (!out.valid) out.error = "err: usage: m2ex_help";
    return out;
  }

  if (cmd == "set_population") {
    out.kind = K::SetPopulation;
    if (toks.size() < 3) {
      out.error = "err: usage: set_population <settlement> <amount>";
      return out;
    }
    int64_t amt = 0;
    if (!ParseInt64Strict(toks.back(), &amt) || amt < 0 || amt > kMaxPopulation) {
      out.error = "err: set_population needs an amount from 0 to 2000000000";
      return out;
    }
    out.target = join(1, toks.size() - 1);
    out.int_val = amt;
    out.valid = true;
    return out;
  }

  if (cmd == "go_to_capital") {
    out.kind = K::GoToCapital;
    if (toks.size() == 1) {
      out.valid = true;
    } else if (toks.size() == 2) {
      out.target = toks[1];
      out.valid = true;
    } else {
      out.error = "err: usage: go_to_capital [faction]";
    }
    return out;
  }

  if (cmd == "go_to_sett") {
    out.kind = K::GoToSett;
    if (toks.size() < 2) {
      out.error = "err: usage: go_to_sett <settlement>";
      return out;
    }
    out.target = join(1, toks.size());
    out.valid = true;
    return out;
  }

  if (cmd == "go_to_pos") {
    out.kind = K::GoToPos;
    if (toks.size() != 3) {
      out.error = "err: usage: go_to_pos <x> <y>";
      return out;
    }
    int64_t x = 0, y = 0;
    if (!ParseInt64Strict(toks[1], &x) || !ParseInt64Strict(toks[2], &y)) {
      out.error = "err: go_to_pos requires integer coordinates <x> <y>";
      return out;
    }
    out.int_val = x;
    out.int_val2 = y;
    out.valid = true;
    return out;
  }

  if (cmd == "show_counter") {
    out.kind = K::ShowCounter;
    if (toks.size() != 2 || toks[1].empty()) {
      out.error = "err: usage: show_counter <name>";
      return out;
    }
    out.target = toks[1];
    out.valid = true;
    return out;
  }

  if (cmd == "show_counters") {
    out.kind = K::ShowCounters;
    out.valid = (toks.size() == 1);
    if (!out.valid) out.error = "err: usage: show_counters";
    return out;
  }

  if (cmd == "give_settlement") {
    out.kind = K::GiveSettlement;
    if (toks.size() < 3) {
      out.error = "err: usage: give_settlement <faction> <settlement>";
      return out;
    }
    out.target = toks[1];
    out.target2 = join(2, toks.size());
    out.valid = true;
    return out;
  }

  if (cmd == "kill_army") {
    out.kind = K::KillArmy;
    if (toks.size() < 2) {
      out.error = "err: usage: kill_army <character>";
      return out;
    }
    out.target = join(1, toks.size());
    out.valid = true;
    return out;
  }

  if (cmd == "replen_soldiers") {
    out.kind = K::ReplenSoldiers;
    if (toks.size() < 3) {
      out.error = "err: usage: replen_soldiers <character | settlement> <percent>";
      return out;
    }
    int64_t pct = 0;
    if (!ParseInt64Strict(toks.back(), &pct) || pct < 1 || pct > 100) {
      out.error = "err: replen_soldiers needs a percent from 1 to 100";
      return out;
    }
    out.target = join(1, toks.size() - 1);
    out.int_val = pct;
    out.valid = true;
    return out;
  }

  if (cmd == "adjust_treasury") {
    out.kind = K::AdjustTreasury;
    if (toks.size() != 2 && toks.size() != 3) {
      out.error = "err: usage: adjust_treasury [faction] <multiplier>";
      return out;
    }
    double mult = 0.0;
    if (!ParseDoubleStrict(toks.back(), &mult) || mult < 0.0 || mult > 1000.0) {
      out.error = "err: adjust_treasury needs a multiplier from 0 to 1000 (1.05 = 105%)";
      return out;
    }
    if (toks.size() == 3) out.target = toks[1];
    out.float_val = mult;
    out.valid = true;
    return out;
  }

  if (cmd == "battle_time_multiplier") {
    out.kind = K::BattleTimeMultiplier;
    if (toks.size() == 1) {
      out.int_val = 0;  // query
      out.valid = true;
      return out;
    }
    if (toks.size() == 2) {
      double mult = 0.0;
      if (!ParseDoubleStrict(toks[1], &mult) || mult < 0.0 || mult > 10.0) {
        out.error = "err: battle_time_multiplier needs a value from 0.0 to 10.0 (0 freezes clock)";
        return out;
      }
      out.int_val = 1;  // set
      out.float_val = mult;
      out.valid = true;
      return out;
    }
    out.error = "err: usage: battle_time_multiplier [0.0..10.0]";
    return out;
  }

  if (cmd == "go_to_char") {
    out.kind = K::GoToChar;
    if (toks.size() < 2) {
      out.error = "err: usage: go_to_char <character>";
      return out;
    }
    out.target = join(1, toks.size());
    out.valid = true;
    return out;
  }

  if (cmd == "set_heir") {
    out.kind = K::SetHeir;
    if (toks.size() < 2) {
      out.error = "err: usage: set_heir <character>";
      return out;
    }
    out.target = join(1, toks.size());
    out.valid = true;
    return out;
  }

  if (cmd == "enter_settlement") {
    out.kind = K::EnterSettlement;
    size_t end = toks.size();
    constexpr const char* kCounter = "counter=";
    if (end > 1 && toks[end - 1].rfind(kCounter, 0) == 0) {
      out.target2 = toks[--end].substr(std::strlen(kCounter));
      if (out.target2.empty() || out.target2.size() > 127) {
        out.error = "err: enter_settlement needs a counter name after counter=";
        return out;
      }
    }
    if (end < 3) {
      out.error = "err: usage: enter_settlement <settlement> <character> [counter=<event counter>]";
      return out;
    }
    out.target3 = toks[1];
    out.target = join(2, end);
    out.valid = true;
    return out;
  }

  if (cmd == "add_soldiers") {
    out.kind = K::AddSoldiers;
    if (toks.size() < 3) {
      out.error = "err: usage: add_soldiers <character | settlement> <count>";
      return out;
    }
    int64_t count = 0;
    if (!ParseInt64Strict(toks.back(), &count) || count < 1 || count > 10000) {
      out.error = "err: add_soldiers needs a count from 1 to 10000";
      return out;
    }
    out.target = join(1, toks.size() - 1);
    out.int_val = count;
    out.valid = true;
    return out;
  }

  if (cmd == "decimation_army") {
    out.kind = K::DecimationArmy;
    if (toks.size() < 2) {
      out.error = "err: usage: decimation_army <character | settlement> [percent]";
      return out;
    }
    if (toks.size() >= 3) {
      int64_t pct = 0;
      if (ParseInt64Strict(toks.back(), &pct)) {
        if (pct < 1 || pct > 99) {
          out.error = "err: decimation_army needs a percent from 1 to 99";
          return out;
        }
        out.target = join(1, toks.size() - 1);
        out.int_val = pct;
        out.valid = true;
        return out;
      }
    }
    out.target = join(1, toks.size());
    out.int_val = 10;
    out.valid = true;
    return out;
  }

  return out;
}

namespace {

using K = ParsedM2exConsoleCommand::Kind;

std::string RunSetPopulation(const ParsedM2exConsoleCommand& p) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  void* sett = LookupSettlementByName(p.target);
  if (!sett) return "err: settlement '" + p.target + "' not found";
  void** vt = *reinterpret_cast<void***>(sett);
  if (!vt) return "err: settlement not ready";
  // Population object at SETTLEMENT+0x2130; same setter as the Ironcrown add_population.
  const int32_t target = static_cast<int32_t>(std::clamp<int64_t>(p.int_val, 1, kMaxPopulation));
  GameFn<void (*)(void*, int32_t)>(addr::kFnSetPopulation)(static_cast<char*>(sett) + 0x2130, target);
  RefreshSettlementUi(sett);
  const int32_t now = reinterpret_cast<int32_t (*)(void*)>(vt[0x118 / 8])(sett);
  std::string msg = "Population of " + p.target + " set to " + std::to_string(now);
  if (p.int_val < 1) msg += " (minimum 1)";
  return msg;
}

std::string RunGoToCapital(const ParsedM2exConsoleCommand& p) {
  if (!CampaignActive()) return "err: campaign not active";
  char err[128]{};
  void* fac = FindFactionByNameOrPlayer(ToLowerAscii(p.target) == "player" ? std::string() : p.target,
                                        err, sizeof(err));
  if (!fac) return err[0] ? std::string(err) : std::string("err: faction not found");
  void* capital = ReadField<void*>(fac, 0x180);  // FACTION+0x180 capital (0x100976e02)
  if (!capital) return "err: that faction has no capital";
  int32_t x = 0, y = 0;
  if (!SettlementTile(capital, &x, &y)) return "err: capital position unavailable";
  std::string e;
  if (!SnapCampaignCamera(x, y, &e)) return e;
  return "Camera moved to capital (" + std::to_string(x) + ", " + std::to_string(y) + ")";
}

std::string RunGoToSett(const ParsedM2exConsoleCommand& p) {
  if (!CampaignActive()) return "err: campaign not active";
  void* sett = LookupSettlementByName(p.target);
  if (!sett) return "err: settlement '" + p.target + "' not found";
  int32_t x = 0, y = 0;
  if (!SettlementTile(sett, &x, &y)) return "err: settlement position unavailable";
  std::string e;
  if (!SnapCampaignCamera(x, y, &e)) return e;
  return "Camera moved to " + p.target + " (" + std::to_string(x) + ", " + std::to_string(y) + ")";
}

std::string RunGoToPos(const ParsedM2exConsoleCommand& p) {
  std::string e;
  if (!SnapCampaignCamera(p.int_val, p.int_val2, &e)) return e;
  return "Camera moved to (" + std::to_string(p.int_val) + ", " + std::to_string(p.int_val2) + ")";
}

std::string RunShowCounter(const ParsedM2exConsoleCommand& p) {
  if (!CampaignActive()) return "err: campaign not active";
  bool ok = false;
  const auto counters = ReadScriptCounters(&ok);
  if (!ok) return "err: script counters not available";
  const std::string want = ToLowerAscii(p.target);
  const std::pair<std::string, int32_t>* hit = nullptr;
  for (const auto& c : counters) {
    if (c.first == p.target) {
      hit = &c;
      break;
    }
    if (!hit && ToLowerAscii(c.first) == want) hit = &c;
  }
  if (!hit) return "err: counter '" + p.target + "' not found (counters exist once a script sets them)";
  return hit->first + " = " + std::to_string(hit->second);
}

std::string RunShowCounters() {
  if (!CampaignActive()) return "err: campaign not active";
  bool ok = false;
  const auto counters = ReadScriptCounters(&ok);
  if (!ok) return "err: script counters not available";
  if (counters.empty()) return "No script counters are set";
  std::string text = std::to_string(counters.size()) + " script counters:";
  size_t shown = 0;
  for (const auto& c : counters) {
    std::string line = "\n" + c.first + " = " + std::to_string(c.second);
    if (text.size() + line.size() > 3900) break;
    text += line;
    ++shown;
  }
  if (shown < counters.size()) {
    text += "\n... " + std::to_string(counters.size() - shown) + " more (use show_counter <name>)";
  }
  return text;
}

// give_settlement: same transfer the stock capture_settlement performs (0x1004d0fb0..fd7),
// SETTLEMENT vtable +0x140 (sett, nullptr, faction, 5) then 0x10070f6f0(sett, 1), but to any
// faction. No diplomatic event is raised, so it is not a transgression.
std::string RunGiveSettlement(const ParsedM2exConsoleCommand& p) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  char ferr[128]{};
  const std::string fname = ToLowerAscii(p.target) == "player" ? std::string() : p.target;
  void* fac = FindFactionByNameOrPlayer(fname, ferr, sizeof(ferr));
  if (!fac) return ferr[0] ? std::string(ferr) : std::string("err: faction not found");
  void* sett = LookupSettlementByName(p.target2);
  if (!sett) return "err: settlement '" + p.target2 + "' not found";
  if (ReadField<void*>(sett, 0x270) == fac) return p.target2 + " already belongs to that faction";
  void** vt = *reinterpret_cast<void***>(sett);
  if (!vt || !vt[0x140 / 8]) return "err: settlement not ready";
  auto transfer = reinterpret_cast<void (*)(void*, void*, void*, int32_t)>(vt[0x140 / 8]);
  transfer(sett, nullptr, fac, 5);
  GameFn<void (*)(void*, uint8_t)>(addr::kFnSettlementAfterCapture)(sett, 1u);
  RefreshSettlementUi(sett);
  if (ReadField<void*>(sett, 0x270) != fac) {
    return "err: the game refused to transfer " + p.target2;
  }
  return p.target2 + " now belongs to " + (fname.empty() ? std::string("your faction") : p.target);
}

// kill_army: ARMY::disband(army, kill_general=1, kill_characters=1, death=3, 1, 0), the
// argument set most engine "destroy army" callers use (e.g. 0x1008adeb4, 0x1006a70df).
// Without an army the character alone dies via the stock kill_character pair.
std::string RunKillArmy(const ParsedM2exConsoleCommand& p) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  void* campaign = *GamePtr<void*>(addr::kCampaignPtr);
  if (GameFn<uint8_t (*)(void*)>(addr::kFnCampaignDeferKills)(campaign) != 0) {
    return "err: the campaign is resolving an action; try again in a moment";
  }
  void* fac = nullptr;
  void* ch = FindCharacterByName(p.target, &fac);
  if (!ch) return "err: character '" + p.target + "' not found";
  void* army = CharacterArmy(ch);
  if (army) {
    const uint32_t units = ArmyUnitCount(army);
    GameFn<void (*)(void*, uint8_t, uint8_t, uint32_t, uint8_t, uint8_t)>(addr::kFnArmyDisband)(
        army, 1u, 1u, 3u, 1u, 0u);
    mfmtw::qol::DiagLog("console", "kill_army '%s' units=%u", p.target.c_str(), units);
    return "Destroyed the army of " + p.target + " (" + std::to_string(units) + " units)";
  }
  GameFn<void (*)(void*, int32_t)>(addr::kFnCharacterSetDeathType)(ch, 1);
  GameFn<void (*)(void*, uint8_t)>(addr::kFnCharacterSetDead)(ch, 1u);
  return p.target + " had no army and was killed";
}

std::string RunReplenSoldiers(const ParsedM2exConsoleCommand& p) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  void* army = nullptr;
  std::string what;
  if (!FindArmyByTarget(p.target, &army, &what, &err)) return err;
  const ReplenResult r = ReplenishArmyPercent(army, p.int_val);
  std::string msg = "Replenished " + std::to_string(r.units) + " units (+" +
                    std::to_string(r.soldiers) + " soldiers) in the " + what;
  if (r.skipped_generals > 0) msg += "; bodyguards skipped";
  return msg;
}

std::string RunBattleTimeMultiplier(const ParsedM2exConsoleCommand& p) {
  std::ostringstream os;
  if (p.int_val == 0) {
    os << "battle_time_multiplier = " << mfmtw::qol::EffectiveBattleTimeMultiplier();
    return os.str();
  }
  const float val = static_cast<float>(p.float_val);
  mfmtw::qol::SetRuntimeBattleTimeMultiplier(val);
  const float live = mfmtw::qol::EffectiveBattleTimeMultiplier();
  os << "battle_time_multiplier set to " << live;
  if (live == 0.0f) os << " (battle clock frozen)";
  return os.str();
}

std::string RunGoToChar(const ParsedM2exConsoleCommand& p) {
  if (!CampaignActive()) return "err: campaign not active";
  void* ch = FindCharacterByName(p.target, nullptr);
  if (!ch) return "err: character '" + p.target + "' not found";
  int32_t x = 0, y = 0;
  if (!StratObjectTile(ch, &x, &y)) {
    void* army = CharacterArmy(ch);
    if (!army || !StratObjectTile(army, &x, &y)) {
      return "err: character position unavailable";
    }
  }
  std::string e;
  if (!SnapCampaignCamera(x, y, &e)) return e;
  return "Camera moved to " + p.target + " (" + std::to_string(x) + ", " + std::to_string(y) + ")";
}

// set_heir: what the family tree's own button does, for any named character of the faction. A
// character outside the family tree is taken into the family first, exactly as the game does for a
// `heir` in descr_strat (0x100bf115a); otherwise its setter would leave the faction without an heir.
std::string RunSetHeir(const ParsedM2exConsoleCommand& p) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  void* fac = nullptr;
  void* ch = FindCharacterByName(p.target, &fac);
  if (!ch || !fac) return "err: character '" + p.target + "' not found";
  auto* rec = ReadField<uint8_t*>(ch, 0xC0);
  void** vt = ReadField<void**>(ch, 0x00);
  constexpr int32_t kNamedCharacter = 7;
  if (!rec || !vt || !vt[0x100 / 8] || ReadField<void*>(rec, 0x268) != fac ||
      reinterpret_cast<int32_t (*)(void*)>(vt[0x100 / 8])(ch) != kNamedCharacter) {
    return "err: '" + p.target + "' is not a named character of a faction";
  }
  // +0x308: 1 alive, 2 male, 4 under age. +0x78: 1 leader, 2 heir. Same tests as 0x10020c2ac.
  if ((ReadField<uint16_t>(rec, 0x308) & 0x7u) != 0x3u) {
    return "err: '" + p.target + "' cannot be an heir (must be a living grown man)";
  }
  if ((rec[0x78] & 1u) != 0u) return "err: '" + p.target + "' is already the faction leader";
  if (ReadField<void*>(fac, 0x190) == rec) return p.target + " is already the faction heir";
  rec[0x309] |= 0x20u;
  GameFn<void (*)(void*, void*, uint8_t)>(addr::kFnFactionSetHeir)(fac, rec, 1u);
  if (ReadField<void*>(fac, 0x190) != rec) return "err: the game did not accept the new heir";
  mfmtw::qol::DiagLog("console", "set_heir '%s'", p.target.c_str());
  return p.target + " is now the faction heir";
}

// enter_settlement: puts a general on the map, with his army, into a settlement of his own faction,
// wherever he stands. Scripts cannot do that otherwise: spawn_army never uses a city's tile, and
// move_character leaves the army standing on top of the city. The same steps as the game's own
// faction_emerge (0x10011475a): enter an empty settlement, or join the army that is already in it.
// Everything is checked first; when there is no room nothing changes and he stays where he is.
std::string TryEnterSettlement(const ParsedM2exConsoleCommand& p, bool* inside) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  void* campaign = *GamePtr<void*>(addr::kCampaignPtr);
  if (GameFn<uint8_t (*)(void*)>(addr::kFnCampaignDeferKills)(campaign) != 0) {
    return "err: the campaign is resolving an action; try again in a moment";
  }
  void* sett = LookupSettlementByName(p.target3);
  if (!sett) return "err: settlement '" + p.target3 + "' not found";
  void* fac = nullptr;
  void* ch = FindCharacterByName(p.target, &fac);
  if (!ch || !fac) return "err: character '" + p.target + "' not found";
  if (ReadField<void*>(sett, 0x270) != fac) {
    return "err: " + p.target3 + " does not belong to the faction of " + p.target;
  }
  const auto resident_in = [&] {
    return GameFn<void* (*)(void*)>(addr::kFnCharacterGetSettlement)(ch);
  };
  if (resident_in() == sett) {
    *inside = true;
    return p.target + " is already in " + p.target3;
  }
  // Only a named general who leads a land army on the open map: not in another town, fort or ship,
  // not besieging (army +0xF0), not in the middle of a move (+0x348, which the game's Settle respects).
  constexpr int32_t kNamedCharacter = 7;
  void** vt = ReadField<void**>(ch, 0x00);
  void* army = CharacterArmy(ch);
  if (!vt || !vt[0x100 / 8] ||
      reinterpret_cast<int32_t (*)(void*)>(vt[0x100 / 8])(ch) != kNamedCharacter || !army ||
      ReadField<void*>(army, 0x128) != ch || ReadField<uint8_t>(army, 0xC4) != 0 ||
      ReadField<void*>(army, 0x168) || ReadField<void*>(army, 0xE0) || ReadField<void*>(ch, 0x160) ||
      ReadField<void*>(army, 0xF0) ||
      GameFn<void* (*)(void*)>(addr::kFnCharacterCurrentAction)(static_cast<char*>(ch) + 0x348)) {
    return "err: '" + p.target + "' is not a named general standing on the map with his army";
  }
  if (ReadField<uint8_t>(sett, 0xF0) != 0) return "err: " + p.target3 + " is under siege";

  const auto can_admit = GameFn<uint8_t (*)(void*, void*)>(addr::kFnResidenceCanAdmit);
  void* resident = ReadField<void*>(sett, 0x68);
  const bool admit = can_admit(sett, ch) != 0;
  const std::string no_room = "err: no room in " + p.target3 + " for the army of " + p.target;
  constexpr uint32_t kFullArmy = 20u;
  if (!admit && (!resident || ReadField<uint8_t>(resident, 0xC4) != 0 ||
                 ArmyUnitCount(resident) + ArmyUnitCount(army) > kFullArmy)) {
    return no_room;
  }
  addr::Pos2i tile{}, from{};
  if (!SettlementTile(sett, &tile.x, &tile.y) || !StratObjectTile(ch, &from.x, &from.y)) {
    return "err: settlement not ready";
  }

  const auto place = [&](addr::Pos2i at) {
    GameFn<void (*)(void*)>(addr::kFnCharacterLeaveTile)(ch);
    GameFn<void (*)(void*, addr::Pos2i)>(addr::kFnCharacterPlaceAt)(ch, at);
    GameFn<void (*)(void*)>(addr::kFnCharacterArriveOnTile)(ch);
  };
  place(tile);
  if (!admit) {
    // The game's own test includes the way there, so it can only be asked from the city's tile.
    if (GameFn<uint8_t (*)(void*, void*, uint32_t)>(addr::kFnArmyMerge)(resident, army, 1u) == 0) {
      place(from);
      return no_room;
    }
    GameFn<void (*)(void*, uint32_t)>(addr::kFnCharacterSetMoveState)(ch, 2u);
    GameFn<void (*)(void*, void*)>(addr::kFnArmyDoMerge)(resident, army);
  }
  GameFn<void (*)(void*)>(addr::kFnCharacterSettle)(ch);
  RefreshSettlementUi(sett);
  *inside = resident_in() == sett;
  if (!*inside && CharacterArmy(ch) == army) place(from);  // never left standing on top of the city
  mfmtw::qol::DiagLog("console", "enter_settlement '%s' %s: %s", p.target.c_str(), p.target3.c_str(),
                      !*inside ? "refused" : admit ? "entered" : "joined the army inside");
  if (!*inside) return "err: the game did not let " + p.target + " into " + p.target3;
  return p.target + " is now in " + p.target3;
}

// counter=<name>: the event counter becomes 1 when he is inside, 0 when not, for the script to test.
std::string RunEnterSettlement(const ParsedM2exConsoleCommand& p) {
  bool inside = false;
  const std::string msg = TryEnterSettlement(p, &inside);
  if (!p.target2.empty() && CampaignActive()) {
    struct { const char* str = nullptr; uint32_t hash = 0, pad = 0; } name;
    GameFn<void (*)(void*, const char*)>(addr::kFnHashedStringAssign)(&name, p.target2.c_str());
    GameFn<void (*)(void*, void*, int32_t)>(addr::kFnSetEventCounter)(
        GamePtr<void>(addr::kEventCounterRegistry), &name, inside ? 1 : 0);
    GameFn<void (*)(void*)>(addr::kFnHashedStringFree)(&name);
  }
  return msg;
}

std::string RunAddSoldiers(const ParsedM2exConsoleCommand& p) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  void* army = nullptr;
  std::string what;
  if (!FindArmyByTarget(p.target, &army, &what, &err)) return err;
  auto** units = ReadField<void**>(army, 0x80);
  const uint32_t n = ArmyUnitCount(army);
  if (!units) return "err: army unit list unavailable";
  auto full_soldiers = GameFn<int32_t (*)(void*)>(addr::kFnEduGetFullSoldiers);
  auto add_soldiers = GameFn<void (*)(void*, int32_t, uint32_t)>(addr::kFnUnitAddSoldiers);
  int units_touched = 0;
  int64_t total_added = 0;
  for (uint32_t i = 0; i < n; ++i) {
    void* unit = units[i];
    if (!unit) continue;
    void* edu = ReadField<void*>(unit, 0x480);
    if (!edu) continue;
    const int32_t full = full_soldiers(edu);
    const int32_t cur = ReadField<int32_t>(unit, 0x724);
    if (full <= 0 || full > 10000 || cur < 0 || cur >= full) continue;
    const int32_t add = static_cast<int32_t>(std::min<int64_t>(p.int_val, full - cur));
    if (add <= 0) continue;
    const uint32_t exp = std::min<uint32_t>(ReadField<uint32_t>(unit, 0x710), 9u);
    add_soldiers(unit, add, exp);
    ++units_touched;
    total_added += add;
  }
  return "Added " + std::to_string(total_added) + " soldiers across " +
         std::to_string(units_touched) + " units in the " + what;
}

std::string RunDecimationArmy(const ParsedM2exConsoleCommand& p) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  void* army = nullptr;
  std::string what;
  if (!FindArmyByTarget(p.target, &army, &what, &err)) return err;
  auto** units = ReadField<void**>(army, 0x80);
  const uint32_t n = ArmyUnitCount(army);
  if (!units) return "err: army unit list unavailable";
  int units_touched = 0;
  int64_t total_removed = 0;
  for (uint32_t i = 0; i < n; ++i) {
    void* unit = units[i];
    if (!unit) continue;
    const int32_t cur = ReadField<int32_t>(unit, 0x724);
    if (cur <= 1) continue;
    const int64_t loss = std::max<int64_t>(1, (static_cast<int64_t>(cur) * p.int_val) / 100);
    const int32_t next = static_cast<int32_t>(std::max<int64_t>(1, static_cast<int64_t>(cur) - loss));
    const int32_t removed = cur - next;
    if (removed <= 0) continue;
    WriteField<int32_t>(unit, 0x724, next);
    ++units_touched;
    total_removed += removed;
  }
  return "Decimated " + std::to_string(units_touched) + " units (-" +
         std::to_string(total_removed) + " soldiers) in the " + what;
}

std::string RunAdjustTreasury(const ParsedM2exConsoleCommand& p) {
  std::string err;
  if (!CheckCampaignMutable(&err)) return err;
  char ferr[128]{};
  void* fac = FindFactionByNameOrPlayer(p.target, ferr, sizeof(ferr));
  if (!fac) return ferr[0] ? std::string(ferr) : std::string("err: faction not found");
  const int32_t current = ReadField<int32_t>(fac, 0xC68);
  const double wanted = std::round(static_cast<double>(current) * p.float_val);
  const int64_t target =
      static_cast<int64_t>(std::clamp(wanted, static_cast<double>(-kMaxTreasury),
                                      static_cast<double>(kMaxTreasury)));
  ApplyTreasuryDelta(fac, target - static_cast<int64_t>(current));
  const int32_t updated = ReadField<int32_t>(fac, 0xC68);
  return "Treasury " + std::to_string(current) + " -> " + std::to_string(updated);
}

}  // namespace

bool TryHandleM2exConsoleCommand(const std::string& cmdline, std::string* out_message) {
  const auto parsed = ParseM2exConsoleCommand(cmdline);
  if (parsed.kind == K::None) return false;

  std::string msg;
  if (!parsed.valid) {
    msg = parsed.error;
  } else {
    switch (parsed.kind) {
      case K::Status: {
        const auto& qol = mfmtw::qol::GetConfig();
        const auto& m2 = mfmtw::qol::GetM2exConfig();
        std::ostringstream os;
        os << "m2ex_mode=" << (qol.m2ex_mode ? 1 : 0)
           << " armour_upgrade_gating=" << (m2.armour_upgrade_gating_universal ? 1 : 0)
           << " population_on_disband=" << (m2.population_on_disband ? 1 : 0)
           << " easy_nightfight=" << (m2.easy_nightfight ? 1 : 0)
           << " unit_replenish_rate=" << m2.unit_replenish_rate
           << " siege_surrender=" << (m2.siege_surrender ? 1 : 0)
           << " camera_min_height=" << m2.camera_min_height
           << " camera_max_height=" << m2.camera_max_height
           << " min_rightclick_drag=" << M2exRightClickDragPixels()
           << " battle_time_multiplier=" << mfmtw::qol::EffectiveBattleTimeMultiplier()
           << " rolloff_factor=" << m2.rolloff_factor
           << " stratmap_rolloff_factor=" << m2.stratmap_rolloff_factor
           << " doppler_factor=" << m2.doppler_factor
           << " battle_morale=" << mfmtw::qol::EffectiveBattleMorale(0) << "/"
           << mfmtw::qol::EffectiveBattleMorale(1) << "/"
           << mfmtw::qol::EffectiveBattleMorale(2) << "/"
           << mfmtw::qol::EffectiveBattleMorale(3)
           << " loaded_from_data=" << (m2.loaded_from_data ? 1 : 0);
        msg = os.str();
        break;
      }
      case K::Help:
        msg =
            "-- M2EX console commands --\n"
            "m2ex_status | m2ex_help\n"
            "set_population <settlement> <amount>\n"
            "go_to_capital [faction] | go_to_sett <settlement> | go_to_char <character> | go_to_pos <x> <y>\n"
            "show_counter <name> | show_counters\n"
            "give_settlement <faction> <settlement>\n"
            "set_heir <character>\n"
            "enter_settlement <settlement> <character> [counter=<event counter>]\n"
            "kill_army <character> | replen_soldiers <character|settlement> <percent>\n"
            "add_soldiers <character|settlement> <count> | decimation_army <character|settlement> [pct]\n"
            "battle_time_multiplier [0.0..10.0]\n"
            "adjust_treasury [faction] <multiplier>";
        break;
      case K::SetPopulation:
        msg = RunSetPopulation(parsed);
        break;
      case K::GoToCapital:
        msg = RunGoToCapital(parsed);
        break;
      case K::GoToSett:
        msg = RunGoToSett(parsed);
        break;
      case K::GoToPos:
        msg = RunGoToPos(parsed);
        break;
      case K::ShowCounter:
        msg = RunShowCounter(parsed);
        break;
      case K::ShowCounters:
        msg = RunShowCounters();
        break;
      case K::GiveSettlement:
        msg = RunGiveSettlement(parsed);
        break;
      case K::KillArmy:
        msg = RunKillArmy(parsed);
        break;
      case K::ReplenSoldiers:
        msg = RunReplenSoldiers(parsed);
        break;
      case K::AdjustTreasury:
        msg = RunAdjustTreasury(parsed);
        break;
      case K::BattleTimeMultiplier:
        msg = RunBattleTimeMultiplier(parsed);
        break;
      case K::GoToChar:
        msg = RunGoToChar(parsed);
        break;
      case K::SetHeir:
        msg = RunSetHeir(parsed);
        break;
      case K::EnterSettlement:
        msg = RunEnterSettlement(parsed);
        break;
      case K::AddSoldiers:
        msg = RunAddSoldiers(parsed);
        break;
      case K::DecimationArmy:
        msg = RunDecimationArmy(parsed);
        break;
      case K::None:
        return false;
    }
  }
  if (out_message) *out_message = std::move(msg);
  return true;
}

}  // namespace mfmtw::feral
