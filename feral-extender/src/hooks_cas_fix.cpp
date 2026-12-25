#include "hooks_modules.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "hook_engine.h"

namespace mfmtw::feral {

namespace {

// Overflow-safe static storage replacing tiny [6] / [12] stack arrays in
// Feral's two .cas mesh builders (0x100b1aa60 and 0x100a9ec50).
// Every read/write masks the submesh index to [0, 4095].
constexpr uint32_t kCasSlotMask = 0x0FFFu;
alignas(16) uint32_t g_cas_b1_228[4096]{};  // replaces -0x228(%rbp) in 0x100b1aa60
alignas(16) uint32_t g_cas_b1_240[4096]{};  // replaces -0x240(%rbp) in 0x100b1aa60
alignas(16) uint32_t g_cas_a9_248[4096]{};  // replaces -0x248(%rbp) in 0x100a9ec50
alignas(16) uint32_t g_cas_a9_288[4096]{};  // replaces -0x288(%rbp) in 0x100a9ec50
alignas(16) uint32_t g_cas_a9_270[4096]{};  // replaces -0x270(%rbp) in 0x100a9ec50

enum class Reg : uint8_t {
  RAX = 0,
  RCX = 1,
  RDX = 2,
  RBX = 3,
  RSP = 4,
  RBP = 5,
  RSI = 6,
  RDI = 7,
  R8 = 8,
  R9 = 9,
  R10 = 10,
  R11 = 11,
  R12 = 12,
  R13 = 13,
  R14 = 14,
  R15 = 15,
};

void EmitLoadMaskedIndexAndBase(std::vector<uint8_t>& out, Reg idx_reg, const uint32_t* arr) {
  // Uses RDX and RSI as scratch (caller saves/restores both + rflags).
  out.push_back(0x9Cu);  // pushfq
  out.push_back(0x52u);  // push %rdx
  out.push_back(0x56u);  // push %rsi

  // movl %idx32, %edx  (REX.R if idx >= 8; zero-extends edx->rdx)
  const uint8_t idx = static_cast<uint8_t>(idx_reg);
  if (idx >= 8u) {
    out.push_back(0x44u);
  }
  out.push_back(0x89u);
  out.push_back(static_cast<uint8_t>(0xC0u | ((idx & 7u) << 3) | 2u));

  // andl $0xfff, %edx
  out.push_back(0x81u);
  out.push_back(0xE2u);
  out.push_back(static_cast<uint8_t>(kCasSlotMask & 0xFFu));
  out.push_back(static_cast<uint8_t>((kCasSlotMask >> 8) & 0xFFu));
  out.push_back(0x00u);
  out.push_back(0x00u);

  // movabsq $arr, %rsi
  out.push_back(0x48u);
  out.push_back(0xBEu);
  const uint64_t ptr = reinterpret_cast<uint64_t>(arr);
  for (int i = 0; i < 8; ++i) {
    out.push_back(static_cast<uint8_t>((ptr >> (i * 8)) & 0xFFu));
  }
}

void EmitEpilogue(std::vector<uint8_t>& out) {
  out.push_back(0x5Eu);  // pop %rsi
  out.push_back(0x5Au);  // pop %rdx
  out.push_back(0x9Du);  // popfq
  out.push_back(0xC3u);  // retq
}

bool InstallCasStoreZero(uint64_t va, size_t insn_len, const uint8_t* expected,
                         Reg idx_reg, uint32_t* arr, const char* label) {
  std::vector<uint8_t> code;
  EmitLoadMaskedIndexAndBase(code, idx_reg, arr);
  // movl $0, (%rsi, %rdx, 4): c7 04 96 00 00 00 00
  code.insert(code.end(), {0xC7u, 0x04u, 0x96u, 0x00u, 0x00u, 0x00u, 0x00u});
  EmitEpilogue(code);
  return InstallCallPatch(va, insn_len, expected, code.data(), code.size(), label);
}

bool InstallCasStoreReg32(uint64_t va, size_t insn_len, const uint8_t* expected,
                          Reg val_reg, Reg idx_reg, uint32_t* arr, const char* label) {
  std::vector<uint8_t> code;
  EmitLoadMaskedIndexAndBase(code, idx_reg, arr);
  // movl %val32, (%rsi, %rdx, 4)
  const uint8_t val = static_cast<uint8_t>(val_reg);
  if (val >= 8u) {
    code.push_back(0x44u);
  }
  code.push_back(0x89u);
  code.push_back(static_cast<uint8_t>(0x04u | ((val & 7u) << 3)));
  code.push_back(0x96u);
  EmitEpilogue(code);
  return InstallCallPatch(va, insn_len, expected, code.data(), code.size(), label);
}

bool InstallCasLoadU16(uint64_t va, size_t insn_len, const uint8_t* expected,
                       Reg idx_reg, Reg dst_reg, const uint32_t* arr, const char* label) {
  std::vector<uint8_t> code;
  EmitLoadMaskedIndexAndBase(code, idx_reg, arr);
  // movzwl (%rsi, %rdx, 4), %dst32
  const uint8_t dst = static_cast<uint8_t>(dst_reg);
  if (dst >= 8u) {
    code.push_back(0x44u);
  }
  code.push_back(0x0Fu);
  code.push_back(0xB7u);
  code.push_back(static_cast<uint8_t>(0x04u | ((dst & 7u) << 3)));
  code.push_back(0x96u);
  EmitEpilogue(code);
  return InstallCallPatch(va, insn_len, expected, code.data(), code.size(), label);
}

}  // namespace

HookStats InstallCasOverflowFixHooks() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  // Builder 0x100b1aa60 (6 stack-overflow sites)
  static constexpr uint8_t kB1_ae04[11] = {0xc7, 0x84, 0x85, 0xd8, 0xfd, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t kB1_afef[7]  = {0x89, 0x8c, 0x85, 0xc0, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kB1_b130[7]  = {0x89, 0x84, 0x8d, 0xd8, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kB1_b407[9]  = {0x46, 0x0f, 0xb7, 0x9c, 0xad, 0xc0, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kB1_bd7f[9]  = {0x44, 0x0f, 0xb7, 0x94, 0x9d, 0xd8, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kB1_c6db[8]  = {0x44, 0x89, 0xbc, 0x85, 0xd8, 0xfd, 0xff, 0xff};

  record(InstallCasStoreZero(0x100b1ae04ULL, 11, kB1_ae04, Reg::RAX, g_cas_b1_228, "CasB1_ae04_wr0"));
  record(InstallCasStoreReg32(0x100b1afefULL, 7, kB1_afef, Reg::RCX, Reg::RAX, g_cas_b1_240, "CasB1_afef_wr"));
  record(InstallCasStoreReg32(0x100b1b130ULL, 7, kB1_b130, Reg::RAX, Reg::RCX, g_cas_b1_228, "CasB1_b130_wr"));
  record(InstallCasLoadU16(0x100b1b407ULL, 9, kB1_b407, Reg::R13, Reg::R11, g_cas_b1_240, "CasB1_b407_rd"));
  record(InstallCasLoadU16(0x100b1bd7fULL, 9, kB1_bd7f, Reg::RBX, Reg::R10, g_cas_b1_228, "CasB1_bd7f_rd"));
  record(InstallCasStoreReg32(0x100b1c6dbULL, 8, kB1_c6db, Reg::R15, Reg::RAX, g_cas_b1_228, "CasB1_c6db_wr"));

  // Builder 0x100a9ec50 (10 stack-overflow sites)
  static constexpr uint8_t kA9_f0e8[11] = {0xc7, 0x84, 0x85, 0xb8, 0xfd, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t kA9_f46d[7]  = {0x89, 0x8c, 0x85, 0x78, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kA9_f67d[7]  = {0x89, 0x84, 0x8d, 0xb8, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kA9_f8ff[7]  = {0x89, 0x84, 0x8d, 0x90, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kA9_fb18[7]  = {0x89, 0x84, 0x8d, 0xb8, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kA9_fe57[9]  = {0x44, 0x0f, 0xb7, 0xa4, 0x9d, 0xb8, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kA9_0041[9]  = {0x44, 0x0f, 0xb7, 0xa4, 0x85, 0x78, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kA9_01c1[9]  = {0x44, 0x0f, 0xb7, 0xa4, 0x85, 0x90, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kA9_0366[9]  = {0x46, 0x0f, 0xb7, 0xb4, 0xbd, 0xb8, 0xfd, 0xff, 0xff};
  static constexpr uint8_t kA9_059e[9]  = {0x44, 0x0f, 0xb7, 0xb4, 0x8d, 0xb8, 0xfd, 0xff, 0xff};

  record(InstallCasStoreZero(0x100a9f0e8ULL, 11, kA9_f0e8, Reg::RAX, g_cas_a9_248, "CasA9_f0e8_wr0"));
  record(InstallCasStoreReg32(0x100a9f46dULL, 7, kA9_f46d, Reg::RCX, Reg::RAX, g_cas_a9_288, "CasA9_f46d_wr"));
  record(InstallCasStoreReg32(0x100a9f67dULL, 7, kA9_f67d, Reg::RAX, Reg::RCX, g_cas_a9_248, "CasA9_f67d_wr"));
  record(InstallCasStoreReg32(0x100a9f8ffULL, 7, kA9_f8ff, Reg::RAX, Reg::RCX, g_cas_a9_270, "CasA9_f8ff_wr"));
  record(InstallCasStoreReg32(0x100a9fb18ULL, 7, kA9_fb18, Reg::RAX, Reg::RCX, g_cas_a9_248, "CasA9_fb18_wr"));
  record(InstallCasLoadU16(0x100a9fe57ULL, 9, kA9_fe57, Reg::RBX, Reg::R12, g_cas_a9_248, "CasA9_fe57_rd"));
  record(InstallCasLoadU16(0x100aa0041ULL, 9, kA9_0041, Reg::RAX, Reg::R12, g_cas_a9_288, "CasA9_0041_rd"));
  record(InstallCasLoadU16(0x100aa01c1ULL, 9, kA9_01c1, Reg::RAX, Reg::R12, g_cas_a9_270, "CasA9_01c1_rd"));
  record(InstallCasLoadU16(0x100aa0366ULL, 9, kA9_0366, Reg::R15, Reg::R14, g_cas_a9_248, "CasA9_0366_rd"));
  record(InstallCasLoadU16(0x100aa059eULL, 9, kA9_059e, Reg::RCX, Reg::R14, g_cas_a9_248, "CasA9_059e_rd"));

  return stats;
}

// ----------------------------------------------------------------------------
// UI texture-page table: 400 -> 1024 entries.
// Allocated once at 0x1006f37f0 (operator new 0x1f408): 400 entries x 0x140, then cap@+0x1f400
// and count@+0x1f404. The adders (0x1006f2c20 for <texture> in menu/mtw2.lnt, 0x1006f36c0, ...)
// never check the cap, so a mod with many faction/culture UI pages (TESTWUP Enhanced: 398 pages
// before mtw2.lnt) writes entry #401 over cap/count and calls a garbage vtable -> SIGSEGV
// (crash 2026-12-17 01:50, rax=0x19100000190). All 16 count accesses live in 0x1006f23e1..
// 0x1006f3bd9 and are rewritten together; if any byte differs nothing is patched.
// ----------------------------------------------------------------------------
HookStats InstallUiTexturePageCapHooks() {
  HookStats stats{};
  struct Site {
    uint64_t va;
    uint8_t len;
    uint8_t expected[11];
    uint8_t replacement[11];
  };
  // New layout: 1024 entries -> cap@+0x50000, count@+0x50004, alloc 0x50008, init bound 0x5013c.
  static constexpr Site kSites[] = {
      {0x1006f37f5ULL, 4, {0x08, 0xf4, 0x01, 0x00}, {0x08, 0x00, 0x05, 0x00}},  // mov edi, alloc size
      {0x1006f3838ULL, 4, {0x3c, 0xf5, 0x01, 0x00}, {0x3c, 0x01, 0x05, 0x00}},  // cmp rcx, init bound
      {0x1006f3841ULL, 8, {0x00, 0xf4, 0x01, 0x00, 0x90, 0x01, 0x00, 0x00},
                          {0x00, 0x00, 0x05, 0x00, 0x00, 0x04, 0x00, 0x00}},   // movq $cap, +cap(%rax)
      {0x1006f23e4ULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f241aULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f250eULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f254aULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f26b8ULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f26dfULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f2cfeULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f2d88ULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f2d92ULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f36edULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f377dULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f3787ULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f3ab4ULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f3aeaULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f3ba8ULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
      {0x1006f3bdbULL, 4, {0x04, 0xf4, 0x01, 0x00}, {0x04, 0x00, 0x05, 0x00}},
  };
  for (const auto& site : kSites) {
    if (std::memcmp(reinterpret_cast<const void*>(GameAddr(site.va)), site.expected, site.len) != 0) {
      std::fprintf(stderr,
                   "[ironcrown-feral] ui texture-page cap: byte mismatch at 0x%llx; left at 400\n",
                   static_cast<unsigned long long>(site.va));
      ++stats.failed;
      return stats;
    }
  }
  for (const auto& site : kSites) {
    if (PatchBytes(site.va, site.expected, site.replacement, site.len, "UiTexturePageCap")) {
      ++stats.installed;
    } else {
      ++stats.failed;
    }
  }
  std::fprintf(stderr, "[ironcrown-feral] ui texture-page cap: 400 -> 1024 (%d/%zu sites)\n",
               stats.installed, sizeof(kSites) / sizeof(kSites[0]));
  return stats;
}


// Strat/model texture registry: 0x10084f4d0 appends every loaded texture object to a global
// 500-entry pointer table (0x103eb6448) whose count lives right after it (0x103eb73e8), with no
// bounds check. Big mods (TESTWUP strat models) register more than 500: entry #500 overwrites
// the count with a pointer's low half and the next append writes to a garbage index (SIGSEGV
// 0x10084f6e1 while a campaign loads). The table is only touched by the append and the teardown
// loop, all RIP-relative: move count+array to an 8192-entry slab.
HookStats InstallTextureRegistryCapHooks() {
  HookStats stats{};
  constexpr size_t kEntries = 8192u;
  auto* slab = static_cast<uint8_t*>(AllocNearDataSlab(8u + kEntries * 8u));
  if (!slab) {
    ++stats.failed;
    return stats;
  }
  const uintptr_t count_addr = reinterpret_cast<uintptr_t>(slab);
  const uintptr_t table_addr = count_addr + 8u;
  static constexpr uint8_t kPfxMovEaxLoad[2] = {0x8b, 0x05};
  static constexpr uint8_t kPfxMovEcxStore[2] = {0x89, 0x0d};
  static constexpr uint8_t kPfxMovEaxStore[2] = {0x89, 0x05};
  static constexpr uint8_t kPfxLeaRcx[3] = {0x48, 0x8d, 0x0d};
  static constexpr uint8_t kPfxLeaR14[3] = {0x4c, 0x8d, 0x35};
  bool ok = true;
  ok &= PatchRipDisp32ToAddr(0x10084f6cbULL, 2, 6, kPfxMovEaxLoad, 2, 0x103eb73e8ULL, count_addr, "TexReg_push_count_load");
  ok &= PatchRipDisp32ToAddr(0x10084f6d4ULL, 2, 6, kPfxMovEcxStore, 2, 0x103eb73e8ULL, count_addr, "TexReg_push_count_store");
  ok &= PatchRipDisp32ToAddr(0x10084f6daULL, 3, 7, kPfxLeaRcx, 3, 0x103eb6448ULL, table_addr, "TexReg_push_table");
  ok &= PatchRipDisp32ToAddr(0x10084f791ULL, 2, 6, kPfxMovEaxLoad, 2, 0x103eb73e8ULL, count_addr, "TexReg_free_count0");
  ok &= PatchRipDisp32ToAddr(0x10084f79bULL, 3, 7, kPfxLeaR14, 3, 0x103eb6448ULL, table_addr, "TexReg_free_table");
  ok &= PatchRipDisp32ToAddr(0x10084f7ccULL, 2, 6, kPfxMovEaxLoad, 2, 0x103eb73e8ULL, count_addr, "TexReg_free_count1");
  ok &= PatchRipDisp32ToAddr(0x10084f7d8ULL, 2, 6, kPfxMovEaxStore, 2, 0x103eb73e8ULL, count_addr, "TexReg_free_count_store");
  ok &= PatchRipDisp32ToAddr(0x10084f7e7ULL, 2, 6, kPfxMovEaxLoad, 2, 0x103eb73e8ULL, count_addr, "TexReg_free_count2");
  if (ok) {
    ++stats.installed;
    std::fprintf(stderr, "[ironcrown-feral] texture registry cap: 500 -> %zu\n", kEntries);
  } else {
    ++stats.failed;
  }
  return stats;
}

namespace {

using CreateTextureFn = void* (*)(void* out_sp, void* gfx, const std::string* name,
                                  uint32_t flags, uint32_t width, uint32_t height,
                                  uint32_t format, uint32_t mip_levels, uint32_t usage);
CreateTextureFn g_orig_create_texture = nullptr;

// Fx::Display::AddTexture (0x1019805d0) packs up to 64 effect textures per 1024x1024 atlas
// (8x8 grid of 128x128 tiles). When a mod has more than 64 effect textures, it creates another
// atlas by calling Gfx::Graphics::CreateTexture (0x1018c7b30) with the same hardcoded name
// "EffectsDisplay". TextureManager::CreateTexture (0x1018b2260) caches live textures by name,
// so atlas #1+ receives atlas #0's Texture object; DrawIntoAtlas then overwrites atlas #0's
// slots 0..N-1 with atlas #1's textures (corrupting spell/projectile sprites), and Material::==
// also collapses batches by texture name. Give each additional atlas a distinct name keyed by
// Fx::Display's current atlas count ((textures_end - textures_begin) / 16).
void* DetourCreateTexture(void* out_sp, void* gfx, const std::string* name,
                          uint32_t flags, uint32_t width, uint32_t height,
                          uint32_t format, uint32_t mip_levels, uint32_t usage) {
  if (name && *name == "EffectsDisplay") {
    uint8_t** slot = *GamePtr<uint8_t**>(0x101dca300ULL);
    uint8_t* display = slot ? *slot : nullptr;
    if (display) {
      uintptr_t vec_begin = 0;
      uintptr_t vec_end = 0;
      std::memcpy(&vec_begin, display + 0x78, sizeof(vec_begin));
      std::memcpy(&vec_end, display + 0x80, sizeof(vec_end));
      if (vec_end > vec_begin && ((vec_end - vec_begin) & 0xFu) == 0) {
        const size_t atlas_index = (vec_end - vec_begin) >> 4;
        const std::string unique_name = "EffectsDisplay_" + std::to_string(atlas_index);
        std::fprintf(stderr, "[ironcrown-feral] effect atlas #%zu -> '%s'\n",
                     atlas_index, unique_name.c_str());
        return g_orig_create_texture(out_sp, gfx, &unique_name, flags, width, height,
                                     format, mip_levels, usage);
      }
    }
  }
  return g_orig_create_texture(out_sp, gfx, name, flags, width, height,
                               format, mip_levels, usage);
}

}  // namespace

HookStats InstallEffectAtlasHooks() {
  HookStats stats{};
  static constexpr uint8_t kPrologue[15] = {
      0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x44, 0x89,
      0xc8, 0x44, 0x89, 0xc1, 0x48, 0x89, 0xfb,
  };
  if (InstallDetour(0x1018c7b30ULL, 15, kPrologue, sizeof(kPrologue),
                    reinterpret_cast<void*>(&DetourCreateTexture),
                    reinterpret_cast<void**>(&g_orig_create_texture),
                    "EffectAtlasUniqueName")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }
  return stats;
}

}  // namespace mfmtw::feral
