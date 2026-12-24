// Runs the console commands through the real game code, without starting the game: the game's
// executable is mapped into this process, its own command table is built by its own initializer,
// and typed lines go through its real DEVCON::execute_command with the Ironcrown hook installed.
// The campaign is a small stand-in. Skipped (exit 0) when no game executable is given.
//
//   console_game_test <path to the Medieval II executable> [<a mod's data folder> [many-factions]]
#include <dlfcn.h>
#include <mach-o/loader.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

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
  Replace(0x10069d300ULL, &TownOwner);
  Replace(addr::kFnSettlementProcessCq, &FinishOneBuilding);
  Replace(addr::kFnSettlementProcessRq, &FinishOneUnit);
  Replace(addr::kFnTreasuryAddMoney, &AddMoney);
  Replace(0x1008a9d40ULL, &Nothing);  // movement points changed: redraw
  Replace(addr::kFnFactionFindCharacter, &FindMan);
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
    OnGameMainEnterFactions();
    Check(all.failed == 0 && IsExtendedFactionsActive(), "64-faction layout installed");
    return TestManyFactions();
  }
  BuildCampaign();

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
  Expect("unlimited_movement", "is on for your faction");
  Expect("movement_status", "is on");
  auto spend = GameFn<void (*)(void*, uint8_t, float)>(addr::kFnCharacterDebitMp);
  spend(g_man, 0, 25.0f);
  Check(Get<float>(g_man, 0x12C) == 125.0f, "moving is free");
  Expect("unlimited_movement off", "is off");
  Expect("movement_status", "is off");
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

  std::printf("console_game_test: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}
