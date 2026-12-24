#include "hooks_modules.h"

#include <cxxabi.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "feral_addresses.h"
#include "fps_overlay.h"
#include "hook_engine.h"
#include "input_cocoa.h"
#include "qol_features.h"
#include "tdebug_data.h"

// `tdebug` (expanded console): a panel that describes whatever is under the mouse. Read only: it
// changes nothing in the game. Runs once per frame on the game's main thread (the thread that also
// updates the cursor), and rebuilds the text a few times per second.
//
// Every pointer is read with ReadMem, which reports a bad address instead of crashing, and game
// functions are only called on objects whose class was confirmed by its vtable.

namespace mfmtw::feral {

namespace {

using Lines = std::vector<std::string>;

constexpr auto kRefresh = std::chrono::milliseconds(150);
constexpr size_t kPanelLines = 34;
constexpr size_t kPanelColumns = 104;

bool g_on = false;
bool g_data_loaded = false;
mfmtw::tdebug::ModelData g_data;
std::string g_last_panel;
std::string g_last_logged;

bool ReadMem(const void* addr, void* out, size_t len) {
  if (reinterpret_cast<uintptr_t>(addr) < 0x1000u) return false;
  mach_vm_size_t got = 0;
  return mach_vm_read_overwrite(mach_task_self(), reinterpret_cast<mach_vm_address_t>(addr), len,
                                reinterpret_cast<mach_vm_address_t>(out), &got) == KERN_SUCCESS &&
         got == len;
}

// The field, or T{} when the address is not readable.
template <typename T>
T Field(const void* base, size_t off) {
  T v{};
  if (!base || !ReadMem(static_cast<const char*>(base) + off, &v, sizeof(T))) return T{};
  return v;
}

std::string CStr(const char* p) {
  std::string out;
  for (char c = 0; p && out.size() < 128 && ReadMem(p + out.size(), &c, 1) && c != '\0';)
    out.push_back(static_cast<unsigned char>(c) < 0x20 ? ' ' : c);
  return out;
}

bool IsClass(const void* obj, uint64_t static_vtable) {
  return obj && Field<uint64_t>(obj, 0) == GameAddr(static_vtable);
}

bool InGameText(uintptr_t fn) { return fn >= TextStart() && fn < TextEnd(); }

// C++ class name of a game object, e.g. "SM::WATCHTOWER".
std::string ClassName(const void* obj) {
  const auto* vtable = Field<const void*>(obj, 0);
  if (!vtable || !InGameText(Field<uintptr_t>(vtable, 0))) return {};
  const std::string raw = CStr(Field<const char*>(Field<const void*>(
      static_cast<const char*>(vtable) - sizeof(void*), 0), sizeof(void*)));
  int status = 0;
  char* nice = abi::__cxa_demangle(raw.c_str(), nullptr, nullptr, &status);
  std::string out = status == 0 && nice ? nice : raw;
  std::free(nice);
  return out;
}

// The engine's own conversion of its display strings (used by show_cursorstat, list_characters).
std::string UiText(const void* ui_string) {
  if (!Field<const void*>(ui_string, 0)) return {};
  return CStr(GameFn<const char* (*)(const void*)>(addr::kFnUiStringToAscii)(ui_string));
}

std::string Num(long long v) { return std::to_string(v); }

// ---- factions -----------------------------------------------------------------------------------

std::string FactionName(uint32_t id) {
  if (id >= FactionCountLive()) return {};
  return CStr(Field<const char*>(Field<const void*>(GamePtr<void>(addr::kFactionDb), 0),
                                 static_cast<size_t>(id) * 0x170u + 8u));
}

uint32_t FactionId(const void* faction) {
  return faction ? Field<uint32_t>(faction, 0x168) : 0xffffffffu;
}

std::string FactionTag(const void* faction) {
  const std::string name = faction ? FactionName(FactionId(faction)) : std::string();
  return name.empty() ? "none" : name + " (id " + Num(FactionId(faction)) + ")";
}

const char* StanceName(int32_t stance) {
  if (stance <= 0) return "allied with you";
  if (stance < 200) return "suspicious of you";
  if (stance < 400) return "neutral to you";
  if (stance < 600) return "hostile to you";
  return "at war with you";
}

void AddFaction(Lines* out, void* faction) {
  if (!faction) return;
  const std::string name = FactionName(FactionId(faction));
  std::string line = "faction: " + FactionTag(faction);
  if (const auto it = g_data.cultures.find(name); it != g_data.cultures.end())
    line += ", culture " + it->second;
  // Custom battles have no campaign, and so no player faction or diplomacy to ask about.
  void* player = *GamePtr<void*>(addr::kCampaignPtr) ? LookupPlayerFaction() : nullptr;
  if (player && faction == player) {
    line += ", you";
  } else if (player && !name.empty()) {
    line += std::string(", ") + StanceName(GameFn<int32_t (*)(void*, uint32_t)>(
                                    addr::kFnFactionGetStance)(faction, FactionId(player)));
  }
  out->push_back(line);
  out->push_back("  money " + Num(Field<int32_t>(faction, 0xC68)) + ", settlements " +
                 Num(Field<uint32_t>(faction, 0x224)) + ", characters " +
                 Num(Field<uint32_t>(faction, 0x1F4)));
}

// ---- units and armies ---------------------------------------------------------------------------

// Entry number in export_descr_unit.txt order, or -1 when the pointer is not a unit type.
int EduIndex(const void* edu) {
  const auto base = reinterpret_cast<uintptr_t>(GetLiveEduDbPtr()) + 8u;
  const auto p = reinterpret_cast<uintptr_t>(edu);
  if (p < base || (p - base) % 0x520u != 0) return -1;
  const size_t index = (p - base) / 0x520u;
  return index < GetLiveEduCount() ? static_cast<int>(index) : -1;
}

struct UnitInfo {
  std::string type;
  int edu_index = -1;
  int soldiers = 0, full = 0, exp = 0, weapon = 0, armour = 0;
};

bool ReadUnit(void* unit, UnitInfo* out) {
  void* edu = Field<void*>(unit, 0x480);
  out->edu_index = EduIndex(edu);
  if (out->edu_index < 0) return false;
  out->type = CStr(Field<const char*>(edu, 0));
  out->soldiers = Field<int32_t>(unit, 0x724);
  out->full = GameFn<int32_t (*)(void*)>(addr::kFnEduGetFullSoldiers)(edu);
  out->exp = static_cast<int>(std::min<uint32_t>(Field<uint32_t>(unit, 0x710), 9u));
  // Packed upgrade bits, as read by the stock list_units (0x1002b35c0 and 0x1002b3950).
  const uint32_t bits = Field<uint32_t>(unit, 0x864);
  out->weapon = static_cast<int>((bits >> 8) & 0x1fu);
  out->armour = static_cast<int>((bits >> 13) & 0x1fu);
  return !out->type.empty();
}

void* UnitFaction(void* unit) {
  void* army = Field<void*>(unit, 0x460);
  const auto get = Field<uintptr_t>(Field<const void*>(army, 0), 0x10);
  return army && InGameText(get) ? reinterpret_cast<void* (*)(void*)>(get)(army) : nullptr;
}

void AddUnit(Lines* out, void* unit, bool in_battle) {
  UnitInfo u;
  if (!ReadUnit(unit, &u)) return;
  void* faction = UnitFaction(unit);
  out->push_back("UNIT " + u.type + " (unit no. " + Num(u.edu_index) + ")");
  out->push_back("soldiers " + Num(u.soldiers) + " of " + Num(u.full) + ", experience " +
                 Num(u.exp) + ", weapon +" + Num(u.weapon) + ", armour +" + Num(u.armour));
  if (in_battle) {
    char pos[96];
    std::snprintf(pos, sizeof(pos), "position x %.1f, z %.1f, height %.1f",
                  static_cast<double>(Field<float>(unit, 0x3984)),
                  static_cast<double>(Field<float>(unit, 0x398c)),
                  static_cast<double>(Field<float>(unit, 0x3988)));
    out->push_back(pos);
  }
  const Lines models =
      mfmtw::tdebug::UnitModelLines(g_data, u.type, FactionName(FactionId(faction)), u.armour);
  out->insert(out->end(), models.begin(), models.end());
  AddFaction(out, faction);
}

void AddArmy(Lines* out, const char* label, void* army) {
  const uint32_t count = std::min<uint32_t>(Field<uint32_t>(army, 0x8C), 64u);
  void* const* units = Field<void* const*>(army, 0x80);
  struct Group {
    int units = 0, soldiers = 0;
    std::string model;
  };
  std::map<std::string, Group> groups;
  int total_units = 0, total_soldiers = 0;
  for (uint32_t i = 0; i < count; ++i) {
    UnitInfo u;
    if (!ReadUnit(Field<void*>(units, i * sizeof(void*)), &u)) continue;
    Group& g = groups[u.type];
    ++g.units;
    g.soldiers += u.soldiers;
    if (const auto* def = mfmtw::tdebug::FindUnit(g_data, u.type))
      g.model = mfmtw::tdebug::UnitModelName(*def, u.armour);
    ++total_units;
    total_soldiers += u.soldiers;
  }
  if (total_units == 0) return;
  out->push_back(std::string(label) + ": " + Num(total_units) + " units, " + Num(total_soldiers) +
                 " soldiers");
  for (const auto& [type, g] : groups)
    out->push_back("  " + Num(g.units) + "x " + type + " (" + Num(g.soldiers) + " men), model " +
                   g.model);
}

// ---- campaign map -------------------------------------------------------------------------------

void AddSettlement(Lines* out, void* sett) {
  const auto call = [&](size_t slot) { return Field<uintptr_t>(Field<const void*>(sett, 0), slot); };
  const std::string name = CStr(Field<const char*>(sett, 0x258));
  std::string shown;
  if (const uintptr_t fn = call(0x150); InGameText(fn))
    shown = UiText(reinterpret_cast<const void* (*)(void*)>(fn)(sett));
  void* faction = Field<void*>(sett, 0x270);
  out->push_back("SETTLEMENT " + name + (shown.empty() ? "" : " \"" + shown + "\"") +
                 (Field<void*>(faction, 0x180) == sett ? ", capital" : ""));
  std::string line = std::string(Field<uint8_t>(sett, 0x2A8) ? "castle" : "city") + ", level " +
                     Num(Field<uint32_t>(sett, 0x29C));
  if (const uintptr_t fn = call(0x118); InGameText(fn))
    line += ", population " + Num(reinterpret_cast<int32_t (*)(void*)>(fn)(sett));
  if (Field<uint8_t>(sett, 0xF0)) line += ", under siege";
  out->push_back(line);
  out->push_back("queued: " + Num(Field<uint32_t>(sett, 0x480 + 0x2F0)) + " buildings, " +
                 Num(Field<uint32_t>(sett, 0x460)) + " units");
  AddFaction(out, faction);
  AddArmy(out, "garrison", Field<void*>(sett, 0x68));
}

void AddCharacter(Lines* out, void* ch) {
  void* faction = GameFn<void* (*)(void*)>(addr::kFnCharacterGetFaction)(ch);
  const char* record = Field<const char*>(ch, 0xC0);
  std::string type;
  if (const auto fn = Field<uintptr_t>(Field<const void*>(ch, 0), 0x100); InGameText(fn)) {
    const uint32_t id = reinterpret_cast<uint32_t (*)(void*)>(fn)(ch);
    if (id <= 0xDu) type = CStr(GameFn<const char* (*)(uint32_t)>(addr::kFnCharacterTypeName)(id));
  }
  out->push_back("CHARACTER " + (record ? UiText(record + 8) : std::string("?")) + ", " + type);
  char mp[64];
  std::snprintf(mp, sizeof(mp), "movement %.0f of %.0f",
                static_cast<double>(Field<float>(ch, 0x12C)),
                static_cast<double>(Field<float>(ch, 0x2EC)));
  out->push_back(mp);
  AddFaction(out, faction);
  const Lines models =
      mfmtw::tdebug::CharacterModelLines(g_data, type, FactionName(FactionId(faction)));
  out->insert(out->end(), models.begin(), models.end());
  AddArmy(out, "army", GameFn<void* (*)(void*)>(addr::kFnCharacterGetArmy)(ch));
}

void AddTile(Lines* out, int32_t x, int32_t y) {
  const char* map = *GamePtr<const char*>(addr::kStratMapPtr);
  const int32_t w = Field<int32_t>(map, 0x40), h = Field<int32_t>(map, 0x44);
  if (!map || x < 0 || y < 0 || x >= w || y >= h) return;
  const char* tile = Field<const char*>(map, 0x68) +
                     (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 0x40u;
  const uint32_t region = Field<uint32_t>(tile, 0x20);
  std::string line = "TILE " + Num(x) + ", " + Num(y) + "  region " + Num(region);
  if (region < (mfmtw::qol::GetConfig().extended_regions ? 512u : 200u)) {
    const char* rec = map + static_cast<size_t>(region) * 0x318u;
    line += " " + CStr(Field<const char*>(rec, 0xB0));
    const std::string shown = UiText(rec + 0x390);
    if (!shown.empty()) line += " \"" + shown + "\"";
    line += ", owner " + FactionTag(Field<void*>(rec, 0x380));
  }
  out->push_back(line);

  // Everything standing on this tile: a linked list (next at +8).
  void* obj = Field<void*>(tile, 0);
  for (int i = 0; obj && i < 24; ++i, obj = Field<void*>(obj, 8)) {
    if (IsClass(obj, addr::kVtSettlement)) {
      AddSettlement(out, obj);
    } else if (IsClass(obj, addr::kVtCharacter)) {
      AddCharacter(out, obj);
    } else if (IsClass(obj, addr::kVtFort)) {
      out->push_back("FORT");
      AddArmy(out, "garrison", Field<void*>(obj, 0x68));
    } else {
      const std::string name = ClassName(obj);
      if (name.empty()) break;  // Not a game object: stop instead of following it.
      out->push_back("OBJECT " + name);
      const auto kind_fn = Field<uintptr_t>(Field<const void*>(obj, 0), 0x28);
      const uint32_t kind = InGameText(kind_fn) ? reinterpret_cast<uint32_t (*)(void*)>(kind_fn)(obj) : 99u;
      if (kind < 28u) {  // A trade resource reports its resource number.
        const char* slot = GamePtr<const char>(addr::kResourceDb) + kind * 0x50u;
        out->push_back("  resource no. " + Num(kind) + ", mesh " +
                       CStr(Field<const char*>(slot, 0x20)));
      }
    }
  }
}

// ---- battle -------------------------------------------------------------------------------------

bool AddBattle(Lines* out) {
  char* menu = static_cast<char*>(ActiveBattleMenu());
  if (!menu) return false;
  float pos[3];
  if (GetBattleCursorGroundPos(pos)) {
    char line[96];
    std::snprintf(line, sizeof(line), "GROUND x %.1f, z %.1f, height %.1f",
                  static_cast<double>(pos[0]), static_cast<double>(pos[2]),
                  static_cast<double>(pos[1]));
    out->push_back(line);
  }
  // Filled by BATTLE_MENU's own hover update (0x100048d50): unit, building, siege engine.
  void* unit_ref = menu + 0x368;
  if (GameFn<uint8_t (*)(void*)>(addr::kFnUnitRefValid)(unit_ref)) {
    AddUnit(out, GameFn<void* (*)(void*)>(addr::kFnUnitRefGet)(unit_ref), true);
  }
  void* building_ref = menu + 0x388;
  if (GameFn<uint8_t (*)(void*)>(addr::kFnBattleBuildingRefValid)(building_ref)) {
    void* building = GameFn<void* (*)(void*)>(addr::kFnBattleBuildingRefGet)(building_ref);
    out->push_back("BUILDING " + ClassName(building));
    AddFaction(out, Field<void*>(building, 0x48));
  }
  if (void* engine = Field<void*>(menu, 0x3E0)) {
    out->push_back("SIEGE ENGINE " + ClassName(engine) + ", faction " +
                   FactionName(Field<uint32_t>(engine, 0x7B8)));
    if (void* crew = Field<void*>(engine, 0xB8)) AddUnit(out, crew, true);
  }
  return true;
}

// ---- panel --------------------------------------------------------------------------------------

// The interface element under the mouse, or null over the map.
void* HoveredWidget(const char* cursor) {
  if ((Field<uint8_t>(cursor, 0xF4) & 0x80u) == 0) return nullptr;
  const uint32_t n = Field<uint32_t>(cursor, 0x11C);
  if (n == 0 || n > 256u) return nullptr;
  return Field<void*>(Field<const void*>(cursor, 0x110), (n - 1u) * sizeof(void*));
}

std::string BuildPanel() {
  Lines lines;
  const char* cursor = GamePtr<const char>(addr::kSpecialMode);  // CURSOR_MANAGER
  std::string head = "TDEBUG  mouse " + Num(Field<int32_t>(cursor, 0x0C)) + ", " +
                     Num(Field<int32_t>(cursor, 0x10));
  void* widget = HoveredWidget(cursor);
  if (widget) head += "  interface: " + ClassName(widget);
  lines.push_back(head);

  const bool battle = IsBattleCameraActive() && !IsStratCameraActive();
  if (widget) {
    if (IsClass(widget, addr::kVtUiUnitCard)) {
      void* ref = static_cast<char*>(widget) + 0x458;
      if (GameFn<uint8_t (*)(void*)>(addr::kFnUnitRefValid)(ref))
        AddUnit(&lines, GameFn<void* (*)(void*)>(addr::kFnUnitRefGet)(ref), battle);
    }
  } else if (battle) {
    AddBattle(&lines);
  } else if (*GamePtr<void*>(addr::kCampaignPtr) && *GamePtr<void*>(addr::kStratMapPtr)) {
    if (Field<uint8_t>(cursor, 0xF4) & 0x40u)
      AddTile(&lines, Field<int32_t>(cursor, 0x100), Field<int32_t>(cursor, 0x104));
  } else {
    lines.push_back("Load a campaign or a battle, then point at something.");
  }
  return mfmtw::tdebug::JoinPanel(lines, kPanelLines, kPanelColumns);
}

void LoadData() {
  if (g_data_loaded) return;
  g_data_loaded = true;
  const auto read = [](const char* file) {
    std::string text;
    if (!ReadGameDataText(file, &text))
      std::fprintf(stderr, "[ironcrown-feral][tdebug] could not read %s\n", file);
    return text;
  };
  g_data.units = mfmtw::tdebug::ParseUnits(read("export_descr_unit.txt"));
  g_data.battle_models = mfmtw::tdebug::ParseBattleModels(read("unit_models/battle_models.modeldb"));
  g_data.strat_models = mfmtw::tdebug::ParseStratModels(read("descr_model_strat.txt"));
  g_data.mount_models = mfmtw::tdebug::ParseMounts(read("descr_mount.txt"));
  g_data.characters = mfmtw::tdebug::ParseCharacters(read("descr_character.txt"));
  g_data.cultures = mfmtw::tdebug::ParseCultures(read("descr_sm_factions.txt"));
  std::fprintf(stderr, "[ironcrown-feral][tdebug] %zu units, %zu battle models, %zu map models\n",
               g_data.units.size(), g_data.battle_models.size(), g_data.strat_models.size());
}

}  // namespace

std::string SetTdebug(const std::string& arg) {
  g_on = arg.empty() ? !g_on : arg == "on";
  if (!g_on) {
    g_last_panel.clear();
    PublishTdebugPanel({});
    return "tdebug is off";
  }
  LoadData();
  return "tdebug is on: point at an army, settlement, tile, unit or unit card (tdebug off hides it)";
}

std::string TdebugPanelText() { return BuildPanel(); }

void TickTdebug() {
  if (!g_on) return;
  // Every frame, unlike the text. The game keeps its pointer on a 1024 x 768 grid at any window
  // size, and also knows it where the system does not (fullscreen).
  const char* cursor = GamePtr<const char>(addr::kSpecialMode);  // CURSOR_MANAGER
  MoveTdebugPanel(static_cast<float>(Field<int32_t>(cursor, 0x0C)) / 1024.0f,
                  static_cast<float>(Field<int32_t>(cursor, 0x10)) / 768.0f);
  using Clock = std::chrono::steady_clock;
  static Clock::time_point next{};
  const auto now = Clock::now();
  if (now < next) return;
  next = now + kRefresh;
  const std::string text = BuildPanel();
  if (text == g_last_panel) return;
  g_last_panel = text;
  PublishTdebugPanel(text);
  // The log gets each new target once, without the mouse position in the first line.
  const size_t body = text.find('\n');
  const std::string target = body == std::string::npos ? std::string() : text.substr(body + 1);
  if (!target.empty() && target != g_last_logged && mfmtw::qol::GetConfig().diagnostic_log) {
    g_last_logged = target;
    std::string flat = target;
    for (size_t p = 0; (p = flat.find('\n', p)) != std::string::npos;) flat.replace(p, 1, " | ");
    mfmtw::qol::DiagLog("tdebug", "%s", flat.c_str());
  }
}

}  // namespace mfmtw::feral
