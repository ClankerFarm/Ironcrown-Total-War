// Loads a mod's battle data with the game's own code, without starting the game, and reports what the game would stop on.
//
// The game's executable is mapped into this process, its own initializers run and its own file system
// (loose files first, then the game's packs) is started on the mod's folder. Then everything that is
// read at the start and at the loading of a battle goes through the real parsers and loaders: tables,
// skeletons, unit models, mounts, war machines, units, effects, projectiles, meshes. Only the graphics
// card is a stand-in: it hands out memory, and a write past the end of a buffer is caught.
// Skipped (exit 0) when the game or the mod is not here.
//
//   battle_data_test <path to the Medieval II executable> [<data folder of a mod> [<folder with the game's packs and data>]]
//
// Give it the folder the launcher prepared (.../ironcrown-feral/staged-mods/<mod>/data): that is what
// the game reads. HIDE=<part of a file name> treats matching files as missing, TRACE=1 lists every file.
#include <dlfcn.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <vector>

extern char** environ;

#include "feral_addresses.h"
#include "hook_engine.h"
#include "hooks_modules.h"
#include "qol_features.h"

using namespace mfmtw::feral;

namespace {

int g_failed = 0;
void Fail(const std::string& what) {
  ++g_failed;
  std::printf("  FAILED: %s\n", what.c_str());
}

uint64_t Show(uint64_t a) { return a >= TextStart() && a < TextEnd() ? a - MainSlide() : a; }
sigjmp_buf g_jump;
bool g_guard = false;
void OnCrash(int sig, siginfo_t* info, void* context) {
  const auto& regs = static_cast<ucontext_t*>(context)->uc_mcontext->__ss;
  std::printf("  the game code stops: signal %d at %#llx (data %p); called from", sig, Show(regs.__rip), info->si_addr);
  const auto* frame = reinterpret_cast<const uint64_t*>(regs.__rbp);
  for (int i = 0; i < 14 && frame && frame[0] > reinterpret_cast<uint64_t>(frame); ++i) {
    Dl_info info{};
    if (Show(frame[1]) == frame[1] && dladdr(reinterpret_cast<void*>(frame[1]), &info) && info.dli_sname)
      std::printf(" %s", info.dli_sname);
    else
      std::printf(" %#llx", Show(frame[1]));
    frame = reinterpret_cast<const uint64_t*>(frame[0]);
  }
  std::printf("\n");
  std::fflush(stdout);
  if (g_guard) siglongjmp(g_jump, 1);
  _exit(1);
}
[[noreturn]] void MissingImport() {
  std::printf("the game called an import this test does not provide\n");
  if (g_guard) siglongjmp(g_jump, 1);
  std::exit(1);
}

void* g_thrown = nullptr;  // where the game's C++ exceptions pass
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

std::unordered_map<std::string, uint64_t> g_own;  // what the executable defines and exports itself
void* FindImport(const char* name, uint64_t slide) {
  if (std::strcmp(name, "___cxa_throw") == 0) return g_thrown;
  if (void* sym = dlsym(RTLD_DEFAULT, name[0] == '_' ? name + 1 : name)) return sym;
  const auto it = g_own.find(name);
  return it == g_own.end() ? nullptr : reinterpret_cast<void*>(it->second + slide);
}

void Bind(const uint8_t* p, const uint8_t* end, const std::vector<Segment>& segs, uint64_t slide) {
  uint64_t at = 0;
  int64_t addend = 0;
  const char* name = "";
  auto bind = [&] {
    void* sym = FindImport(name, slide);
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
    } else if (lc->cmd == LC_SYMTAB) {
      const auto* table = reinterpret_cast<const symtab_command*>(cmd);
      const auto* sym = reinterpret_cast<const nlist_64*>(file.data() + table->symoff);
      for (uint32_t n = 0; n < table->nsyms; ++n)
        if ((sym[n].n_type & N_TYPE) == N_SECT && !(sym[n].n_type & N_STAB) && sym[n].n_value)
          g_own[reinterpret_cast<const char*>(file.data() + table->stroff + sym[n].n_un.n_strx)] = sym[n].n_value;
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


template <typename T>
void Set(void* base, size_t off, T v) { std::memcpy(static_cast<char*>(base) + off, &v, sizeof(T)); }
template <typename T>
T Get(const void* base, size_t off) { T v; std::memcpy(&v, static_cast<const char*>(base) + off, sizeof(T)); return v; }
template <typename Fn>
void Replace(uint64_t va, Fn fn) {
  uint8_t jump[12] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
  const auto p = reinterpret_cast<uint64_t>(fn);
  std::memcpy(jump + 2, &p, sizeof(p));
  if (!WriteMemory(GameAddr(va), jump, sizeof(jump), true)) std::exit(1);
}
extern "C" {
__attribute__((used)) char* g_tls_block = nullptr;
void TlsAddress();
}
asm(".text\n.globl _TlsAddress\n_TlsAddress:\n  movq 16(%rdi), %rax\n  addq _g_tls_block(%rip), %rax\n  ret\n");
struct SharedPtr { void* ptr = nullptr; void* count = nullptr; };

// ---- files: the game's Windows-like layer sent to the C library ------------------------------------
std::string g_stock_dir;  // the game's own loose files, below the mod's
bool g_trace = std::getenv("TRACE") != nullptr;
const char* g_hide = std::getenv("HIDE");  // part of a file name to treat as missing
FILE* OpenPath(const char* path, const char* mode) {
  std::string p(path ? path : "");
  for (char& c : p) if (c == '\\') c = '/';
  struct stat st {};
  FILE* f = nullptr;
  if (mode[0] == 'r') {
    if (stat(p.c_str(), &st) == 0 && !S_ISDIR(st.st_mode)) f = std::fopen(p.c_str(), "rb");
    if (!f && p.rfind("data/", 0) == 0) {
      const std::string stock = g_stock_dir + "/" + p;
      if (stat(stock.c_str(), &st) == 0 && !S_ISDIR(st.st_mode)) f = std::fopen(stock.c_str(), "rb");
    }
  }
  if (f && g_hide && p.find(g_hide) != std::string::npos) std::fclose(f), f = nullptr;
  if (g_trace) std::printf("    open %s %s\n", p.c_str(), f ? "" : "-> no loose file");
  return f;
}
FILE* OpenWidePath(const char16_t* path, const char16_t* mode) {
  std::string p, m;
  for (; *path; ++path) p += static_cast<char>(*path);
  for (; *mode; ++mode) m += static_cast<char>(*mode);
  return OpenPath(p.c_str(), m.c_str());
}
uint32_t SizeOfFile(void* h, uint32_t* high) {
  struct stat st {};
  fstat(fileno(static_cast<FILE*>(h)), &st);
  if (high) *high = static_cast<uint32_t>(static_cast<uint64_t>(st.st_size) >> 32);
  return static_cast<uint32_t>(st.st_size);
}
int CloseFile(FILE* f) { return std::fclose(f); }
int SeekFile(FILE* f, int32_t off, int whence) { return std::fseek(f, off, whence); }
int32_t TellFile(FILE* f) { return static_cast<int32_t>(std::ftell(f)); }
uint64_t ReadItems(void* to, uint64_t size, uint64_t n, FILE* f) { return std::fread(to, size, n, f); }
void* CreateFileForReading(const char* path, uint32_t, uint32_t, void*, uint32_t, uint32_t, void*) {
  FILE* f = OpenPath(path, "rb");
  return f ? static_cast<void*>(f) : reinterpret_cast<void*>(-1);
}
int32_t ReadHandle(void* h, void* to, uint32_t n, uint32_t* got, void*) {
  const auto r = static_cast<uint32_t>(std::fread(to, 1, n, static_cast<FILE*>(h)));
  if (got) *got = r;
  return 1;
}
uint32_t SetPointer(void* h, int32_t off, int32_t* high, uint32_t whence) {
  const int64_t to = high ? (static_cast<int64_t>(*high) << 32) | static_cast<uint32_t>(off) : off;
  std::fseek(static_cast<FILE*>(h), to, static_cast<int>(whence));
  return static_cast<uint32_t>(std::ftell(static_cast<FILE*>(h)));
}
void* CreateMapping(void* file, void*, uint32_t, uint32_t, uint32_t, const char*) { return file; }
void* MapView(void* mapping, uint32_t, uint32_t, uint32_t offset, uint64_t) {
  const int fd = fileno(static_cast<FILE*>(mapping));
  struct stat st {};
  fstat(fd, &st);
  void* at = mmap(nullptr, static_cast<size_t>(st.st_size), PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
  return at == MAP_FAILED ? nullptr : static_cast<char*>(at) + offset;
}
int32_t CloseHandleFile(void* h) { return h && h != reinterpret_cast<void*>(-1) ? std::fclose(static_cast<FILE*>(h)), 1 : 0; }

void ReplaceFileLayer() {
  Replace(0x10138ab40ULL, &OpenPath);
  Replace(0x10138ac30ULL, &OpenWidePath);
  Replace(0x1013a0ed0ULL, &SizeOfFile);
  Replace(0x10138b570ULL, &CloseFile);
  Replace(0x10138c140ULL, &SeekFile);
  Replace(0x10138c1b0ULL, &TellFile);
  Replace(0x10138c270ULL, &ReadItems);
  Replace(0x10139f010ULL, &CreateFileForReading);
  Replace(0x10139f840ULL, &ReadHandle);
  Replace(0x1013a0ff0ULL, &SetPointer);
  Replace(0x1013c7e00ULL, &CloseHandleFile);
  Replace(0x10137d510ULL, &CreateMapping);
  Replace(0x10137d8a0ULL, &MapView);
}

// ---- what the game says ----------------------------------------------------------------------------
std::string g_section;
bool g_quiet = false;
bool g_expect_failure = false;
void Problem(const std::string& what) {
  if (!g_expect_failure && !g_quiet) Fail("[" + g_section + "] " + what);
}
constexpr uint32_t kFileInfo = 1200, kError = 1600;  // the game's log levels
uint8_t LogLevelEnabled(void*, uint32_t level) { return level == kFileInfo || (level >= kError && level < 3000); }
void EndLogLine(void** self) {
  if (!self[0]) return;
  std::string text;
  GameFn<void (*)(std::string*, void*)>(0x1000108a0ULL)(&text, static_cast<char*>(self[0]) + 8);
  self[0] = nullptr;
  if (Get<uint32_t>(self, 0x10) >= kError) return Problem(text);
  if (!g_quiet && text.rfind("open: ", 0) == 0 && text.find(" is missing") != std::string::npos && text.find(".strings.bin") == std::string::npos)
    std::printf("  note: [%s] %s\n", g_section.c_str(), text.c_str());
}
void FatalError(int32_t code) {
  Problem("fatal error " + std::to_string(code));
  std::fflush(stdout);
  if (g_guard) siglongjmp(g_jump, 1);
  _exit(1);
}
extern "C" [[noreturn]] void __cxa_throw(void*, std::type_info*, void (*)(void*));
[[noreturn]] void Thrown(void* what, std::type_info* type, void (*destroy)(void*)) {
  if (!g_expect_failure) {
    std::printf("  the game throws %s from", type->name());
    const auto* frame = static_cast<const uint64_t*>(__builtin_frame_address(0));
    for (int i = 0; i < 9 && frame && frame[0] > reinterpret_cast<uint64_t>(frame); ++i) {
      std::printf(" %#llx", Show(frame[1]));
      frame = reinterpret_cast<const uint64_t*>(frame[0]);
    }
    std::printf("\n");
  }
  __cxa_throw(what, type, destroy);
}
// Tells the unwinder about the mapped executable, so the game's own try/catch works.
struct UnwindSections { uintptr_t base, dwarf; size_t dwarf_size; uintptr_t compact; size_t compact_size; };
int FindUnwind(uintptr_t at, UnwindSections* out) {
  if (at < TextStart() || at >= TextEnd()) return 0;
  *out = {TextStart(), GameAddr(0x101dc7e98ULL), 0x150, GameAddr(0x101d57e20ULL), 0x70078};
  return 1;
}

// Runs one piece of game code; a crash, a fatal error or an escaping exception fails this piece only.
template <typename Fn>
bool Section(const std::string& name, Fn fn) {
  g_section = name;
  const int before = g_failed;
  g_guard = true;
  bool ok = false;
  if (sigsetjmp(g_jump, 1) == 0) {
    try {
      fn();
      ok = true;
    } catch (const std::exception& e) {
      Problem(std::string("stopped by an exception: ") + e.what());
    } catch (...) {
      Problem("stopped by an exception");
    }
  } else {
    Problem("stopped");
  }
  g_guard = false;
  return ok && g_failed == before;
}
void* Global(uint64_t va) { return Get<void*>(GamePtr<char>(va), 0); }
// A loader that answers whether it worked, or (answers = false) says nothing.
void Load(const char* name, uint64_t fn, void* self, int32_t arg = 0, bool answers = true) {
  Section(name, [&] {
    if (!GameFn<uint8_t (*)(void*, int32_t)>(fn)(self, arg) && answers) Problem("the loader reports failure");
  });
}

// ---- the graphics card ------------------------------------------------------------------------------
// A Direct3D device that only hands out memory. A write past a buffer's end hits a closed page.
struct Buffer { void** vtable; char* memory; uint32_t size; };
int32_t DeviceOk() { return 0; }
void Nothing() {}
int32_t LockBuffer(Buffer* self, uint32_t offset, uint32_t, void** out, uint32_t) { *out = self->memory + offset; return 0; }
int32_t CreateBuffer(void*, uint32_t size, uint32_t, uint32_t, uint32_t, Buffer** out, void*) {
  static void* vtable[32];
  for (void*& f : vtable) f = reinterpret_cast<void*>(&DeviceOk);
  vtable[11] = reinterpret_cast<void*>(&LockBuffer);
  const size_t page = 0x4000, room = (size + page - 1) / page * page;
  auto* at = static_cast<char*>(mmap(nullptr, room + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0));
  mprotect(at + room, page, PROT_NONE);
  *out = new Buffer{vtable, at + room - size, size};
  return 0;
}
void* StandInDevice() {
  static void* vtable[256];
  static void** device[1] = {vtable};
  for (void*& f : vtable) f = reinterpret_cast<void*>(&DeviceOk);
  vtable[26] = vtable[27] = reinterpret_cast<void*>(&CreateBuffer);  // vertex and index buffers
  return device;
}
SharedPtr* NoBuffer(SharedPtr* out) { *out = {}; return out; }
SharedPtr* GetTexture(SharedPtr* out, void*, const std::string* name) {  // textures are only named, never made
  static std::map<std::string, SharedPtr> textures;
  SharedPtr& tex = textures[*name];
  if (!tex.ptr) {
    tex.ptr = std::calloc(1, 0x90);
    GameFn<void (*)(void*, const std::string*)>(0x101898b40ULL)(tex.ptr, name);
    GameFn<void (*)(void**, void*)>(0x1018b4690ULL)(&tex.count, tex.ptr);
  }
  *out = tex;
  if (out->count) Set(out->count, 8, Get<uint64_t>(out->count, 8) + 1);
  return out;
}
SharedPtr* GetShader(SharedPtr* out, void*, const std::string*) {
  static char shader[0x400];
  *out = {shader, nullptr};
  return out;
}
std::set<std::string> g_effect_textures;
void DrawIntoAtlas(char* display) {  // Fx::Display draws every named texture into large shared ones
  std::set<void*> seen_atlases;
  for (char* node = Get<char*>(display, 0x68); node != display + 0x60; node = Get<char*>(node, 8)) {
    void* tex = Get<void*>(node, 0x38);
    if (!tex || !seen_atlases.insert(tex).second)
      Problem("effect atlases share the same texture (more than 64 effect textures overwrite earlier slots)");
    for (const auto& [name, place] : *reinterpret_cast<std::map<std::string, char>*>(node + 0x18)) g_effect_textures.insert(name);
  }
}
void* Scene(void*) {  // what finished models are put into
  static void* vtable[32];
  for (void*& f : vtable) f = reinterpret_cast<void*>(&Nothing);
  static void* scene[1] = {vtable};
  static void* holder[1] = {scene};
  return holder;
}
void ReplaceGraphics() {
  static char graphics[0x4000];
  static int32_t no_renderer[0x400];
  for (int32_t& i : no_renderer) i = -1;
  static void* renderers[1] = {no_renderer};
  Set(graphics, 0x5f0, static_cast<void*>(graphics + 0x5f8));  // geometry by name: an empty std::map
  Set(graphics, 0xcd0, static_cast<void*>(renderers));
  Set(Global(0x101dca318ULL), 0, static_cast<void*>(graphics));
  Set(GamePtr<char>(0x103f83be0ULL), 0, StandInDevice());
  Replace(0x100125e10ULL, +[](void*, void*) -> int32_t { return 0; });  // a texture stored inside a .cas
  Replace(0x1018cc880ULL, &NoBuffer);
  Replace(0x1018b1490ULL, &GetTexture);
  Replace(0x1018b2260ULL, &GetTexture);  // TextureManager::CreateTexture, underneath 0x1018c7b30's effect-atlas detour
  Replace(0x1018c5410ULL, &GetShader);
  Replace(0x101980c60ULL, &DrawIntoAtlas);
  Replace(0x1018d0d10ULL, &Nothing);  // loads the textures asked for
  Replace(0x1018a48b0ULL, &Nothing);  // fills a mesh's vertex buffer in the card's own layout
  Replace(0x1005691a0ULL, &Scene);
}

// ---- checks on what was loaded ----------------------------------------------------------------------
bool InGameFiles(const std::string& path) {
  const bool quiet = g_quiet;
  g_quiet = true;
  const bool there = GameFn<bool (*)(void*, const std::string*)>(0x10184eca0ULL)(Get<void*>(Global(0x101dca348ULL), 0), &path);
  g_quiet = quiet;
  return there;
}
void CollectSkeletons(const char* node, std::set<std::string>* out) {
  if (!node) return;
  if (const char* name = Get<const char*>(node, 0x20)) out->insert(name);
  CollectSkeletons(Get<const char*>(node, 0), out);
  CollectSkeletons(Get<const char*>(node, 8), out);
}

// Every mesh of every unit model through the real mesh loader, and the files and skeletons it names.
void CheckUnitModels() {
  struct Lod { std::string mesh; float distance; };
  struct Textures { std::string owner, texture, normal, sprite; };
  struct Skeletons { std::string mount, primary, secondary; std::vector<std::string> weapons, more; };
  struct Model { std::string name; float scale; std::vector<Lod> lods; std::vector<Textures> body, attachments; std::vector<Skeletons> skeletons; char rest[0x50]; };
  static_assert(sizeof(Model) == 0xd0);
  std::set<std::string> skeletons;
  CollectSkeletons(Get<char*>(GamePtr<char>(0x103a844d8ULL), 0x30), &skeletons);
  const auto& models = *reinterpret_cast<std::vector<Model>*>(Get<char*>(Global(0x101dca338ULL), 0) + 0x100);
  size_t meshes = 0, textures = 0;
  for (const Model& m : models) {
    for (const Lod& lod : m.lods)
      meshes += Section("model " + m.name + ", " + lod.mesh, [&] {
        SharedPtr geometry;
        GameFn<void (*)(SharedPtr*, void*, const std::string*)>(0x1018ca910ULL)(&geometry, Get<void*>(Global(0x101dca318ULL), 0), &lod.mesh);
      });
    g_section = "model " + m.name;
    if (m.lods.empty()) Problem("no mesh");
    for (const auto* list : {&m.body, &m.attachments})
      for (const Textures& t : *list)
        for (const std::string* file : {&t.texture, &t.normal}) {
          ++textures;
          if (!file->empty() && !InGameFiles("data/" + *file)) Problem(t.owner + ": no file " + *file);
        }
    for (const Skeletons& k : m.skeletons)
      for (const std::string* name : {&k.primary, &k.secondary})
        if (!name->empty() && !skeletons.count(*name)) std::printf("  note: [%s] no skeleton %s\n", g_section.c_str(), name->c_str());
  }
  std::printf("  %zu unit models, %zu skeletons, %zu meshes loaded, %zu textures looked up\n", models.size(), skeletons.size(), meshes, textures);
}

// The words of each line of a text file of the mod, without comments.
std::vector<std::vector<std::string>> Lines(const char* file) {
  std::vector<std::vector<std::string>> out;
  std::ifstream in(std::string("data/") + file);
  for (std::string line; std::getline(in, line);) {
    line = line.substr(0, line.find(';'));
    for (char& c : line) if (c == ',' || c == '\r') c = ' ';
    std::istringstream words(line);
    std::vector<std::string> w((std::istream_iterator<std::string>(words)), {});
    if (!w.empty()) out.push_back(std::move(w));
  }
  return out;
}
// Asks the game's area effect table for one value of one area effect; empty when it is not there.
std::string AreaEffect(const std::string& name, const char* key) {
  void* db = GameFn<void* (*)()>(0x100497130ULL)();
  std::string out, none;
  GameFn<void (*)(std::string*, void*, const char*, const char*, const std::string*)>(0x100496c50ULL)(&out, db, name.c_str(), key, &none);
  return out;
}
// Projectiles make area effects and area effects make projectiles: every such name must exist.
void CheckNames(const std::set<std::string>& projectiles, const std::set<std::string>& effect_sets) {
  g_section = "names";
  std::set<std::string> area_effects;
  auto effect_set = [&](const std::string& owner, std::string name) {
    if (name == "none") return;
    for (char& c : name) c = static_cast<char>(std::tolower(c));
    if (!effect_sets.count(name)) std::printf("  note: %s: no effect set %s (nothing is shown)\n", owner.c_str(), name.c_str());
  };
  std::string owner;
  auto used = [&](const std::string& name) {
    area_effects.insert(name);
    if (AreaEffect(name, "type").empty()) Problem(owner + ": no area effect " + name);
  };
  for (const auto& w : Lines("descr_projectile.txt")) {
    if (w[0] == "projectile" && w.size() > 1) owner = "projectile " + w[1];
    if (w[0] == "area_effect" && w.size() > 1) {
      used(w[1]);
    } else if (w[0].size() >= 6 && w[0].compare(w[0].size() - 6, 6, "effect") == 0 && w.size() > 1) {
      effect_set(owner, w[1]);
    }
  }
  for (const auto& w : Lines("export_descr_unit.txt")) {
    if (w[0] == "type") owner = "unit " + (w.size() > 1 ? w[1] : "") + (w.size() > 2 ? " " + w[2] : "");
    if (w[0] != "attributes") continue;
    for (const std::string& a : w)
      if (a.rfind("area_effect_", 0) == 0) used(a.substr(12));
  }
  for (const char* file : {"descr_engines.txt", "descr_mounted_engines.txt"})
    for (const auto& w : Lines(file)) {
      if (w[0] == "type" && w.size() > 1) owner = "engine " + w[1];
      if (w[0].rfind("shot_pfx", 0) == 0 && w.size() > 1) effect_set(owner, w[1]);
      if (w[0] == "area_effect" && w.size() > 1) used(w[1]);
    }
  // An area effect can be a set of others, each with its own delay.
  std::map<std::string, std::vector<std::string>> members;
  std::ifstream in("data/descr_area_effects.xml");
  const std::string xml((std::istreambuf_iterator<char>(in)), {});
  for (size_t at = 0; (at = xml.find("<area_effect>", at)) != std::string::npos; ++at) {
    const std::string block = xml.substr(at, xml.find("</area_effect>", at) - at);
    const size_t name = block.find("<name>");
    if (name == std::string::npos) continue;
    auto& list = members[block.substr(name + 6, block.find("</name>") - name - 6)];
    for (size_t e = 0; (e = block.find("<effect", e)) != std::string::npos; ++e) {
      const size_t from = block.find('>', e) + 1;
      list.push_back(block.substr(from, block.find('<', from) - from));
    }
  }
  std::vector<std::string> todo(area_effects.begin(), area_effects.end());
  while (!todo.empty()) {
    const std::string name = todo.back();
    todo.pop_back();
    const std::string type = AreaEffect(name, "type");
    if (strcasecmp(type.c_str(), "area_effect_set") == 0) {
      for (const std::string& member : members[name]) {
        if (AreaEffect(member, "type").empty()) Problem("area effect " + name + ": no area effect " + member);
        else if (area_effects.insert(member).second) todo.push_back(member);
      }
      continue;
    }
    const std::string made = AreaEffect(name, "projectile_type"), shown = AreaEffect(name, "effect");
    if (strcasecmp(type.c_str(), "projectile") == 0 && !projectiles.count(made)) Problem("area effect " + name + ": no projectile " + made);
    if (!shown.empty()) effect_set("area effect " + name, shown);
  }
  std::printf("  %zu area effects in use\n", area_effects.size());
  for (const std::string& name : area_effects)  // the game makes each of them once, at a point of an empty field
    Section("area effect " + name, [&] {
      SharedPtr made;
      const float at[4] = {1, 2, 3, 0};
      GameFn<void (*)(SharedPtr*, void*, const std::string*, const float*, void*, void*, float)>(0x100495fd0ULL)(
          &made, GameFn<void* (*)()>(0x10029bd90ULL)(), &name, at, nullptr, nullptr, 0.f);
      if (!made.ptr) Problem("the game does not make it");
    });
}

void LoadEffects(const char* list) {
  static char manager[0xd8];
  static uint64_t surroundings[2] = {GameAddr(0x101e696a8ULL)};
  const auto kind = *GamePtr<uint32_t>(0x101faf004ULL);
  GameFn<void (*)(void*, void*, const char*, uint32_t, uint32_t, uint32_t)>(0x10198de80ULL)(manager, surroundings, list, kind, 0xa1, kind);
}

// ---- start --------------------------------------------------------------------------------------------
void StartGameCode(int argc, char** argv) {
  auto* add_unwind = reinterpret_cast<int (*)(int (*)(uintptr_t, UnwindSections*))>(dlsym(RTLD_DEFAULT, "__unw_add_find_dynamic_unwind_sections"));
  if (!add_unwind || add_unwind(&FindUnwind) != 0) std::printf("  note: exceptions inside the game code cannot be caught on this system\n");
  // Thread-local variables: one block is enough, the test has one thread.
  g_tls_block = static_cast<char*>(std::calloc(1, 0x2000));
  std::memcpy(g_tls_block, GamePtr<char>(0x101fe80d0ULL), 0x98);
  for (uint64_t at = 0x101fe7930ULL; at < 0x101fe7930ULL + 0x798; at += 24)
    Set(GamePtr<char>(at), 0, reinterpret_cast<uint64_t>(&TlsAddress));
  if (auto* name_of = reinterpret_cast<void* (*)(const char*)>(dlsym(RTLD_DEFAULT, "sel_registerName")))
    for (uint64_t at = 0x101fa4590ULL; at < 0x101fa4590ULL + 0x2ab0; at += 8)
      Set(GamePtr<char>(at), 0, name_of(Get<const char*>(GamePtr<char>(at), 0)));

  const uint64_t* inits = GamePtr<uint64_t>(0x101dd0018ULL);
  for (int i = 0; i < 0x2ab8 / 8; ++i)
    Section("initializer " + std::to_string(i), [&] {
      reinterpret_cast<void (*)(int, char**, char**, char**, void*)>(inits[i])(argc, argv, environ, nullptr, nullptr);
    });

  mfmtw::qol::Config cfg;
  cfg.m2ex_mode = cfg.extended_compat = cfg.extended_limits = cfg.extended_factions = cfg.extended_regions = true;
  mfmtw::qol::SetConfigForTest(cfg);
  uint32_t installed = 0, failed = 0;
  for (const HookStats& more :
       {InstallCasOverflowFixHooks(), InstallTextureRegistryCapHooks(), InstallEffectAtlasHooks(), InstallEngineSafetyHooks(),
        InstallCrossModLimitGuards(), InstallBattleAllianceSafetyHooks(), InstallBattleTerrainGuardHooks(), InstallLimitExtenderHooks(),
        InstallExtendedRegionsHooks(), InstallExtendedFactionsHooks(), InstallCombatFixHooks()}) {
    installed += static_cast<uint32_t>(more.installed);
    failed += static_cast<uint32_t>(more.failed);
  }
  if (failed || !installed) Fail("Ironcrown's hooks");

  ReplaceFileLayer();
  ReplaceGraphics();
  Replace(0x101805390ULL, &LogLevelEnabled);
  Replace(0x100010800ULL, &EndLogLine);
  Replace(0x1009ee4d0ULL, &FatalError);
  Section("file system", [] {
    *GamePtr<uint8_t>(0x1039b0020ULL) = 1;  // --io.file_first, as the launcher starts the game
    *GamePtr<uint8_t>(0x1039b0021ULL) = 1;
    GameFn<void (*)()>(0x10184b430ULL)();
    g_quiet = true;
    OnGameMainEnter();
    OnGameMainEnterRegions();
    OnGameMainEnterFactions();
    g_quiet = false;
    for (int i = 0; i < 5; ++i) {
      std::string pack = "packs/data_" + std::to_string(i) + ".pack";
      GameFn<bool (*)(void*, const std::string*)>(0x10184c2b0ULL)(Get<void*>(Global(0x101dca348ULL), 0), &pack);
    }
    std::string data = "data";
    GameFn<void (*)(std::string*)>(0x10185bac0ULL)(&data);
  });
  static float sines[0x5000];
  for (int i = 0; i < 0x5000; ++i) sines[i] = static_cast<float>(std::sin(i * 6.283185307179586 / 0x4000));
  if (!Global(0x103f7ed78ULL)) Set(GamePtr<char>(0x103f7ed78ULL), 0, static_cast<void*>(sines));
}

// What the game reads when it starts, in its own order (0x1009f4190).
void LoadTables() {
  Load("first tables", 0x1001d08d0ULL, nullptr, 0, false);
  g_quiet = true;  // the campaign map's town models are not read here, so cultures miss them
  Load("cultures", 0x1005e2fd0ULL, nullptr, 0, false);
  g_quiet = false;
  static char religions[0x30];
  GameFn<void (*)(void*)>(0x1000147d0ULL)(religions);
  Set(Global(0x101dcaf88ULL), 0, static_cast<void*>(religions));
  Load("religions", 0x100014990ULL, religions, 0, false);
  Load("factions", 0x100737470ULL, nullptr, 0, false);
  Load("battle light", 0x100576fd0ULL, GamePtr<void>(0x103a863d8ULL));
  Load("climates", 0x1003b3d50ULL, GamePtr<void>(0x103a6abe8ULL), 0, false);
  Load("projectiles", 0x1006395b0ULL, GamePtr<void>(0x103a8f500ULL));
  Load("animals", 0x1003bdae0ULL, GamePtr<void>(0x103a6acd0ULL));
  Load("ships", 0x1001aca00ULL, Global(0x101dcffc0ULL));
  Load("limb controllers", 0x1008772f0ULL, nullptr, 0, false);
  Load("skeletons and animations", 0x1004b15c0ULL, GamePtr<void>(0x103a844d8ULL), 1);
  static char gfx[0x420];
  for (const size_t map : {0x118u, 0x340u, 0x3d0u, 0x3e8u}) Set(gfx, map, static_cast<void*>(gfx + map + 8));  // empty std::map
  Set(gfx, 0x3b8, static_cast<void*>(gfx + 0x3b8));  // empty std::list
  Set(gfx, 0x3c0, static_cast<void*>(gfx + 0x3b8));
  Set(gfx, 0xe0, std::calloc(1, 0x100));  // the light of the battlefield
  Set(Global(0x101dca338ULL), 0, static_cast<void*>(gfx));
  Section("unit models", [] {
    std::string file = "data/unit_models/battle_models.modeldb";
    GameFn<void (*)(void*, std::string*)>(0x101973a90ULL)(gfx + 0x100, &file);
  });
  Load("unit models: skeletons", 0x1005692f0ULL, gfx, 0, false);
  Load("mounts", 0x100b3fe10ULL, Global(0x101dcff88ULL));
  Load("engine skeletons", 0x1007588f0ULL, GamePtr<void>(0x103a9d960ULL));
  Load("engines", 0x100366ba0ULL, Global(0x101dcfbf0ULL));
  Load("mounted engines", 0x100367450ULL, Global(0x101dcff90ULL));
  Load("unit names", 0x1007e9dd0ULL, Global(0x101dcffe0ULL), 0, false);
  Load("units", 0x1007e85c0ULL, Global(0x101dcffe0ULL));
  Load("factions: horde units", 0x1007388c0ULL, nullptr, 0, false);
  Load("units: second pass", 0x1007e9e70ULL, Global(0x101dcffe0ULL), 0, false);
  Load("particles", 0x1005b2d50ULL, GamePtr<void>(0x103a89290ULL));
}

// What is read when a battle loads (0x100269340).
void LoadBattle() {
  Section("effects", [] { LoadEffects("data/descr_effects.txt"); });
  g_section = "effects";
  for (std::string name : g_effect_textures) {
    if (name.rfind("../", 0) == 0) name = name.substr(3);
    if (!name.empty() && !InGameFiles("data/" + name)) Problem("no file " + name);
  }
  std::set<std::string> effect_sets;
  size_t effects = 0;
  if (const char* fx = Get<const char*>(Global(0x101dca308ULL), 0)) {
    effects = (Get<uint64_t>(fx, 0x10) - Get<uint64_t>(fx, 8)) / 8;
    for (void** set = Get<void**>(fx, 0x20); set != Get<void**>(fx, 0x28); ++set) {
      std::string name = GameFn<const char* (*)(void*)>(0x10197efc0ULL)(*set);
      for (char& c : name) c = static_cast<char>(std::tolower(c));
      effect_sets.insert(name);
    }
  }
  std::printf("  %zu effects, %zu effect sets, %zu effect textures\n", effects, effect_sets.size(), g_effect_textures.size());

  auto* engines = static_cast<char*>(Global(0x101dcfbf0ULL));
  const auto n_engines = Get<int32_t>(engines, 0x43408);
  for (int32_t i = 0; i < n_engines; ++i)
    Section("models of engine " + std::to_string(i) + " in descr_engines.txt", [&] { GameFn<void (*)(void*)>(0x100363470ULL)(engines + 8 + i * 0x868); });

  std::set<std::string> projectiles;
  for (char* chunk = GamePtr<char>(0x103a8f500ULL) + 0xc00; chunk; chunk = Get<char*>(chunk, 8))
    for (uint32_t i = 0; i < Get<uint32_t>(chunk, 0x1c); ++i) {
      char* projectile = Get<char*>(chunk, 0) + i * 0x510;
      projectile[0] = 1;  // wanted in this battle
      if (const char* name = Get<const char*>(projectile, 8)) projectiles.insert(name);
    }
  Load("projectile models", 0x10063c3e0ULL, GamePtr<void>(0x103a8f500ULL));
  std::printf("  %d of 128 engines, %d of 4 mounted engines, %d of 100 mounts, %zu projectiles (no limit)\n", n_engines,
              Get<int32_t>(Global(0x101dcff90ULL), 8 + 4 * 0x110), Get<int32_t>(Global(0x101dcff88ULL), 8 + 100 * 0x150), projectiles.size());
  Section("area effects", [&] { CheckNames(projectiles, effect_sets); });
  CheckUnitModels();
}
}  // namespace

int main(int argc, char** argv) {
  const std::string game = argc > 1 ? argv[1] : "";
  // <folder>/Medieval II Total War.app/Contents/MacOS/<executable>, next to <folder>/Medieval2Data
  std::string stock = argc > 3 ? argv[3] : game.substr(0, game.rfind(".app/") == std::string::npos ? 0 : game.rfind('/', game.rfind(".app/"))) + "/Medieval2Data";
  const std::string mod = argc > 2 ? argv[2] : "";
  auto full = [](const std::string& path) {
    char* real = realpath(path.c_str(), nullptr);
    return std::string(real ? real : "");
  };
  g_stock_dir = full(stock);
  if (game.empty() || !std::ifstream(game) || !std::ifstream(g_stock_dir + "/packs/data_0.pack")) {
    std::printf("battle_data_test: skipped, no game here\n");
    return 0;
  }
  if (!mod.empty() && !std::ifstream(mod + "/export_descr_unit.txt")) {
    std::printf("battle_data_test: skipped, no mod in %s\n", mod.c_str());
    return 0;
  }
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  struct sigaction crash {};
  crash.sa_sigaction = &OnCrash;
  crash.sa_flags = SA_SIGINFO | SA_NODEFER;
  for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGTRAP, SIGABRT, SIGFPE}) sigaction(sig, &crash, nullptr);
  g_thrown = reinterpret_cast<void*>(&Thrown);
  MapGame(game.c_str());
  if (!IsKnownFeralBinary()) {
    std::printf("battle_data_test: skipped, another version of the game\n");
    return 0;
  }

  // The game reads "data/..." and "packs/..." below the current folder. Its paths may not hold spaces.
  const std::string mod_data = mod.empty() ? "" : full(mod);
  std::string dir = std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp";
  dir += "/ironcrown-battle-XXXXXX";
  if (!mkdtemp(dir.data()) || symlink((g_stock_dir + "/packs").c_str(), (dir + "/packs").c_str()) != 0 ||
      symlink((mod_data.empty() ? g_stock_dir + "/data" : mod_data).c_str(), (dir + "/data").c_str()) != 0 || chdir(dir.c_str()) != 0) {
    std::printf("battle_data_test: no temporary folder\n");
    return 1;
  }
  std::printf("Battle data of %s:\n", mod.empty() ? "the game itself" : mod.c_str());
  StartGameCode(argc, argv);
  LoadTables();
  LoadBattle();

  // Regression check: packing >64 effect textures spans multiple atlases and each atlas must get its own Texture.
  if (char* display = Get<char*>(Global(0x101dca300ULL), 0)) {
    struct AtlasSlot { int32_t atlas; float u, v; };
    for (int i = 0; i < 65; ++i) {
      AtlasSlot slot{};
      const std::string synth = "ironcrown_atlas_check_" + std::to_string(i) + ".texture";
      GameFn<void (*)(AtlasSlot*, void*, const char*)>(0x1019805d0ULL)(&slot, display, synth.c_str());
    }
    std::set<void*> atlas_textures;
    size_t atlas_count = 0;
    for (char* node = Get<char*>(display, 0x68); node != display + 0x60; node = Get<char*>(node, 8)) {
      ++atlas_count;
      void* tex = Get<void*>(node, 0x38);
      if (!tex || !atlas_textures.insert(tex).second) Fail("effect atlases >64 share a Texture object");
    }
    if (atlas_count < 2) Fail("expected at least 2 effect atlases after adding 65 textures");
  } else {
    Fail("Fx::Display singleton missing after LoadBattle");
  }

  // The list of effect files knows no comments: the game opens every line as a file, and stops (2026-12-25).
  std::ofstream("effects_with_comment.txt") << "; a comment\ndescr_event_effects.txt\n";
  g_expect_failure = true;
  const bool accepted = Section("a comment in descr_effects.txt", [] { LoadEffects("effects_with_comment.txt"); });
  g_expect_failure = false;
  if (accepted) Fail("a comment in descr_effects.txt must be noticed");

  for (const char* file : {"/effects_with_comment.txt", "/packs", "/data"}) std::remove((dir + file).c_str());
  if (chdir("/") == 0) rmdir(dir.c_str());
  std::printf("battle_data_test: %d problems\n", g_failed);
  std::fflush(stdout);
  _exit(g_failed ? 1 : 0);
}
