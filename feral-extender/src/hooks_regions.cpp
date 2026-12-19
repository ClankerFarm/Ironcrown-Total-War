#include "hooks_modules.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "qol_features.h"
#include "region_stack_relocs.h"
#include "strat_map_relocs.h"

namespace mfmtw::feral {

namespace {

constexpr uint64_t kStaticStratMapVa = 0x103857b80ULL;
constexpr size_t kStratMapAllocSize = 0x64c90u;

constexpr uint64_t kFnStratMapCtor = 0x10052be20ULL;
constexpr uint64_t kFnStratMapDtor = 0x10052c730ULL;

constexpr uint64_t kPatchStratMapBound1 = 0x10052bf96ULL;
constexpr uint64_t kPatchStratMapBound2 = 0x10052c141ULL;
constexpr uint64_t kPatchStratMapBound3 = 0x10052c7feULL;

constexpr uint64_t kStratMapSlot1 = 0x103a1fd00ULL;
constexpr uint64_t kStratMapSlot2 = 0x103a1fd08ULL;
constexpr uint64_t kStratMapSlot3 = 0x103a1fd10ULL;
constexpr uint64_t kStratMapSlot4 = 0x103a11218ULL;

constexpr uint64_t kRegionsDbConstVa = 0x101b8ba70ULL;
constexpr uint64_t kFnRegionTailCtor = 0x100661180ULL;
constexpr size_t kNewRegionsCap = 512u;
constexpr size_t kRegionEntryStride = 0x88u;

using StratMapLifecycleFn = void (*)(void* self);
StratMapLifecycleFn g_orig_strat_map_ctor = nullptr;
StratMapLifecycleFn g_orig_strat_map_dtor = nullptr;

void* g_reloc_strat_map = nullptr;
bool g_strat_map_destructed = false;
bool g_regions_hooks_installed = false;

extern "C" {
uintptr_t g_mfmtw_rbs_8c7206_resume = 0;
uintptr_t g_mfmtw_rbs_8c731d_resume = 0;
uintptr_t g_mfmtw_rbs_8c534a_resume = 0;
uintptr_t g_mfmtw_rbs_77f011_resume = 0;
uintptr_t g_mfmtw_rbs_8c72d3_copy = 0;
uintptr_t g_mfmtw_rbs_8c72d3_skip = 0;
uintptr_t g_mfmtw_rbs_8c73bd_copy = 0;
uintptr_t g_mfmtw_rbs_8c73bd_skip = 0;
uintptr_t g_mfmtw_rbs_6b4350_zero = 0;
uintptr_t g_mfmtw_rbs_6b4350_skip = 0;

// 0x1008c7080 loop 1 (0x1008c7206 -> 0x1008c72c0): guard 7-dword stack bitset at -0x4c(%rbp)
// against region_id >= 224 (which otherwise ORs into fid2 at -0x30(%rbp) -> GetFactionById(31) NULL).
__attribute__((naked)) void MfmtwRegionBitset8c7206Stub() {
  __asm__ volatile(
      "testq %%rax, %%rax\n\t"
      "jz 2f\n\t"
      "movl 0x214(%%rax), %%edx\n\t"
      "testl %%edx, %%edx\n\t"
      "jz 2f\n\t"
      "movq 0x208(%%rax), %%rax\n\t"
      "testq %%rax, %%rax\n\t"
      "jz 2f\n\t"
      "xorl %%esi, %%esi\n\t"
      "1:\n\t"
      "movq (%%rax,%%rsi,8), %%rcx\n\t"
      "cmpq $224, %%rcx\n\t"
      "jae 3f\n\t"
      "movl $1, %%r8d\n\t"
      "shll %%cl, %%r8d\n\t"
      "shrq $3, %%rcx\n\t"
      "andl $0x1c, %%ecx\n\t"
      "orl %%r8d, -0x4c(%%rbp,%%rcx)\n\t"
      "3:\n\t"
      "incq %%rsi\n\t"
      "cmpq %%rdx, %%rsi\n\t"
      "jb 1b\n\t"
      "2:\n\t"
      "jmpq *_g_mfmtw_rbs_8c7206_resume(%%rip)\n\t"
      ::: "memory");
}

// 0x1008c7080 loop 2 (0x1008c731d -> 0x1008c73a0): same 7-dword stack bitset guard + NULL check.
__attribute__((naked)) void MfmtwRegionBitset8c731dStub() {
  __asm__ volatile(
      "testq %%rax, %%rax\n\t"
      "jz 2f\n\t"
      "movl 0x214(%%rax), %%edx\n\t"
      "testl %%edx, %%edx\n\t"
      "jz 2f\n\t"
      "movq 0x208(%%rax), %%rax\n\t"
      "testq %%rax, %%rax\n\t"
      "jz 2f\n\t"
      "xorl %%esi, %%esi\n\t"
      "1:\n\t"
      "movq (%%rax,%%rsi,8), %%rcx\n\t"
      "cmpq $224, %%rcx\n\t"
      "jae 3f\n\t"
      "movl $1, %%r8d\n\t"
      "shll %%cl, %%r8d\n\t"
      "shrq $3, %%rcx\n\t"
      "andl $0x1c, %%ecx\n\t"
      "orl %%r8d, -0x4c(%%rbp,%%rcx)\n\t"
      "3:\n\t"
      "incq %%rsi\n\t"
      "cmpq %%rdx, %%rsi\n\t"
      "jb 1b\n\t"
      "2:\n\t"
      "jmpq *_g_mfmtw_rbs_8c731d_resume(%%rip)\n\t"
      ::: "memory");
}

// 0x1008c52b0 (0x1008c534a -> 0x1008c5387): guard caller-supplied RegionBitset (%rbx)
// against region_id >= (*(uint32_t*)rbx) * 32.
__attribute__((naked)) void MfmtwRegionBitset8c534aStub() {
  __asm__ volatile(
      "testq %%rax, %%rax\n\t"
      "jz 2f\n\t"
      "movl 0x214(%%rax), %%r8d\n\t"
      "testl %%r8d, %%r8d\n\t"
      "jz 2f\n\t"
      "movq 0x208(%%rax), %%rdx\n\t"
      "testq %%rdx, %%rdx\n\t"
      "jz 2f\n\t"
      "movl (%%rbx), %%r9d\n\t"
      "shlq $5, %%r9\n\t"
      "xorl %%esi, %%esi\n\t"
      "1:\n\t"
      "movq (%%rdx,%%rsi,8), %%rcx\n\t"
      "cmpq %%r9, %%rcx\n\t"
      "jae 3f\n\t"
      "movl $1, %%edi\n\t"
      "shll %%cl, %%edi\n\t"
      "shrq $3, %%rcx\n\t"
      "andl $0x1ffffffc, %%ecx\n\t"
      "orl %%edi, 0x4(%%rbx,%%rcx)\n\t"
      "3:\n\t"
      "incq %%rsi\n\t"
      "cmpq %%r8, %%rsi\n\t"
      "jb 1b\n\t"
      "2:\n\t"
      "jmpq *_g_mfmtw_rbs_8c534a_resume(%%rip)\n\t"
      ::: "memory");
}

// 0x10077ef40 (0x10077f011 -> 0x10077f02a): guard caller-supplied RegionBitset (%rbx)
// against REGION->id >= (*(uint32_t*)rbx) * 32.
__attribute__((naked)) void MfmtwRegionBitset77f011Stub() {
  __asm__ volatile(
      "testq %%rax, %%rax\n\t"
      "jz 1f\n\t"
      "movq 0x38(%%rax), %%rcx\n\t"
      "movl (%%rbx), %%edx\n\t"
      "shlq $5, %%rdx\n\t"
      "cmpq %%rdx, %%rcx\n\t"
      "jae 1f\n\t"
      "movl $1, %%eax\n\t"
      "shll %%cl, %%eax\n\t"
      "shrq $3, %%rcx\n\t"
      "andl $0x1ffffffc, %%ecx\n\t"
      "orl %%eax, 0x4(%%rbx,%%rcx)\n\t"
      "1:\n\t"
      "jmpq *_g_mfmtw_rbs_77f011_resume(%%rip)\n\t"
      ::: "memory");
}

// 0x1008c7080 memcpy 1 (0x1008c72d3): clamp corrupted DIPLOMACY_CELL+0x50 dword count <= 7.
__attribute__((naked)) void MfmtwDiplCell50_8c72d3Stub() {
  __asm__ volatile(
      "movl 0x50(%%r12,%%r13), %%edx\n\t"
      "cmpl $7, %%edx\n\t"
      "jbe 1f\n\t"
      "movl $7, 0x50(%%r12,%%r13)\n\t"
      "movl $7, %%edx\n\t"
      "1:\n\t"
      "testq %%rdx, %%rdx\n\t"
      "jz 2f\n\t"
      "leaq (%%rbx,%%r13), %%rax\n\t"
      "jmpq *_g_mfmtw_rbs_8c72d3_copy(%%rip)\n\t"
      "2:\n\t"
      "jmpq *_g_mfmtw_rbs_8c72d3_skip(%%rip)\n\t"
      ::: "memory");
}

// 0x1008c7080 memcpy 2 (0x1008c73bd): clamp corrupted DIPLOMACY_CELL+0x50 dword count <= 7.
__attribute__((naked)) void MfmtwDiplCell50_8c73bdStub() {
  __asm__ volatile(
      "movl 0x50(%%r12,%%rbx), %%edx\n\t"
      "cmpl $7, %%edx\n\t"
      "jbe 1f\n\t"
      "movl $7, 0x50(%%r12,%%rbx)\n\t"
      "movl $7, %%edx\n\t"
      "1:\n\t"
      "testq %%rdx, %%rdx\n\t"
      "jz 2f\n\t"
      "leaq (%%r15,%%rbx), %%rax\n\t"
      "jmpq *_g_mfmtw_rbs_8c73bd_copy(%%rip)\n\t"
      "2:\n\t"
      "jmpq *_g_mfmtw_rbs_8c73bd_skip(%%rip)\n\t"
      ::: "memory");
}

// 0x1006b4300 memset (0x1006b4350): clamp corrupted DIPLOMACY_CELL+0x50 dword count <= 7.
__attribute__((naked)) void MfmtwDiplCell50_6b4350Stub() {
  __asm__ volatile(
      "movl 0x50(%%rdi), %%esi\n\t"
      "cmpl $7, %%esi\n\t"
      "jbe 1f\n\t"
      "movl $7, 0x50(%%rdi)\n\t"
      "movl $7, %%esi\n\t"
      "1:\n\t"
      "testq %%rsi, %%rsi\n\t"
      "jz 2f\n\t"
      "addq $0x54, %%rdi\n\t"
      "shlq $2, %%rsi\n\t"
      "jmpq *_g_mfmtw_rbs_6b4350_zero(%%rip)\n\t"
      "2:\n\t"
      "jmpq *_g_mfmtw_rbs_6b4350_skip(%%rip)\n\t"
      ::: "memory");
}
}  // extern "C"

void HookedStratMapCtor(void* self) {
  if (g_reloc_strat_map && self == GamePtr<void>(kStaticStratMapVa)) {
    self = g_reloc_strat_map;
  }
  if (self == g_reloc_strat_map) {
    g_strat_map_destructed = false;
  }
  g_orig_strat_map_ctor(self);
}

void HookedStratMapDtor(void* self) {
  if (g_reloc_strat_map &&
      (self == GamePtr<void>(kStaticStratMapVa) || self == g_reloc_strat_map)) {
    if (g_strat_map_destructed) {
      return;
    }
    g_strat_map_destructed = true;
    g_orig_strat_map_dtor(g_reloc_strat_map);
    return;
  }
  g_orig_strat_map_dtor(self);
}

bool RelocateRegionsDb(HookStats* stats) {
  auto record = [&](bool ok) {
    if (ok) ++stats->installed;
    else ++stats->failed;
  };

  const size_t total_bytes = kNewRegionsCap * kRegionEntryStride;
  void* slab = AllocNearDataSlab(total_bytes);
  if (!slab) {
    ++stats->failed;
    return false;
  }
  std::memset(slab, 0, total_bytes);

  const void* default_consts = GamePtr<void>(kRegionsDbConstVa);
  auto tail_ctor = GameFn<void (*)(void*)>(kFnRegionTailCtor);
  auto* base = static_cast<uint8_t*>(slab);
  for (size_t i = 0; i < kNewRegionsCap; ++i) {
    uint8_t* entry = base + i * kRegionEntryStride;
    std::memcpy(entry + 0x58u, default_consts, 16u);
    tail_ctor(entry + 0x80u);
  }

  const uintptr_t new_base = reinterpret_cast<uintptr_t>(slab);
  SetLiveRegionsDbBase(new_base);

  struct RegionRefSite {
    uint64_t insn_va;
    uint8_t prefix[3];
    uint64_t expected_target;
    uint64_t offset;
    const char* label;
  };
  static constexpr RegionRefSite kSites[] = {
      {0x1008905caULL, {0x4c, 0x8d, 0x3d}, addr::kRegionDescArray, 0u, "RegionsDb_05ca"},
      {0x1008905fcULL, {0x4c, 0x8d, 0x3d}, addr::kRegionDescArray, 0u, "RegionsDb_05fc"},
      {0x100890661ULL, {0x4c, 0x8d, 0x3d}, addr::kRegionDescArray, 0u, "RegionsDb_0661"},
      {0x1008906b0ULL, {0x48, 0x8d, 0x0d}, addr::kRegionDescArray, 0u, "RegionsDb_06b0"},
      {0x1008906deULL, {0x48, 0x8d, 0x05}, addr::kRegionDescArray, 0u, "RegionsDb_06de"},
      {0x10089071eULL, {0x4c, 0x8d, 0x3d}, addr::kRegionDescArray, 0u, "RegionsDb_071e"},
      {0x100890761ULL, {0x48, 0x8d, 0x0d}, addr::kRegionDescArray, 0u, "RegionsDb_0761"},
      {0x10089097fULL, {0x48, 0x8d, 0x05}, addr::kRegionDescArray, 0u, "RegionsDb_097f"},
      {0x100890b30ULL, {0x48, 0x8d, 0x0d}, addr::kRegionDescArray, 0u, "RegionsDb_0b30"},
      {0x100890b4cULL, {0x48, 0x8d, 0x0d}, addr::kRegionDescArray, 0u, "RegionsDb_0b4c"},
      {0x100890b68ULL, {0x48, 0x8d, 0x0d}, addr::kRegionDescArray, 0u, "RegionsDb_0b68"},
      {0x100890b80ULL, {0x48, 0x8d, 0x05}, addr::kRegionDescArray, 0u, "RegionsDb_0b80"},
      {0x100890d44ULL, {0x48, 0x8d, 0x0d}, addr::kRegionDescArray, 0u, "RegionsDb_0d44"},
      {0x100890d60ULL, {0x48, 0x8d, 0x0d}, addr::kRegionDescArray, 0u, "RegionsDb_0d60"},
      {0x100890d74ULL, {0x48, 0x8d, 0x05}, addr::kRegionDescArray, 0u, "RegionsDb_0d74"},
      {0x100891166ULL, {0x4c, 0x8d, 0x05}, addr::kRegionDescArray, 0u, "RegionsDb_1166"},
      {0x100891280ULL, {0x4c, 0x8d, 0x25}, addr::kRegionDescArray, 0u, "RegionsDb_1280"},
      {0x10089126fULL, {0x4c, 0x8d, 0x2d}, addr::kRegionDescArray + 0x68ULL, 0x68u, "RegionsDb_126f"},
      {0x100891276ULL, {0x48, 0x8d, 0x1d}, addr::kRegionDescArray + 0x60ULL, 0x60u, "RegionsDb_1276"},
  };
  for (const auto& s : kSites) {
    record(PatchRipDisp32ToAddr(s.insn_va, 3, 7, s.prefix, sizeof(s.prefix),
                                s.expected_target, new_base + s.offset, s.label));
  }
  return stats->failed == 0;
}

bool RelocateStratMap(HookStats* stats) {
  auto record = [&](bool ok) {
    if (ok) ++stats->installed;
    else ++stats->failed;
  };
  if (!g_orig_strat_map_ctor) {
    ++stats->failed;
    return false;
  }

  void* buf = std::calloc(1u, kStratMapAllocSize);
  if (!buf) {
    ++stats->failed;
    return false;
  }
  g_reloc_strat_map = buf;
  g_strat_map_destructed = false;
  g_orig_strat_map_ctor(g_reloc_strat_map);

  static constexpr uint64_t kSlots[4] = {
      kStratMapSlot1, kStratMapSlot2, kStratMapSlot3, kStratMapSlot4};
  for (uint64_t slot_va : kSlots) {
    record(WriteMemory(GameAddr(slot_va), &g_reloc_strat_map, sizeof(void*), false));
  }
  return stats->failed == 0;
}

HookStats ApplyExtendedRegionsPatches() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  // 1. Patch all 326 STRAT_MAP tail field displacements/immediates (+0x3C540).
  for (size_t i = 0; i < relocs::kStratMapRelocsCount; ++i) {
    const auto& e = relocs::kStratMapRelocs[i];
    const auto* exp_bytes = reinterpret_cast<const uint8_t*>(&e.expected_u32);
    const auto* new_bytes = reinterpret_cast<const uint8_t*>(&e.new_u32);
    record(PatchBytes(e.patch_va, exp_bytes, new_bytes, 4u, "StratMapReloc"));
  }

  // 2. Raise STRAT_MAP::regions[200] -> regions[512] loop bounds in ctor & dtor.
  {
    static constexpr uint8_t kOldB1[7] = {0x49, 0x81, 0xfc, 0x40, 0x95, 0xfd, 0xff};
    static constexpr uint8_t kNewB1[7] = {0x49, 0x81, 0xfc, 0x00, 0xd0, 0xf9, 0xff};
    record(PatchBytes(kPatchStratMapBound1, kOldB1, kNewB1, sizeof(kOldB1), "StratMapBound1"));

    static constexpr uint8_t kOldB23[6] = {0x41, 0xbe, 0x58, 0x68, 0x02, 0x00};
    static constexpr uint8_t kNewB23[6] = {0x41, 0xbe, 0x98, 0x2d, 0x06, 0x00};
    record(PatchBytes(kPatchStratMapBound2, kOldB23, kNewB23, sizeof(kOldB23), "StratMapBound2"));
    record(PatchBytes(kPatchStratMapBound3, kOldB23, kNewB23, sizeof(kOldB23), "StratMapBound3"));
  }

  // 3. Raise 5 script_campaign.cpp region count checks (200 -> 512).
  {
    static constexpr uint8_t kOldSc1[7] = {0x41, 0x81, 0xfe, 0xc8, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewSc1[7] = {0x41, 0x81, 0xfe, 0x00, 0x02, 0x00, 0x00};
    record(PatchBytes(0x10010dd94ULL, kOldSc1, kNewSc1, sizeof(kOldSc1), "ScriptRegionCap1"));

    static constexpr uint8_t kOldSc2[7] = {0x49, 0x81, 0xfe, 0xc8, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewSc2[7] = {0x49, 0x81, 0xfe, 0x00, 0x02, 0x00, 0x00};
    record(PatchBytes(0x10010e0d4ULL, kOldSc2, kNewSc2, sizeof(kOldSc2), "ScriptRegionCap2"));
    record(PatchBytes(0x10010e27aULL, kOldSc2, kNewSc2, sizeof(kOldSc2), "ScriptRegionCap3"));
    record(PatchBytes(0x10010e6d4ULL, kOldSc2, kNewSc2, sizeof(kOldSc2), "ScriptRegionCap4"));
    record(PatchBytes(0x10010e87aULL, kOldSc2, kNewSc2, sizeof(kOldSc2), "ScriptRegionCap5"));
  }

  // 3b. Grow region-indexed stack scratch arrays (200 -> 512/520, 100 -> 512) in
  //     0x10054b2e0 (per-turn region pass; crashed Stormcloak 224 regions: entry 205
  //     overwrote the freed vector pointer -> malloc abort), 0x10025dee0, 0x10025e5f0
  //     and 0x1004594c0 (region-group AI). Frame size, epilogue, array displacements
  //     and the clear-loop bound are all shifted together.
  for (size_t i = 0; i < relocs::kRegionStackArrayRelocsCount; ++i) {
    const auto& e = relocs::kRegionStackArrayRelocs[i];
    const auto* exp_bytes = reinterpret_cast<const uint8_t*>(&e.expected_u32);
    const auto* new_bytes = reinterpret_cast<const uint8_t*>(&e.new_u32);
    record(PatchBytes(e.patch_va, exp_bytes, new_bytes, 4u, "RegionStackArray"));
  }

  // 3c. Bounds-check all 3 RegionBitset builders (4 sites) against bitset capacity
  //     (prevents 224-bit stack overflow in 0x1008c7080 that corrupted fid2 -> NULL slot 31).
  {
    g_mfmtw_rbs_8c7206_resume = GameAddr(0x1008c72c0ULL);
    static constexpr uint8_t kRbs8c7206[15] = {
        0x8b, 0x90, 0x14, 0x02, 0x00, 0x00, 0x48, 0x85,
        0xd2, 0x0f, 0x84, 0xab, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(0x1008c7206ULL, sizeof(kRbs8c7206), kRbs8c7206,
                                  reinterpret_cast<void*>(&MfmtwRegionBitset8c7206Stub),
                                  "RegionBitset8c7206Bounds"));

    g_mfmtw_rbs_8c731d_resume = GameAddr(0x1008c73a0ULL);
    static constexpr uint8_t kRbs8c731d[18] = {
        0x8b, 0x90, 0x14, 0x02, 0x00, 0x00, 0x48, 0x85, 0xd2,
        0x74, 0x78, 0x48, 0x8b, 0x80, 0x08, 0x02, 0x00, 0x00};
    record(InstallMidFunctionJump(0x1008c731dULL, sizeof(kRbs8c731d), kRbs8c731d,
                                  reinterpret_cast<void*>(&MfmtwRegionBitset8c731dStub),
                                  "RegionBitset8c731dBounds"));

    g_mfmtw_rbs_8c534a_resume = GameAddr(0x1008c5387ULL);
    static constexpr uint8_t kRbs8c534a[16] = {
        0x83, 0xb8, 0x14, 0x02, 0x00, 0x00, 0x00, 0x74,
        0x34, 0x48, 0x8b, 0x90, 0x08, 0x02, 0x00, 0x00};
    record(InstallMidFunctionJump(0x1008c534aULL, sizeof(kRbs8c534a), kRbs8c534a,
                                  reinterpret_cast<void*>(&MfmtwRegionBitset8c534aStub),
                                  "RegionBitset8c534aBounds"));

    g_mfmtw_rbs_77f011_resume = GameAddr(0x10077f02aULL);
    static constexpr uint8_t kRbs77f011[25] = {
        0x48, 0x8b, 0x48, 0x38, 0xb8, 0x01, 0x00, 0x00, 0x00,
        0xd3, 0xe0, 0x48, 0xc1, 0xe9, 0x03, 0x81, 0xe1, 0xfc,
        0xff, 0xff, 0x1f, 0x09, 0x44, 0x0b, 0x04};
    record(InstallMidFunctionJump(0x10077f011ULL, sizeof(kRbs77f011), kRbs77f011,
                                  reinterpret_cast<void*>(&MfmtwRegionBitset77f011Stub),
                                  "RegionBitset77f011Bounds"));

    // Clamp DIPLOMACY_CELL+0x50 (region_bitset dword count) to <= 7 before memcpy/memset.
    g_mfmtw_rbs_8c72d3_copy = GameAddr(0x1008c72e1ULL);
    g_mfmtw_rbs_8c72d3_skip = GameAddr(0x1008c72fdULL);
    static constexpr uint8_t kDiplCell50_8c72d3[14] = {
        0x43, 0x8b, 0x54, 0x2c, 0x50, 0x48, 0x85, 0xd2, 0x74, 0x20, 0x4a, 0x8d, 0x04, 0x2b};
    record(InstallMidFunctionJump(0x1008c72d3ULL, sizeof(kDiplCell50_8c72d3), kDiplCell50_8c72d3,
                                  reinterpret_cast<void*>(&MfmtwDiplCell50_8c72d3Stub),
                                  "DiplCell50_8c72d3Clamp"));

    g_mfmtw_rbs_8c73bd_copy = GameAddr(0x1008c73cbULL);
    g_mfmtw_rbs_8c73bd_skip = GameAddr(0x1008c73e3ULL);
    static constexpr uint8_t kDiplCell50_8c73bd[14] = {
        0x41, 0x8b, 0x54, 0x1c, 0x50, 0x48, 0x85, 0xd2, 0x74, 0x1c, 0x49, 0x8d, 0x04, 0x1f};
    record(InstallMidFunctionJump(0x1008c73bdULL, sizeof(kDiplCell50_8c73bd), kDiplCell50_8c73bd,
                                  reinterpret_cast<void*>(&MfmtwDiplCell50_8c73bdStub),
                                  "DiplCell50_8c73bdClamp"));

    g_mfmtw_rbs_6b4350_zero = GameAddr(0x1006b4360ULL);
    g_mfmtw_rbs_6b4350_skip = GameAddr(0x1006b4366ULL);
    static constexpr uint8_t kDiplCell50_6b4350[16] = {
        0x8b, 0x77, 0x50, 0x48, 0x85, 0xf6, 0x74, 0x0e,
        0x48, 0x83, 0xc7, 0x54, 0x48, 0xc1, 0xe6, 0x02};
    record(InstallMidFunctionJump(0x1006b4350ULL, sizeof(kDiplCell50_6b4350), kDiplCell50_6b4350,
                                  reinterpret_cast<void*>(&MfmtwDiplCell50_6b4350Stub),
                                  "DiplCell50_6b4350Clamp"));
  }

  // 4. Detour STRAT_MAP::ctor and STRAT_MAP::dtor to guard static vs relocated object.
  {
    static constexpr uint8_t kPreCtor[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x38, 0x48, 0x89, 0xfb};
    record(InstallDetour(kFnStratMapCtor, 20, kPreCtor, sizeof(kPreCtor),
                         reinterpret_cast<void*>(&HookedStratMapCtor),
                         reinterpret_cast<void**>(&g_orig_strat_map_ctor),
                         "STRAT_MAP::ctor"));

    static constexpr uint8_t kPreDtor[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48,
        0x89, 0xfb, 0xe8, 0xb1, 0x96, 0xfe, 0xff};
    static constexpr RipRelFixup kDtorFixup{11, 15};
    record(InstallDetourRelocated(kFnStratMapDtor, 15, kPreDtor, sizeof(kPreDtor),
                                  &kDtorFixup, 1,
                                  reinterpret_cast<void*>(&HookedStratMapDtor),
                                  reinterpret_cast<void**>(&g_orig_strat_map_dtor),
                                  "STRAT_MAP::dtor"));
  }

  return stats;
}

}  // namespace

HookStats InstallExtendedRegionsHooks() {
  HookStats stats{};
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.extended_compat || !cfg.extended_regions) {
    return stats;
  }
  // Defer STRAT_MAP layout patches until GameMain so __mod_init_func safely constructs
  // the stock static objects in __DATA,__bss without overflowing before relocation.
  std::fprintf(stderr,
               "[ironcrown-feral][regions] Phase 5B regions deferred to GameMain (512 regions)\n");
  return stats;
}

void OnGameMainEnterRegions() {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.extended_compat || !cfg.extended_regions || g_regions_hooks_installed) {
    return;
  }
  HookStats verify_stats{};
  {
    ScopedPatchVerifyOnly verify_guard;
    verify_stats = ApplyExtendedRegionsPatches();
  }
  if (verify_stats.failed > 0) {
    std::fprintf(stderr,
                 "[ironcrown-feral][regions] Phase 5B regions pre-check failed "
                 "(ok=%d failed=%d); 0 bytes written, aborting relocation\n",
                 verify_stats.installed, verify_stats.failed);
    return;
  }
  const HookStats patch_stats = ApplyExtendedRegionsPatches();
  if (patch_stats.failed > 0) {
    std::fprintf(stderr,
                 "[ironcrown-feral][regions] Phase 5B regions patch failed "
                 "(installed=%d failed=%d); aborting relocation\n",
                 patch_stats.installed, patch_stats.failed);
    return;
  }
  g_regions_hooks_installed = true;

  HookStats reloc_stats{};
  const bool reg_ok = RelocateRegionsDb(&reloc_stats);
  const bool map_ok = RelocateStratMap(&reloc_stats);
  std::fprintf(stderr,
               "[ironcrown-feral][regions] GameMain patches installed=%d failed=%d; "
               "relocation regions_db=%d strat_map=%d installed=%d failed=%d\n",
               patch_stats.installed, patch_stats.failed,
               reg_ok ? 1 : 0, map_ok ? 1 : 0, reloc_stats.installed, reloc_stats.failed);
}

}  // namespace mfmtw::feral
