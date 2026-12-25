// Which campaign voice a character speaks with, through the real game code without starting the game:
// the executable is mapped into this process, the game's own parser reads the accents, and its own
// character vocal player picks the entry, with the Ironcrown hook installed. The campaign and the
// sound bank are small stand-ins. Skipped (exit 0) when no game executable is given.
//
//   character_voice_test <path to the Medieval II executable>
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

using namespace mfmtw::feral;

namespace {

int g_failed = 0, g_checks = 0;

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

// ---- stand-ins ------------------------------------------------------------------------------------

void Check(bool ok, const std::string& what, const std::string& detail = {}) {
  ++g_checks;
  if (ok) return;
  ++g_failed;
  std::printf("  FAILED: %s%s%s\n", what.c_str(), detail.empty() ? "" : " -> ", detail.c_str());
}

template <typename T>
void Set(void* base, size_t off, T v) {
  std::memcpy(static_cast<char*>(base) + off, &v, sizeof(T));
}

// Sends one game function to a test function.
template <typename Fn>
void Replace(uint64_t va, Fn fn) {
  uint8_t jump[12] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};  // movabs rax; jmp rax
  const auto p = reinterpret_cast<uint64_t>(fn);
  std::memcpy(jump + 2, &p, sizeof(p));
  if (!WriteMemory(GameAddr(va), jump, sizeof(jump), true)) std::exit(1);
}

constexpr uint32_t kPlayer = 0, kEnemy = 1;
constexpr const char* kFactionNames[] = {"hungary", "venice", "skaven"};
uint32_t FactionByName(const char* const* name) {
  for (uint32_t i = 0; i < 3; ++i)
    if (*name && std::strcmp(*name, kFactionNames[i]) == 0) return i;
  return 31;  // the engine's "no such faction"
}
uint32_t PlayerIndex(void*) { return kPlayer; }
uint8_t Yes() { return 1; }
uint8_t No() { return 0; }
void Nothing() {}

void* g_spoken = nullptr;  // the bank entry's samples that reached the game's sound player
int g_spoken_count = 0;
void Speak(void*, int32_t, void* samples, void*) {
  g_spoken = samples;
  ++g_spoken_count;
}

// descr_sounds_accents.txt, read by the game's own parser.
void LoadAccents(const std::string& file) {
  std::memset(GamePtr<void>(0x103a6e6a0ULL), 0, 48);  // accent names and faction accents: both empty
  static std::vector<std::string> kept;
  kept.push_back(file + "\r\n" + std::string(16, '\0'));
  std::string& text = kept.back();
  for (size_t at = text.find("accent "); at != std::string::npos; at = text.find("accent ", at + 1)) {
    static char lexer[0x80];
    std::memset(lexer, 0, sizeof(lexer));
    char* data = text.data();
    Set(lexer, 0x00, data);
    Set(lexer, 0x08, static_cast<int32_t>(text.size()));
    Set(lexer, 0x10, data + text.size() - 3);
    Set(lexer, 0x20, data + at + 7);
    Set(lexer, 0x28, data + at);
    Set(lexer, 0x30, int32_t{1});
    GameFn<void (*)(void*)>(0x1003c3e40ULL)(lexer);
  }
}

int32_t AccentIndex(const char* name) {
  return GameFn<int32_t (*)(const char*)>(0x1003c90a0ULL)(name);
}

// The character vocal sample bank: entries of (vocal, sound type, accent).
struct Entry {
  alignas(16) char data[0xA0];
  uint64_t accents;
};
alignas(16) char g_bank[0x40];
void* g_entries[64];
Entry g_entry_pool[64];
uint32_t g_entry_count = 0;

constexpr uint32_t kGeneralType = 10, kArmyType = 11;  // sound types
constexpr int32_t kEnteringCity = 0x0A, kBattleWon = 0x04, kAttacking = 0x02, kMove = 0x1B,
                  kIllegalMove = 0x1C, kSelected = 0x20, kSelectEnemy = 0x23;
constexpr int32_t kVocals[] = {kEnteringCity, kBattleWon, kAttacking, kMove, kIllegalMove,
                               kSelected, kSelectEnemy};

void* Add(int32_t vocal, uint32_t type, const char* accent) {
  Entry& e = g_entry_pool[g_entry_count];
  std::memset(&e, 0, sizeof(e));
  e.accents = 1ULL << AccentIndex(accent);
  Set(e.data, 0x80, vocal);
  Set(e.data, 0x84 + type, uint8_t{1});
  Set(e.data, 0x98, &e.accents);
  static int samples[64];
  Set(e.data, 0x08, static_cast<void*>(&samples[g_entry_count]));
  g_entries[g_entry_count] = e.data;
  Set(g_bank, 0x08, static_cast<void*>(g_entries));
  Set(g_bank, 0x14, ++g_entry_count);
  return &samples[g_entry_count - 1];
}

// A character with his army: a bodyguard unit behind one ordinary unit.
struct Man {
  alignas(16) char character[0x400], record[0x400], army[0x200], guard[0x800], other[0x800], edu[0x100],
      other_edu[0x100];
  uint32_t kind;
  void* units[2];
  void* owner[1];
};

alignas(16) char g_factions[2][0x400], g_faction_types[2][0x200];

void MakeMan(Man& m, uint32_t faction, uint32_t kind, const char* guard_accent) {
  std::memset(&m, 0, sizeof(m));
  m.kind = kind;
  m.units[0] = m.other;
  m.units[1] = m.guard;
  m.owner[0] = g_factions[faction];
  Set(m.character, 0, GameAddr(addr::kVtCharacter));
  Set(m.character, 0xC0, static_cast<void*>(m.record));
  Set(m.character, 0xC8, static_cast<void*>(m.owner));
  Set(m.character, 0xD0, static_cast<void*>(&m.kind));
  Set(m.character, 0x180, static_cast<void*>(m.army));
  Set(m.character, 0x190, static_cast<void*>(m.guard));
  Set(m.army, 0x80, static_cast<void*>(m.units));
  Set(m.army, 0x8C, uint32_t{2});
  Set(m.guard, 0x480, static_cast<void*>(m.edu));
  Set(m.guard, 0x718, static_cast<void*>(m.character));
  Set(m.other, 0x480, static_cast<void*>(m.other_edu));
  Set(m.edu, 0x80, guard_accent);
  Set(m.other_edu, 0x80, "Skaven");  // only the general's own bodyguard counts
}

// What the game's vocal player hands to the sound player for this character, or null for silence.
void* Say(int32_t vocal, void* character) {
  g_spoken = nullptr;
  const int before = g_spoken_count;
  GameFn<void (*)(int32_t, void*, uint32_t)>(0x1003c8d10ULL)(vocal, character, 0);
  Check(g_spoken_count - before <= 1, "at most one sample per vocal");
  return g_spoken;
}

void Setup() {
  static char sound_options[0x200], strat_map[0x400];
  *GamePtr<void*>(0x103a1fd68ULL) = sound_options;  // +0xAC: speech off, 0 = on
  *GamePtr<void*>(addr::kStratMapPtr) = strat_map;
  *GamePtr<void*>(0x103a6e4a0ULL) = g_bank;
  *GamePtr<int32_t>(0x101faf390ULL) = -4;  // dread_level
  *GamePtr<int32_t>(0x101faf38cULL) = 4;   // chivalry_level
  for (uint32_t i = 0; i < 2; ++i) {
    Set(g_factions[i], 0x168, i);
    Set(g_factions[i], 0x198, static_cast<void*>(g_faction_types[i]));
  }
  Replace(0x100739910ULL, &FactionByName);
  Replace(addr::kFnGetPlayerFactionIdx, &PlayerIndex);
  Replace(0x100966d00ULL, &Yes);      // sound is running
  Replace(0x100bb7c30ULL, &Nothing);  // random seed for the sample choice
  Replace(0x1003db6c0ULL, &Nothing);  // log: no sample for this vocal
  Replace(0x10051fcb0ULL, &No);       // the other faction's character is out of sight
  Replace(0x10059fe60ULL, &Speak);
}

const char* kStock =
    "accent German\r\n\tfactions hungary\r\n"
    "accent English\r\n\tfactions venice\r\n"
    "accent Skaven\r\n\tfactions\r\n";

void Run() {
  // Before any accent is read: no names, no faction table.
  static Man general;
  MakeMan(general, kPlayer, 7, "Skaven");
  Check(Say(kSelected, general.character) == nullptr, "no accents, empty bank: silence, no crash");

  // A mod without a SkavenStrat accent, then one that gives it to a faction: the stock voice.
  for (const char* extra : {"", "accent SkavenStrat\r\n\tfactions skaven\r\n"}) {
    LoadAccents(std::string(kStock) + extra);
    g_entry_count = 0;
    void* own = Add(kSelected, kGeneralType, "German");
    if (*extra) Add(kSelected, kGeneralType, "SkavenStrat");
    Check(Say(kSelected, general.character) == own,
          *extra ? "a faction's Strat accent stays that faction's" : "no Strat accent: unchanged");
  }

  // The opt-in: SkavenStrat with no faction.
  LoadAccents(std::string(kStock) + "accent SkavenStrat\r\n\tfactions\r\n");
  Check(AccentIndex("German") == 0 && AccentIndex("SkavenStrat") == 3, "the game's parser read the accents");
  const auto* table = GamePtr<const int32_t* const>(0x103a6e6b8ULL);
  Check(table[1] - table[0] == 2 && table[0][0] == 0 && table[0][1] == 1, "faction accents");
  g_entry_count = 0;
  void *german[7], *english[7], *skaven[7];
  for (int i = 0; i < 7; ++i) {
    german[i] = Add(kVocals[i], kGeneralType, "German");
    english[i] = Add(kVocals[i], kGeneralType, "English");
    skaven[i] = Add(kVocals[i], kGeneralType, "SkavenStrat");
  }
  void* captain_german = Add(kSelected, kArmyType, "German");
  Add(kSelected, kArmyType, "SkavenStrat");

  static Man elf, captain, enemy, enemy_elf;
  MakeMan(elf, kPlayer, 7, "Darkelves");
  MakeMan(captain, kPlayer, 6, "Skaven");
  MakeMan(enemy, kEnemy, 7, "Skaven");
  MakeMan(enemy_elf, kEnemy, 7, "Darkelves");
  for (int i = 0; i < 7; ++i) {
    const std::string vocal = "vocal " + std::to_string(kVocals[i]);
    if (kVocals[i] != kSelectEnemy) {
      Check(Say(kVocals[i], general.character) == skaven[i], vocal + ": the general's own voice");
      Check(Say(kVocals[i], elf.character) == german[i], vocal + ": another general keeps the faction's");
    }
  }
  Check(Say(kSelectEnemy, enemy.character) == skaven[6], "selecting an enemy general with that bodyguard");
  Check(Say(kSelectEnemy, enemy_elf.character) == english[6], "selecting another enemy general");
  Check(Say(kSelected, enemy.character) == nullptr, "an enemy's own orders stay unheard");
  Check(Say(kSelected, captain.character) == captain_german, "a captain keeps the faction voice");

  // Nothing recorded for the vocal in the general's accent: the faction's.
  void* only_german = Add(0x16, kGeneralType, "German");
  Check(Say(0x16, general.character) == only_german, "vocal missing from the bank: faction voice");
  Check(Say(0x05, general.character) == nullptr, "vocal missing everywhere: silence");

  // Garrisoned in a settlement or secondary general in another army: +0x180 is null, +0x190 stays set.
  MakeMan(general, kPlayer, 7, "Skaven");
  Set(general.character, 0x180, nullptr);
  Check(Say(kSelected, general.character) == skaven[5], "garrisoned or merged general keeps own voice");

  // Army scan fallback when +0x190 is null.
  MakeMan(general, kPlayer, 7, "Skaven");
  Set(general.character, 0x190, nullptr);
  Check(Say(kSelected, general.character) == skaven[5], "army scan fallback when +0x190 is null");

  // Missing pieces fall back to the faction voice.
  auto falls_back = [&](const char* what, auto&& change) {
    MakeMan(general, kPlayer, 7, "Skaven");
    change();
    Check(Say(kSelected, general.character) == german[5], what);
  };
  falls_back("no army and no bodyguard", [&] {
    Set(general.character, 0x180, nullptr);
    Set(general.character, 0x190, nullptr);
  });
  falls_back("no unit list", [&] {
    Set(general.character, 0x190, nullptr);
    Set(general.army, 0x80, nullptr);
  });
  falls_back("empty army", [&] {
    Set(general.character, 0x190, nullptr);
    Set(general.army, 0x8C, uint32_t{0});
  });
  falls_back("broken unit count", [&] {
    Set(general.character, 0x190, nullptr);
    Set(general.army, 0x8C, uint32_t{0xFFFFFFFF});
  });
  falls_back("empty unit slots", [&] {
    Set(general.character, 0x190, nullptr);
    general.units[0] = general.units[1] = nullptr;
  });
  falls_back("bodyguard lost", [&] { Set(general.guard, 0x718, nullptr); });
  falls_back("no unit data", [&] { Set(general.guard, 0x480, nullptr); });
  falls_back("unit without accent", [&] { Set(general.edu, 0x80, nullptr); });
  falls_back("empty accent", [&] { Set(general.edu, 0x80, ""); });
  static const std::string long_name(200, 'a');
  falls_back("overlong accent", [&] { Set(general.edu, 0x80, long_name.c_str()); });
  falls_back("unknown accent", [&] { Set(general.edu, 0x80, "Nobody"); });
  MakeMan(general, kPlayer, 7, "Skaven");
  Check(Say(kSelected, general.character) == skaven[5], "and the own voice again");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2 || !std::ifstream(argv[1])) {
    std::printf("character_voice_test: skipped, no game executable\n");
    return 0;
  }
  struct sigaction crash {};
  crash.sa_sigaction = OnCrash;
  crash.sa_flags = SA_SIGINFO;
  sigaction(SIGSEGV, &crash, nullptr);
  sigaction(SIGBUS, &crash, nullptr);
  sigaction(SIGILL, &crash, nullptr);
  MapGame(argv[1]);
  Setup();
  const HookStats stats = InstallCharacterVoiceHooks();
  Check(stats.installed == 1 && stats.failed == 0, "the hook installs on the game code");
  Run();
  std::printf("character_voice_test: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}
