// Runs the console commands through the real game code, without starting the game: the game's
// executable is mapped into this process, its own command table is built by its own initializer,
// and typed lines go through its real DEVCON::execute_command with the Ironcrown hook installed.
// The campaign is a small stand-in. Skipped (exit 0) when no game executable is given.
//
//   console_game_test <path to the Medieval II executable> [<a mod's data folder> [many-factions | return-to-city | animations | region-tags | map-figures | always-attack | escape-menu]]
#include <dlfcn.h>
#include <mach-o/loader.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "hooks_modules.h"
#include "input_cocoa.h"
#include "qol_features.h"
#include "tdebug_data.h"

using namespace mfmtw::feral;

namespace {

int g_failed = 0, g_checks = 0;

void Check(bool ok, const std::string& what, const std::string& detail = {}) {
  ++g_checks;
  if (ok) return;
  ++g_failed;
  std::printf("  FAILED: %s%s%s\n", what.c_str(), detail.empty() ? "" : " -> ", detail.c_str());
}

// Prints where the game code stopped, as addresses in the executable, for a disassembler.
void OnCrash(int sig, siginfo_t* info, void* context) {
  const auto& regs = static_cast<ucontext_t*>(context)->uc_mcontext->__ss;
  auto show = [](uint64_t a) { return a >= TextStart() && a < TextEnd() ? a - MainSlide() : a; };
  std::printf("signal %d at %#llx (data %p); called from", sig, show(regs.__rip), info->si_addr);
  const auto* frame = reinterpret_cast<const uint64_t*>(regs.__rbp);
  for (int i = 0; i < 6 && frame && frame[0] > reinterpret_cast<uint64_t>(frame); ++i) {
    std::printf(" %#llx", show(frame[1]));
    frame = reinterpret_cast<const uint64_t*>(frame[0]);
  }
  std::printf("\n");
  std::fflush(stdout);
  _exit(1);
}

[[noreturn]] void MissingImport() {
  std::printf("the game called an import this test does not provide\n");
  std::exit(1);
}

struct Segment {
  uint64_t va = 0;
};

uint64_t Uleb(const uint8_t*& p) {
  uint64_t v = 0;
  for (int shift = 0;; shift += 7) {
    const uint8_t b = *p++;
    v |= static_cast<uint64_t>(b & 0x7f) << shift;
    if (!(b & 0x80)) return v;
  }
}

int64_t Sleb(const uint8_t*& p) {
  int64_t v = 0;
  int shift = 0;
  uint8_t b = 0;
  do {
    b = *p++;
    v |= static_cast<int64_t>(b & 0x7f) << shift;
    shift += 7;
  } while (b & 0x80);
  if (shift < 64 && (b & 0x40)) v |= -(int64_t{1} << shift);
  return v;
}

void Rebase(const uint8_t* p, const uint8_t* end, const std::vector<Segment>& segs, uint64_t slide) {
  uint64_t at = 0;
  auto apply = [&](uint64_t n, uint64_t skip) {
    for (; n > 0; --n, at += 8 + skip) *reinterpret_cast<uint64_t*>(at + slide) += slide;
  };
  while (p < end) {
    const uint8_t op = *p & 0xf0, imm = *p & 0x0f;
    ++p;
    switch (op) {
      case REBASE_OPCODE_DONE: return;
      case REBASE_OPCODE_SET_TYPE_IMM: break;
      case REBASE_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB: at = segs[imm].va + Uleb(p); break;
      case REBASE_OPCODE_ADD_ADDR_ULEB: at += Uleb(p); break;
      case REBASE_OPCODE_ADD_ADDR_IMM_SCALED: at += imm * 8u; break;
      case REBASE_OPCODE_DO_REBASE_IMM_TIMES: apply(imm, 0); break;
      case REBASE_OPCODE_DO_REBASE_ULEB_TIMES: apply(Uleb(p), 0); break;
      case REBASE_OPCODE_DO_REBASE_ADD_ADDR_ULEB: apply(1, Uleb(p)); break;
      case REBASE_OPCODE_DO_REBASE_ULEB_TIMES_SKIPPING_ULEB: {
        const uint64_t n = Uleb(p);
        apply(n, Uleb(p));
        break;
      }
      default: std::printf("unknown rebase opcode\n"); std::exit(1);
    }
  }
}

void Bind(const uint8_t* p, const uint8_t* end, const std::vector<Segment>& segs, uint64_t slide) {
  uint64_t at = 0;
  int64_t addend = 0;
  const char* name = "";
  auto bind = [&] {
    void* sym = dlsym(RTLD_DEFAULT, name[0] == '_' ? name + 1 : name);
    *reinterpret_cast<uint64_t*>(at + slide) =
        sym ? reinterpret_cast<uint64_t>(sym) + static_cast<uint64_t>(addend)
            : reinterpret_cast<uint64_t>(&MissingImport);
    at += 8;
  };
  while (p < end) {
    const uint8_t op = *p & 0xf0, imm = *p & 0x0f;
    ++p;
    switch (op) {
      case BIND_OPCODE_DONE: break;  // Separates entries in the lazy list.
      case BIND_OPCODE_SET_DYLIB_ORDINAL_IMM: break;
      case BIND_OPCODE_SET_DYLIB_ORDINAL_ULEB: Uleb(p); break;
      case BIND_OPCODE_SET_DYLIB_SPECIAL_IMM: break;
      case BIND_OPCODE_SET_SYMBOL_TRAILING_FLAGS_IMM:
        name = reinterpret_cast<const char*>(p);
        p += std::strlen(name) + 1;
        break;
      case BIND_OPCODE_SET_TYPE_IMM: break;
      case BIND_OPCODE_SET_ADDEND_SLEB: addend = Sleb(p); break;
      case BIND_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB: at = segs[imm].va + Uleb(p); break;
      case BIND_OPCODE_ADD_ADDR_ULEB: at += Uleb(p); break;
      case BIND_OPCODE_DO_BIND: bind(); break;
      case BIND_OPCODE_DO_BIND_ADD_ADDR_ULEB: bind(); at += Uleb(p); break;
      case BIND_OPCODE_DO_BIND_ADD_ADDR_IMM_SCALED: bind(); at += imm * 8u; break;
      case BIND_OPCODE_DO_BIND_ULEB_TIMES_SKIPPING_ULEB: {
        const uint64_t n = Uleb(p), skip = Uleb(p);
        for (uint64_t i = 0; i < n; ++i) { bind(); at += skip; }
        break;
      }
      default: std::printf("unknown bind opcode\n"); std::exit(1);
    }
  }
}

// Maps the executable at any free address, applies its fixups and starts the hook engine on it.
void MapGame(const char* path) {
  std::ifstream in(path, std::ios::binary);
  const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
  const auto* header = reinterpret_cast<const mach_header_64*>(file.data());
  if (file.size() < sizeof(*header) || header->magic != MH_MAGIC_64) {
    std::printf("not a 64-bit executable: %s\n", path);
    std::exit(1);
  }
  std::vector<Segment> segs;
  const segment_command_64* loads[8] = {};
  size_t n_loads = 0;
  const dyld_info_command* info = nullptr;
  uint64_t end = 0, text_size = 0;
  const uint8_t* cmd = file.data() + sizeof(*header);
  for (uint32_t i = 0; i < header->ncmds; ++i) {
    const auto* lc = reinterpret_cast<const load_command*>(cmd);
    if (lc->cmd == LC_SEGMENT_64) {
      const auto* seg = reinterpret_cast<const segment_command_64*>(cmd);
      segs.push_back({seg->vmaddr});
      if (std::strcmp(seg->segname, "__TEXT") == 0) text_size = seg->vmsize;
      if (seg->vmaddr >= 0x100000000ULL && std::strcmp(seg->segname, "__LINKEDIT") != 0) {
        loads[n_loads++] = seg;
        end = seg->vmaddr + seg->vmsize;
      }
    } else if (lc->cmd == LC_DYLD_INFO_ONLY) {
      info = reinterpret_cast<const dyld_info_command*>(cmd);
    }
    cmd += lc->cmdsize;
  }
  auto* base = static_cast<uint8_t*>(mmap(nullptr, end - 0x100000000ULL, PROT_READ | PROT_WRITE,
                                          MAP_PRIVATE | MAP_ANON, -1, 0));
  if (base == MAP_FAILED || !info) std::exit(1);
  const uint64_t slide = reinterpret_cast<uint64_t>(base) - 0x100000000ULL;
  for (size_t i = 0; i < n_loads; ++i) {
    std::memcpy(base + (loads[i]->vmaddr - 0x100000000ULL), file.data() + loads[i]->fileoff,
                loads[i]->filesize);
  }
  const uint8_t* f = file.data();
  Rebase(f + info->rebase_off, f + info->rebase_off + info->rebase_size, segs, slide);
  Bind(f + info->bind_off, f + info->bind_off + info->bind_size, segs, slide);
  Bind(f + info->lazy_bind_off, f + info->lazy_bind_off + info->lazy_bind_size, segs, slide);
  mprotect(base, text_size, PROT_READ | PROT_EXEC);
  InitHookEngine(slide, reinterpret_cast<uintptr_t>(base), reinterpret_cast<uintptr_t>(base) + text_size);
}

// ---- stand-in campaign ----------------------------------------------------------------------------

template <typename T>
void Set(void* base, size_t off, T v) {
  std::memcpy(static_cast<char*>(base) + off, &v, sizeof(T));
}
template <typename T>
T Get(const void* base, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const char*>(base) + off, sizeof(T));
  return v;
}

constexpr size_t kFactionSize = 0x4000;
constexpr const char* kNames[] = {"england", "scotland", "spain", "jerusalem"};
constexpr uint32_t kPlayer = 2;  // spain, as in the log that reported the fault
alignas(16) char g_campaign[0x60000];
alignas(16) char g_factions[3][kFactionSize];
alignas(16) char g_faction_types[3][0x200];
alignas(16) char g_faction_db[4 * 0x170];
alignas(16) char g_town[0x4000];
void* g_town_list[1] = {g_town};
void* g_town_vtable[0x60];
char g_town_name[] = "Imperial_City";
int g_stance_calls = 0;

uint32_t PlayerIndex(void*) { return kPlayer; }
char* g_matrix = g_campaign + 0xA88;  // DIPLOMACY_MATRIX, its stance cells and their row size
char* g_stances = g_campaign + 0xA88 + 0xF08;
size_t g_stance_row = 0xFFC;
int32_t& Stance(uint32_t a, uint32_t b) {
  return *reinterpret_cast<int32_t*>(g_stances + a * g_stance_row + b * 0x84u);
}
void RecordStance(void* matrix, uint32_t a, uint32_t b, int32_t stance, uint8_t, uint8_t) {
  ++g_stance_calls;
  Check(matrix == g_matrix, "diplomacy matrix pointer");
  Stance(a, b) = Stance(b, a) = stance;
}
// Display strings are reduced to a plain pointer: enough to pass a file name or a label along.
void* UiStringCtor(void** self, const char* text) { *self = strdup(text); return self; }
const char* UiStringText(const char* const* self) { return *self; }

std::string g_mod_data;  // the mod's data folder, or empty
const char* DataPath(const char* file) {
  static std::string path;
  path = g_mod_data.empty() ? std::string() : g_mod_data + "/" + file;
  return path.c_str();
}
void OpenLexer(void* lexer, const char* const* path, int32_t) {
  static std::string text;
  std::ifstream in(*path, std::ios::binary);
  text.assign((std::istreambuf_iterator<char>(in)), {});
  Set(lexer, 0, in ? text.data() : nullptr);
  Set(lexer, 8, static_cast<int32_t>(text.size()) + 4);
}
int32_t FullStrength(void*) { return 60; }
void Nothing() {}
void* FindNoShownName(void*, void*) { return nullptr; }
int32_t TownPopulation(void*) { return Get<int32_t>(g_town, 0x3000); }
void SetTownPopulation(void* pop, int32_t v) {
  Check(pop == g_town + 0x2130, "population object");
  Set(g_town, 0x3000, v);
}
void TransferTown(void* sett, void*, void* faction, int32_t reason) {
  Check(sett == g_town && reason == 5, "capture arguments");
  Set(g_town, 0x270, faction);
}
uint32_t TownOwner(void* sett) { return Get<uint32_t>(Get<void*>(sett, 0x270), 0x168); }
void FinishOneBuilding(void* s) { if (auto n = Get<uint32_t>(s, 0x770)) Set(s, 0x770, n - 1); }
void FinishOneUnit(void* s) { if (auto n = Get<uint32_t>(s, 0x460)) Set(s, 0x460, n - 1); }
void AddMoney(void* treasury, int32_t v, uint32_t) { Set(treasury, 8, Get<int32_t>(treasury, 8) + v); }

// Characters, camera and armies for the M2EX commands.
alignas(16) char g_man[0x1000], g_man_army[0x400], g_man_units[2][0x4000], g_edu_entry[0x600];
void* g_man_unit_list[2] = {g_man_units[0], g_man_units[1]};
void* g_man_owner[1] = {g_factions[2]};
addr::Pos2i g_camera{-1, -1};
int g_disbanded = 0;
void* FindMan(void* faction, const char* name) {
  return faction == g_factions[2] && std::strcmp(name, "Ulfric") == 0 ? g_man : nullptr;
}
void SnapCamera(int32_t x, int32_t y) { g_camera = {x, y}; }
void DisbandArmy(void* army, uint8_t, uint8_t, uint32_t, uint8_t, uint8_t) { g_disbanded += army == g_man_army; }
void AddSoldiers(void* unit, int32_t n, uint32_t) { Set(unit, 0x724, Get<int32_t>(unit, 0x724) + n); }
uint8_t No(void*) { return 0; }
uint8_t g_game_find[12];  // the game's own find_character_by_name, under FindMan
uint8_t g_game_process_cq[12];  // the real process_cq, under FinishOneBuilding

// Sends one game function to a test function.
template <typename Fn>
void Replace(uint64_t va, Fn fn) {
  uint8_t jump[12] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};  // movabs rax; jmp rax
  const auto p = reinterpret_cast<uint64_t>(fn);
  std::memcpy(jump + 2, &p, sizeof(p));
  if (!WriteMemory(GameAddr(va), jump, sizeof(jump), true)) std::exit(1);
}

void ReplaceTextFunctions() {
  Replace(addr::kFnUiStringCtorFromAscii, &UiStringCtor);
  Replace(addr::kFnUiStringDtor, &Nothing);
  Replace(addr::kFnUiStringToAscii, &UiStringText);
  Replace(addr::kFnResolveDataPath, &DataPath);
  Replace(addr::kFnLexerOpen, &OpenLexer);
  Replace(addr::kFnLexerClose, &Nothing);
}

void BuildCampaign() {
  for (uint32_t i = 0; i < 4; ++i) Set(g_faction_db, i * 0x170u + 8u, kNames[i]);
  Set(GamePtr<void>(addr::kFactionDb), 0x00, static_cast<void*>(g_faction_db));
  Set(GamePtr<void>(addr::kFactionDb), 0x08, uint32_t{4});
  Set(GamePtr<void>(addr::kFactionDb), 0x0C, uint32_t{4});
  for (uint32_t i = 0; i < 3; ++i) {  // jerusalem is known to the mod but not in this campaign
    Set(g_factions[i], 0x168, i);
    Set(g_factions[i], 0x198, static_cast<void*>(g_faction_types[i]));
    Set(g_factions[i], 0x1A0, i == kPlayer ? 1 : 0);
    Set(g_factions[i], 0xB80, static_cast<int32_t>(i));
    Set(g_factions[i], 0xC68, 1000);
    Set(g_campaign, 0x340 + i * 8u, static_cast<void*>(g_factions[i]));
    Set(g_campaign, 0x248 + i * 8u, static_cast<void*>(g_factions[i]));
  }
  Set(g_campaign, 0x438, uint32_t{3});
  for (uint32_t a = 0; a < 31; ++a)
    for (uint32_t b = 0; b < 31; ++b) Stance(a, b) = 200;

  g_town_vtable[0x118 / 8] = reinterpret_cast<void*>(&TownPopulation);
  g_town_vtable[0x140 / 8] = reinterpret_cast<void*>(&TransferTown);
  Set(g_town, 0, static_cast<void*>(g_town_vtable));
  Set(g_town, 0x258, static_cast<void*>(g_town_name));
  Set(g_town, 0x260, [] {  // The name's hash, computed by the game's own string class.
    char hashed[0x10] = {};
    GameFn<void (*)(void*, const char*)>(0x10023f210ULL)(hashed, g_town_name);
    return Get<uint32_t>(hashed, 8);
  }());
  Set(g_town, 0x270, static_cast<void*>(g_factions[0]));
  Set(g_factions[0], 0x218, static_cast<void*>(g_town_list));
  Set(g_factions[0], 0x224, uint32_t{1});

  static char player_mgr[0x40];
  *GamePtr<void*>(addr::kCampaignPtr) = g_campaign;
  *GamePtr<void*>(addr::kPlayerFactionMgrPtr) = player_mgr;
  *GamePtr<void*>(0x103a1fd50ULL) = player_mgr;
  static char empty_map[0x100];
  *GamePtr<void*>(addr::kStratMapPtr) = empty_map;

  Replace(addr::kFnGetPlayerFactionIdx, &PlayerIndex);
  Replace(0x1008c7980ULL, &RecordStance);      // set stance: also raises events and messages
  ReplaceTextFunctions();
  Replace(addr::kFnEduGetFullSoldiers, &FullStrength);
  Replace(0x1001fb7e0ULL, &FindNoShownName);   // settlement by its translated name
  Replace(addr::kFnSetPopulation, &SetTownPopulation);
  Replace(addr::kFnSettlementAfterCapture, &Nothing);
  Replace(addr::kFnRefreshSettlementUiRq, &Nothing);
  Replace(0x1007964a0ULL, &Nothing);
  Replace(0x10069d300ULL, &TownOwner);
  std::memcpy(g_game_process_cq, GamePtr<void>(addr::kFnSettlementProcessCq), sizeof(g_game_process_cq));
  Replace(addr::kFnSettlementProcessCq, &FinishOneBuilding);
  Replace(addr::kFnSettlementProcessRq, &FinishOneUnit);
  Replace(addr::kFnTreasuryAddMoney, &AddMoney);
  Replace(0x1008a9d40ULL, &Nothing);  // movement points changed: redraw
  std::memcpy(g_game_find, GamePtr<void>(addr::kFnFactionFindCharacter), sizeof(g_game_find));
  Replace(addr::kFnFactionFindCharacter, &FindMan);
  // As in the running game, where the battle speed hook overwrites the start of SetBattleSpeed:
  // the commands must not take that for another game version.
  Replace(addr::kFnSetBattleSpeed, &Nothing);
  Replace(addr::kFnSnapStratCamera, &SnapCamera);
  Replace(addr::kFnArmyDisband, &DisbandArmy);
  Replace(addr::kFnUnitAddSoldiers, &AddSoldiers);
  Replace(addr::kFnCampaignDeferKills, &No);
  Replace(0x100bf81b0ULL, &Nothing);  // toggle_fow: redraw
  Replace(0x10077ebf0ULL, &Nothing);
  Replace(0x100796270ULL, &Nothing);
  Replace(0x100796250ULL, &Nothing);
}

// ---- console ----------------------------------------------------------------------------------------

struct Reply {
  bool returned = false;  // execute_command's result; the console window prints the text on false
  std::string text;
};

// What the console window does with a line (0x10072b2a6): set the "typed" flag, run, clear it.
Reply Type(const std::string& line, bool typed = true) {
  auto* devcon = GamePtr<char>(addr::kDevcon);
  char out[0x1000] = {};
  devcon[0x68] = typed ? 1 : 0;
  Reply r;
  r.returned = GameFn<uint8_t (*)(void*, const char*, char*)>(addr::kFnDevconExecuteCommand)(
                   devcon, line.c_str(), out) != 0;
  Check(devcon[0x68] == (typed ? 1 : 0), "typed flag kept: " + line);
  devcon[0x68] = 0;
  r.text = out;
  return r;
}

void Expect(const std::string& line, const std::string& want, bool state = true) {
  const Reply r = Type(line);
  std::printf("  > %-38s %s\n", line.c_str(), r.text.substr(0, 110).c_str());
  Check(r.text.find(want) != std::string::npos, line + ": expected \"" + want + "\"", r.text);
  Check(state, line + ": game state");
}

// Tells Ironcrown which battle menu is open, through its hook on BATTLE_MENU::UpdateDrag. The body
// of that function is cut to its return: only the hook in front of it matters here.
void OpenBattleMenu(void* menu) {
  static constexpr uint8_t kReturn[] = {0x48, 0x8d, 0x65, 0xd8, 0x5b, 0x41, 0x5c, 0x41,
                                        0x5d, 0x41, 0x5e, 0x41, 0x5f, 0x5d, 0xc3};
  const HookStats hooks = InstallInputBattleHooks();
  Check(hooks.failed == 0, "battle hooks installed");
  WriteMemory(GameAddr(addr::kFnBattleMenuUpdateDrag) + 17, kReturn, sizeof(kReturn), true);
  GameFn<void (*)(void*)>(addr::kFnBattleMenuUpdateDrag)(menu);
}

void PanelHas(const std::string& panel, const std::string& want) {
  Check(panel.find(want) != std::string::npos, "panel shows \"" + want + "\"");
}

// tdebug over a tile holding a settlement with a garrison and a character with an army, and over a
// watchtower. The objects carry the game's real class tables, so the real methods run on them.
void TestTdebug() {
  alignas(16) static char map[0x64C88], tiles[4 * 64], town[0x4000], ch[0x1000], record[0x400];
  alignas(16) static char armies[2][0x400], units[2][0x4000], tower[0x100];
  static void* unit_lists[2][1] = {{units[0]}, {units[1]}};
  static uint32_t general = 2;  // character type number
  static void* owner[1] = {g_factions[0]};
  static char region_name[] = "Whiterun_Province", town_name[] = "Whiterun";
  static const char *region_shown = "Whiterun Hold", *town_shown = "Dragonsreach", *who = "Balgruuf";
  static char type_a[] = "first unit";
  static std::string type_b = "some riders";  // or a mounted unit of the mod
  if (!g_mod_data.empty()) {
    std::string text;
    ReadGameDataText("export_descr_unit.txt", &text);
    for (const auto& [type, unit] : mfmtw::tdebug::ParseUnits(text))
      if (!unit.mount.empty()) type_b = type;
  }
  auto* edu = static_cast<char*>(GetLiveEduDbPtr());
  Set(edu, 8, static_cast<void*>(type_a));
  Set(edu, 8 + 0x520, static_cast<void*>(type_b.data()));
  Set(edu, 0xA0288, uint32_t{2});
  Check(GetLiveEduCount() == 2, "unit list");
  for (int i = 0; i < 2; ++i) {
    Set(units[i], 0x480, static_cast<void*>(edu + 8 + 0x520));
    Set(units[i], 0x724, 40 + i);
    Set(units[i], 0x710, uint32_t{3});
    Set(units[i], 0x864, uint32_t{(1u << 13) | (2u << 8)});  // armour 1, weapon 2
    Set(armies[i], 0x80, static_cast<void*>(unit_lists[i]));
    Set(armies[i], 0x8C, uint32_t{1});
  }
  Set(town, 0, GameAddr(addr::kVtSettlement));
  Set(town, 8, static_cast<void*>(ch));
  Set(town, 0x68, static_cast<void*>(armies[0]));
  Set(town, 0x258, static_cast<void*>(town_name));
  Set(town, 0x268, town_shown);
  Set(town, 0x270, static_cast<void*>(g_factions[0]));
  Set(town, 0x22B4, 4321);
  Set(town, 0x29C, uint32_t{3});
  Set(g_factions[0], 0x180, static_cast<void*>(town));
  Set(ch, 0, GameAddr(addr::kVtCharacter));
  Set(ch, 0xC0, static_cast<void*>(record));
  Set(record, 8, who);
  Set(ch, 0xC8, static_cast<void*>(owner));
  Set(ch, 0xD0, static_cast<void*>(&general));
  Set(ch, 0x12C, 80.0f);
  Set(ch, 0x2EC, 125.0f);
  Set(ch, 0x180, static_cast<void*>(armies[1]));
  Set(tower, 0, GameAddr(0x101e0c678ULL));  // SM::WATCHTOWER
  Set(map, 0x40, 2);
  Set(map, 0x44, 2);
  Set(map, 0x68, static_cast<void*>(tiles));
  Set(tiles, 3 * 64, static_cast<void*>(town));
  Set(tiles, 3 * 64 + 0x20, uint32_t{7});
  Set(tiles, 2 * 64, static_cast<void*>(tower));
  Set(tiles, 1 * 64, reinterpret_cast<void*>(0x4141414141ULL));  // a damaged object pointer
  Set(map, 7 * 0x318 + 0xB0, static_cast<void*>(region_name));
  Set(map, 7 * 0x318 + 0x390, region_shown);
  Set(map, 7 * 0x318 + 0x380, static_cast<void*>(g_factions[0]));
  *GamePtr<void*>(addr::kStratMapPtr) = map;

  char* cursor = GamePtr<char>(addr::kSpecialMode);
  auto point_at = [&](int32_t x, int32_t y) {
    Set(cursor, 0xF4, uint8_t{0xC0});
    Set(cursor, 0x100, x);
    Set(cursor, 0x104, y);
    return TdebugPanelText();
  };
  Expect("tdebug", "tdebug is on");
  std::string panel = point_at(1, 1);
  std::printf("%s\n", panel.c_str());
  for (const char* want :
       {"TILE 1, 1  region 7 Whiterun_Province \"Whiterun Hold\", owner england (id 0)",
        "SETTLEMENT Whiterun \"Dragonsreach\", capital", "city, level 3, population 4321",
        "faction: england (id 0)", "CHARACTER Balgruuf", "movement 80 of 125",
        "garrison: 1 units, 40 soldiers", "army: 1 units, 41 soldiers"})
    PanelHas(panel, want);
  PanelHas(point_at(0, 1), "OBJECT SM::WATCHTOWER");
  PanelHas(point_at(1, 0), "TILE 1, 0");
  Check(point_at(9, 9).find("TILE") == std::string::npos, "outside the map");

  // A unit card under the mouse.
  static char card[0x500], army_iface[0x80], tracker[0x40];
  static void* army_vtable[4];
  static void* widgets[1] = {card};
  // UNIT+0x460 answers "which faction" through slot +0x10; use a small game function for it.
  army_vtable[2] = GamePtr<void>(addr::kFnCharacterGetFaction);
  Set(army_iface, 0, static_cast<void*>(army_vtable));
  Set(units[0], 0x460, static_cast<void*>(ch));
  static char real_vtable[0x200];
  std::memcpy(real_vtable, GamePtr<void>(addr::kVtCharacter), sizeof(real_vtable));
  Set(real_vtable, 0x10, GameAddr(addr::kFnCharacterGetFaction));
  Set(ch, 0, static_cast<void*>(real_vtable));
  Set(card, 0, GameAddr(addr::kVtUiUnitCard));
  Set(card, 0x458, static_cast<void*>(units[0]));
  Set(tracker, 0x24, uint8_t{1});
  Set(card, 0x460, static_cast<void*>(tracker));
  Set(card, 0x468, static_cast<void*>(tracker));
  Set(cursor, 0x110, static_cast<void*>(widgets));
  Set(cursor, 0x11C, uint32_t{1});
  panel = TdebugPanelText();
  std::printf("%s\n", panel.c_str());
  PanelHas(panel, "UI_UNIT_CARD");
  PanelHas(panel, "UNIT " + type_b + " (unit no. 1)");
  PanelHas(panel, "soldiers 40 of 60, experience 3, weapon +2, armour +1");
  if (!g_mod_data.empty()) {
    PanelHas(panel, "mesh lod0: ");
    PanelHas(panel, "texture: ");
  }
  Set(cursor, 0x11C, uint32_t{0});

  // In battle: the game's own hover fields of BATTLE_MENU (unit, building, siege engine, ground).
  static char menu[0x1000], building[0x100], camera[0x100];
  static void* cameras[1] = {camera};
  Set(camera, 0, GameAddr(addr::kVtBattleCams[0]));
  Set(units[0], 0x3984, 100.5f);
  Set(units[0], 0x398C, -20.0f);
  Set(menu, 0x354, uint8_t{1});
  Set(menu, 0x358, 12.5f);
  Set(menu, 0x35C, 3.0f);
  Set(menu, 0x360, 77.0f);
  OpenBattleMenu(menu);
  *GamePtr<void*>(addr::kCamStackPtr) = cameras;
  *GamePtr<uint32_t>(addr::kCamStackDepth) = 1;
  Check(IsBattleCameraActive() && ActiveBattleMenu() == menu, "battle set up");
  panel = TdebugPanelText();
  PanelHas(panel, "GROUND x 12.5, z 77.0, height 3.0");
  Check(panel.find("UNIT") == std::string::npos, "nothing hovered");
  std::memcpy(menu + 0x368, card + 0x458, 0x20);
  panel = TdebugPanelText();
  std::printf("%s\n", panel.c_str());
  PanelHas(panel, "UNIT " + type_b);
  PanelHas(panel, "position x 100.5, z -20.0");
  std::memset(menu + 0x368, 0, 0x20);
  Set(building, 0, GameAddr(0x101e0c678ULL));  // any real class
  Set(building, 0x48, static_cast<void*>(g_factions[0]));
  Set(menu, 0x388, static_cast<void*>(building));
  Set(menu, 0x3E0, static_cast<void*>(building));  // an engine without crew: faction number 0
  panel = TdebugPanelText();
  PanelHas(panel, "BUILDING SM::WATCHTOWER");
  PanelHas(panel, "SIEGE ENGINE SM::WATCHTOWER, faction");
  *GamePtr<void*>(addr::kCampaignPtr) = nullptr;  // a custom battle
  PanelHas(TdebugPanelText(), "BUILDING");
  *GamePtr<void*>(addr::kCampaignPtr) = g_campaign;
  *GamePtr<uint32_t>(addr::kCamStackDepth) = 0;

  Expect("tdebug", "tdebug is off");
  Expect("tdebug on", "tdebug is on");
  Expect("tdebug off", "tdebug is off");
}

}  // namespace

// The same diplomacy commands with the 64-faction layout that mods with more than 31 factions use.
// Factions 33 and 35 are TESTWUP's whiterunhold and volkiharclan.
int TestManyFactions() {
  static char names[38][16], db[38 * 0x170];
  static char* campaign = static_cast<char*>(std::calloc(1, 0x240000));
  std::vector<std::string> list;
  for (uint32_t i = 0; i < 38; ++i) {
    std::snprintf(names[i], sizeof(names[i]), "faction%u", i);
    Set(db, i * 0x170u + 8u, static_cast<void*>(names[i]));
    if (i != 31) list.push_back(names[i]);
  }
  Set(GamePtr<void>(addr::kFactionDb), 0x00, static_cast<void*>(db));
  Set(GamePtr<void>(addr::kFactionDb), 0x08, uint32_t{38});
  Set(GamePtr<void>(addr::kFactionDb), 0x0C, uint32_t{38});
  const uint32_t ids[] = {2, 33, 35};
  for (int i = 0; i < 3; ++i) {
    Set(g_factions[i], 0x168, ids[i]);
    Set(g_factions[i], 0x198, static_cast<void*>(g_faction_types[i]));
    Set(g_factions[i], 0xB80, i);
    Set(campaign, 0x20E00 + ids[i] * 8u, static_cast<void*>(g_factions[i]));
  }
  g_matrix = campaign + 0x21000;
  g_stances = campaign + 0x21000 + 0x4004;
  g_stance_row = 0x2100;
  for (uint32_t a = 0; a < 64; ++a)
    for (uint32_t b = 0; b < 64; ++b) Stance(a, b) = 200;
  static char player_mgr[0x40];
  *GamePtr<void*>(addr::kCampaignPtr) = campaign;
  *GamePtr<void*>(addr::kPlayerFactionMgrPtr) = player_mgr;
  Replace(addr::kFnGetPlayerFactionIdx, &PlayerIndex);
  Replace(0x1008c7980ULL, &RecordStance);
  g_mod_data.clear();  // Keep the made-up faction names.
  ReplaceTextFunctions();
  mfmtw::qol::SetFactionNames(list);
  std::printf("With more than 31 factions:\n");
  Expect("force_ally faction33 faction35", "faction33 and faction35 are now allied");
  Check(Stance(33, 35) == 0 && Stance(35, 33) == 0, "alliance set between 33 and 35");
  Expect("force_war faction35", "faction35 and faction2 are now at war");
  Check(Stance(35, 2) == 600 && Stance(2, 35) == 600, "war with 35");
  Expect("force_peace faction35", "are now at peace");
  Expect("force_ally faction31", "not in this campaign");
  Expect("ally_all", "now allied with 2 factions");
  Expect("war_all faction33", "now at war with 2 factions");
  Expect("peace_all faction33", "now at peace with 2 factions");
  std::printf("console_game_test (many factions): %d checks, %d failed\n", g_checks, g_failed);
  std::fflush(stdout);
  _exit(g_failed == 0 ? 0 : 1);
}

// A battle beside a city takes the city's army out onto the city tile and puts it back afterwards.
// Runs the game's own leave, admit and enter routines on its own settlement and character classes,
// with an automatic garrison present: the army has to end up inside again, the garrison beside it.
int TestReturnToCity() {
  alignas(16) static char map[0x400], tiles[4 * 64], town[0x4000], record[2][0x400], type[2][0x40];
  alignas(16) static char levels[0x400], ch[2][0x1000], army[2][0x400], unit[3][0x4000];
  static void *field_units[2] = {unit[0], unit[1]}, *garrison_units[1] = {unit[2]};
  static void *armies[2] = {army[0], army[1]}, *chars[2] = {ch[0], ch[1]};
  static void* owner[1] = {g_factions[kPlayer]};
  char *field = army[0], *garrison = army[1], *general = ch[0], *captain = ch[1];
  void* faction = g_factions[kPlayer];

  static uint16_t nickname[3 + 32];
  static constexpr char kNickname[] = "Mod for Mac TW Garrison";
  nickname[1] = sizeof(kNickname) - 1;
  for (size_t i = 0; i < sizeof(kNickname) - 1; ++i) nickname[3 + i] = static_cast<uint8_t>(kNickname[i]);
  static void *name_data = nickname, *name_handle = &name_data;
  Set(unit[2], 0x3B58, static_cast<void*>(name_handle));

  Set(town, 0, GameAddr(addr::kVtSettlement));
  Set(town, 0x18, addr::Pos2i{1, 1});
  Set(town, 0x270, faction);
  Set(map, 0x40, 2);
  Set(map, 0x44, 2);
  Set(map, 0x68, static_cast<void*>(tiles));
  Set(tiles, 3 * 64, static_cast<void*>(town));
  *GamePtr<void*>(addr::kStratMapPtr) = map;
  *GamePtr<void*>(0x103a11218ULL) = map;         // world + 0x48
  *GamePtr<void*>(0x103a11210ULL) = g_campaign;  // world + 0x40
  Set(g_campaign, 0x44, 1);
  for (int i = 0; i < 2; ++i) {
    Set(army[i], 0x70, faction);
    Set(army[i], 0x80, static_cast<void*>(i == 0 ? field_units : garrison_units));
    Set(army[i], 0x8C, uint32_t{i == 0 ? 2u : 1u});
    Set(type[i], 0, uint32_t{i == 0 ? 7u : 6u});  // a named general; a captain
    Set(type[i], 8, static_cast<void*>(levels));
    Set(type[i], 0x14, uint32_t{1});
    Set(ch[i], 0, GameAddr(addr::kVtCharacter));
    Set(ch[i], 0x18, addr::Pos2i{1, 1});
    Set(ch[i], 0xC0, static_cast<void*>(record[i]));
    Set(ch[i], 0xC8, static_cast<void*>(owner));
    Set(ch[i], 0xD0, static_cast<void*>(type[i]));
  }
  Set(faction, 0x1F8, static_cast<void*>(armies));
  Set(faction, 0x204, uint32_t{2});
  Set(faction, 0x1E8, static_cast<void*>(chars));
  Set(faction, 0x1F4, uint32_t{2});
  Replace(0x100470820ULL, &Nothing);  // recompute the settlement's statistics
  Replace(0x1006a44a0ULL, &Nothing);  // become governor
  Replace(0x100710e70ULL, &Nothing);  // announce the arrival

  mfmtw::qol::Config cfg;
  cfg.garrisons = cfg.garrison_all = true;
  mfmtw::qol::SetConfigForTest(cfg);
  const HookStats hooks = InstallGarrisonHooks();
  Check(hooks.failed == 0 && hooks.installed > 0, "garrison hooks installed");

  auto track = GameFn<void (*)(void*, void*)>(0x100bb7090ULL);
  auto lead = [&](char* who, char* what) {  // as 0x1008adef0 links a character and its army
    Set(what, 0x128, static_cast<void*>(who));
    track(what + 0x120, who + 0x30);
    Set(who, 0x180, static_cast<void*>(what));
    track(who + 0x178, what);
  };
  auto settle = GameFn<void (*)(void*)>(addr::kFnCharacterSettle);
  auto can_admit = GameFn<uint8_t (*)(void*, void*)>(addr::kFnResidenceCanAdmit);
  auto slot = [&] { return Get<char*>(town, 0x68); };
  auto home = [&](const char* a) { return Get<char*>(a, 0x168) == town; };
  // What 0x100bc9e80 leaves behind: the slot emptied, the general on the city tile with the army.
  auto pull_out = [&] {
    GameFn<void (*)(void*)>(addr::kFnResidenceDetachPrimaryArmy)(town);
    lead(general, field);
  };

  GameFn<void (*)(void*, void*)>(addr::kFnArmySetResidence)(garrison, town);
  GameFn<void (*)(void*, void*)>(addr::kFnSettlementSetArmy)(town, field);
  Check(slot() == field && home(field) && home(garrison), "army in the city, garrison beside it");

  pull_out();
  Check(slot() == garrison && !home(field), "army out for the battle, garrison holds the city");
  cfg.garrisons = false;  // the game's own admission check, as before the fix
  mfmtw::qol::SetConfigForTest(cfg);
  settle(general);
  Check(slot() == garrison && !home(field) && Get<char*>(general, 0x180) == field,
        "the game alone leaves the army on top of the city");
  cfg.garrisons = true;
  mfmtw::qol::SetConfigForTest(cfg);

  auto check_inside = [&](const std::string& when) {
    Check(slot() == field && home(field), when + ": army back in the city");
    Check(home(garrison), when + ": garrison still resident");
    Check(!Get<void*>(field, 0x128) && !Get<void*>(general, 0x180), when + ": general in the city");
    Check(Get<uint32_t>(field, 0x8C) == 2 && Get<uint32_t>(garrison, 0x8C) == 1, when + ": no units lost");
  };
  settle(general);
  check_inside("first battle");
  pull_out();
  Check(slot() == garrison && home(garrison), "second battle: garrison holds the city");
  settle(general);
  check_inside("second battle");

  // Another faction's army is not let in, and asking changes nothing.
  pull_out();
  static void* enemy[1] = {g_factions[0]};
  Set(general, 0xC8, static_cast<void*>(enemy));
  Check(can_admit(town, general) == 0 && slot() == garrison, "enemy army stays out");
  Set(general, 0xC8, static_cast<void*>(owner));
  settle(general);
  check_inside("after the enemy");

  // After a siege the garrison's temporary captain goes, the garrison and the army stay.
  lead(captain, garrison);
  settle(captain);
  Check(!Get<void*>(garrison, 0x128) && !Get<void*>(captain, 0x180), "garrison captain dismissed");
  Check(Get<uint8_t>(captain, 0x108) == 1, "garrison captain retired");
  check_inside("after a siege");

  // A save made with the army already stuck on top: let in at the start of the faction's turn.
  std::string dir = std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp";
  dir += "/ironcrown-return-XXXXXX";
  Check(mkdtemp(dir.data()) != nullptr, "folder for the unit list");
  std::ofstream(dir + "/export_descr_unit.txt")
      << "type             test spearmen\ncategory         infantry\nclass            light\n"
         "soldier          test, 60, 0, 1\nstat_cost        1, 300, 100, 50, 50, 300\nownership        spain\n";
  std::ofstream(dir + "/export_descr_buildings.txt") << "building core_building\n{\n  levels wooden_pallisade\n}\n";
  g_mod_data = dir;
  pull_out();
  // Only Ironcrown's hook on the event matters here: the dispatcher itself is cut to its return.
  static constexpr uint8_t kReturn[] = {0x48, 0x81, 0xc4, 0xd8, 0x01, 0x00, 0x00, 0x5b, 0x41,
                                        0x5c, 0x41, 0x5d, 0x41, 0x5e, 0x41, 0x5f, 0x5d, 0xc3};
  WriteMemory(GameAddr(addr::kFnEventDispatcher) + 20, kReturn, sizeof(kReturn), true);
  static char event[0x20];
  Set(event, 0, GameAddr(addr::kVtEventFactionTurnStart));
  Set(event, 8, faction);
  Set(faction, 0x224, uint32_t{0});
  GameFn<void (*)(void*)>(addr::kFnEventDispatcher)(event);
  check_inside("stuck in a save");

  // enter_settlement: the same general, now standing somewhere else on the map with his army.
  static char* s_general = general;
  static char* s_town = town;
  Replace(addr::kFnFactionFindCharacter, +[](void* f, const char* name) -> void* {
    return f == g_factions[kPlayer] && std::strcmp(name, "throt1") == 0 ? s_general : nullptr;
  });
  Replace(addr::kFnLookupSettlement, +[](const char* name) -> void* {
    return std::strcmp(name, "Dagoth_Ur") == 0 ? s_town : nullptr;
  });
  // Drawing and pathfinding around a tile, as console move_character uses them; the tile itself counts.
  static int steps = 0;
  Replace(addr::kFnCharacterLeaveTile, +[](void*) { Check(steps++ % 3 == 0, "leaves his tile first"); });
  static std::string trail;
  Replace(addr::kFnCharacterPlaceAt, +[](void* who, addr::Pos2i at) {
    Check(steps++ % 3 == 1, "placed between leaving and arriving");
    trail += std::to_string(at.x) + "," + std::to_string(at.y) + " ";
    Set(who, 0x18, at);
  });
  // May he stand there (0x100519160)? The path cost and everything else in the merge test is real.
  static uint8_t may_stand = 1;
  Replace(0x100519160ULL, +[](void*, void*, void*) { return may_stand; });
  *GamePtr<void*>(0x103a1fd08ULL) = map;
  Replace(0x100b56d70ULL, +[](void*, uint32_t) -> void* { return nullptr; });  // nothing is selected
  Replace(addr::kFnCharacterArriveOnTile, +[](void*) { Check(steps++ % 3 == 2, "arrives last"); });
  static std::string counter_name;
  static int counter = -1;
  Replace(addr::kFnSetEventCounter, +[](void* registry, void* const* name, int32_t value) {
    Check(registry == GamePtr<void>(addr::kEventCounterRegistry), "event counter registry");
    counter_name = static_cast<const char*>(*name);
    counter = value;
  });
  // Becoming governor and announcing the arrival both make him a resident (0x1008afe50).
  Replace(0x1006a44a0ULL, +[](void* where, void* who) { Set(who, 0x160, where); });
  Replace(0x100710e70ULL, +[](void* where, void* who) { Set(who, 0x160, where); });
  Set(general, 0x160, static_cast<void*>(town));
  static void* army_vtable[4];
  army_vtable[2] = reinterpret_cast<void*>(+[](void* a) { return Get<void*>(a, 0x70); });
  Set(field, 0, static_cast<void*>(army_vtable));
  cfg.m2ex_mode = true;
  mfmtw::qol::SetConfigForTest(cfg);
  auto enter = [&](const char* line, const char* want, int inside) {
    std::string text;
    counter = -1;
    Check(TryHandleM2exConsoleCommand(line, &text) && text.find(want) != std::string::npos, line, text);
    Check(counter == inside, std::string(line) + ": counter", std::to_string(counter));
  };
  constexpr const char* kEnter = "enter_settlement Dagoth_Ur throt1 counter=fyr_throt_inside";
  enter("enter_settlement Dagoth_Ur", "usage", -1);
  enter("enter_settlement Nowhere throt1 counter=fyr_throt_inside", "not found", 0);
  enter("enter_settlement Dagoth_Ur nobody counter=fyr_throt_inside", "not found", 0);
  enter(kEnter, "already in", 1);
  Check(counter_name == "fyr_throt_inside", "the named counter is set", counter_name);

  auto outside = [&] {
    pull_out();
    Set(general, 0x190, static_cast<void*>(unit[0]));  // his own bodyguard, as every general has
    Set(general, 0x160, static_cast<void*>(nullptr));
    Set(general, 0x18, addr::Pos2i{0, 0});
  };
  outside();
  Set(town, 0x270, static_cast<void*>(g_factions[0]));
  enter(kEnter, "does not belong", 0);
  Set(town, 0x270, faction);
  Set(town, 0xF0, uint8_t{1});
  enter(kEnter, "under siege", 0);
  Set(town, 0xF0, uint8_t{0});
  Set(army[0], 0xC4, uint8_t{1});
  enter(kEnter, "not a named general", 0);
  Set(army[0], 0xC4, uint8_t{0});
  Set(army[0], 0xF0, static_cast<void*>(town));
  enter(kEnter, "not a named general", 0);  // laying siege somewhere
  Set(army[0], 0xF0, static_cast<void*>(nullptr));
  Check(steps == 0 && Get<char*>(general, 0x180) == field && slot() == garrison, "refusals change nothing");
  enter(kEnter, "is now in", 1);
  Check(trail == "1,1 ", "went to the city's tile", trail);
  check_inside("enter_settlement beside a garrison");

  // The city holds a field army already: he joins it when there is room and stays out when not.
  static char other[0x400];
  static void* other_units[20];
  for (auto& u : other_units) u = unit[1];
  std::memcpy(other, field, sizeof(other));
  Set(other, 0x80, static_cast<void*>(other_units));
  Set(other, 0x8C, uint32_t{19});
  Set(other, 0x128, static_cast<void*>(nullptr));
  outside();
  GameFn<void (*)(void*)>(addr::kFnResidenceDetachPrimaryArmy)(town);
  Set(other, 0x168, static_cast<void*>(town));
  Set(town, 0x68, static_cast<void*>(other));
  const int before = steps;
  enter(kEnter, "no room", 0);
  Check(steps == before && Get<char*>(general, 0x180) == field && Get<addr::Pos2i>(general, 0x18).x == 0 &&
            slot() == other && Get<uint32_t>(other, 0x8C) == 19,
        "a full city changes nothing");
  Set(other, 0x8C, uint32_t{18});
  static char* s_other = other;
  static char* s_field = field;
  static int merges = 0;
  // Unit by unit the game rebuilds both armies and their cards; here only who joins whom counts.
  Replace(0x10029ea10ULL, +[](void* u, void* target, addr::Pos2i) -> uint8_t {
    Check(target == s_other && Get<void*>(Get<void*>(s_field, 0x80), 0) == u, "units go to the army inside");
    auto** from = Get<void**>(s_field, 0x80);
    const auto n = Get<uint32_t>(s_field, 0x8C), m = Get<uint32_t>(s_other, 0x8C);
    for (uint32_t i = 1; i < n; ++i) from[i - 1] = from[i];
    Set(s_field, 0x8C, n - 1);
    Set(s_other, 0x8C, m + 1);
    ++merges;
    if (n == 1) GameFn<void (*)(void*)>(addr::kFnCharacterReleaseArmy)(s_general);
    return n == 1;  // the emptied army is gone
  });
  trail.clear();
  may_stand = 0;
  enter(kEnter, "no room", 0);
  Check(trail == "1,1 0,0 " && merges == 0 && Get<char*>(general, 0x180) == field &&
            Get<uint32_t>(other, 0x8C) == 18 && Get<uint32_t>(field, 0x8C) == 2,
        "refused on the spot: back where he was", trail);
  may_stand = 1;
  enter(kEnter, "is now in", 1);
  Check(merges == 2 && Get<uint32_t>(other, 0x8C) == 20 && slot() == other, "both units joined, 20 in all");
  Check(!Get<void*>(general, 0x180) && Get<char*>(general, 0x160) == town, "the general is in the city");

  for (const char* file : {"/export_descr_unit.txt", "/export_descr_buildings.txt", ""})
    std::remove((dir + file).c_str());
  std::printf("console_game_test (return to city): %d checks, %d failed\n", g_checks, g_failed);
  std::fflush(stdout);
  _exit(g_failed == 0 ? 0 : 1);
}

// ---- animation packs --------------------------------------------------------------------------------

struct SharedPtr {
  void* ptr = nullptr;
  void* count = nullptr;
};
// The game looks for a loose .cas file when a name is in no pack. There is none here.
SharedPtr* NoLooseAnimation(SharedPtr* out, void*, void*, uint32_t, uint32_t, float) {
  *out = {};
  return out;
}

using PackEntryFn = void (*)(void* ctx, const uint8_t* entry, uint32_t len, const uint8_t* data,
                             uint32_t size);

// Reads a whole .idx/.dat pair with the game's own entry reader; returns the number of entries.
uint32_t ReadPack(const std::string& base, PackEntryFn read, void* ctx) {
  std::ifstream idx_in(base + ".idx", std::ios::binary), dat_in(base + ".dat", std::ios::binary);
  // Kept for good: the game's animations may point into them.
  auto* idx = new std::vector<uint8_t>((std::istreambuf_iterator<char>(idx_in)), {});
  auto* dat = new std::vector<uint8_t>((std::istreambuf_iterator<char>(dat_in)), {});
  Check(idx->size() > 20 && dat->size() > 20, base + " is readable");
  if (idx->size() <= 20 || dat->size() <= 20) return 0;
  const auto count = Get<uint32_t>(idx->data(), 16);
  Check(count == Get<uint32_t>(dat->data(), 16), base + ": the two files agree on the count");
  size_t at = 20;
  for (uint32_t i = 0; i < count; ++i) {
    const auto len = Get<uint32_t>(idx->data(), at), off = Get<uint32_t>(idx->data(), at + 4),
               size = Get<uint32_t>(idx->data(), at + 8);
    if (at + 12 + len > idx->size() || size_t{off} + size > dat->size()) {
      Check(false, base + ": entry " + std::to_string(i) + " is inside the files");
      return i;
    }
    read(ctx, idx->data() + at + 12, len, dat->data() + off, size);
    at += 12 + len;
  }
  Check(at == idx->size(), base + ": nothing after the last entry");
  return count;
}

// ANIM_DB with the game's own readers: a skeleton that names an animation no pack holds must load
// with that slot empty, and (with a mod's data folder) every skeleton of the mod must load.
int TestAnimations() {
  GameFn<void (*)()>(0x1004b9000ULL)();  // the game's own initializer: builds the empty database
  Replace(0x1004b71a0ULL, &NoLooseAnimation);
  auto* db = GamePtr<char>(0x103a844d8ULL);
  const auto read_anim = GameFn<PackEntryFn>(0x1004b51d0ULL);
  const auto read_skel = GameFn<PackEntryFn>(0x1004b3c90ULL);

  if (std::getenv("WITHOUT_IRONCROWN") == nullptr) {
    const HookStats hooks = InstallEngineSafetyHooks();
    Check(hooks.failed == 0 && hooks.installed > 0, "safety hooks installed");
  }
  if (!g_mod_data.empty()) {
    void* anims = Get<void*>(db, 8);
    const std::string dir = g_mod_data + "/animations/";
    std::printf("  %u animations read by the game\n", ReadPack(dir + "pack", read_anim, &anims));
    void* self = db;
    std::printf("  %u skeletons read by the game\n", ReadPack(dir + "skeletons", read_skel, &self));
    std::printf("  %llu skeletons in the database\n", Get<unsigned long long>(db, 0x38));
  } else {
    // scale, 0 bones, 687 slots of which slot 5 names an animation, then the closing fields.
    std::vector<uint8_t> skel;
    auto add = [&](auto v) {
      const auto* p = reinterpret_cast<const uint8_t*>(&v);
      skel.insert(skel.end(), p, p + sizeof(v));
    };
    add(1.0f), add(uint16_t{0}), add(uint32_t{0});
    for (int slot = 0; slot < 0x2AF; ++slot) {
      if (slot == 5) {
        for (const char* c = "mods/other/data/animations/none.cas"; *c; ++c) skel.push_back(*c);
      }
      skel.push_back(0);
      if (slot == 5) skel.insert(skel.end(), 0x2A + 4 + 6, 0);
    }
    skel.insert(skel.end(), 256, 0);
    void* self = db;
    static const char name[] = "test_skeleton";
    read_skel(&self, reinterpret_cast<const uint8_t*>(name), sizeof(name), skel.data(),
              static_cast<uint32_t>(skel.size()));
    Check(Get<uint64_t>(db, 0x38) == 1, "the skeleton with a missing animation is loaded");
  }
  std::printf("console_game_test animations: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}

// ---- region tags (hidden resources) above 63 --------------------------------------------------------

extern "C" void MfmtwRegionSetHiddenRes(void* region_desc, int32_t idx);
uint32_t g_tag_region = 0;
uint32_t TagRegion(void*) { return g_tag_region; }

// descr_regions lists the regions in one order, the map numbers them in another. A building that asks
// for a tag must be offered in the region that has the tag, for tag 5 and for tag 82 alike.
int TestRegionTags() {
  mfmtw::qol::Config cfg;
  cfg.m2ex_mode = cfg.extended_compat = cfg.extended_limits = true;
  mfmtw::qol::SetConfigForTest(cfg);
  Check(InstallLimitExtenderHooks().failed == 0, "limit hooks installed");
  constexpr const char* kFile[] = {"Imperial_City_Province", "Tel_Fir_Province", "Vos_Province"};
  constexpr uint32_t kOnMap[] = {2, 0, 1};  // where each of them ends up on the map
  constexpr uint32_t kTagged = 1;
  alignas(16) static char map[0xB0 + 3 * 0x318];
  auto* descs = GamePtr<char>(addr::kRegionDescArray);
  const auto set_name = GameFn<void (*)(void*, const char*)>(0x10023f210ULL);
  for (int campaign = 0; campaign < 2; ++campaign) {  // the second pass must not keep old tags
    std::memset(map, 0, sizeof(map));
    for (uint32_t i = 0; i < 3; ++i) {
      char* desc = descs + i * 0x88u;
      Set(desc, 0x68, uint64_t{0});
      set_name(desc, kFile[i]);
      MfmtwRegionSetHiddenRes(desc, 3);
      if (i == kTagged) {
        MfmtwRegionSetHiddenRes(desc, 5);
        MfmtwRegionSetHiddenRes(desc, campaign == 0 ? 82 : 83);
      }
      char* region = map + 0xB0 + kOnMap[i] * 0x318u;
      set_name(region, kFile[i]);
      Set(region, 0x2AC, Get<uint64_t>(desc, 0x68));  // what 0x100891240 copies
    }
    *GamePtr<void*>(addr::kStratMapPtrAlias) = map;
    static void* vtable[0x40];
    vtable[0x110 / 8] = reinterpret_cast<void*>(&TagRegion);
    void* settlement[1] = {vtable};
    void* context[1] = {settlement};
    for (uint32_t i = 0; i < 3; ++i) {
      g_tag_region = kOnMap[i];
      for (const uint32_t tag : {3u, 5u, 82u, 83u}) {
        const uint32_t cond[3] = {0, 0, tag};
        const bool want = tag == 3 || (i == kTagged && (tag == 5 || tag == (campaign ? 83u : 82u)));
        const std::string what = std::string(kFile[i]) + " tag " + std::to_string(tag);
        Check((GameFn<uint8_t (*)(const void*, void*)>(0x100a31700ULL)(cond, context) != 0) == want,
              what + " (requirement)");
        Check((GameFn<uint8_t (*)(const void*, void*)>(0x100a31c80ULL)(cond, settlement) != 0) == want,
              what + " (building list)");
      }
    }
  }
  std::printf("console_game_test region tags: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}

// ---- map figures ------------------------------------------------------------------------------------

// The game's own choice of a character's map figure (Level trait effect -> strat_model line).
int TestMapFigures() {
  struct Figure { char name[16]; void* model; };
  static_assert(sizeof(Figure) == 24);
  static Figure list[200];
  for (auto& f : list) f.model = &f;
  alignas(16) static char man[0x650], record[0x400], slot[0x68];
  Set(man, 0xC0, static_cast<void*>(record));
  Set(man, 0xD0, static_cast<void*>(slot));
  Set(slot, 0x08, static_cast<void*>(list));
  const auto pick = [&](int32_t level, uint32_t lines) {
    Set(record, 0xA8, level);
    Set(slot, 0x14, lines);
    const auto* f = static_cast<const Figure*>(GameFn<void* (*)(void*)>(0x1008afb80ULL)(man));
    return static_cast<int>(f - list);
  };
  Check(pick(11, 12) == 10, "the game alone shows figure 10 for Level 11");
  int before[12][16];
  for (int n = 1; n <= 11; ++n)
    for (int level = -1; level < 15; ++level) before[n][level + 1] = pick(level, n);
  Check(InstallCrossModLimitGuards().failed == 0, "limit guards installed");
  Check(pick(11, 12) == 11, "Level 11 shows the 12th figure");
  bool same = true;
  for (int n = 1; n <= 11; ++n)
    for (int level = -1; level < 15; ++level) same &= before[n][level + 1] == pick(level, n);
  Check(same, "lists of up to 11 figures behave as before");
  bool inside = true;
  for (int n : {1, 12, 40, 127, 128, 200})
    for (int level : {-2147483647, -1, 0, 1, 10, 11, 12, 126, 127, 128, 5000, 2147483647}) {
      const int got = pick(level, n), want = std::min(std::clamp(level, 0, 127), n - 1);
      inside &= got == want;
    }
  Check(inside, "never past the end of the list");
  std::printf("console_game_test map figures: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}

// ---- set_heir ---------------------------------------------------------------------------------------

int g_heir_events = 0, g_heir_announced = 0;
void CountHeirEvent(void*) { ++g_heir_events; }
void CountHeirMessage(void*) { ++g_heir_announced; }

// Runs the game's own FACTION::set_faction_heir on a faction with a leader, an heir inside the family
// and Ulfric, a general outside it. Only the event queue and the message to the player are stand-ins.
void TestSetHeir() {
  Replace(0x100437f50ULL, &CountHeirEvent);    // event dispatcher
  Replace(0x100ac5820ULL, &CountHeirMessage);  // "a new heir" message
  alignas(16) static char leader[0x400], heir[0x400], ulfric[0x400], faction_vt[0x400], man_vt[0x200];
  char* fac = g_factions[kPlayer];
  void* const old_fac_vt = Get<void*>(fac, 0);
  void* const old_man_vt = Get<void*>(g_man, 0);
  Set(faction_vt, 0x48, GameAddr(0x10020b9c0ULL));
  Set(faction_vt, 0x58, GameAddr(addr::kFnFactionSetHeir));
  Set(fac, 0, static_cast<void*>(faction_vt));
  static int32_t man_type = 7;
  std::memcpy(man_vt, GamePtr<void>(addr::kVtCharacter), sizeof(man_vt));
  Set(man_vt, 0x100, +[](void*) -> int32_t { return man_type; });
  Set(g_man, 0, static_cast<void*>(man_vt));
  Set(g_man, 0xC0, static_cast<void*>(ulfric));
  for (char* rec : {leader, heir, ulfric}) {
    Set(rec, 0x268, static_cast<void*>(fac));
    Set(rec, 0x308, static_cast<uint16_t>(rec == ulfric ? 0x0003 : 0x2003));
  }
  leader[0x78] = 1;
  heir[0x78] = 2;
  Set(fac, 0x188, static_cast<void*>(leader));
  Set(fac, 0x190, static_cast<void*>(heir));

  Expect("set_heir", "usage");
  Expect("set_heir Nobody", "not found");
  Set(ulfric, 0x308, uint16_t{0x0007});
  Expect("set_heir Ulfric", "cannot be an heir");  // under age
  Set(ulfric, 0x308, uint16_t{0x0002});
  Expect("set_heir Ulfric", "cannot be an heir");  // dead
  Set(ulfric, 0x308, uint16_t{0x0003});
  man_type = 6;
  Expect("set_heir Ulfric", "not a named character");
  man_type = 7;
  Check(Get<void*>(fac, 0x190) == heir && (heir[0x78] & 2) != 0, "a refused name changes nothing");
  Check(g_heir_events == 0, "no events for a refused name");

  // As a campaign script runs it, by the label of its character line, through the game's own lookup.
  static char label[] = "ner1";
  static void* people[1] = {g_man};
  Set(ulfric, 0x58, static_cast<void*>(label));
  char hashed[0x10] = {};
  GameFn<void (*)(void*, const char*)>(0x10023f210ULL)(hashed, label);
  Set(ulfric, 0x60, Get<uint32_t>(hashed, 8));
  Set(fac, 0x1E8, static_cast<void*>(people));
  Set(fac, 0x1F4, uint32_t{1});
  WriteMemory(GameAddr(addr::kFnFactionFindCharacter), g_game_find, sizeof(g_game_find), true);
  const Reply script = Type("set_heir ner1", false);
  Replace(addr::kFnFactionFindCharacter, &FindMan);
  Set(fac, 0x1E8, static_cast<void*>(nullptr));
  Set(fac, 0x1F4, uint32_t{0});
  Check(script.returned && script.text == "ner1 is now the faction heir",
        "set_heir works from a script, by label", script.text);
  Check(Get<void*>(fac, 0x190) == ulfric && (ulfric[0x78] & 2) != 0, "Ulfric is the heir");
  Check((heir[0x78] & 2) == 0, "the old heir is an heir no more");
  Check(Get<uint16_t>(ulfric, 0x308) == 0x2003, "Ulfric belongs to the family");
  Check(Get<void*>(fac, 0x188) == leader && leader[0x78] == 1, "the leader stays");
  Check(g_heir_events == 2 && g_heir_announced == 1, "one goes, one comes, one message");
  Expect("set_heir Ulfric", "already the faction heir");
  Check(g_heir_events == 2, "nothing happens twice");
  ulfric[0x78] = 1;
  Expect("set_heir Ulfric", "already the faction leader");

  Set(fac, 0, old_fac_vt);
  Set(g_man, 0, old_man_vt);
  Set(fac, 0x188, static_cast<void*>(nullptr));
  Set(fac, 0x190, static_cast<void*>(nullptr));
  Set(g_man, 0xC0, static_cast<void*>(nullptr));
}

// ---- construction queue ------------------------------------------------------------------------
// The game's own queue code on fake chains: add (0x1006ab350), process_cq, the item constructor and
// the completion loop. Only what builds the world around a finished building is stood in for.
struct FakeChain {
  alignas(16) char chain[0x120];
  alignas(16) char level[0x4C8];
};
std::vector<void*> g_built;  // chains whose building was finished
bool g_requirement = true;
int g_queue_refreshes = 0;
uint8_t Requirement(void*, void*) { return g_requirement; }
void* FakeBuild(void*, void*, void* chain, uint32_t) {
  static char building[0x80];
  g_built.push_back(chain);
  return building;
}
void CountQueueRefresh(void*, void*, int32_t) { ++g_queue_refreshes; }
void ZeroEventRecord(void* out) { std::memset(out, 0, 0x20); }
void* NoLevelName() {
  static char none[0x40];
  return none;
}

void InitChain(FakeChain& c, uint32_t id, uint8_t turns, uint16_t cost = 1000) {
  std::memset(&c, 0, sizeof(c));
  Set(c.chain, 0x18, id);
  Set(c.chain, 0xE8, static_cast<void*>(c.level));
  Set(c.chain, 0xF8, uint32_t{1});
  Set(c.level, 0x480, cost);
  Set(c.level, 0x482, turns);
}
char* Queued(uint32_t i) {
  return GameFn<char* (*)(void*, uint32_t)>(0x1001cce00ULL)(g_town + 0x480, i);
}
uint32_t QueueCount() { return Get<uint32_t>(g_town, 0x770); }
void NewItem(char* item, FakeChain& c) {  // the game's "new construction" option
  static const char bonuses[0x100] = {};
  GameFn<void (*)(void*, void*, void*, const void*)>(0x100c00050ULL)(item, g_town, c.chain, bonuses);
}
bool AddItem(char* item) { return GameFn<uint8_t (*)(void*, void*)>(0x1006ab350ULL)(g_town, item) != 0; }
bool Enqueue(FakeChain& c) {
  alignas(16) char item[0x50] = {};
  NewItem(item, c);
  return AddItem(item);
}
void EmptyQueue(int32_t money = 1000000) {
  std::memset(g_town + 0x480, 0, 0x300);
  Set(g_town, 0x780, static_cast<void*>(g_town));
  Set(g_town, 0x788, static_cast<void*>(g_town + 0x270));
  Set(g_factions[kPlayer], 0xC68, money);
  Set(g_town, 0x2130, static_cast<void*>(g_factions[kPlayer]));  // the settlement's money records
  g_built.clear();
}

char g_damaged[0x80];  // the standing building a repair order belongs to
void* FindDamaged(void*, uint32_t) { return g_damaged; }

// build_everything and recruit_everything. What a settlement offers is made up here; the list itself,
// ordering, the queue, finishing and cancelling are the game's.
FakeChain g_offer[12];
bool IsBuilt(int i) { return std::find(g_built.begin(), g_built.end(), g_offer[i].chain) != g_built.end(); }
void Offer(void* list, int i, uint32_t kind = 1) {
  char* item = GameFn<char* (*)(void*)>(0x100c00a20ULL)(list);
  NewItem(item, g_offer[i]);
  Set(item, 0x0, kind);
}
int g_asked = 0;
void FakeBuildOptions(void* sett, void* list, uint32_t upgrades, uint32_t skip_queued, uint32_t zero) {
  ++g_asked;
  Check(sett == g_town && upgrades == 1 && skip_queued == 1 && zero == 0, "asked as the game's scroll does");
  Check(Get<int32_t>(g_factions[kPlayer], 0xC68) > 900000000 && TownPopulation(nullptr) >= 50000,
        "money and people enough");
  for (int i = 0; i < 8; ++i)  // more than the six the queue holds; 6 and 7 only after 0
    if (!IsBuilt(i) && (i < 6 || IsBuilt(0))) Offer(list, i);
  if (IsBuilt(7) && !IsBuilt(8)) Offer(list, 8);
  Offer(list, 9, 4);  // always offered: turning the city into a castle
  if (!IsBuilt(10)) Offer(list, 10);  // offered, but its requirement fails
}
std::vector<int> g_recruited;
int g_offered_units = 0;
char g_pool[3 * 8];
void FakeRecruitOptions(void*, void** vec) {
  auto* items = static_cast<char*>(::operator new(12 * 0x28));
  std::memset(items, 0, 12 * 0x28);
  g_offered_units = 0;
  for (int i = 0; i < 12; ++i) {
    Set(items, i * 0x28 + 0x0, static_cast<void*>(g_offer + (i == 11 ? 0 : i)));
    Set(items, i * 0x28 + 0x11, static_cast<uint8_t>(i == 11 ? 3 : 0));  // the last one is a retraining
  }
  for (int i = 0; i < 3; ++i) g_offered_units += Get<float>(g_pool, i * 8 + 4) >= 1.0f;
  vec[0] = items;
  vec[1] = vec[2] = items + 12 * 0x28;
}
uint8_t FakeQueueRecruit(void* sett, char* item) {
  const uint32_t n = Get<uint32_t>(sett, 0x460);
  Check(n < 9 && item[0x11] == 0, "room in the queue, no retraining");
  g_recruited.push_back(static_cast<int>(Get<FakeChain*>(item, 0) - g_offer));
  Set(sett, 0x460, n + 1);
  if (g_recruited.back() == 1) Set(g_pool, 1 * 8 + 4, 0.0f);  // recruiting uses up the pool
  return 1;
}

void TestEverything() {
  Replace(addr::kFnSettlementBuildOptions, &FakeBuildOptions);
  EmptyQueue(1234);
  Set(g_town, 0x3000, 900);
  for (int i = 0; i < 12; ++i) InitChain(g_offer[i], 20 + i * 15, 4, 6000);
  static void* never[3] = {nullptr, nullptr, reinterpret_cast<void*>(+[](void*, void*) -> uint8_t { return 0; })};
  static void* requirement = never;
  Set(g_offer[10].level, 0x478, static_cast<void*>(&requirement));
  g_asked = 0;
  // The player's own blocked order comes first in the queue, and the queue changes its order on the way.
  static FakeChain players;
  InitChain(players, 7, 4, 500);
  Set(players.level, 0x478, static_cast<void*>(&requirement));
  Check(Enqueue(players), "the player's own order");
  Expect("build_everything Imperial_City", "Built 9 building(s) in Imperial_City; 1 could not be built");
  Check(QueueCount() == 1 && Get<void*>(Queued(0), 0x8) == players.chain, "the player's own order stays");
  GameFn<void (*)(void*, uint32_t)>(addr::kFnSettlementCancelBuilding)(g_town, 0);
  Set(g_factions[kPlayer], 0xC68, 1234);
  for (int i = 0; i < 9; ++i) Check(IsBuilt(i), "building " + std::to_string(i));
  Check(g_built.size() == 9 && !IsBuilt(9), "each once, no conversion", std::to_string(g_built.size()));
  Check(QueueCount() == 0, "nothing left in the queue", std::to_string(QueueCount()));
  Check(g_asked < 8, "stops by itself", std::to_string(g_asked));
  Check(Get<int32_t>(g_factions[kPlayer], 0xC68) == 1234, "money as before",
        std::to_string(Get<int32_t>(g_factions[kPlayer], 0xC68)));
  Check(TownPopulation(nullptr) == 900, "people as before");
  InitChain(g_offer[10], 170, 4);
  Set(g_town, 0xF0, uint8_t{1});
  Expect("build_everything Imperial_City", "under siege");
  Set(g_town, 0xF0, uint8_t{0});
  Expect("build_everything Nowhere", "not found");
  Expect("build_everything", "usage");

  void* const old_pool = Get<void*>(g_town, 0x20A8 + 0x08);
  const uint32_t old_count = Get<uint32_t>(g_town, 0x20A8 + 0x14);
  Replace(addr::kFnSettlementRecruitOptions, &FakeRecruitOptions);
  Replace(addr::kFnSettlementQueueRecruit, &FakeQueueRecruit);
  Set(g_town, 0x20A8 + 0x08, static_cast<void*>(g_pool));
  Set(g_town, 0x20A8 + 0x14, uint32_t{3});
  for (int i = 0; i < 3; ++i) Set(g_pool, i * 8, static_cast<uint32_t>(i));
  Set(g_pool, 0 * 8 + 4, 0.25f);
  Set(g_pool, 1 * 8 + 4, 0.5f);
  Set(g_pool, 2 * 8 + 4, 3.0f);
  Set(g_town, 0x460, uint32_t{0});
  Expect("recruit_everything Imperial_City", "Recruited 11 unit(s) and agent(s) in Imperial_City");
  Check(g_recruited == std::vector<int>({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}), "one of each, in order");
  Check(Get<uint32_t>(g_town, 0x460) == 0 && g_offered_units >= 2, "all trained, empty pools too");
  Check(Get<float>(g_pool, 4) == 0.25f && Get<float>(g_pool, 12) == 0.0f && Get<float>(g_pool, 20) == 3.0f,
        "pools: untouched ones put back, used ones used");
  Check(Get<int32_t>(g_factions[kPlayer], 0xC68) == 1234 && TownPopulation(nullptr) == 900,
        "money and people as before");
  Set(g_town, 0x20A8 + 0x08, old_pool);
  Set(g_town, 0x20A8 + 0x14, old_count);
  g_built.clear();
}

void TestBuildQueue() {
  std::printf("Construction queue, chains numbered 128 and up:\n");
  const HookStats guards = InstallCrossModLimitGuards();
  const HookStats levels = InstallBattleTerrainGuardHooks();
  Check(guards.failed == 0 && levels.failed == 0, "guards installed");
  WriteMemory(GameAddr(addr::kFnSettlementProcessCq), g_game_process_cq, sizeof(g_game_process_cq), true);
  Replace(0x100603a00ULL, &Nothing);  // requirement context
  Replace(0x100605d20ULL, &Nothing);
  Replace(0x100a31100ULL, &Nothing);
  Replace(0x1001f5df0ULL, &Nothing);  // faction totals
  Replace(0x100470820ULL, &Nothing);  // money moved: settlement economy and treasury totals
  Replace(0x1007d41a0ULL, &Nothing);
  Replace(0x100b90ba0ULL, &ZeroEventRecord);
  Replace(0x100437f50ULL, &Nothing);
  Replace(0x1008fe560ULL, &NoLevelName);
  Replace(0x100351a20ULL, &Nothing);  // "building completed" events
  Replace(0x100b908e0ULL, &Nothing);
  Replace(0x100a4cb30ULL, &FakeBuild);
  Replace(0x1007964a0ULL, &CountQueueRefresh);
  static char campaign_data[0x1000], strat_ui[0x40];
  Set(campaign_data, 0x4AC, uint32_t{7});  // the turn number stamped on queue items
  *GamePtr<void*>(0x103a11210ULL) = campaign_data;
  *GamePtr<void*>(addr::kStratUiPtr) = strat_ui;
  Set(g_town, 0x270, static_cast<void*>(g_factions[kPlayer]));

  // Six queued buildings whose flags the game would write into the queued items themselves.
  static FakeChain six[6];
  const uint32_t ids[6] = {200, 196, 148, 188, 198, 130};
  const uint8_t turns[6] = {8, 4, 6, 4, 5, 8};
  EmptyQueue();
  for (int i = 0; i < 6; ++i) {
    InitChain(six[i], ids[i], turns[i]);
    Check(Enqueue(six[i]), "chain " + std::to_string(ids[i]) + " accepted");
  }
  Check(QueueCount() == 6, "six queued");
  for (uint32_t i = 0; i < 6 && i < QueueCount(); ++i) {
    const char* item = Queued(i);
    const std::string who = "queued item " + std::to_string(i) + " (chain " + std::to_string(ids[i]) + ") ";
    Check(Get<uint32_t>(item, 0x20) == 0, who + "level", std::to_string(Get<uint32_t>(item, 0x20)));
    Check(Get<uint32_t>(item, 0x30) == turns[i], who + "turns", std::to_string(Get<uint32_t>(item, 0x30)));
    Check(Get<uint32_t>(item, 0x34) == 0, who + "turns done", std::to_string(Get<uint32_t>(item, 0x34)));
  }
  g_queue_refreshes = 0;
  Expect("build_all Imperial_City", "Built everything queued");
  Check(QueueCount() == 0, "queue empty");
  Check(g_built.size() == 6, "six buildings finished", std::to_string(g_built.size()));
  for (size_t i = 0; i < 6 && i < g_built.size(); ++i)
    Check(g_built[i] == six[i].chain, "finished in queue order, each once");
  Check(g_queue_refreshes > 0, "open settlement scroll rebuilt");

  // Chain 129 landed on the "a conversion is queued" count: nothing else could be queued.
  static FakeChain a, b, c;
  InitChain(a, 129, 4);
  InitChain(b, 131, 4);
  EmptyQueue();
  Check(Enqueue(a), "chain 129 accepted");
  Check(Enqueue(b), "another building next to chain 129");
  alignas(16) char option[0x50] = {};
  NewItem(option, b);
  auto offered = [&](char* item) {  // true: the game leaves it out of the construction list
    return GameFn<uint8_t (*)(void*, void*)>(0x1001cc730ULL)(g_town + 0x480, item) != 0;
  };
  Check(offered(option), "a queued chain is not offered again");
  Check(!AddItem(option), "a queued chain cannot be queued twice");
  InitChain(c, 196, 4);
  NewItem(option, c);
  Check(!offered(option), "an unqueued chain is offered");
  Check(!GameFn<uint8_t (*)(void*, void*)>(0x1001cc5d0ULL)(g_town + 0x480, b.chain), "no repair queued");
  GameFn<void (*)(void*, uint32_t)>(0x1006ab690ULL)(g_town, 1);  // the player cancels chain 131
  Check(QueueCount() == 1 && Enqueue(b), "cancelled building can be queued again");
  Expect("build_all Imperial_City", "Built everything queued");
  Check(g_built.size() == 2, "both built");
  Check(Enqueue(a), "finished chain no longer counts as queued");

  // A level that does not exist is never taken into the queue.
  EmptyQueue();
  InitChain(a, 196, 4);
  NewItem(option, a);
  Set(option, 0x20, uint32_t{1});
  Check(!AddItem(option) && QueueCount() == 0, "level 1 of a one-level chain refused");

  // One already queued (an old save) goes away and its money comes back.
  EmptyQueue(50000);
  InitChain(b, 40, 4);
  Check(Enqueue(a) && Enqueue(b), "two queued");
  const int32_t after_paying = Get<int32_t>(g_factions[kPlayer], 0xC68);
  const int32_t broken_cost = Get<int32_t>(Queued(0), 0x28);
  Check(broken_cost > 0 && after_paying < 50000, "both paid for");
  Set(Queued(0), 0x20, uint32_t{1});
  Expect("build_all Imperial_City", "1 broken");
  Check(QueueCount() == 0, "queue empty");
  Check(g_built.size() == 1 && g_built[0] == b.chain, "only the good one built");
  // Only the first had been paid (the second starts when it is done), so what is spent in the end
  // is the price of the good one.
  Check(Get<int32_t>(g_factions[kPlayer], 0xC68) == 50000 - broken_cost, "the broken item is paid back",
        std::to_string(Get<int32_t>(g_factions[kPlayer], 0xC68)));

  // Damaged turn counts (turns left below zero, shown as 65535) are repaired and finished.
  EmptyQueue();
  InitChain(a, 40, 4);
  Check(Enqueue(a), "queued");
  Set(Queued(0), 0x34, uint32_t{5});
  Set(Queued(0), 0x38, uint32_t{101});
  Expect("build_all Imperial_City", "Built everything queued");
  Check(QueueCount() == 0 && g_built.size() == 1, "damaged item built");

  // An item that really cannot be built does not hold the others back.
  static FakeChain blocked, slow, quick;
  InitChain(blocked, 150, 8);
  InitChain(slow, 151, 8);
  InitChain(quick, 152, 2);
  static void* requirement_table[3] = {nullptr, nullptr, reinterpret_cast<void*>(&Requirement)};
  static void* requirement = requirement_table;
  Set(blocked.level, 0x478, static_cast<void*>(&requirement));
  EmptyQueue();
  Check(Enqueue(blocked) && Enqueue(slow) && Enqueue(quick), "three queued");
  g_requirement = false;
  Expect("build_all Imperial_City", "1 queued item(s) cannot be completed (requirements not met)");
  Check(QueueCount() == 1 && Get<void*>(Queued(0), 0x8) == blocked.chain, "only the blocked one stays");
  Check(g_built.size() == 2 && g_built[0] == slow.chain && g_built[1] == quick.chain, "the other two built");
  Expect("build_all Imperial_City", "1 queued item(s) cannot be completed (requirements not met)");
  Check(QueueCount() == 1, "still there");
  g_requirement = true;
  Expect("build_all Imperial_City", "Built everything queued");
  Check(QueueCount() == 0 && g_built.size() == 3, "all built");

  // Money is named as the reason when it is the reason.
  EmptyQueue(100);
  InitChain(a, 153, 4, 6000);
  Check(Enqueue(a), "queued without money");
  Expect("build_all Imperial_City", "1 queued item(s) cannot be completed (not enough money)");
  Check(QueueCount() == 1 && g_built.empty(), "waiting for money");
  Check(Get<int32_t>(g_factions[kPlayer], 0xC68) == 100, "no money taken");
  TestEverything();
  // SettlementBuildingContainer (SETTLEMENT+0x790) for chains >= 128: HasChain (0x1001cbef0) and
  // HasChainAtLevel (0x1001cbf10) used to read list[idx - 128], so finished chains 192..197 looked
  // unbuilt (re-added as unclickable transparent cards) while unbuilt chains 128+ looked built.
  {
    static FakeChain c5, c6, c128, c192, c193, c197;
    InitChain(c5, 5, 2);
    InitChain(c6, 6, 2);
    InitChain(c128, 128, 4);
    InitChain(c192, 192, 4);
    InitChain(c193, 193, 4);
    InitChain(c197, 197, 8);
    static char b5[0x80], b192[0x80], b197[0x80];
    std::memset(b5, 0, sizeof(b5));
    std::memset(b192, 0, sizeof(b192));
    std::memset(b197, 0, sizeof(b197));
    Set(b5, 0x48, static_cast<void*>(c5.chain));
    Set(b5, 0x50, uint8_t{1});
    Set(b5, 0x6C, uint32_t{100});
    Set(b192, 0x48, static_cast<void*>(c192.chain));
    Set(b192, 0x50, uint8_t{0});
    Set(b192, 0x6C, uint32_t{40});  // damaged, to exercise repair-queued flag in 0x1001cbad0
    Set(b197, 0x48, static_cast<void*>(c197.chain));
    Set(b197, 0x50, uint8_t{2});
    Set(b197, 0x6C, uint32_t{100});

    char* const cont = g_town + 0x790;
    std::memset(cont, 0, 0x818);
    Set(cont, 0x810, static_cast<void*>(g_town));
    // by_chain[5] = b5; chains 192 and 197 sit ONLY in list[0..1] (by_chain[>=128] is never written).
    Set(cont, 5u * 8u, static_cast<void*>(b5));
    Set(cont, 0x400u + 0u * 8u, static_cast<void*>(b192));
    Set(cont, 0x400u + 1u * 8u, static_cast<void*>(b197));
    Set(cont, 0x400u + 2u * 8u, static_cast<void*>(b5));
    Set(cont, 0x800u, uint32_t{3});

    auto has_chain = GameFn<uint8_t (*)(void*, void*)>(0x1001cbef0ULL);
    auto has_level = GameFn<uint8_t (*)(void*, void*, uint32_t)>(0x1001cbf10ULL);
    auto can_add = GameFn<int32_t (*)(void*, void*)>(0x1001cc7a0ULL);
    Check(has_chain(cont, c5.chain) == 1, "HasChain: built chain <128");
    Check(has_chain(cont, c6.chain) == 0, "HasChain: unbuilt chain <128");
    Check(has_chain(cont, c192.chain) == 1, "HasChain: built chain 192 found in list");
    Check(has_chain(cont, c197.chain) == 1, "HasChain: built chain 197 found in list");
    Check(has_chain(cont, c193.chain) == 0, "HasChain: unbuilt chain 193 not found");
    Check(has_chain(cont, c128.chain) == 0, "HasChain: unbuilt chain 128 not fooled by list[0]");
    Check(has_level(cont, c197.chain, 0) == 1 && has_level(cont, c197.chain, 2) == 1 &&
              has_level(cont, c197.chain, 3) == 0,
          "HasChainAtLevel: built chain 197 level 2");
    Check(has_level(cont, c128.chain, 0) == 0, "HasChainAtLevel: unbuilt chain 128 not fooled by list[0]");
    Check(has_level(cont, c5.chain, 1) == 1 && has_level(cont, c5.chain, 2) == 0,
          "HasChainAtLevel: built chain 5 level 1");

    // PopulateBuildOptions (HasChain) and CqCanAdd must agree on built chain 192 vs unbuilt 193.
    EmptyQueue();
    NewItem(option, c192);
    Check(can_add(g_town + 0x480, option) == 6 && has_chain(cont, c192.chain) == 1,
          "built chain 192 rejected by CqCanAdd AND hidden by HasChain");
    NewItem(option, c193);
    Check(can_add(g_town + 0x480, option) == 0 && has_chain(cont, c193.chain) == 0,
          "unbuilt chain 193 accepted by CqCanAdd AND offered by HasChain");

    // CalculateModifiersWithQueue (0x1001cbad0) & CalculateProjectedStateWithQueue (0x1001ce4a0)
    // must query CqChainQueued instead of reading the NOPped/OOB u16[128] table at SETTLEMENT+0x480.
    static int mod_full1 = 0, mod_full2 = 0, mod_dmg = 0;
    static void* core_ret = nullptr;
    Replace(0x10021ff30ULL, +[](void*, void*, void*) { ++mod_full1; });
    Replace(0x10021ffa0ULL, +[](void*, void*, void*) { ++mod_full2; });
    Replace(0x10021fbd0ULL, +[](void*, void*, void*) { ++mod_dmg; });
    Replace(0x1006abfe0ULL, &Nothing);
    Replace(0x100a4c910ULL, +[](void*, uint32_t) -> void* { return core_ret; });

    static char proj_ctx[0x400];
    EmptyQueue();
    // Queue an upgrade (kind 0) on chain 197 so its modifiers are skipped in both passes, leave
    // b192 damaged (unrepaired), and b5 healthy.
    alignas(16) char upg[0x50] = {};
    Set(upg, 0x00, uint32_t{0});  // upgrade
    Set(upg, 0x08, static_cast<void*>(c197.chain));
    Set(upg, 0x10, static_cast<void*>(b197));
    Set(upg, 0x20, uint32_t{3});
    Set(upg, 0x30, uint32_t{4});
    std::memcpy(g_town + 0x480 + 0x108, upg, sizeof(upg));
    Set(g_town, 0x770, uint32_t{1});
    mod_full1 = mod_full2 = mod_dmg = 0;
    GameFn<void (*)(void*, void*)>(0x1001cbad0ULL)(cont, proj_ctx);
    Check(mod_full1 == 2 && mod_full2 == 2 && mod_dmg == 2,
          "0x1001cbad0 skips build-queued chain 197 and flags damaged b192",
          std::to_string(mod_full1) + "/" + std::to_string(mod_full2) + "/" + std::to_string(mod_dmg));

    // Also queue a repair (kind 2) on b192: damaged callback must now be skipped (bit 1 set).
    alignas(16) char rep192[0x50] = {};
    Set(rep192, 0x00, uint32_t{2});  // repair
    Set(rep192, 0x08, static_cast<void*>(c192.chain));
    Set(rep192, 0x10, static_cast<void*>(b192));
    std::memcpy(g_town + 0x480 + 0x108 + 0x50, rep192, sizeof(rep192));
    Set(g_town, 0x770, uint32_t{2});
    mod_full1 = mod_full2 = mod_dmg = 0;
    GameFn<void (*)(void*, void*)>(0x1001cbad0ULL)(cont, proj_ctx);
    Check(mod_full1 == 2 && mod_full2 == 2 && mod_dmg == 0,
          "0x1001cbad0 skips damaged check when repair queued on chain 192",
          std::to_string(mod_full1) + "/" + std::to_string(mod_full2) + "/" + std::to_string(mod_dmg));

    // Projected settlement level (0x1001ce4a0): core chain queued -> level + 1; unqueued -> level.
    static FakeChain core_chain;
    InitChain(core_chain, 0, 2);
    core_ret = core_chain.chain;
    Set(g_town, 0x29C, uint32_t{2});
    Set(g_town, 0x2A8, uint8_t{0});
    EmptyQueue();
    const uint32_t lvl_no_q = GameFn<uint32_t (*)(void*, void*)>(0x1001ce4a0ULL)(g_town, proj_ctx);
    Check(lvl_no_q == 2, "0x1001ce4a0 returns current level when core chain unqueued",
          std::to_string(lvl_no_q));
    Check(Enqueue(core_chain), "core chain queued");
    const uint32_t lvl_q = GameFn<uint32_t (*)(void*, void*)>(0x1001ce4a0ULL)(g_town, proj_ctx);
    Check(lvl_q == 3, "0x1001ce4a0 returns level+1 when core chain queued", std::to_string(lvl_q));

    std::memset(cont, 0, 0x818);
  }

  // A repair order has 0 turns in all, made here by the game's own constructor (0x10021fb5f passes
  // 0): it is a good item and must survive the turn, next to a broken one that goes.
  EmptyQueue();
  InitChain(a, 154, 4);
  InitChain(b, 155, 4);
  static char* const damaged = g_damaged;
  alignas(16) char repair[0x50] = {};
  static char bonuses[0x100] = {};
  static void* building_table[8];
  for (void*& slot : building_table) slot = reinterpret_cast<void*>(+[](void*) -> uint8_t { return 0; });
  Set(damaged, 0x00, static_cast<void*>(building_table));
  Set(damaged, 0x48, static_cast<void*>(a.chain));
  Set(damaged, 0x6C, uint32_t{40});
  Set(damaged, 0x70, static_cast<void*>(g_town));
  GameFn<void (*)(void*, void*, int32_t, int32_t, void*)>(0x100bffee0ULL)(repair, damaged, 500, 0, bonuses);
  Check(Get<uint32_t>(repair, 0x0) == 2 && Get<uint32_t>(repair, 0x30) == 0, "the game's repair order: 0 turns");
  Check(Enqueue(b), "a new building queued");
  std::memcpy(Queued(0) + 0x50, repair, sizeof(repair));
  Set(g_town, 0x770, uint32_t{2});
  Set(Queued(0), 0x20, uint32_t{1});  // now a level that does not exist
  static char context[0x100];
  Replace(0x1001c9e60ULL, &FindDamaged);
  g_requirement = false;  // nothing moves on by itself this turn
  GameFn<void (*)(void*, void*, void*, void*)>(0x1001cd770ULL)(g_town + 0x480, g_town, context, nullptr);
  bool kept = false;
  for (uint32_t i = 0; i < QueueCount(); ++i) kept = kept || Get<uint32_t>(Queued(i), 0x0) == 2;
  Check(kept || Get<uint32_t>(damaged, 0x6C) == 100, "a repair order is not thrown away",
        std::to_string(QueueCount()) + " queued, building at " + std::to_string(Get<uint32_t>(damaged, 0x6C)));
  for (uint32_t i = 0; i < QueueCount(); ++i)
    Check(Get<uint32_t>(Queued(i), 0x0) == 2, "the broken one beside it is gone");
  g_requirement = true;
  EmptyQueue();
  *GamePtr<void*>(addr::kStratUiPtr) = nullptr;
}

void TestScrollPreserve() {
  std::printf("Settlement scroll position preservation (real slider & card layout):\n");
  static int32_t thumb_x = -1, thumb_y = -1;
  static int32_t card_y[6] = {};
  Replace(0x100a5fc10ULL, +[](void*, const int32_t* pos) {
    thumb_x = pos[0];
    thumb_y = pos[1];
  });

  static void* card_vt[8] = {};
  card_vt[0x18 / 8] = reinterpret_cast<void*>(+[](void* self, int32_t y) {
    const uint32_t idx = Get<uint32_t>(self, 0x10);
    if (idx < 6u) card_y[idx] = y;
  });
  alignas(16) static char cards[6][0x20];
  static void* card_ptrs[6];
  for (uint32_t i = 0; i < 6; ++i) {
    std::memset(cards[i], 0, sizeof(cards[i]));
    Set(cards[i], 0x00, static_cast<void*>(card_vt));
    Set(cards[i], 0x10, i);
    card_ptrs[i] = cards[i];
  }

  static void* frame_vt[0x300 / 8] = {};
  frame_vt[0x290 / 8] = reinterpret_cast<void*>(GameAddr(addr::kFnScrollingQueueOnWidgetEvent));

  alignas(16) static char slider[0x440];
  alignas(16) static char frame[0x1D0];
  std::memset(slider, 0, sizeof(slider));
  std::memset(frame, 0, sizeof(frame));
  Set(slider, 0x00, reinterpret_cast<void*>(GameAddr(0x101ee91e0ULL)));
  Set(slider, 0x14, int32_t{16});
  Set(slider, 0x18, int32_t{200});
  Set(slider, 0x118, int32_t{10});
  Set(slider, 0x310, int32_t{0});
  Set(slider, 0x314, int32_t{4});
  Set(slider, 0x318, int32_t{0});
  Set(slider, 0x430, static_cast<void*>(frame));

  Set(frame, 0x00, static_cast<void*>(frame_vt));
  Set(frame, 0x68, static_cast<void*>(card_ptrs));
  Set(frame, 0x74, uint32_t{6});
  Set(frame, 0x9C, uint32_t{2});   // 2 cols/row -> 3 rows of 2 cards
  Set(frame, 0x14C, int32_t{50});  // card_height = 50 -> stride 51
  Set(frame, 0x158, static_cast<void*>(slider));

  auto set_val = GameFn<void (*)(void*, int32_t, uint8_t)>(addr::kFnUiVertSliderSetValue);
  set_val(slider, 2, 1u);
  Check(Get<int32_t>(slider, 0x318) == 2, "slider row set to 2");
  Check(thumb_x == 8 && thumb_y == 110, "slider thumb moved to row 2",
        std::to_string(thumb_x) + "," + std::to_string(thumb_y));
  Check(card_y[0] == -101 && card_y[1] == -101 && card_y[2] == -50 && card_y[4] == 1,
        "child card Y positions shifted to row 2",
        std::to_string(card_y[0]) + "/" + std::to_string(card_y[2]) + "/" + std::to_string(card_y[4]));

  set_val(slider, 99, 1u);
  Check(Get<int32_t>(slider, 0x318) == 4 && thumb_y == 210, "slider clamps out-of-range row to max");

  set_val(slider, 0, 1u);
  Check(Get<int32_t>(slider, 0x318) == 0 && thumb_y == 10 && card_y[0] == 1 && card_y[2] == 52,
        "slider resets cleanly to row 0");
}

// "AI always attacks": the game's own plan choice (0x100293bc0) for one side of a stand-in battle.
struct BattleSide {
  uint32_t type = 2;       // 2 open field, 3 siege, 4 sally
  bool defender = true;
  int32_t own = 100, enemy = 100;
  bool can_withdraw = false;
  bool deployed = true;
  bool human = false;
  uint32_t scripted_plan = 0;  // set by a battle script when not 0
  uint32_t difficulty = 2;     // hard; easy never looks for an ambush spot, which needs a real map
};

uint32_t PlanOf(const BattleSide& s) {
  alignas(16) static char battle[0x12000], alliance[0x21e0], gta[0x968], army[0x400], faction[0x400];
  alignas(16) static char config[0x100], no_river[0x10], no_crossing[0x10];
  static void* config_ptr = config;
  for (auto [p, n] : {std::pair<char*, size_t>{battle, sizeof(battle)}, {alliance, sizeof(alliance)},
                      {gta, sizeof(gta)}, {army, sizeof(army)}, {faction, sizeof(faction)}}) {
    std::memset(p, 0, n);
  }
  config[0x68] = 1;  // no config_ai_battle.xml: the game uses its built-in values
  *GamePtr<void*>(0x101dcb0a8ULL) = &config_ptr;
  *GamePtr<void*>(0x103a1fea0ULL) = no_river;
  *GamePtr<void*>(0x103a1fec0ULL) = no_crossing;
  *GamePtr<void*>(0x103a11198ULL) = battle;
  *GamePtr<void*>(addr::kBattleStatePtr) = battle;
  Set(battle, 0, uint32_t{5});
  Set(battle, 4, s.type);
  Set(alliance, 0, static_cast<uint8_t>(s.defender));
  Set(alliance, 1, static_cast<uint8_t>(s.can_withdraw));
  Set(alliance, 0x2080, uint32_t{1});
  Set(alliance, 0x88, static_cast<void*>(army));
  Set(army, 0x70, static_cast<void*>(faction));
  Set(faction, 0x1A0, uint32_t{s.human ? 1u : 0u});
  Set(gta, 0, static_cast<void*>(alliance));
  Set(gta, 0x18, static_cast<void*>(gta));
  Set(gta, 0x860, static_cast<uint8_t>(s.defender));
  Set(gta, 0x862, static_cast<uint8_t>(!s.deployed));
  Set(gta, 0x863, static_cast<uint8_t>(s.deployed));
  Set(gta, 0x868, s.difficulty);
  Set(gta, 0x858, uint32_t{6000});  // ten minutes in
  Set(gta, 0x8D4, s.own);
  Set(gta, 0x8C4, s.own);
  Set(gta, 0x90C, s.enemy);
  if (s.scripted_plan) {
    Set(gta, 8, uint8_t{1});
    Set(gta, 0xC, s.scripted_plan);
  }
  for (int i = 0; i < 3; ++i) GameFn<void (*)(void*)>(0x100293bc0ULL)(gta);
  return Get<uint32_t>(gta, 0xC);
}

// The game's own attack tactic, lining up with `formed` percent of its soldiers in place, looked at every
// second for `seconds`. Returns true when it goes on to march, and at which second.
struct LineUp {
  uint32_t type = 2, plan = 1;
  bool human = false;
  uint32_t formed = 50;
  uint32_t first_step = 1;  // 0 change formation, 1 line up
};
int MarchesAfter(const LineUp& s, int seconds) {
  alignas(16) static char battle[0x12000], alliance[0x21e0], gta[0x968], army[0x400], faction[0x400];
  alignas(16) static char tactic[0x2800], detachment[0x100], objective[0x240], group[0x200], tmpl[0x100];
  alignas(16) static char config[0x100], phase[0x100], unit[0x10];
  static void* config_ptr = config;
  static void* groups[1] = {group};
  for (auto [p, n] : {std::pair<char*, size_t>{battle, sizeof(battle)}, {alliance, sizeof(alliance)},
                      {gta, sizeof(gta)}, {army, sizeof(army)}, {faction, sizeof(faction)},
                      {tactic, sizeof(tactic)}, {detachment, sizeof(detachment)}, {phase, sizeof(phase)},
                      {objective, sizeof(objective)}, {group, sizeof(group)}, {unit, sizeof(unit)}}) {
    std::memset(p, 0, n);
  }
  config[0x68] = 1;
  *GamePtr<void*>(0x101dcb0a8ULL) = &config_ptr;
  *GamePtr<void*>(addr::kBattleStatePtr) = battle;
  Set(battle, 4, s.type);
  Set(alliance, 0x2080, uint32_t{1});
  Set(alliance, 0x88, static_cast<void*>(army));
  Set(army, 0x70, static_cast<void*>(faction));
  Set(faction, 0x1A0, uint32_t{s.human ? 1u : 0u});
  Set(gta, 0, static_cast<void*>(alliance));
  Set(gta, 0x0C, s.plan);
  GameFn<void (*)(void*)>(0x1008811b0ULL)(group);  // the enemy, an empty group
  Set(group, 0, uint32_t{7});
  Set(gta, 0x1A8, static_cast<void*>(groups));
  Set(gta, 0x1B0, uint32_t{1});
  Set(gta, 0x1B4, uint32_t{1});
  Set(objective, 8, static_cast<void*>(gta));
  Set(detachment, 8, static_cast<void*>(objective));
  Set(tactic, 0, GamePtr<void>(0x101ed10a0ULL));
  Set(tactic, 8, static_cast<void*>(detachment));
  Set(tactic, 0x54, uint32_t{12});
  Set(tactic, 0x58, uint32_t{7});
  Set(tactic, 0xA0 + 0x48, static_cast<void*>(tmpl));  // the formation it is in ...
  Set(tactic, 0xA0 + 0x50, uint8_t{1});
  Set(tactic, 0x2748, static_cast<void*>(tmpl));       // ... is the one it wants
  Set(tactic, 0x2700, s.formed);
  Set(tactic, 0x2770, s.first_step);
  *GamePtr<void*>(addr::kAttackTacticCurrent) = tactic + 0x60;
  void* const march = GamePtr<void>(addr::kAttackStepMoveToTarget);
  for (int second = 0; second <= seconds; ++second) {
    Set(gta, 0x858, uint32_t(1000 + second * 10));
    GameFn<void (*)(void*, uint32_t)>(addr::kFnAttackTacticSetFlags)(tactic, 0u);
    const uint64_t next = s.first_step == 0 ? addr::kFnAttackChangeFormationNext : addr::kFnAttackReformNext;
    if (GameFn<void* (*)(void*)>(next)(nullptr) == march) return second;
  }
  return -1;
}

int TestAlwaysAttack() {
  enum : uint32_t { kAttack = 1, kDefend = 2, kFeature = 3, kWithdraw = 7, kStorm = 8, kHoldTown = 9, kSally = 10 };
  struct Case {
    const char* what;
    BattleSide side;
    uint32_t stock, bold;
  };
  const Case cases[] = {
      {"even defender in the field", {}, kDefend, kAttack},
      {"weaker defender in the field", {.own = 100, .enemy = 180}, kDefend, kAttack},
      {"hopeless defender leaves", {.own = 10, .enemy = 100, .can_withdraw = true}, kWithdraw, kAttack},
      {"ambushed defender", {.type = 1}, kDefend, kAttack},
      {"attacker in the field", {.defender = false}, kAttack, kAttack},
      {"defender still deploying", {.deployed = false, .difficulty = 0}, kDefend, kDefend},
      {"town or fort under assault", {.type = 3}, kHoldTown, kHoldTown},
      {"army storming a town", {.type = 3, .defender = false}, kStorm, kStorm},
      {"besieger during a sally", {.type = 4}, kDefend, kDefend},
      {"garrison sallying out", {.type = 4, .defender = false}, kSally, kSally},
      {"the player's own side", {.human = true}, kDefend, kDefend},
      {"told to defend by a script", {.scripted_plan = kDefend}, kDefend, kAttack},
      {"told to defend a feature by a script", {.scripted_plan = kFeature}, kFeature, kAttack},
      {"told to attack by a script", {.scripted_plan = kAttack}, kAttack, kAttack},
      {"besieged and told to hold by a script", {.type = 3, .scripted_plan = kDefend}, kDefend, kDefend},
      {"sally and told to hold by a script", {.type = 4, .scripted_plan = kDefend}, kDefend, kDefend},
      {"the player's side, told by a script", {.human = true, .scripted_plan = kFeature}, kFeature, kFeature},
  };
  auto run = [&](bool on) {
    for (const Case& c : cases) {
      const uint32_t plan = PlanOf(c.side);
      Check(plan == (on ? c.bold : c.stock), std::string(on ? "switched on: " : "stock: ") + c.what,
            "plan " + std::to_string(plan));
    }
  };
  auto lines_up = [](const std::string& what, const LineUp& s, int want) {
    const int got = MarchesAfter(s, 600);
    Check(got == want, what, "marched after " + std::to_string(got) + " s");
  };
  run(false);
  lines_up("stock: half in place never marches", {}, -1);
  lines_up("stock: all in place marches", {.formed = 100}, 0);
  mfmtw::qol::Config cfg;
  cfg.ai_always_attacks = true;
  mfmtw::qol::SetConfigForTest(cfg);
  Check(InstallInputBattleHooks().failed == 0, "hooks installed");
  run(true);
  lines_up("switched on: half in place marches in the end", {}, 30);
  lines_up("switched on: nobody in place marches in the end", {.formed = 0}, 30);
  lines_up("switched on: all in place marches at once", {.formed = 100}, 0);
  lines_up("switched on: stuck before lining up", {.formed = 10, .first_step = 0}, 30);
  lines_up("switched on: a siege is left alone", {.type = 3}, -1);
  lines_up("switched on: a sally is left alone", {.type = 4}, -1);
  lines_up("switched on: the player's own side", {.human = true}, -1);
  lines_up("switched on: a plan other than attack", {.plan = 2}, -1);
  std::printf("console_game_test (always attack): %d checks, %d failed\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}

// The Escape menu: while it is open the camera takes no input and the pointer may leave the window.
int TestEscapeMenu() {
  Check(InstallCameraSpeedHooks().failed == 0, "camera hooks installed");
  Check(InstallInputBattleHooks().failed == 0, "input hooks installed");
  alignas(16) static char ui[0x100], menu[0x500], other[0x500];
  static void* widgets[3] = {nullptr, other, menu};
  auto show = [&](void* modal, uint16_t count) {
    Set(ui, 0x30, static_cast<void*>(widgets));
    Set(ui, 0x3A, count);
    Set(ui, 0x88, modal);
    UpdateEscapeMenuState(ui);
    return IsEscapeMenuOpen();
  };
  Set(other, 0, GamePtr<void>(0x101e47650ULL));  // END_DEPLOYMENT_SCROLL
  Check(!show(nullptr, 3), "no dialog");
  Check(!show(other, 3), "another dialog is not the Escape menu");
  const uint64_t cams[] = {addr::kVtRtsCamHandleInputSlot, addr::kVtTwCamHandleInputSlot,
                           addr::kVtRtmCamHandleInputSlot, addr::kVtTrackUnitCamHandleInputSlot,
                           addr::kVtTrackGeneralCamHandleInputSlot,
                           addr::kVtTrackProjectileCamHandleInputSlot, addr::kVtStratCamHandleInputSlot};
  for (const uint64_t vt : addr::kVtEscapeMenus) {
    Set(menu, 0, GamePtr<void>(vt));
    Check(show(menu, 3), "the Escape menu is open");
    for (const uint64_t slot : cams) {  // The game's own code would crash on this camera.
      for (int32_t cmd = 0; cmd < 14; ++cmd) {
        (*GamePtr<void (*)(void*, int32_t, float)>(slot))(nullptr, cmd, 1.0f);
      }
    }
    const float wanted[2] = {-300.0f, 2000.0f};
    float allowed[2] = {};
    const uint32_t held = GameFn<uint32_t (*)(void*, const float*, float*, uint32_t)>(
        addr::kFnConstrainCursorToWindow)(reinterpret_cast<void*>(8), wanted, allowed, 1u);
    Check(!held && allowed[0] == wanted[0] && allowed[1] == wanted[1], "the pointer may leave the window");
    Check(show(other, 3), "a dialog on top keeps it open");
    Check(!show(nullptr, 3), "closed again");
    Check(!show(menu, 2), "a dialog that is gone is not read");
  }
  std::printf("console_game_test (escape menu): %d checks, %d failed\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}

// always_win through its hook on the game's auto battle. The body of that function is cut to its
// return; what matters is the winner it is handed, and that the game's own end check respects it.
void TestAlwaysWin() {
  static constexpr uint8_t kReturn[] = {0x48, 0x81, 0xc4, 0x88, 0x08, 0x00, 0x00, 0x5b, 0x41,
                                        0x5c, 0x41, 0x5d, 0x41, 0x5e, 0x41, 0x5f, 0x5d, 0xc3};
  WriteMemory(GameAddr(addr::kFnAutoBattleRun) + 20, kReturn, sizeof(kReturn), true);
  alignas(16) static char battle[addr::kBattleAutoResolver + 0x100];
  static char armies[4][0x200];
  static char human[0x400];
  static char ai[0x400];
  Set(human, 0x1A0, int32_t{1});
  Set(ai, 0x1A0, int32_t{0});
  char* resolver = battle + addr::kBattleAutoResolver;
  auto** current = GamePtr<char*>(addr::kBattlePtr);
  char* before = *current;
  *current = battle;
  Set(battle, 0x24, uint32_t{1});  // the attacker is not simply the first side
  Set(battle, 0x28, uint32_t{0});
  auto side = [&](uint64_t getter) { return GameFn<char* (*)(void*)>(getter)(battle); };
  char* attackers = side(addr::kFnBattleAttackers);
  char* defenders = side(addr::kFnBattleDefenders);
  Check(attackers != defenders, "two sides");
  // Returns 1 attacker forced, 0 defender forced, -1 left to the game.
  auto run = [&](char* attacker, char* defender, uint32_t campaign) {
    Set(armies[0], 0x70, static_cast<void*>(attacker));
    Set(armies[1], 0x70, static_cast<void*>(defender));
    Set(attackers, addr::kAllianceArmies, static_cast<void*>(armies[0]));
    Set(attackers, addr::kAllianceArmyCount, uint32_t{1});
    Set(defenders, addr::kAllianceArmies, static_cast<void*>(armies[1]));
    Set(defenders, addr::kAllianceArmyCount, uint32_t{1});
    std::memset(resolver + addr::kAutoBattleForced, 0, 3);
    GameFn<void (*)(void*, uint32_t)>(addr::kFnAutoBattleRun)(resolver, campaign);
    if (!Get<uint8_t>(resolver, addr::kAutoBattleForced)) return -1;
    return static_cast<int>(Get<uint8_t>(resolver, addr::kAutoBattleAttackerWins));
  };
  Check(run(human, ai, 1) == -1, "off at the start: the game decides");
  Expect("always_win", "Always win is on.");
  Check(run(human, ai, 1) == 1, "you attack: the attacker wins");
  Check(run(ai, human, 1) == 0, "you defend: the defender wins");
  Check(run(human, ai, 1) == 1, "and the next battle too");
  Check(run(ai, ai, 1) == -1, "battles between other factions are left alone");
  Check(run(human, human, 1) == -1, "player against player is left alone");
  Check(run(human, ai, 0) == -1, "a fought battle you left early is left alone");
  Set(armies[2], 0x70, static_cast<void*>(human));
  Set(defenders, addr::kAllianceArmies + 0x80, static_cast<void*>(armies[2]));
  Set(defenders, addr::kAllianceLateArmies, static_cast<void*>(armies[2]));
  Set(defenders, addr::kAllianceLateArmyCount, uint32_t{1});
  Check(run(ai, ai, 1) == 0, "your army arriving as reinforcement counts");
  Set(defenders, addr::kAllianceLateArmyCount, uint32_t{0});

  // The game's own check for the end of the battle: your side is broken, the enemy is not.
  Check(run(human, ai, 1) == 1, "you attack");
  static char sides[2][0x30];
  static char units[2][0x168];
  Set(units[0], 0x158, uint8_t{1});
  for (int i = 0; i < 2; ++i) {
    Set(sides[i], 8, static_cast<void*>(units[i]));
    Set(sides[i], 0x14, uint32_t{1});
    Set(sides[i], 0x28, static_cast<uint8_t>(i == 0));
  }
  Set(resolver, 0x10, static_cast<void*>(sides));
  Set(resolver, 0x1C, uint32_t{2});
  Check(GameFn<uint8_t (*)(void*)>(0x10076bd10ULL)(resolver) == 0, "a broken army of yours does not lose the battle");

  Expect("always_win off", "Always win is off");
  Check(run(human, ai, 1) == -1, "off: the game decides again");
  Expect("always_win on", "Always win is on.");
  Expect("always_win", "Always win is off");
  Check(run(ai, human, 1) == -1, "the same command again turns it off");
  Expect("always_win maybe", "usage: always_win");
  *current = before;
}

int main(int argc, char** argv) {
  if (argc < 2 || !std::ifstream(argv[1])) {
    std::printf("console_game_test: skipped, no game executable here\n");
    return 0;
  }
  if (argc > 2) g_mod_data = argv[2];
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  struct sigaction crash {};
  crash.sa_sigaction = &OnCrash;
  crash.sa_flags = SA_SIGINFO;
  for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGTRAP}) sigaction(sig, &crash, nullptr);
  MapGame(argv[1]);
  Check(IsKnownFeralBinary(), "game version");
  GameFn<void (*)()>(0x1004da550ULL)();  // the game's own initializer: builds the command table
  auto* devcon = GamePtr<char>(addr::kDevcon);
  Check(Get<uint32_t>(devcon, 0x0C) > 100, "command table");
  devcon[0x64] = 2;  // campaign map
  if (argc > 3 && std::strcmp(argv[3], "animations") == 0) return TestAnimations();
  if (argc > 3 && std::strcmp(argv[3], "region-tags") == 0) return TestRegionTags();
  if (argc > 3 && std::strcmp(argv[3], "map-figures") == 0) return TestMapFigures();
  if (argc > 3 && std::strcmp(argv[3], "always-attack") == 0) return TestAlwaysAttack();
  if (argc > 3 && std::strcmp(argv[3], "escape-menu") == 0) return TestEscapeMenu();
  if (argc > 3 && std::strcmp(argv[3], "many-factions") == 0) {
    mfmtw::qol::Config big;
    big.expanded_console = big.m2ex_mode = big.extended_compat = true;
    big.extended_limits = big.extended_factions = big.extended_regions = true;
    mfmtw::qol::SetConfigForTest(big);
    HookStats all = InstallLimitExtenderHooks();
    for (const HookStats& more : {InstallExtendedFactionsHooks(), InstallCampaignUiHooks()}) {
      all.installed += more.installed;
      all.failed += more.failed;
    }
    // The campaign constructor appends to this list. The game's startup function 0x1003b83f0 gives
    // it 8 places, but MapGame does not run startup functions, and a capacity of 0 never grows.
    *GamePtr<void*>(0x1038d6f28ULL) = new uint64_t[8]();
    *GamePtr<uint64_t>(0x1038d6f30ULL) = 8;  // capacity 8, size 0
    OnGameMainEnterFactions();
    Check(all.failed == 0 && IsExtendedFactionsActive(), "64-faction layout installed");
    return TestManyFactions();
  }
  BuildCampaign();
  if (argc > 3 && std::strcmp(argv[3], "return-to-city") == 0) return TestReturnToCity();

  std::printf("The game alone refuses these when typed, but not from a script:\n");
  for (const char* line : {"diplomatic_stance england spain allied", "force_diplomacy accept",
                           "toggle_perfect_spy", "ai_turn_speed 8", "process_rq Imperial_City"}) {
    const Reply typed = Type(line), script = Type(line, false);
    std::printf("  > %-40s typed: %s\n", line, typed.text.c_str());
    Check(typed.text.find("not recognised") != std::string::npos, std::string(line) + " typed");
    Check(script.returned, std::string(line) + " from a script", script.text);
  }
  Stance(0, 2) = Stance(2, 0) = 200;
  *GamePtr<uint8_t>(addr::kPerfectSpyOn) = 0;

  mfmtw::qol::Config cfg;
  cfg.expanded_console = true;
  cfg.m2ex_mode = true;
  mfmtw::qol::SetConfigForTest(cfg);
  mfmtw::qol::SetFactionNames({"england", "scotland", "spain", "jerusalem"});
  const HookStats hooks = InstallCampaignUiHooks();
  Check(hooks.failed == 0 && hooks.installed > 0, "hooks installed");

  std::printf("With Ironcrown:\n");
  Expect("force_ally england spain", "england and spain are now allied");
  Check(Stance(0, 2) == 0 && Stance(2, 0) == 0, "alliance set both ways");
  Expect("force_war england", "england and spain are now at war");
  Check(Stance(0, 2) == 600, "war set");
  Expect("force_peace england, spain", "england and spain are now at peace");
  Check(Stance(0, 2) == 200, "peace set");
  Expect("force_ally England", "are now allied");
  Expect("force_ally jerusalem", "not in this campaign");
  Expect("force_war jerusalem spain", "not in this campaign");
  Expect("force_ally nobody", "not in this campaign");
  Expect("force_ally spain", "two different factions");
  Expect("force_ally", "usage");
  Expect("war_all", "now at war with 2 factions");
  Check(Stance(2, 0) == 600 && Stance(2, 1) == 600, "war with all");
  Expect("ally_all", "now allied with 2 factions");
  Expect("peace_all england", "england is now at peace with 2 factions");
  Expect("list_factions", "spain (you)");

  Expect("yesman", "Yesman on");
  Check(*GamePtr<uint8_t>(0x103a83cc4ULL) == 1, "force_diplomacy accept");
  Expect("yesman off", "Yesman off");
  Check(*GamePtr<uint8_t>(0x103a83cc4ULL) == 0, "force_diplomacy off");
  Expect("yesman maybe", "usage");
  Expect("master_spies", "Perfect spying is on");
  Expect("master_spies", "Perfect spying is off");
  Expect("fast_ai", "up to 64x");
  Check(*GamePtr<int32_t>(0x101faef94ULL) == 64, "ai speed 64");
  Expect("fast_ai 127", "up to 127x");
  Check(*GamePtr<int32_t>(0x101faef94ULL) == 127, "ai speed 127");
  Expect("fast_ai 200", "usage");
  const uint8_t fog = *GamePtr<uint8_t>(addr::kFogOfWarOn);
  Expect("reveal_map", fog ? "visible" : "is on");
  Expect("toggle_fow", "");
  Check(*GamePtr<uint8_t>(addr::kFogOfWarOn) == fog, "fog back");

  Set(g_town, 0x770, uint32_t{5});
  Set(g_town, 0x460, uint32_t{12});
  Expect("build_all Imperial_City", "Built everything");
  Check(Get<uint32_t>(g_town, 0x770) == 0, "buildings done");
  Expect("recruit_all Imperial_City", "Recruited everything");
  Check(Get<uint32_t>(g_town, 0x460) == 0, "all 12 units done");
  Set(g_town, 0x770, uint32_t{3});
  Set(g_town, 0x460, uint32_t{4});
  Expect("finish_queues \"Imperial_City\"", "Built and recruited everything");
  Check(Get<uint32_t>(g_town, 0x770) + Get<uint32_t>(g_town, 0x460) == 0, "both queues done");
  Set(g_town, 0x770, uint32_t{4});
  Expect("finish_all_buildings england", "construction queues in 1 settlements");
  Check(Get<uint32_t>(g_town, 0x770) == 0, "whole queue, not one item");
  Set(g_town, 0x460, uint32_t{9});
  Expect("finish_all_recruitment england", "recruitment queues in 1 settlements");
  Check(Get<uint32_t>(g_town, 0x460) == 0, "whole recruitment queue");
  Expect("build_all Nowhere", "settlement not found");
  Expect("garrison_info Nowhere", g_mod_data.empty() ? "err:" : "settlement not found");
  Set(g_town, 0x3000, 2000);
  Expect("add_population Imperial_City 500", "Population updated: 2500");
  Expect("max_population england", "in 1 settlements");
  Check(TownPopulation(nullptr) == 50000, "50,000 people");
  Expect("set_population Imperial_City 777", "set to 777");
  static char pool[2 * 8];
  Set(g_town, 0x20A8 + 0x08, static_cast<void*>(pool));
  Set(g_town, 0x20A8 + 0x14, uint32_t{2});
  Expect("refill_pools england", "across 1 settlements (2 entries)");
  Check(Get<float>(pool, 4) == 99.0f && Get<float>(pool, 12) == 99.0f, "pools at 99");
  static void* men[1] = {g_man};
  Set(g_factions[kPlayer], 0x1E8, static_cast<void*>(men));
  Set(g_factions[kPlayer], 0x1F4, uint32_t{1});
  Set(g_man, 0, GameAddr(addr::kVtCharacter));
  Set(g_man, 0x18, addr::Pos2i{12, 34});
  Set(g_man, 0xC8, static_cast<void*>(g_man_owner));
  Set(g_man, 0x2EC, 125.0f);
  Set(g_man, 0x180, static_cast<void*>(g_man_army));
  Set(g_man_army, 0x80, static_cast<void*>(g_man_unit_list));
  Set(g_man_army, 0x8C, uint32_t{2});
  for (auto& unit : g_man_units) {
    Set(unit, 0x480, static_cast<void*>(g_edu_entry));
    Set(unit, 0x724, 20);
  }
  Expect("refill_mp", "Refilled movement points for 1");
  Check(Get<float>(g_man, 0x12C) == 125.0f, "movement full");
  Expect("unlimited_movement", "Unlimited movement is on.");
  Expect("movement_status", "is on");
  auto spend = GameFn<void (*)(void*, uint8_t, float)>(addr::kFnCharacterDebitMp);
  spend(g_man, 0, 25.0f);
  Check(Get<float>(g_man, 0x12C) == 125.0f, "moving is free");
  Expect("unlimited_movement", "is off");
  Expect("movement_status", "is off");
  spend(g_man, 0, 25.0f);
  Check(Get<float>(g_man, 0x12C) == 100.0f, "moving costs again");
  Expect("unlimited_movement on", "Unlimited movement is on.");
  Expect("unlimited_movement on", "Unlimited movement is on.");
  Expect("unlimited_movement off", "is off");
  Expect("unlimited_movement off", "is off");
  Expect("movement_status", "is off");
  TestAlwaysWin();
  Expect("add_money 500", "Treasury updated: 1500");
  Expect("set_money england 70000", "Treasury updated: 70000");
  Expect("adjust_treasury england 0.5", "70000 -> 35000");
  Expect("annex Imperial_City", "is now yours");
  Check(Get<void*>(g_town, 0x270) == g_factions[kPlayer], "town captured");
  Expect("annex Imperial_City", "already belongs");
  Set(g_factions[kPlayer], 0x218, static_cast<void*>(g_town_list));
  Set(g_factions[kPlayer], 0x224, uint32_t{1});
  Expect("give_settlement scotland Imperial_City", "now belongs to scotland");
  Expect("go_to_pos 10,20", "map view not available");
  static char view[0x10], big_map[0x100];
  Set(big_map, 0x40, 200);
  Set(big_map, 0x44, 200);
  *GamePtr<void*>(addr::kStratMapViewPtr) = view;
  *GamePtr<void*>(addr::kStratMapPtr) = big_map;
  Expect("go_to_pos 10,20", "moved to (10, 20)");
  Check(g_camera.x == 10 && g_camera.y == 20, "camera");
  Expect("go_to_pos 900 20", "outside the map");
  Expect("go_to_char Ulfric", "(12, 34)");
  Expect("go_to_char Nobody", "not found");
  static addr::Pos2i town_pos{5, 6};
  g_town_vtable[0xD8 / 8] = reinterpret_cast<void*>(+[](void*) -> const addr::Pos2i* { return &town_pos; });
  Expect("go_to_sett Imperial_City", "(5, 6)");
  Set(g_factions[1], 0x180, static_cast<void*>(g_town));
  Expect("go_to_capital scotland", "(5, 6)");
  Expect("go_to_capital england", "no capital");
  Expect("replen_soldiers Ulfric 50", "2 units (+60 soldiers)");
  Expect("add_soldiers Ulfric 5", "Added 10 soldiers across 2 units");
  Expect("decimation_army Ulfric 10", "2 units (-10 soldiers)");
  Check(Get<int32_t>(g_man_units[0], 0x724) == 50, "soldier count");
  TestSetHeir();
  Expect("kill_army Ulfric", "Destroyed the army of Ulfric (2 units)");
  Check(g_disbanded == 1, "army destroyed once");
  Expect("battle_time_multiplier 0.5", "set to 0.5");
  Expect("show_counters", "not available");
  static char entries[2 * 0x18], table[0x20], counter[] = "dragon_awake";
  static void *table_ptr = table, *holder = &table_ptr;
  Set(entries, 0x18, static_cast<void*>(counter));
  Set(entries, 0x18 + 0x10, 7);
  Set(table, 0x00, uint32_t{2});
  Set(table, 0x08, static_cast<void*>(entries));
  *GamePtr<void*>(addr::kScriptCounterTablePtrPtr) = holder;
  Expect("show_counters", "dragon_awake = 7");
  Expect("show_counter Dragon_Awake", "dragon_awake = 7");
  Expect("show_counter nothing", "not found");
  Expect("m2ex_status", "m2ex_mode=1");
  *GamePtr<void*>(addr::kStratMapViewPtr) = nullptr;
  Expect("m2ex_help", "M2EX console commands");
  Expect("extra_help", "tdebug");
  Expect("tdebug sometimes", "usage");
  TestTdebug();

  // A script's console_command still gets the plain result.
  const Reply script = Type("force_ally scotland spain", false);
  Check(script.returned && Stance(1, 2) == 0, "force_ally from a script", script.text);
  // Up-arrow recalls what was typed, not the stock command behind it.
  Type("force_peace scotland spain");
  const uint32_t n = Get<uint32_t>(devcon, 0x60);
  Check(std::string(Get<const char*>(devcon, 0x10 + ((n - 1) % 10) * 8)) == "force_peace scotland spain",
        "history");
  // In a battle the campaign commands answer clearly.
  devcon[0x64] = 1;
  Expect("force_ally england", "only available on the campaign map");
  devcon[0x64] = 2;
  TestBuildQueue();
  TestScrollPreserve();

  std::printf("console_game_test: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}
