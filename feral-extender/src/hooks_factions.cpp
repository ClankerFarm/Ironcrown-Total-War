#include "hooks_modules.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "battle_relocs.h"
#include "campaign_header.h"
#include "campaign_relocs.h"
#include "faction_ext_codec.h"
#include "feral_addresses.h"
#include "hook_engine.h"
#include "qol_features.h"
#include "world_info_relocs.h"

namespace mfmtw::feral {

namespace {

// Static globals & pointer slots in read-only Mach-O image
constexpr uint64_t kWorldInfoGotVa = 0x101dd0008ULL;
constexpr size_t kWorldInfoAllocSize = 0x1260u;

constexpr uint64_t kStaticCampaignVa = 0x1038371b8ULL;
constexpr uint64_t kCampSlot1Va = 0x103a11210ULL;
constexpr uint64_t kCampSlot2Va = 0x103a1fd20ULL;
constexpr uint64_t kCampSlot3Va = 0x103a1fd30ULL;
// Private scratch after both diplomacy arrays. Never serialized.
constexpr size_t kCampaignAllocSize = kCampHeaderOff + sizeof(CampaignHeader);
static_assert(kCampHeaderOff + offsetof(CampaignHeader, listed) == 0x235000u);
static_assert(kCampHeaderOff + offsetof(CampaignHeader, playable) == 0x235008u);

constexpr uint64_t kStaticBattleBundleVa = 0x102033790ULL;
constexpr uint64_t kBattleBundleInitedFlagVa = 0x103a11190ULL;
constexpr uint64_t kStaticBattleVa = 0x102033798ULL;
constexpr uint64_t kBattleSlot1Va = 0x103a11198ULL;
constexpr uint64_t kBattleSlot2Va = 0x103a1fd38ULL;
constexpr uint64_t kBattleSlot3Va = 0x103a1fd48ULL;
constexpr size_t kBattleAllocSize = 0x11600u;

// Zero-shift CAMPAIGN tail offsets
constexpr size_t kCampOldArrAOff = 0x150u;
constexpr size_t kCampOldArrBOff = 0x1ccu;
constexpr size_t kCampNewArrAOff = 0x20a00u;
constexpr size_t kCampNewArrBOff = 0x20b00u;
constexpr size_t kCampNewFacByIdOff = 0x20e00u;

// Zero-shift BATTLE tail offset
constexpr size_t kBattleOldAffOff = 0x10fa0u;
constexpr size_t kBattleNewAffOff = 0x11500u;

struct alignas(16) ExtFrontendFactionIcons {
  alignas(16) uint8_t fac_icons[64 * 0x60];
  alignas(16) uint8_t fac_icons_fb[0x60];
  uint64_t fac_special_art[64];
  uint64_t fac_special_art_fb;
  uint64_t fac_map_art[64];
  uint64_t fac_map_art_fb;
};
static_assert(offsetof(ExtFrontendFactionIcons, fac_icons_fb) % 16 == 0);
static_assert(sizeof(ExtFrontendFactionIcons::fac_icons) == 64 * 0x60);

ExtFrontendFactionIcons* g_ext_frontend_icons = nullptr;

// Function addresses
constexpr uint64_t kMidFactionDbSentinel31 = 0x100737578ULL;
constexpr uint64_t kRetFactionDbSentinel31 = 0x100737587ULL;
constexpr uint64_t kFnFactionEntryCtor = 0x100739f30ULL;
constexpr uint64_t kFnFactionEntryDtor = 0x10073a200ULL;
constexpr uint64_t kFnFactionDbPushBack = 0x100738710ULL;

constexpr uint64_t kFnFactionMaskSetSingleOrAll = 0x100243530ULL;
constexpr uint64_t kFnFactionMaskInvert = 0x100243580ULL;
constexpr uint64_t kFnFactionMaskFirst = 0x1002435b0ULL;

constexpr uint64_t kFnWorldInfoCtor = 0x1005c90e0ULL;
constexpr uint64_t kFnWorldInfoReset = 0x1005c91f0ULL;
constexpr uint64_t kFnWorldInfoInitSlots = 0x1005cb620ULL;
constexpr uint64_t kFnWorldInfoSlotCtor = 0x1005c89a0ULL;
constexpr uint64_t kFnWorldInfoSlotReset = 0x1005c8a40ULL;
constexpr uint64_t kFnWorldInfoReadPlayable = 0x1005c9450ULL;
constexpr uint64_t kFnWorldInfoReadFactionCamp = 0x1005cab60ULL;
constexpr uint64_t kPatchWiCheck1 = 0x1005c9487ULL;
constexpr uint64_t kPatchWiCheck2 = 0x1005c94dbULL;

constexpr uint64_t kSelectedFactionVa = 0x101faefd8ULL;
constexpr uint64_t kGameModeVa = 0x103a25a74ULL;
constexpr uint64_t kHotseatFactionMaskVa = 0x103a25ac4ULL;
constexpr uint64_t kPatchUiFacBtnCtorCap1 = 0x100a12531ULL;
constexpr uint64_t kPatchUiFacBtnCtorCap2 = 0x100a12578ULL;
constexpr uint64_t kPatchUiFacCtrlRebuildCap = 0x100a0f41fULL;
constexpr uint64_t kFnUiFacBtnUpdate = 0x100a12590ULL;
constexpr uint64_t kFnUiFacBtnOnClick = 0x100a12600ULL;
constexpr uint64_t kFnFrontendNextFaction = 0x100317670ULL;
constexpr uint64_t kFnFrontendPrevFaction = 0x1003176f0ULL;

constexpr uint64_t kFnDiplomacyCtor = 0x1008c4e30ULL;
constexpr uint64_t kFnDiplomacyCellCtor = 0x1006b4280ULL;
constexpr uint64_t kFnDiplomacySave = 0x1008c9760ULL;
constexpr uint64_t kFnDiplomacyLoad = 0x1008c9a00ULL;
constexpr uint64_t kFnDiplomacyCellSave = 0x1006b3c20ULL;
constexpr uint64_t kFnDiplomacyCellLoad = 0x1006b3ea0ULL;
constexpr uint64_t kPatchDiplTurnBound1 = 0x1008c96deULL;
constexpr uint64_t kPatchDiplTurnBound2 = 0x1008c96faULL;
constexpr uint64_t kPatchCampFacLoopBound = 0x100bf20c3ULL;

constexpr uint64_t kFnCampaignCtor = 0x100be3ea0ULL;
constexpr uint64_t kFnCampaignDtor = 0x100be49d0ULL;
constexpr uint64_t kFnCampaignInitPlayerSlots = 0x100be4db0ULL;
constexpr uint64_t kFnCampaignUpdateFacPtrs = 0x100bf6b60ULL;
constexpr uint64_t kFnCampaignSave = 0x100bfb360ULL;
constexpr uint64_t kFnCampaignLoad = 0x100bf5060ULL;

constexpr uint64_t kFnBattleCtor = 0x10012a900ULL;
constexpr uint64_t kFnBattleBundleCtor = 0x1001d0a70ULL;
constexpr uint64_t kFnBattleDtor = 0x10012ac90ULL;
constexpr uint64_t kFnBattleReset1 = 0x10012ae30ULL;
constexpr uint64_t kFnBattleReset2 = 0x10012cff0ULL;
constexpr uint64_t kFnBattleAddAlliance = 0x10012d620ULL;
constexpr uint64_t kFnBattleAllianceInitMask = 0x10004ce40ULL;
constexpr uint64_t kFnBattleAllianceInitRest = 0x10004dab0ULL;

constexpr uint64_t kFnSetupDescInitFromMasks = 0x1006f4cc0ULL;
constexpr uint64_t kFnSetupDescFindSlot = 0x1006f49b0ULL;
constexpr uint64_t kFnSetupDescGetHumanMask = 0x1006f5e90ULL;
constexpr uint64_t kFnSetupDescGetAllMask = 0x1006f5ef0ULL;
constexpr uint64_t kFnSetupDescSetDiff = 0x1006f5b00ULL;
constexpr uint64_t kFnLocalPlayerMgrInit = 0x100687260ULL;
constexpr uint64_t kObserverModeFlagVa = 0x103a09133ULL;
constexpr uint64_t kLocalPlayerMgrPtrVa = 0x103a1fd50ULL;
constexpr uint64_t kLocalPlayerMgrPtr2Va = 0x103a1fd58ULL;
constexpr uint64_t kFnLocalPlayerGetFid = 0x100687130ULL;

// Trampolines
using VoidSelfFn = void (*)(void*);
using QuickBattleLoadFn = void* (*)(void* a, void* b, void* c);
using WiReadPlayableFn = uint8_t (*)(uint8_t*, void*, uint32_t, const uint32_t*);
using WiReadFacCampFn = uint8_t (*)(uint8_t*, void*, uint8_t*);
using CampInitSlotsFn = void (*)(uint8_t*, void*);
using CampSaveLoadFn = uint64_t (*)(uint8_t*, void*, void*, void*);
using BattleReset2Fn = void (*)(uint8_t*, void*, uint32_t, uint32_t, uint32_t, uint32_t);
using SetupDescInitFn = void (*)(uint8_t*, const uint32_t*, const uint32_t*);
using LocalPlayerMgrInitFn = void (*)(uint8_t*, const uint8_t*, uint32_t);

VoidSelfFn g_orig_world_info_reset = nullptr;
WiReadPlayableFn g_orig_wi_read_playable = nullptr;
WiReadFacCampFn g_orig_wi_read_fac_camp = nullptr;

VoidSelfFn g_orig_camp_ctor = nullptr;
VoidSelfFn g_orig_camp_dtor = nullptr;
CampInitSlotsFn g_orig_camp_init_slots = nullptr;
VoidSelfFn g_orig_camp_update_fac_ptrs = nullptr;
CampSaveLoadFn g_orig_camp_save = nullptr;
CampSaveLoadFn g_orig_camp_load = nullptr;

VoidSelfFn g_orig_battle_ctor = nullptr;
VoidSelfFn g_orig_battle_bundle_ctor = nullptr;
VoidSelfFn g_orig_battle_dtor = nullptr;
VoidSelfFn g_orig_battle_reset1 = nullptr;
BattleReset2Fn g_orig_battle_reset2 = nullptr;
QuickBattleLoadFn g_orig_quick_battle_load = nullptr;
thread_local uint64_t g_quick_battle_alliance_masks[8]{};
thread_local bool g_in_quick_battle_load = false;
VoidSelfFn g_orig_spying_info_ctor = nullptr;
SetupDescInitFn g_orig_setup_desc_init = nullptr;
LocalPlayerMgrInitFn g_orig_local_player_mgr_init = nullptr;

std::atomic<uint64_t> g_last_setup_playable64{0ULL};

void* g_reloc_world_info = nullptr;
void* g_reloc_campaign = nullptr;
void* g_reloc_battle = nullptr;
bool g_camp_destructed = false;
bool g_battle_constructed = false;
bool g_battle_destructed = false;
bool g_factions_hooks_installed = false;

std::mutex g_settlement_influence_mu;
std::unordered_map<uintptr_t, std::array<uint8_t, 64>> g_settlement_influence;

std::mutex g_spying_extra_mu;
std::unordered_map<uintptr_t, std::array<int8_t, 33>> g_spying_extra;

uint8_t* g_bss_103a85820_slab = nullptr;
uint8_t* g_bss_103a09cd8_slab = nullptr;
uint8_t* g_bss_1039ff0f4_slab = nullptr;
uint8_t* g_bss_103a0a498_slab = nullptr;

std::array<uint8_t, 64> ComputeSettlementInfluence(const uint8_t* settlement);

int8_t SpyingGetLevel(const uint8_t* self, uint32_t fac_id) {
  if (!self || fac_id >= 64u) return -1;
  if (fac_id < 31u) return static_cast<int8_t>(self[8u + fac_id]);
  std::lock_guard<std::mutex> lock(g_spying_extra_mu);
  const auto it = g_spying_extra.find(reinterpret_cast<uintptr_t>(self));
  return it != g_spying_extra.end() ? it->second[fac_id - 31u] : static_cast<int8_t>(-1);
}

void SpyingSetLevelRaw(uint8_t* self, uint32_t fac_id, int8_t val) {
  if (!self || fac_id >= 64u) return;
  if (fac_id < 31u) {
    self[8u + fac_id] = static_cast<uint8_t>(val);
    return;
  }
  std::lock_guard<std::mutex> lock(g_spying_extra_mu);
  auto [it, inserted] = g_spying_extra.emplace(reinterpret_cast<uintptr_t>(self),
                                                std::array<int8_t, 33>{});
  if (inserted) it->second.fill(-1);
  it->second[fac_id - 31u] = val;
}

struct ExtraModelStratTex {
  std::array<std::pair<int32_t, int32_t>, 64> tex;
  ExtraModelStratTex() { tex.fill({-1, -1}); }
};
std::mutex g_extra_model_tex_mu;
std::unordered_map<uintptr_t, ExtraModelStratTex> g_extra_model_tex;

extern "C" {
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_faction_sentinel = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_ui_strat_preview = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_quick_battle_mask = 0;

__attribute__((visibility("hidden"), used)) uint32_t MfmtwRecordQuickBattleAllianceBit(
    uint32_t slot, uint32_t fid) {
  if (slot < 8u && fid < 64u) {
    g_quick_battle_alliance_masks[slot] |= (1ULL << fid);
    const uint32_t low32 = static_cast<uint32_t>(g_quick_battle_alliance_masks[slot] & 0xFFFFFFFFULL);
    return low32 ? low32 : 1u;
  }
  return (fid < 32u) ? (1u << fid) : 1u;
}

__attribute__((naked)) void StubQuickBattleAllianceMask() {
  // Replaces 0x100bedd58..0x100bedd75 (29B) inside QuickBattleLoad (stack is 16-byte aligned).
  // Preserves %rax (used later at 0x100bedd93), %rdi, %rsi, %rdx.
  __asm__ volatile(
      "movl 0x4(%rdi,%r15), %ebx\n"
      "movl 0xc(%rdi,%r15), %edx\n"
      "pushq %rax\n"
      "pushq %rdi\n"
      "pushq %rsi\n"
      "pushq %rdx\n"
      "movl %edx, %edi\n"
      "movl %ebx, %esi\n"
      "callq _MfmtwRecordQuickBattleAllianceBit\n"
      "movl %eax, %r8d\n"
      "popq %rdx\n"
      "popq %rsi\n"
      "popq %rdi\n"
      "popq %rax\n"
      "orl %r8d, -0xf0(%rbp,%rdx,4)\n"
      "jmpq *_g_mfmtw_ret_quick_battle_mask(%rip)\n");
}

// Front-end campaign preview (0x1006f8510) builds a WORLD_INFO on its own stack
// (-0x980(%rbp), stock 31-slot size 0x910) and reads descr_strat into it. With the 64-slot
// relocation active, the (relocated) ctor 0x1005c90e0 and reader 0x1005c9610 write slots 32..63
// and the moved tail fields (+0x1248..+0x1258) up to ~0x8d8 bytes ABOVE rbp -> stack smash, and
// faction 32+ "listed" flags land outside the object ("Faction volkiharclan not listed in
// playable/nonplayable header section", TESTWUP Stormcloak). Build + read a full 64-slot
// WORLD_INFO on the heap instead, then shallow-move into the stack object exactly what the
// function later reads/destroys in stock layout: header + slots 0..30 ([0,0x900)) and the
// faction-entry vector (heap +0x1248 -> stack +0x900, 16 bytes). Slots 31..63 of the heap copy
// are intentionally leaked (a few small strings per preview) because only the stack object is
// destroyed by the game.
__attribute__((visibility("hidden"), used)) uint8_t MfmtwUiReadStratPreview(uint8_t* stack_wi,
                                                                             void* path) {
  constexpr size_t kStockMovePrefix = 0x900u;
  constexpr size_t kRelocVecOff = 0x1248u;
  constexpr size_t kStockVecOff = 0x900u;
  constexpr size_t kVecBytes = 0x10u;
  auto* heap = static_cast<uint8_t*>(std::calloc(1u, kWorldInfoAllocSize));
  if (!heap) {
    std::memset(stack_wi, 0, 0x910u);
    return 0u;
  }
  GameFn<void (*)(void*)>(kFnWorldInfoCtor)(heap);
  const uint8_t rc = GameFn<uint8_t (*)(void*, void*, uint32_t)>(0x1005c9610ULL)(heap, path, 1u);
  std::memcpy(stack_wi, heap, kStockMovePrefix);
  std::memcpy(stack_wi + kStockVecOff, heap + kRelocVecOff, kVecBytes);
  std::free(heap);
  return rc;
}

__attribute__((naked)) void StubUiReadStratPreview() {
  // Replaces 0x1006f887f..0x1006f889e (lea r12,-0x980(rbp); ctor; reader(r12, r15, 1)).
  // rsp is 16-byte aligned here (prologue: 6 pushes after the call + sub 0x958).
  __asm__ volatile(
      "leaq -0x980(%rbp), %rdi\n"
      "movq %r15, %rsi\n"
      "callq _MfmtwUiReadStratPreview\n"
      "leaq -0x980(%rbp), %r12\n"
      "jmpq *_g_mfmtw_ret_ui_strat_preview(%rip)\n");
}

// Strat-map terrain manager init (0x100b0e1f0) copies every faction's primary/secondary colour
// into two arrays INSIDE the 0x78a8-byte manager (+0x13c and +0x978, 31 x 0x44 each). With >31
// factions the second array runs into the manager's block-grid fields (+0x1228 width/height,
// +0x1230 block pointer) -> garbage pointer -> SIGSEGV in strat height sampling (0x10077e61d) as
// soon as any campaign of a >31-faction mod opens (TESTWUP, every faction). The arrays are read
// through code we cannot enumerate safely, so cap the init loop at 31 entries: factions 31+ get
// no colour in this terrain overlay table (cosmetic) and nothing past the arrays is written.
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_terrain_fac_colours = 0;
__attribute__((naked)) void StubTerrainFactionColourCap() {
  // Replaces 0x100b0e40d..0x100b0e41b: incq r14; movl 0xc(r15),eax; addq $0x44,r12; cmpq rax,r14
  __asm__ volatile(
      "incq %r14\n"
      "movl 0xc(%r15), %eax\n"
      "cmpl $31, %eax\n"
      "jbe 1f\n"
      "movl $31, %eax\n"
      "1:\n"
      "addq $0x44, %r12\n"
      "cmpq %rax, %r14\n"
      "jmpq *_g_mfmtw_ret_terrain_fac_colours(%rip)\n");
}

// Campaign per-faction overlay manager (ctor 0x10005c020, allocated 0x498 bytes at 0x10005dbab):
// a 31-slot table of per-faction child objects at +0x388. The ctor and 7 methods loop over the
// whole FACTION_DB, so with >31 factions children 32+ were stored over the fields after the table
// (+0x480..) and the readers then called a vfunc on slot 31's leftover constant 0x500000001
// (SIGSEGV 0x10005c607 right after a TESTWUP campaign opens). Allocate 0x698 zeroed bytes and move
// the table to +0x498 (64 slots); all 16 indexed accesses are repointed (kFacOverlaySites).
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_fac_overlay_alloc = 0;
__attribute__((visibility("hidden"), used)) void* MfmtwAllocFacOverlayMgr() {
  constexpr size_t kSize = 0x698u;
  void* p = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNew)(kSize);
  if (p) std::memset(p, 0, kSize);
  return p;
}
__attribute__((naked)) void StubFacOverlayAlloc() {
  // Replaces 0x10005dbab..0x10005dbbb: movl $0x498,edi; call operator new; mov rax,r12; mov rax,rdi
  __asm__ volatile(
      "callq _MfmtwAllocFacOverlayMgr\n"
      "movq %rax, %r12\n"
      "movq %rax, %rdi\n"
      "jmpq *_g_mfmtw_ret_fac_overlay_alloc(%rip)\n");
}

// Zeroing replacement for `call operator new` at allocation sites whose object we enlarge
// (InstallCallPatch target: rdi = size, returns the block like operator new).
// Strat model DB (0x103e8d6d0, 0x290-byte entries): per-faction texture pairs live at
// entry+0x68 + fid*8 for fid 0..31 only (default/"unknown faction" pair at entry+0x1dc). The
// descr_model_strat parser (0x10084d61c) stored factions 32+ at +0x168.. over the entry's other
// fields - including the model name pointer at +0x280 -> NULL name -> strlen SIGSEGV while the
// campaign loads (TESTWUP: volkiharclan etc. have strat textures). Skip those writes; the two
// runtime readers (0x100576a2c / 0x100576bc0) use the model's default texture for fid >= 31.
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_model_tex_write = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_model_tex_read1 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_model_tex_read2 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_model_tex_read2_none = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_model_tex_used_ok = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_model_tex_used_skip = 0;
__attribute__((visibility("hidden"), used)) uint8_t g_mfmtw_model_tex_always_used = 1u;
__attribute__((visibility("hidden"), used)) void MfmtwModelTexWriteExtra(
    const uint8_t* entry, uint32_t fid, int32_t tex0, int32_t tex1) {
  if (!entry || fid < 31u || fid >= 64u) return;
  std::lock_guard<std::mutex> lock(g_extra_model_tex_mu);
  g_extra_model_tex[reinterpret_cast<uintptr_t>(entry)].tex[fid] = {tex0, tex1};
}
__attribute__((visibility("hidden"), used)) int32_t MfmtwModelTexReadExtra(
    const uint8_t* entry, uint32_t fid) {
  if (!entry) return -1;
  if (fid < 64u) {
    std::lock_guard<std::mutex> lock(g_extra_model_tex_mu);
    const auto it = g_extra_model_tex.find(reinterpret_cast<uintptr_t>(entry));
    if (it != g_extra_model_tex.end() && it->second.tex[fid].first != -1) {
      return it->second.tex[fid].first;
    }
  }
  const int32_t def_tex = *reinterpret_cast<const int32_t*>(entry + 0x1dcu);
  if (def_tex != -1) return def_tex;
  for (uint32_t i = 0u; i < 31u; ++i) {
    const int32_t slot_tex = *reinterpret_cast<const int32_t*>(entry + 0x68u + i * 8u);
    if (slot_tex != -1) return slot_tex;
  }
  return -1;
}
__attribute__((naked)) void StubModelTexUsedCheck() {
  // Replaces 0x10084d451..0x10084d467 (bool[31] + fallback slot stack table in descr_model_strat).
  __asm__ volatile(
      "cmpl $31, %r12d\n"
      "ja 1f\n"
      "movl %r12d, %eax\n"
      "addq -0x340(%rbp), %rax\n"
      "cmpl $0x1f, %r12d\n"
      "cmoveq -0x420(%rbp), %rax\n"
      "jmpq *_g_mfmtw_ret_model_tex_used_ok(%rip)\n"
      "1:\n"
      "cmpl $64, %r12d\n"
      "jae 2f\n"
      "leaq _g_mfmtw_model_tex_always_used(%rip), %rax\n"
      "jmpq *_g_mfmtw_ret_model_tex_used_ok(%rip)\n"
      "2:\n"
      "jmpq *_g_mfmtw_ret_model_tex_used_skip(%rip)\n");
}
__attribute__((naked)) void StubModelTexWrite() {
  __asm__ volatile(
      "movl %r12d, %eax\n"
      "movq -0x338(%rbp), %rcx\n"
      "cmpl $31, %eax\n"
      "jae 1f\n"
      "movl %r13d, (%rcx,%rax,8)\n"
      "movl %r15d, 0x4(%rcx,%rax,8)\n"
      "jmp 2f\n"
      "1:\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %rbx, %rdi\n"
      "movl %r12d, %esi\n"
      "movl %r13d, %edx\n"
      "movl %r15d, %ecx\n"
      "callq _MfmtwModelTexWriteExtra\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "2:\n"
      "jmpq *_g_mfmtw_ret_model_tex_write(%rip)\n");
}
__attribute__((naked)) void StubModelTexRead1() {
  __asm__ volatile(
      "movl 0x168(%rax), %eax\n"
      "cmpl $31, %eax\n"
      "jae 1f\n"
      "movl 0x68(%rbx,%rax,8), %ebx\n"
      "jmp 2f\n"
      "1:\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %rbx, %rdi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwModelTexReadExtra\n"
      "movl %eax, %ebx\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "2:\n"
      "movq -0x88(%rbp), %rdi\n"
      "jmpq *_g_mfmtw_ret_model_tex_read1(%rip)\n");
}
__attribute__((naked)) void StubModelTexRead2() {
  __asm__ volatile(
      "movl 0x28(%r12,%r14), %eax\n"
      "cmpl $31, %eax\n"
      "jae 1f\n"
      "movl 0x68(%rbx,%rax,8), %ebx\n"
      "jmp 2f\n"
      "1:\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %rbx, %rdi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwModelTexReadExtra\n"
      "movl %eax, %ebx\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "2:\n"
      "cmpl $-1, %ebx\n"
      "je 3f\n"
      "jmpq *_g_mfmtw_ret_model_tex_read2(%rip)\n"
      "3:\n"
      "jmpq *_g_mfmtw_ret_model_tex_read2_none(%rip)\n");
}

__attribute__((visibility("hidden"), used)) void* MfmtwOperatorNewZeroed(size_t n) {
  void* p = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNew)(n);
  if (p) std::memset(p, 0, n);
  return p;
}

__attribute__((visibility("hidden"), used)) uint32_t MfmtwOnFactionDbInitEntry(
    uint8_t* entry, uint32_t idx) {
  auto entry_ctor = GameFn<void (*)(void*)>(kFnFactionEntryCtor);
  auto entry_dtor = GameFn<void (*)(void*)>(kFnFactionEntryDtor);
  auto push_back = GameFn<void (*)(void*, void*)>(kFnFactionDbPushBack);
  auto assign_cstr = GameFn<void (*)(void*, const char*)>(addr::kFnHashedStrAssignCstr);

  if (idx == 31u) {
    entry_ctor(entry);
    *reinterpret_cast<uint32_t*>(entry) = 31u;
    assign_cstr(entry + 8u, "__ironcrown_invalid_31__");
    const uint32_t ccount = *GamePtr<uint32_t>(addr::kCultureDb + 0x0cu);
    *reinterpret_cast<void**>(entry + 0x80u) =
        (ccount > 0u) ? *GamePtr<void*>(addr::kCultureDb) : nullptr;
    // Campaign load (0x100739310) loads every record's symbol textures from the hashed strings at
    // +0x98 and +0xb0 (descr_sm_factions symbol / rebel_symbol). The sentinel had NULL there ->
    // strlen(NULL) SIGSEGV in the texture loader as soon as a >31-faction campaign loads.
    // Give it faction 0's paths (record 31 is never shown or played).
    if (const auto* facs = *GamePtr<const uint8_t* const>(addr::kFactionDb)) {
      for (size_t off : {size_t{0x98u}, size_t{0xb0u}}) {
        const char* src = *reinterpret_cast<const char* const*>(facs + off);
        if (src && *reinterpret_cast<const char* const*>(entry + off) == nullptr) {
          assign_cstr(entry + off, src);
        }
      }
    }
    push_back(GamePtr<void>(addr::kFactionDb), entry);
    entry_dtor(entry);
    idx = 32u;
  }

  entry_ctor(entry);
  *reinterpret_cast<uint32_t*>(entry) = idx;
  return idx;
}

__attribute__((naked)) void StubFactionDbSentinel31() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbx\n"
      "movq %r15, %rdi\n"
      "movl %r14d, %esi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwOnFactionDbInitEntry\n"
      "movq %rbx, %rsp\n"
      "movl %eax, %r14d\n"
      "popq %rbx\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "jmpq *_g_mfmtw_ret_faction_sentinel(%rip)\n");
}

__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_settl_inf_read = 0;
__attribute__((visibility("hidden"), used)) uint32_t MfmtwGetSettlementInfluence(
    const uint8_t* settlement, uint32_t fac_id) {
  if (!settlement || fac_id >= 64u) return 0u;
  if (fac_id < 31u) return settlement[0x27cu + fac_id];
  {
    std::lock_guard<std::mutex> lock(g_settlement_influence_mu);
    const auto it = g_settlement_influence.find(reinterpret_cast<uintptr_t>(settlement));
    if (it != g_settlement_influence.end()) return it->second[fac_id];
  }
  // Not in the save: after a load the values are missing until the settlement's next update. They
  // follow from the buildings alone, so work them out now. The caller keeps only two xmm registers.
  alignas(16) uint8_t fpu[512];
  __asm__ volatile("fxsave64 %0" : "=m"(fpu));
  const std::array<uint8_t, 64> scores = ComputeSettlementInfluence(settlement);
  __asm__ volatile("fxrstor64 %0" : : "m"(fpu));
  std::lock_guard<std::mutex> lock(g_settlement_influence_mu);
  g_settlement_influence.emplace(reinterpret_cast<uintptr_t>(settlement), scores);
  return scores[fac_id];
}

__attribute__((naked)) void StubSettlementInfluenceRead() {
  // Replaces 0x1006a28a9..0x1006a28be (movq 0x270(%rbx),rax; movl 0x168(%rax),eax; movzbl 0x27c(%rbx,%rax),eax).
  __asm__ volatile(
      "movq 0x270(%rbx), %rax\n"
      "movl 0x168(%rax), %eax\n"
      "cmpl $31, %eax\n"
      "jae 1f\n"
      "movzbl 0x27c(%rbx,%rax), %eax\n"
      "jmpq *_g_mfmtw_ret_settl_inf_read(%rip)\n"
      "1:\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "subq $32, %rsp\n"
      "movups %xmm0, (%rsp)\n"
      "movups %xmm1, 16(%rsp)\n"
      "movq %rbx, %rdi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwGetSettlementInfluence\n"
      "movups (%rsp), %xmm0\n"
      "movups 16(%rsp), %xmm1\n"
      "addq $32, %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "jmpq *_g_mfmtw_ret_settl_inf_read(%rip)\n");
}

__attribute__((visibility("hidden"), used)) uint32_t MfmtwSpyingGetU8(const uint8_t* self,
                                                                      uint32_t fac_id) {
  return static_cast<uint8_t>(SpyingGetLevel(self, fac_id));
}

__attribute__((visibility("hidden"), used)) void MfmtwSpyingReset(uint8_t* self, uint32_t fac_id) {
  SpyingSetLevelRaw(self, fac_id, -1);
}

__attribute__((naked)) void StubSpyingReset() {
  // Entered via zero-clobber jump stub at ResetSpyLevel sites (movb $-1, 0x8(%rbx,%rax)).
  __asm__ volatile(
      "cmpl $31, %eax\n"
      "jae 1f\n"
      "movb $-1, 0x8(%rbx,%rax)\n"
      "retq\n"
      "1:\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "subq $8, %rsp\n"
      "movq %rbx, %rdi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwSpyingReset\n"
      "addq $8, %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "retq\n");
}

__attribute__((naked)) void StubSpyingQueryU8() {
  // Entered via zero-clobber jump stub at QuerySpyInfo sites (movzbl 0x8(%r14,%rax), %eax).
  __asm__ volatile(
      "cmpl $31, %eax\n"
      "jae 1f\n"
      "movzbl 0x8(%r14,%rax), %eax\n"
      "retq\n"
      "1:\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movq %r14, %rdi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwSpyingGetU8\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "retq\n");
}

__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_clear_ai_diff = 0;
__attribute__((visibility("hidden"), used)) void MfmtwClearAiDifficultyFlags(void* camp) {
  if (!camp || !g_bss_1039ff0f4_slab) return;
  auto is_alive = GameFn<uint8_t (*)(void*, uint32_t)>(0x100bfadc0ULL);
  for (uint32_t fid = 0; fid < 64u; ++fid) {
    if (is_alive(camp, fid)) {
      std::memset(g_bss_1039ff0f4_slab + fid * 6u, 0, 6u);
    }
  }
}

__attribute__((naked)) void StubClearAiDifficultyFlags() {
  // Replaces 0x1000b6596..0x1000b65a4 and skips unrolled 0..30 clear, jumping to 0x1000b69ef.
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %rbx, %rdi\n"
      "callq _MfmtwClearAiDifficultyFlags\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "jmpq *_g_mfmtw_ret_clear_ai_diff(%rip)\n");
}

__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_clear_pair_row = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_clear_all_ai_stats = 0;

__attribute__((visibility("hidden"), used)) void MfmtwClearPairStatsRow(uint64_t row_times_64) {
  if (!g_bss_103a0a498_slab) return;
  if (row_times_64 + 64u <= 64u * 64u) {
    std::memset(g_bss_103a0a498_slab + row_times_64 * 12u, 0, 64u * 12u);
  }
}

__attribute__((naked)) void StubClearPairStatsRow() {
  // Replaces 0x10017547e..0x100175490 and skips 31-entry row zeroing, jumping to 0x10017570f.
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %r12, %rdi\n"
      "callq _MfmtwClearPairStatsRow\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "jmpq *_g_mfmtw_ret_clear_pair_row(%rip)\n");
}

__attribute__((visibility("hidden"), used)) void MfmtwClearAllAiGlobalStats() {
  if (g_bss_103a09cd8_slab) {
    std::memset(g_bss_103a09cd8_slab, 0, 64u * 0x40u);
    const uint32_t kInvalidFid = 0x1fu;
    for (size_t i = 0; i < 64u; ++i) {
      std::memcpy(g_bss_103a09cd8_slab + i * 0x40u + 0x3cu, &kInvalidFid, 4u);
    }
  }
  if (g_bss_103a0a498_slab) {
    std::memset(g_bss_103a0a498_slab, 0, 64u * 64u * 12u);
  }
}

__attribute__((naked)) void StubClearAllAiGlobalStats() {
  // Replaces 0x10017c4ce..0x10017c4de and skips 0x2d00 clear loop, jumping to 0x10017c597.
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwClearAllAiGlobalStats\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "jmpq *_g_mfmtw_ret_clear_all_ai_stats(%rip)\n");
}

__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hs_bf8d09 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hs_bfa844 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hs_a07d56 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hs_48c2c6 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hs_9f2118 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_al_4f09d6 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_al_50ea8e = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_al_50ed03 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_al_71cd6f = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_al_71da23 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_al_a8d011 = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_pmgr2_ptr_va = 0;

__attribute__((visibility("hidden"), used)) uint32_t MfmtwTestHotseatMask64(uint32_t fid) {
  if (fid >= 64u || fid == 31u) return 0u;
  const uint64_t hs64 = GetFactionMask64(GamePtr<uint32_t>(kHotseatFactionMaskVa));
  return ((hs64 >> fid) & 1ULL) != 0ULL ? 1u : 0u;
}

__attribute__((visibility("hidden"), used)) void MfmtwRefreshHotseatMask64(uint32_t selected_fid) {
  const auto* wi = *GamePtr<const uint8_t* const>(kWorldInfoGotVa);
  const uint64_t wi_p64 =
      wi ? GetFactionMask64(reinterpret_cast<const uint32_t*>(wi + 0x38u)) : 0ULL;
  auto* hs_ptr = GamePtr<uint32_t>(kHotseatFactionMaskVa);
  const uint64_t hs64 = GetFactionMask64(hs_ptr);
  uint64_t m64 = wi_p64 & hs64;
  if (m64 == 0ULL && selected_fid < 64u && selected_fid != 31u) {
    m64 = (1ULL << selected_fid);
  }
  *hs_ptr = static_cast<uint32_t>(m64);
  SetFactionMask64(hs_ptr, m64);
}

__attribute__((visibility("hidden"), used)) uint32_t MfmtwHotseatFirstFaction() {
  const uint32_t* hs_ptr = GamePtr<uint32_t>(kHotseatFactionMaskVa);
  const uint64_t m64 = GetFactionMask64(hs_ptr);
  if (m64 == 0ULL) return 0x1fu;
  const uint32_t n = std::min<uint32_t>(FactionCountLive(), 64u);
  for (uint32_t i = 0; i < n; ++i) {
    if (i == 31u) continue;
    if ((m64 >> i) & 1ULL) return i;
  }
  return 0x1fu;
}

__attribute__((visibility("hidden"), used)) uint32_t MfmtwIsLocalPlayerInAlliance(
    const uint8_t* alliance) {
  if (!alliance) return 0u;
  void* pmgr = *GamePtr<void*>(kLocalPlayerMgrPtrVa);
  if (!pmgr) return 0u;
  const uint32_t fid = GameFn<uint32_t (*)(void*)>(kFnLocalPlayerGetFid)(pmgr);
  if (fid >= 64u || fid == 31u) return 0u;
  const uint64_t m64 = GetFactionMask64(reinterpret_cast<const uint32_t*>(alliance + 4u));
  return ((m64 >> fid) & 1ULL) != 0ULL ? 1u : 0u;
}

__attribute__((naked)) void StubTestHotseatR13_bf8d09() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movl %r13d, %edi\n"
      "callq _MfmtwTestHotseatMask64\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "testl %eax, %eax\n"
      "jmpq *_g_mfmtw_ret_hs_bf8d09(%rip)\n");
}

__attribute__((naked)) void StubTestHotseatR14_bfa844() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movl %r14d, %edi\n"
      "callq _MfmtwTestHotseatMask64\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "testl %eax, %eax\n"
      "jmpq *_g_mfmtw_ret_hs_bfa844(%rip)\n");
}

__attribute__((naked)) void StubRefreshHotseat_a07d56() {
  __asm__ volatile(
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movl %r14d, %edi\n"
      "callq _MfmtwRefreshHotseatMask64\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "jmpq *_g_mfmtw_ret_hs_a07d56(%rip)\n");
}

__attribute__((naked)) void StubHotseatFirst_48c2c6() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwHotseatFirstFaction\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "jmpq *_g_mfmtw_ret_hs_48c2c6(%rip)\n");
}

__attribute__((naked)) void StubHotseatFirst_9f2118() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwHotseatFirstFaction\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "jmpq *_g_mfmtw_ret_hs_9f2118(%rip)\n");
}

__attribute__((naked)) void StubAllianceLocal_4f09d6() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %r14, %rdi\n"
      "callq _MfmtwIsLocalPlayerInAlliance\n"
      "movq _g_mfmtw_pmgr2_ptr_va(%rip), %r14\n"
      "movq (%r14), %r14\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "testl %eax, %eax\n"
      "jmpq *_g_mfmtw_ret_al_4f09d6(%rip)\n");
}

__attribute__((naked)) void StubAllianceLocal_50ea8e() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %rax, %rdi\n"
      "callq _MfmtwIsLocalPlayerInAlliance\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "testl %eax, %eax\n"
      "jmpq *_g_mfmtw_ret_al_50ea8e(%rip)\n");
}

__attribute__((naked)) void StubAllianceLocal_50ed03() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %rax, %rdi\n"
      "callq _MfmtwIsLocalPlayerInAlliance\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "testl %eax, %eax\n"
      "jmpq *_g_mfmtw_ret_al_50ed03(%rip)\n");
}

__attribute__((naked)) void StubAllianceLocal_71cd6f() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %rax, %rdi\n"
      "callq _MfmtwIsLocalPlayerInAlliance\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "testl %eax, %eax\n"
      "jmpq *_g_mfmtw_ret_al_71cd6f(%rip)\n");
}

__attribute__((naked)) void StubAllianceLocal_71da23() {
  __asm__ volatile(
      "movq -0x30(%rbp), %rdi\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwIsLocalPlayerInAlliance\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "testl %eax, %eax\n"
      "jmpq *_g_mfmtw_ret_al_71da23(%rip)\n");
}

__attribute__((naked)) void StubAllianceLocal_a8d011() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "andq $-16, %rsp\n"
      "movq %rsi, %rdi\n"
      "callq _MfmtwIsLocalPlayerInAlliance\n"
      "movq _g_mfmtw_pmgr2_ptr_va(%rip), %rbx\n"
      "movq (%rbx), %rbx\n"
      "movq %rbp, %rsp\n"
      "popq %rbp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "testl %eax, %eax\n"
      "jmpq *_g_mfmtw_ret_al_a8d011(%rip)\n");
}
}  // extern "C"

// ----------------------------------------------------------------------------
// 64-bit FACTION_MASK replacements
// ----------------------------------------------------------------------------

void HookedFactionMaskSetSingleOrAll(uint32_t* mask, uint32_t fid) {
  if (!mask) return;
  const uint32_t count = FactionCountLive();
  uint64_t m64 = 0ULL;
  if (fid == count) {
    m64 = AllFactionsMask64Live();
  } else if (fid < 64u) {
    m64 = (1ULL << fid);
  }
  *mask = static_cast<uint32_t>(m64);
  SetFactionMask64(mask, m64);
}

uint32_t* HookedFactionMaskInvert(uint32_t* mask) {
  if (!mask) return mask;
  const uint64_t cur = GetFactionMask64(mask);
  const uint64_t inv = AllFactionsMask64Live() & ~cur;
  *mask = static_cast<uint32_t>(inv);
  SetFactionMask64(mask, inv);
  return mask;
}

uint32_t HookedFactionMaskFirst(const uint32_t* mask) {
  if (!mask) return 0x1fu;
  const uint32_t low = *mask;
  const uint32_t n = std::min<uint32_t>(FactionCountLive(), 64u);
  const uint32_t low_limit = std::min<uint32_t>(n, 31u);
  for (uint32_t i = 0; i < low_limit; ++i) {
    if ((low >> i) & 1u) return i;
  }
  if ((low & 0x80000000u) != 0u) return 0x1fu;
  if (low == 0u) {
    const uint64_t m64 = GetFactionMask64(mask);
    for (uint32_t i = 32u; i < n; ++i) {
      if ((m64 >> i) & 1ULL) return i;
    }
  }
  return 0x1fu;
}

// ----------------------------------------------------------------------------
// CAMPAIGN_SETUP_DESC (31-slot adapter for 64 factions) & LocalPlayerMgr
// ----------------------------------------------------------------------------

void HookedSetupDescInitFromMasks(uint8_t* desc, const uint32_t* playable_ptr,
                                  const uint32_t* human_ptr) {
  if (!desc || !g_orig_setup_desc_init) return;

  uint64_t playable64 = playable_ptr ? GetFactionMask64(playable_ptr) : 0ULL;
  uint64_t human64 = human_ptr ? GetFactionMask64(human_ptr) : 0ULL;

  if (playable64 != 0ULL && human_ptr && !HasTrackedFactionMask64(human_ptr) &&
      *GamePtr<uint32_t>(kGameModeVa) == 2u && *GamePtr<uint8_t>(kObserverModeFlagVa) == 0u) {
    const uint64_t hs64 = GetFactionMask64(GamePtr<uint32_t>(kHotseatFactionMaskVa));
    if (hs64 != 0ULL && *human_ptr == static_cast<uint32_t>(hs64)) {
      human64 = hs64;
    }
  }

  if (playable64 != 0ULL) {
    const auto* wi = *GamePtr<const uint8_t* const>(kWorldInfoGotVa);
    if (wi != nullptr) {
      const uint64_t wi_p64 = GetFactionMask64(reinterpret_cast<const uint32_t*>(wi + 0x38u));
      if ((playable64 & 0x7FFFFFFFULL) == (wi_p64 & 0x7FFFFFFFULL)) {
        playable64 |= (wi_p64 & ~0xFFFFFFFFULL);
      }
    }
    if (*GamePtr<uint32_t>(kGameModeVa) == 1u &&
        human64 == (playable64 & 0xFFFFFFFFULL) && playable64 != 0ULL) {
      human64 = playable64;
    }
    playable64 |= human64;
  }

  playable64 &= ~(1ULL << 31);
  human64 &= ~(1ULL << 31);

  std::array<uint32_t, 31> slot_fid{};
  slot_fid.fill(0x1fu);
  std::array<bool, 31> slot_human{};

  for (uint32_t i = 0; i < 31u; ++i) {
    if ((playable64 >> i) & 1ULL) {
      slot_fid[i] = i;
      slot_human[i] = ((human64 >> i) & 1ULL) != 0ULL;
    }
  }

  auto place_ext = [&](uint32_t fid, bool is_human) {
    int chosen = -1;
    for (int s = 0; s < 31; ++s) {
      if (slot_fid[static_cast<size_t>(s)] == 0x1fu) {
        chosen = s;
        break;
      }
    }
    if (chosen < 0 && is_human) {
      for (int s = 30; s >= 0; --s) {
        if (!slot_human[static_cast<size_t>(s)]) {
          chosen = s;
          break;
        }
      }
    }
    if (chosen >= 0) {
      slot_fid[static_cast<size_t>(chosen)] = fid;
      slot_human[static_cast<size_t>(chosen)] = is_human;
    }
  };

  for (uint32_t fid = 32u; fid < 64u; ++fid) {
    if ((human64 >> fid) & 1ULL) {
      place_ext(fid, true);
    }
  }
  for (uint32_t fid = 32u; fid < 64u; ++fid) {
    if (((playable64 & ~human64) >> fid) & 1ULL) {
      place_ext(fid, false);
    }
  }

  uint32_t synth_p32 = 0u;
  uint32_t synth_h32 = 0u;
  for (uint32_t s = 0; s < 31u; ++s) {
    if (slot_fid[s] != 0x1fu) {
      synth_p32 |= (1u << s);
      if (slot_human[s]) synth_h32 |= (1u << s);
    }
  }

  g_orig_setup_desc_init(desc, &synth_p32, &synth_h32);

  for (uint32_t s = 0; s < 31u; ++s) {
    if (slot_fid[s] != 0x1fu) {
      *reinterpret_cast<uint32_t*>(desc + static_cast<size_t>(s) * 0x248u + 4u) = slot_fid[s];
    }
  }

  if (playable64 != 0ULL) {
    g_last_setup_playable64.store(playable64, std::memory_order_relaxed);
  }
  if (playable_ptr) ClearStackFactionMask64(playable_ptr);
  if (human_ptr) ClearStackFactionMask64(human_ptr);

  if (human64 != 0ULL) {
    mfmtw::qol::DiagLog("factions", "SetupDesc::InitFromMasks playable=%016llx human=%016llx",
                        playable64, human64);
  }
}

uint32_t* HookedSetupDescGetHumanMask(uint32_t* out_mask, const uint8_t* desc) {
  if (!out_mask) return nullptr;
  uint64_t mask64 = 0ULL;
  if (desc) {
    for (size_t s = 0; s < 31u; ++s) {
      const uint8_t* slot = desc + s * 0x248u;
      if (slot[0] == 0u || slot[1] == 0u) continue;
      const uint32_t fid = *reinterpret_cast<const uint32_t*>(slot + 4u);
      if (fid < 64u && fid != 31u) {
        mask64 |= (1ULL << fid);
      }
    }
  }
  *out_mask = static_cast<uint32_t>(mask64);
  SetFactionMask64(out_mask, mask64);
  return out_mask;
}

uint32_t* HookedSetupDescGetAllMask(uint32_t* out_mask, const uint8_t* desc) {
  if (!out_mask) return nullptr;
  uint64_t mask64 = 0ULL;
  if (desc) {
    for (size_t s = 0; s < 31u; ++s) {
      const uint8_t* slot = desc + s * 0x248u;
      if (slot[0] == 0u) continue;
      const uint32_t fid = *reinterpret_cast<const uint32_t*>(slot + 4u);
      if (fid < 64u && fid != 31u) {
        mask64 |= (1ULL << fid);
      }
    }
  }
  if ((mask64 & ~0xFFFFFFFFULL) != 0ULL) {
    mask64 |= (g_last_setup_playable64.load(std::memory_order_relaxed) & 0x7FFFFFFFULL);
  }
  *out_mask = static_cast<uint32_t>(mask64);
  SetFactionMask64(out_mask, mask64);
  return out_mask;
}

void HookedSetupDescSetDiff(uint8_t* desc, uint32_t slot, uint32_t camp_diff,
                            uint32_t battle_diff) {
  if (!desc) return;
  if (slot >= 31u) {
    slot = GameFn<uint32_t (*)(const uint8_t*, uint32_t)>(kFnSetupDescFindSlot)(desc, slot);
  }
  if (slot >= 31u) return;
  uint8_t* s = desc + static_cast<size_t>(slot) * 0x248u;
  s[0] = 1u;
  *reinterpret_cast<uint32_t*>(s + 0x10u) = camp_diff;
  *reinterpret_cast<uint32_t*>(s + 0x14u) = battle_diff;
}

void HookedLocalPlayerMgrInit(uint8_t* mgr, const uint8_t* desc, uint32_t player_slot) {
  if (!mgr || !g_orig_local_player_mgr_init) return;
  if (desc != nullptr && player_slot >= 31u) {
    for (uint32_t s = 0; s < 31u; ++s) {
      const uint8_t* slot = desc + static_cast<size_t>(s) * 0x248u;
      if (slot[0] != 0u && slot[1] != 0u) {
        player_slot = s;
        break;
      }
    }
  }
  if (player_slot < 31u) {
    g_orig_local_player_mgr_init(mgr, desc, player_slot);
  } else {
    g_orig_local_player_mgr_init(mgr, desc, 0u);
    *reinterpret_cast<uint32_t*>(mgr + 0u) = 0x1fu;
    *reinterpret_cast<uint32_t*>(mgr + 4u) = 0x1fu;
  }
  mfmtw::qol::DiagLog("factions", "LocalPlayerMgr::Init slot=%u fid=%u",
                      *reinterpret_cast<const uint32_t*>(mgr + 4u),
                      *reinterpret_cast<const uint32_t*>(mgr + 0u));
}

// ----------------------------------------------------------------------------
// Frontend campaign faction picker (64 factions)
// ----------------------------------------------------------------------------

void HookedUiSelectFactionButtonUpdate(uint8_t* self) {
  if (!self) return;
  const uint32_t fid = *reinterpret_cast<const uint32_t*>(self + 0x34u);
  if (fid == 31u || fid >= 64u) {
    if (void** vt = *reinterpret_cast<void***>(self)) {
      reinterpret_cast<void (*)(void*)>(vt[0x30u / 8u])(self);
    }
    self[0x28u] |= 1u;
    return;
  }
  if (*GamePtr<uint32_t>(kGameModeVa) == 2u) {
    const uint64_t m64 = GetFactionMask64(GamePtr<uint32_t>(kHotseatFactionMaskVa));
    self[0x2au] = ((m64 >> fid) & 1ULL) != 0ULL ? 1u : 0u;
  } else {
    self[0x2au] = (*GamePtr<uint32_t>(kSelectedFactionVa) == fid) ? 1u : 0u;
  }
}

void HookedUiSelectFactionButtonOnClick(uint8_t* self) {
  if (!self) return;
  const uint32_t fid = *reinterpret_cast<const uint32_t*>(self + 0x34u);
  if (fid == 31u || fid >= 64u) return;
  auto* sel_ptr = GamePtr<uint32_t>(kSelectedFactionVa);
  if (*GamePtr<uint32_t>(kGameModeVa) == 2u) {
    auto* mask_ptr = GamePtr<uint32_t>(kHotseatFactionMaskVa);
    uint64_t m64 = GetFactionMask64(mask_ptr);
    const uint64_t bit = 1ULL << fid;
    if ((m64 & bit) != 0ULL && __builtin_popcountll(m64) >= 2) {
      m64 &= ~bit;
      *mask_ptr = static_cast<uint32_t>(m64);
      SetFactionMask64(mask_ptr, m64);
      if (*sel_ptr == fid) {
        *sel_ptr = HookedFactionMaskFirst(mask_ptr);
      }
    } else {
      m64 |= bit;
      *mask_ptr = static_cast<uint32_t>(m64);
      SetFactionMask64(mask_ptr, m64);
      *sel_ptr = fid;
    }
  } else {
    *sel_ptr = fid;
  }
}

void StepFrontendSelectedFaction(int32_t delta) {
  const auto* wi = *GamePtr<const uint8_t* const>(kWorldInfoGotVa);
  if (!wi) return;
  auto* sel_ptr = GamePtr<uint32_t>(kSelectedFactionVa);
  uint32_t cur = *sel_ptr;
  if (cur >= 64u) cur = 0u;
  for (uint32_t step = 1u; step <= 64u; ++step) {
    const uint32_t cand = static_cast<uint32_t>(
        (static_cast<int32_t>(cur) + delta * static_cast<int32_t>(step) + 6400) % 64);
    if (cand == 31u) continue;
    if (wi[0x48u + static_cast<size_t>(cand) * 0x48u + 1u] != 0u) {
      *sel_ptr = cand;
      return;
    }
  }
}

void HookedFrontendNextFaction() { StepFrontendSelectedFaction(+1); }
void HookedFrontendPrevFaction() { StepFrontendSelectedFaction(-1); }

// ----------------------------------------------------------------------------
// WORLD_INFO (64 slots)
// ----------------------------------------------------------------------------

void HookedWorldInfoInitSlots(void* slots_base) {
  auto slot_ctor = GameFn<void (*)(void*)>(kFnWorldInfoSlotCtor);
  auto* base = static_cast<uint8_t*>(slots_base);
  for (size_t i = 0; i < 64u; ++i) {
    slot_ctor(base + i * 0x48u);
  }
}

void HookedWorldInfoReset(void* self) {
  g_orig_world_info_reset(self);
  auto slot_reset = GameFn<void (*)(void*)>(kFnWorldInfoSlotReset);
  auto* base = static_cast<uint8_t*>(self);
  for (size_t i = 31u; i < 64u; ++i) {
    slot_reset(base + 0x48u + i * 0x48u);
  }
  SetFactionMask64(reinterpret_cast<const uint32_t*>(base + 0x38u), 0ULL);
}

uint8_t HookedWorldInfoReadPlayable(uint8_t* self, void* lexer, uint32_t mode,
                                    const uint32_t* unlock_mask) {
  // Stock 0x1005c9450 reads ONE header section: mode 0 = playable (slot = listed|playable),
  // mode 2 = nonplayable (listed), mode 1 = unlockable (listed; playable iff Feral's
  // "all unlocked" check passes or the 32-bit unlock mask has the bit). For fid >= 32 the
  // stock unlock test (`testl eax,(mask)` with eax = 1<<fid) is always 0, so fix up ONLY the
  // slots this unlockable section newly listed and left non-playable. (The previous version
  // rewrote every listed slot >= 32 here, which un-made factions from the earlier `playable`
  // section - whiterunhold/volkiharclan vanished from the TESTWUP faction picker.)
  std::array<uint8_t, 64> listed_before{};
  for (size_t i = 32u; i < 64u; ++i) listed_before[i] = self[0x48u + i * 0x48u];
  const uint8_t ok = g_orig_wi_read_playable(self, lexer, mode, unlock_mask);
  if (ok != 0u && mode == 1u && unlock_mask != nullptr) {
    const uint64_t unlock64 = GetFactionMask64(unlock_mask);
    for (size_t i = 32u; i < 64u; ++i) {
      uint8_t* slot = self + 0x48u + i * 0x48u;
      if (listed_before[i] == 0u && slot[0] != 0u && slot[1] == 0u &&
          ((unlock64 >> i) & 1ULL) != 0ULL) {
        slot[1] = 1u;
      }
    }
  }
  uint64_t m64 = 0ULL;
  for (size_t i = 0; i < 64u; ++i) {
    if (i == 31u) continue;
    if (self[0x48u + i * 0x48u + 1u] != 0u) {
      m64 |= (1ULL << i);
    }
  }
  *reinterpret_cast<uint32_t*>(self + 0x38u) = static_cast<uint32_t>(m64);
  SetFactionMask64(reinterpret_cast<const uint32_t*>(self + 0x38u), m64);
  return ok;
}

uint8_t HookedWorldInfoReadFactionCamp(uint8_t* wi, void* lexer, uint8_t* entry_out) {
  const uint8_t ok = g_orig_wi_read_fac_camp(wi, lexer, entry_out);
  if (ok != 0u && wi != nullptr && entry_out != nullptr) {
    const uint32_t fid = *reinterpret_cast<const uint32_t*>(entry_out);
    const uint64_t playable64 =
        GetFactionMask64(reinterpret_cast<const uint32_t*>(wi + 0x38u));
    const bool playable =
        (fid < 64u && fid != 31u && ((playable64 >> fid) & 1ULL) != 0ULL && entry_out[8] == 0u);
    entry_out[9] = playable ? 1u : 0u;
  }
  return ok;
}

// ----------------------------------------------------------------------------
// DIPLOMACY_MATRIX (64x64: matrix1 @ +0x0000 stride 0x100, matrix2 @ +0x4000 stride 0x2100)
// ----------------------------------------------------------------------------

void HookedDiplomacyCtor(uint8_t* self) {
  std::memset(self, 0, 0x4000u);
  auto cell_ctor = GameFn<void (*)(void*)>(kFnDiplomacyCellCtor);
  for (size_t r = 0; r < 64u; ++r) {
    for (size_t c = 0; c < 64u; ++c) {
      cell_ctor(self + 0x4000u + r * 0x2100u + c * 0x84u);
    }
  }
}

// ---------------------------------------------------------------------------------------------
// Late factions (32..63) in crusades/jihads, diplomacy deals and scouting. Storage rules live in
// faction_ext_codec.h.
// ---------------------------------------------------------------------------------------------

// High halves of the crusade (campaign+0x580) and jihad (campaign+0x740) masks: +0x190 joined,
// +0x194 on the way, +0x198, +0x19c. Simulation thread only, like the masks they extend.
uint32_t g_crusade_high[2][4]{};
uint32_t g_crusade_pending[2][4]{};
bool g_crusade_pending_set = false;

uint32_t* CrusadeHigh(const uint32_t* field) {
  if (!g_reloc_campaign) return nullptr;
  const uintptr_t off = reinterpret_cast<uintptr_t>(field) - reinterpret_cast<uintptr_t>(g_reloc_campaign);
  if (off >= 0x710u && off < 0x720u) return &g_crusade_high[0][(off - 0x710u) / 4u];
  if (off >= 0x8d0u && off < 0x8e0u) return &g_crusade_high[1][(off - 0x8d0u) / 4u];
  return nullptr;
}

extern "C" {
#define MFMTW_STUB_FN __attribute__((visibility("hidden"), used))

MFMTW_STUB_FN uint32_t MfmtwCrusadeTest(const uint32_t* field, uint64_t mask) {
  const uint32_t* high = CrusadeHigh(field);
  return ((*field & static_cast<uint32_t>(mask)) != 0u ||
          (high && (*high & static_cast<uint32_t>(mask >> 32)) != 0u))
             ? 1u
             : 0u;
}
MFMTW_STUB_FN uint32_t MfmtwCrusadeTestFid(const uint32_t* field, uint32_t fid) {
  return MfmtwCrusadeTest(field, 1ULL << (fid & 63u));
}
MFMTW_STUB_FN uint32_t MfmtwCrusadeAny(const uint32_t* field) {
  const uint32_t* high = CrusadeHigh(field);
  return (*field != 0u || (high && *high != 0u)) ? 1u : 0u;
}
MFMTW_STUB_FN void MfmtwCrusadeOr(uint32_t* field, uint64_t mask) {
  *field |= static_cast<uint32_t>(mask);
  if (uint32_t* high = CrusadeHigh(field)) *high |= static_cast<uint32_t>(mask >> 32);
}
MFMTW_STUB_FN void MfmtwCrusadeJoin(uint8_t* crusade, uint32_t fid) {
  MfmtwCrusadeOr(reinterpret_cast<uint32_t*>(crusade + 0x190u), 1ULL << (fid & 63u));
  MfmtwCrusadeOr(reinterpret_cast<uint32_t*>(crusade + 0x194u), 1ULL << (fid & 63u));
}
MFMTW_STUB_FN void MfmtwCrusadeClearFid(uint32_t* field, uint32_t fid) {
  const uint64_t mask = 1ULL << (fid & 63u);
  *field &= ~static_cast<uint32_t>(mask);
  if (uint32_t* high = CrusadeHigh(field)) *high &= ~static_cast<uint32_t>(mask >> 32);
}
MFMTW_STUB_FN void MfmtwCrusadeZero(uint32_t* field) {
  *field = 0u;
  if (uint32_t* high = CrusadeHigh(field)) *high = 0u;
}
MFMTW_STUB_FN void MfmtwCrusadeReset(uint8_t* crusade) {
  for (uint32_t i = 0; i < 4u; ++i) {
    if (uint32_t* high = CrusadeHigh(reinterpret_cast<uint32_t*>(crusade + 0x190u + i * 4u))) *high = 0u;
  }
}

MFMTW_STUB_FN uint32_t MfmtwDealHasA(const uint8_t* deal, uint32_t fid) {
  return codec::DealHasTerm(deal, codec::kDealSideA, fid) ? 1u : 0u;
}
MFMTW_STUB_FN uint32_t MfmtwDealHasB(const uint8_t* deal, uint32_t fid) {
  return codec::DealHasTerm(deal, codec::kDealSideB, fid) ? 1u : 0u;
}
MFMTW_STUB_FN int32_t MfmtwDealValueA(const uint8_t* deal, uint32_t fid) {
  return codec::DealTermValue(deal, codec::kDealSideA, fid);
}
MFMTW_STUB_FN int32_t MfmtwDealValueB(const uint8_t* deal, uint32_t fid) {
  return codec::DealTermValue(deal, codec::kDealSideB, fid);
}

MFMTW_STUB_FN void MfmtwSpySet(uint8_t* self, uint32_t fid, int32_t level) {
  SpyingSetLevelRaw(self, fid, static_cast<int8_t>(level));
}
MFMTW_STUB_FN int32_t MfmtwSpyGet(const uint8_t* self, uint32_t fid) { return SpyingGetLevel(self, fid); }
}  // extern "C"

// The patched instructions sit in the middle of engine functions, so a stub keeps every register
// except the one it is meant to produce. After MFMTW_KEEP the saved %rax/%rdx are at 64/48(%rsp).
#define MFMTW_KEEP \
  "pushq %rax\n pushq %rcx\n pushq %rdx\n pushq %rsi\n pushq %rdi\n" \
  "pushq %r8\n pushq %r9\n pushq %r10\n pushq %r11\n"
#define MFMTW_CALL(fn) \
  "pushq %rbp\n movq %rsp, %rbp\n andq $-16, %rsp\n subq $256, %rsp\n" \
  "movups %xmm0, 0(%rsp)\n movups %xmm1, 16(%rsp)\n movups %xmm2, 32(%rsp)\n movups %xmm3, 48(%rsp)\n" \
  "movups %xmm4, 64(%rsp)\n movups %xmm5, 80(%rsp)\n movups %xmm6, 96(%rsp)\n movups %xmm7, 112(%rsp)\n" \
  "movups %xmm8, 128(%rsp)\n movups %xmm9, 144(%rsp)\n movups %xmm10, 160(%rsp)\n movups %xmm11, 176(%rsp)\n" \
  "movups %xmm12, 192(%rsp)\n movups %xmm13, 208(%rsp)\n movups %xmm14, 224(%rsp)\n movups %xmm15, 240(%rsp)\n" \
  "callq " fn "\n" \
  "movups 0(%rsp), %xmm0\n movups 16(%rsp), %xmm1\n movups 32(%rsp), %xmm2\n movups 48(%rsp), %xmm3\n" \
  "movups 64(%rsp), %xmm4\n movups 80(%rsp), %xmm5\n movups 96(%rsp), %xmm6\n movups 112(%rsp), %xmm7\n" \
  "movups 128(%rsp), %xmm8\n movups 144(%rsp), %xmm9\n movups 160(%rsp), %xmm10\n movups 176(%rsp), %xmm11\n" \
  "movups 192(%rsp), %xmm12\n movups 208(%rsp), %xmm13\n movups 224(%rsp), %xmm14\n movups 240(%rsp), %xmm15\n" \
  "movq %rbp, %rsp\n popq %rbp\n"
#define MFMTW_RESTORE \
  "popq %r11\n popq %r10\n popq %r9\n popq %r8\n" \
  "popq %rdi\n popq %rsi\n popq %rdx\n popq %rcx\n popq %rax\n retq\n"
// ZF ends up as after the replaced test/cmp: set when the helper returned 0. pop keeps flags.
#define MFMTW_FLAGS_RESTORE "testl %eax, %eax\n" MFMTW_RESTORE
#define MFMTW_NAKED_STUB(name, body) \
  __attribute__((naked)) void name() { __asm__ volatile(body); }

// testl %eax, 0x190(%r13)
MFMTW_NAKED_STUB(StubCrusadeJoinedR13, MFMTW_KEEP "leaq 0x190(%r13), %rdi\n movq %rax, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") MFMTW_FLAGS_RESTORE)
// movl 0x198(%r13), %eax; andl %edx, %eax   (%eax: non-zero when set)
MFMTW_NAKED_STUB(StubCrusadeField198, MFMTW_KEEP "leaq 0x198(%r13), %rdi\n movq %rdx, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") "movl %eax, %eax\n movq %rax, 64(%rsp)\n" MFMTW_FLAGS_RESTORE)
// andl 0x19c(%r13), %edx
MFMTW_NAKED_STUB(StubCrusadeField19cEdx, MFMTW_KEEP "leaq 0x19c(%r13), %rdi\n movq %rdx, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") "movl %eax, %eax\n movq %rax, 48(%rsp)\n" MFMTW_FLAGS_RESTORE)
// testl %eax, 0x19c(%rbx)
MFMTW_NAKED_STUB(StubCrusadeField19cRbx, MFMTW_KEEP "leaq 0x19c(%rbx), %rdi\n movq %rax, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") MFMTW_FLAGS_RESTORE)
// orl %eax, 0x19c(%rbx)
MFMTW_NAKED_STUB(StubCrusadeOr19c, MFMTW_KEEP "leaq 0x19c(%rbx), %rdi\n movq %rax, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeOr") MFMTW_RESTORE)
// cmpl $0, 0x194(%rbx)
MFMTW_NAKED_STUB(StubCrusadeAny194, MFMTW_KEEP "leaq 0x194(%rbx), %rdi\n"
                 MFMTW_CALL("_MfmtwCrusadeAny") MFMTW_FLAGS_RESTORE)
// mask = 1 << faction(%r14)->id; testl mask, (%r15)
MFMTW_NAKED_STUB(StubCrusadeTestR15, MFMTW_KEEP "movq %r15, %rdi\n movl 0x168(%r14), %esi\n"
                 MFMTW_CALL("_MfmtwCrusadeTestFid") MFMTW_FLAGS_RESTORE)
// mask = 1 << faction(%r14)->id; andl ~mask, (%r15)
MFMTW_NAKED_STUB(StubCrusadeClearR15, MFMTW_KEEP "movq %r15, %rdi\n movl 0x168(%r14), %esi\n"
                 MFMTW_CALL("_MfmtwCrusadeClearFid") MFMTW_RESTORE)
// cmpl $0, (%r15); movl -0x2c(%rbp), %r14d
MFMTW_NAKED_STUB(StubCrusadeAnyR15, "movl -0x2c(%rbp), %r14d\n" MFMTW_KEEP "movq %r15, %rdi\n"
                 MFMTW_CALL("_MfmtwCrusadeAny") MFMTW_FLAGS_RESTORE)
// movl $0, (%r15)
MFMTW_NAKED_STUB(StubCrusadeZeroR15, MFMTW_KEEP "movq %r15, %rdi\n"
                 MFMTW_CALL("_MfmtwCrusadeZero") MFMTW_RESTORE)
// already joined?  0x190(%rbx) against id %r13d
MFMTW_NAKED_STUB(StubCrusadeAlreadyJoined, MFMTW_KEEP "leaq 0x190(%rbx), %rdi\n movl %r13d, %esi\n"
                 MFMTW_CALL("_MfmtwCrusadeTestFid") MFMTW_FLAGS_RESTORE)
// record the join in 0x190 and 0x194
MFMTW_NAKED_STUB(StubCrusadeJoin, MFMTW_KEEP "movq %rbx, %rdi\n movl %r13d, %esi\n"
                 MFMTW_CALL("_MfmtwCrusadeJoin") MFMTW_RESTORE)
// movups %xmm0, 0x190(%rdi) in the three constructors/resets
MFMTW_NAKED_STUB(StubCrusadeReset, "movups %xmm0, 0x190(%rdi)\n" MFMTW_KEEP
                 MFMTW_CALL("_MfmtwCrusadeReset") MFMTW_RESTORE)
// campaign-level readers: testl %eax|%edx, 0x710|0x8d0(campaign)
MFMTW_NAKED_STUB(StubCrusade710R14, MFMTW_KEEP "leaq 0x710(%r14), %rdi\n movq %rax, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubCrusade710R13, MFMTW_KEEP "leaq 0x710(%r13), %rdi\n movq %rax, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubCrusade8d0R14, MFMTW_KEEP "leaq 0x8d0(%r14), %rdi\n movq %rax, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubCrusade8d0R13, MFMTW_KEEP "leaq 0x8d0(%r13), %rdi\n movq %rax, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubCrusade710RbxEdx, MFMTW_KEEP "leaq 0x710(%rbx), %rdi\n movq %rdx, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubCrusade8d0RbxEax, MFMTW_KEEP "leaq 0x8d0(%rbx), %rdi\n movq %rax, %rsi\n"
                 MFMTW_CALL("_MfmtwCrusadeTest") MFMTW_FLAGS_RESTORE)

// Deal terms, applied (deal in %rbx) and listed (deal in %rax, then %r14), faction in %r15.
MFMTW_NAKED_STUB(StubDealApplyHasB, MFMTW_KEEP "movq %rbx, %rdi\n movl %r15d, %esi\n"
                 MFMTW_CALL("_MfmtwDealHasB") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubDealApplyHasA, MFMTW_KEEP "movq %rbx, %rdi\n movl %r15d, %esi\n"
                 MFMTW_CALL("_MfmtwDealHasA") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubDealApplyValueB, MFMTW_KEEP "movq %rbx, %rdi\n movl %r15d, %esi\n"
                 MFMTW_CALL("_MfmtwDealValueB") "movl %eax, %eax\n movq %rax, 64(%rsp)\n" MFMTW_RESTORE)
MFMTW_NAKED_STUB(StubDealApplyValueA, MFMTW_KEEP "movq %rbx, %rdi\n movl %r15d, %esi\n"
                 MFMTW_CALL("_MfmtwDealValueA") "movl %eax, %eax\n movq %rax, 64(%rsp)\n" MFMTW_RESTORE)
MFMTW_NAKED_STUB(StubDealListHasB, MFMTW_KEEP "movq %rax, %rdi\n movl %r15d, %esi\n"
                 MFMTW_CALL("_MfmtwDealHasB") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubDealListHasA, MFMTW_KEEP "movq %rax, %rdi\n movl %r15d, %esi\n"
                 MFMTW_CALL("_MfmtwDealHasA") MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubDealListValueB, MFMTW_KEEP "movq %r14, %rdi\n movl %r15d, %esi\n"
                 MFMTW_CALL("_MfmtwDealValueB") "movl %eax, %r13d\n" MFMTW_RESTORE)
MFMTW_NAKED_STUB(StubDealListValueA, MFMTW_KEEP "movq %r14, %rdi\n movl %r15d, %esi\n"
                 MFMTW_CALL("_MfmtwDealValueA") "movl %eax, %ebx\n" MFMTW_RESTORE)
// testl %eax, mask(%rbx) with %eax = factions not allowed as a term. The late-faction marker is
// not a faction, so leave it out of the comparison.
MFMTW_NAKED_STUB(StubDealAllowedA, "pushq %rax\n andl $0x7fffffff, %eax\n testl %eax, 0xdc(%rbx)\n popq %rax\n retq\n")
MFMTW_NAKED_STUB(StubDealAllowedB, "pushq %rax\n andl $0x7fffffff, %eax\n testl %eax, 0xe0(%rbx)\n popq %rax\n retq\n")

// Scouting levels written or read inline at object+0x18+8+id. For ids above 30 the stock writes hit
// the two random seeds behind the array.
MFMTW_NAKED_STUB(StubSpyResetUnitRaxR15, MFMTW_KEEP "leaq 0x18(%rax), %rdi\n movl %r15d, %esi\n movl $-1, %edx\n"
                 MFMTW_CALL("_MfmtwSpySet") MFMTW_RESTORE)
MFMTW_NAKED_STUB(StubSpyResetUnitRsiRcx, MFMTW_KEEP "leaq 0x18(%rsi), %rdi\n movl %ecx, %esi\n movl $-1, %edx\n"
                 MFMTW_CALL("_MfmtwSpySet") MFMTW_RESTORE)
MFMTW_NAKED_STUB(StubSpySetArmyRbxR14, MFMTW_KEEP "leaq 0x18(%rbx), %rdi\n movl %r14d, %esi\n movsbl %al, %edx\n"
                 MFMTW_CALL("_MfmtwSpySet") MFMTW_RESTORE)
MFMTW_NAKED_STUB(StubSpySetArmyR14Rax, MFMTW_KEEP "leaq 0x18(%r14), %rdi\n movl %eax, %esi\n movsbl %bl, %edx\n"
                 MFMTW_CALL("_MfmtwSpySet") MFMTW_RESTORE)
MFMTW_NAKED_STUB(StubSpyGetArmyRdiRax, MFMTW_KEEP "leaq 0x18(%rdi), %rdi\n movl %eax, %esi\n"
                 MFMTW_CALL("_MfmtwSpyGet") "movl %eax, %r13d\n" MFMTW_RESTORE)
// cmpb $-1, level   (ZF set when unknown)
MFMTW_NAKED_STUB(StubSpyUnknownSettlement, MFMTW_KEEP "leaq 0x1e8(%r12), %rdi\n movl %eax, %esi\n"
                 MFMTW_CALL("_MfmtwSpyGet") "incl %eax\n" MFMTW_FLAGS_RESTORE)
MFMTW_NAKED_STUB(StubSpyUnknownFort, MFMTW_KEEP "leaq 0x128(%r12), %rdi\n movl %eax, %esi\n"
                 MFMTW_CALL("_MfmtwSpyGet") "incl %eax\n" MFMTW_FLAGS_RESTORE)

void HookedBuildingSpyReset(uint8_t* building, uint32_t fid) { SpyingSetLevelRaw(building, fid, -1); }

void HookedCrusadeSetField198(uint8_t* crusade, const uint8_t* faction) {
  MfmtwCrusadeOr(reinterpret_cast<uint32_t*>(crusade + 0x198u),
                 1ULL << (*reinterpret_cast<const uint32_t*>(faction + 0x168u) & 63u));
}

void DealChanged(uint8_t* deal) { GameFn<void (*)(void*)>(0x100480750ULL)(deal); }
void HookedDealSetB(uint8_t* deal, uint32_t fid, int32_t value) {
  codec::DealSetTerm(deal, codec::kDealSideB, fid, value);
  DealChanged(deal);
}
void HookedDealClearB(uint8_t* deal, uint32_t fid) {
  codec::DealClearTerm(deal, codec::kDealSideB, fid);
  DealChanged(deal);
}
void HookedDealSetA(uint8_t* deal, uint32_t fid, int32_t value) {
  codec::DealSetTerm(deal, codec::kDealSideA, fid, value);
  DealChanged(deal);
}
void HookedDealClearA(uint8_t* deal, uint32_t fid) {
  codec::DealClearTerm(deal, codec::kDealSideA, fid);
  DealChanged(deal);
}

// Scouting levels across save and load. While an object is being written its 31 bytes carry the
// late factions in their unused high bits; they are put back as soon as the writer returns.
class ScopedPackedSpying {
 public:
  explicit ScopedPackedSpying(uint8_t* info) : levels_(info + 8u) {
    std::memcpy(stock_, levels_, codec::kSpySlots);
    std::lock_guard<std::mutex> lock(g_spying_extra_mu);
    const auto it = g_spying_extra.find(reinterpret_cast<uintptr_t>(info));
    if (it == g_spying_extra.end()) return;
    for (size_t i = 1; i < codec::kSpySlots; ++i) {
      levels_[i] = codec::PackSpyByte(stock_[i], it->second[i]);
    }
  }
  ~ScopedPackedSpying() { std::memcpy(levels_, stock_, codec::kSpySlots); }
  ScopedPackedSpying(const ScopedPackedSpying&) = delete;
  ScopedPackedSpying& operator=(const ScopedPackedSpying&) = delete;

 private:
  uint8_t* levels_;
  uint8_t stock_[codec::kSpySlots];
};

void UnpackLoadedSpying(uint8_t* info) {
  uint8_t* levels = info + 8u;
  std::array<int8_t, 33> extra;
  extra.fill(-1);
  bool any = false;
  for (size_t i = 0; i < codec::kSpySlots; ++i) {
    uint8_t raw = 0;
    int8_t late = -1;
    if (!codec::UnpackSpyByte(levels[i], &raw, &late)) continue;
    levels[i] = raw;
    extra[i] = late;
    any = any || late >= 0;
  }
  std::lock_guard<std::mutex> lock(g_spying_extra_mu);
  if (any) g_spying_extra[reinterpret_cast<uintptr_t>(info)] = extra;
  else g_spying_extra.erase(reinterpret_cast<uintptr_t>(info));
}

using ObjectIoFn = uint64_t (*)(uint8_t*, void*, void*, void*);
enum SpyOwner { kSpyUnit, kSpySettlement, kSpyCharacter, kSpyFort, kSpyArmy, kSpyBuilding, kSpyOwnerCount };
constexpr uint32_t kSpyInfoOff[kSpyOwnerCount] = {0x18u, 0x1e8u, 0x48u, 0x128u, 0x18u, 0x00u};
ObjectIoFn g_orig_spy_save[kSpyOwnerCount]{};
ObjectIoFn g_orig_spy_load[kSpyOwnerCount]{};

template <SpyOwner kOwner>
uint64_t HookedSpyOwnerSave(uint8_t* self, void* a2, void* a3, void* a4) {
  const ScopedPackedSpying packed(self + kSpyInfoOff[kOwner]);
  return g_orig_spy_save[kOwner](self, a2, a3, a4);
}
template <SpyOwner kOwner>
uint64_t HookedSpyOwnerLoad(uint8_t* self, void* a2, void* a3, void* a4) {
  const uint64_t ret = g_orig_spy_load[kOwner](self, a2, a3, a4);
  UnpackLoadedSpying(self + kSpyInfoOff[kOwner]);
  return ret;
}

void HookedDiplomacySave(uint8_t* self, void* stream) {
  auto save_raw = GameFn<void (*)(void*, const void*, uint32_t)>(addr::kFnStreamWriteBytes);
  auto save_cell = GameFn<void (*)(void*, void*)>(kFnDiplomacyCellSave);

  if (FactionCountLive() <= 31u) {
    std::array<uint8_t, 0xf04u> packed{};
    for (size_t r = 0; r < 31u; ++r) {
      std::memcpy(packed.data() + r * 0x7cu, self + r * 0x100u, 0x7cu);
    }
    save_raw(stream, packed.data(), 0xf04u);
    for (size_t r = 0; r < 31u; ++r) {
      for (size_t c = 0; c < 31u; ++c) {
        save_cell(self + 0x4000u + r * 0x2100u + c * 0x84u, stream);
      }
    }
    return;
  }

  if (FactionCountLive() < 64u) {
    std::vector<uint8_t> matrix(self, self + 0x4000u);
    codec::StoreCrusadeRow(matrix.data(), g_crusade_high);
    save_raw(stream, matrix.data(), 0x4000u);
  } else {
    save_raw(stream, self, 0x4000u);
  }
  for (size_t r = 0; r < 64u; ++r) {
    for (size_t c = 0; c < 64u; ++c) {
      save_cell(self + 0x4000u + r * 0x2100u + c * 0x84u, stream);
    }
  }
}

void HookedDiplomacyLoad(uint8_t* self, void* stream) {
  void* stream_impl = *reinterpret_cast<void**>(static_cast<uint8_t*>(stream) + 8u);
  auto read_raw = (*reinterpret_cast<void (***)(void*, void*, uint32_t)>(stream_impl))[0x38u / 8u];
  auto load_cell = GameFn<void (*)(void*, void*)>(kFnDiplomacyCellLoad);

  if (FactionCountLive() <= 31u) {
    std::array<uint8_t, 0xf04u> packed{};
    read_raw(stream_impl, packed.data(), 0xf04u);
    std::memset(self, 0, 0x4000u);
    for (size_t r = 0; r < 31u; ++r) {
      std::memcpy(self + r * 0x100u, packed.data() + r * 0x7cu, 0x7cu);
    }
    for (size_t r = 0; r < 31u; ++r) {
      for (size_t c = 0; c < 31u; ++c) {
        load_cell(self + 0x4000u + r * 0x2100u + c * 0x84u, stream);
      }
    }
    return;
  }

  read_raw(stream_impl, self, 0x4000u);
  if (codec::TakeCrusadeRow(self, g_crusade_pending)) {
    // The crusade objects are read separately and may reset their masks, so HookedCampaignLoad
    // applies this once everything is in.
    g_crusade_pending_set = true;
    std::memcpy(g_crusade_high, g_crusade_pending, sizeof(g_crusade_high));
  }
  for (size_t r = 0; r < 64u; ++r) {
    for (size_t c = 0; c < 64u; ++c) {
      load_cell(self + 0x4000u + r * 0x2100u + c * 0x84u, stream);
    }
  }
}

int32_t HookedDiplSumRow10(const uint8_t* dip, uint32_t fid) {
  if (!dip || fid >= 64u) return 0;
  void* camp = *GamePtr<void*>(kCampSlot2Va);
  auto is_alive = GameFn<uint8_t (*)(void*, uint32_t)>(0x100bfadc0ULL);
  int32_t sum = 0;
  const uint8_t* row = dip + 0x4000u + static_cast<size_t>(fid) * 0x2100u;
  for (uint32_t c = 0u; c < 64u; ++c) {
    if (c == 31u || !camp || !is_alive(camp, c)) continue;
    sum += *reinterpret_cast<const int32_t*>(row + static_cast<size_t>(c) * 0x84u + 0x10u);
  }
  return sum;
}

uint32_t HookedDiplCountStance(const uint8_t* dip, uint32_t fid, uint32_t stance) {
  if (!dip || fid >= 64u) return 0u;
  uint32_t count = 0u;
  const size_t col_off = 0x4000u + static_cast<size_t>(fid) * 0x84u + 0x04u;
  for (uint32_t r = 0u; r < 64u; ++r) {
    if (r == fid || r == 31u) continue;
    if (*reinterpret_cast<const uint32_t*>(dip + col_off + static_cast<size_t>(r) * 0x2100u) ==
        stance) {
      ++count;
    }
  }
  return count;
}

uint32_t HookedDiplCountAllied(const uint8_t* dip, uint32_t fid) {
  return HookedDiplCountStance(dip, fid, 0u);
}

uint32_t HookedDiplCountAtWar(const uint8_t* dip, uint32_t fid) {
  return HookedDiplCountStance(dip, fid, 0x258u);
}

uint32_t* HookedDiplMaskStance(uint32_t* out_mask, const uint8_t* dip, uint32_t fid,
                               uint32_t stance) {
  if (!out_mask) return nullptr;
  *out_mask = 0u;
  uint64_t mask64 = 0ULL;
  if (dip && fid < 64u) {
    const size_t col_off = 0x4000u + static_cast<size_t>(fid) * 0x84u + 0x04u;
    for (uint32_t r = 0u; r < 64u; ++r) {
      if (r == fid || r == 31u) continue;
      if (*reinterpret_cast<const uint32_t*>(dip + col_off + static_cast<size_t>(r) * 0x2100u) ==
          stance) {
        mask64 |= (1ULL << r);
      }
    }
  }
  *out_mask = static_cast<uint32_t>(mask64);
  SetFactionMask64(out_mask, mask64);
  return out_mask;
}

uint8_t HookedDiplIsAtWarAny(const uint8_t* dip, uint32_t fid) {
  if (!dip || fid >= 64u) return 0u;
  const size_t col_off = 0x4000u + static_cast<size_t>(fid) * 0x84u + 0x04u;
  for (uint32_t r = 0u; r < 64u; ++r) {
    if (r == 31u) continue;
    if (*reinterpret_cast<const uint32_t*>(dip + col_off + static_cast<size_t>(r) * 0x2100u) ==
        0x258u) {
      return 1u;
    }
  }
  return 0u;
}

// ----------------------------------------------------------------------------
// CAMPAIGN lifecycle hooks (zero-shift tail @ +0x20A00..+0x234FFF)
// ----------------------------------------------------------------------------

void FillOnes(uint32_t* dst, size_t count) {
  for (size_t i = 0; i < count; ++i) dst[i] = 1u;
}

void HookedCampaignCtor(void* self) {
  if (g_reloc_campaign && self == GamePtr<void>(kStaticCampaignVa)) {
    self = g_reloc_campaign;
  }
  if (self == g_reloc_campaign) {
    g_camp_destructed = false;
  }
  if (self == g_reloc_campaign) {
    std::memset(static_cast<uint8_t*>(self) + kCampNewArrAOff, 0, 0x600u);
  }
  g_orig_camp_ctor(self);
}

void HookedCampaignDtor(void* self) {
  std::memset(g_crusade_high, 0, sizeof(g_crusade_high));
  {
    std::lock_guard<std::mutex> lock(g_settlement_influence_mu);
    g_settlement_influence.clear();
  }
  {
    std::lock_guard<std::mutex> lock(g_spying_extra_mu);
    g_spying_extra.clear();
  }
  if (g_reloc_campaign &&
      (self == GamePtr<void>(kStaticCampaignVa) || self == g_reloc_campaign)) {
    if (g_camp_destructed) return;
    g_camp_destructed = true;
    g_orig_camp_dtor(g_reloc_campaign);
    return;
  }
  g_orig_camp_dtor(self);
}

void HookedCampaignInitPlayerSlots(uint8_t* self, void* arg2) {
  FillOnes(reinterpret_cast<uint32_t*>(self + kCampNewArrAOff), 64u);
  FillOnes(reinterpret_cast<uint32_t*>(self + kCampNewArrBOff), 64u);
  g_orig_camp_init_slots(self, arg2);
  uint64_t human64 = 0ULL;
  if (const auto* desc = static_cast<const uint8_t*>(arg2)) {
    for (size_t s = 0; s < 31u; ++s) {
      const uint8_t* slot = desc + s * 0x248u;
      if (slot[0] == 0u || slot[1] == 0u) continue;
      const uint32_t fid = *reinterpret_cast<const uint32_t*>(slot + 4u);
      if (fid < 64u && fid != 31u) {
        human64 |= (1ULL << fid);
      }
    }
  }
  SetFactionMask64(reinterpret_cast<const uint32_t*>(self + 0x14cu), human64);
  const uint32_t num_players = *reinterpret_cast<const uint32_t*>(self + 0x148u);
  const uint32_t first_fid =
      (num_players > 0u) ? *reinterpret_cast<const uint32_t*>(self + 0x54u) : 0x1fu;
  mfmtw::qol::DiagLog("factions", "Campaign::InitPlayerSlots num_players=%u first_fid=%u human=%016llx",
                      num_players, first_fid, human64);
}

void HookedCampaignUpdateFacPtrs(void* self) {
  auto* base = static_cast<uint8_t*>(self);
  std::memset(base + kCampNewFacByIdOff, 0, 64u * sizeof(void*));
  g_orig_camp_update_fac_ptrs(self);
}

uint64_t HookedCampaignSave(uint8_t* self, void* a2, void* a3, void* a4) {
  std::memcpy(self + kCampOldArrAOff, self + kCampNewArrAOff, 31u * sizeof(uint32_t));
  std::memcpy(self + kCampOldArrBOff, self + kCampNewArrBOff, 31u * sizeof(uint32_t));
  return g_orig_camp_save(self, a2, a3, a4);
}

uint64_t HookedCampaignLoad(uint8_t* self, void* a2, void* a3, void* a4) {
  FillOnes(reinterpret_cast<uint32_t*>(self + kCampNewArrAOff), 64u);
  FillOnes(reinterpret_cast<uint32_t*>(self + kCampNewArrBOff), 64u);
  std::memset(g_crusade_high, 0, sizeof(g_crusade_high));
  g_crusade_pending_set = false;
  const uint64_t ret = g_orig_camp_load(self, a2, a3, a4);
  if (g_crusade_pending_set) {
    std::memcpy(g_crusade_high, g_crusade_pending, sizeof(g_crusade_high));
    g_crusade_pending_set = false;
  }
  std::memcpy(self + kCampNewArrAOff, self + kCampOldArrAOff, 31u * sizeof(uint32_t));
  std::memcpy(self + kCampNewArrBOff, self + kCampOldArrBOff, 31u * sizeof(uint32_t));
  if (ret != 0ULL) {
    uint64_t hs64 = 0ULL;
    const uint32_t count =
        std::min<uint32_t>(*reinterpret_cast<const uint32_t*>(self + 0x438u), 64u);
    auto* const* fac_ord = reinterpret_cast<const uint8_t* const*>(self + 0x20c00u);
    for (uint32_t i = 0; i < count; ++i) {
      const uint8_t* fac = fac_ord[i];
      if (!fac) continue;
      if (*reinterpret_cast<const uint32_t*>(fac + 0x1a0u) != 1u) continue;
      const uint32_t fid = *reinterpret_cast<const uint32_t*>(fac + 0x168u);
      if (fid < 64u && fid != 31u) {
        hs64 |= (1ULL << fid);
      }
    }
    auto* hs_ptr = GamePtr<uint32_t>(kHotseatFactionMaskVa);
    *hs_ptr = static_cast<uint32_t>(hs64);
    SetFactionMask64(hs_ptr, hs64);
  }
  return ret;
}

// ----------------------------------------------------------------------------
// BATTLE zero-shift tail hooks (alliance_for_faction[64] @ +0x11500)
// ----------------------------------------------------------------------------

void ClearBattleAllianceMap(uint8_t* self) {
  if (!self || (g_reloc_battle && self != g_reloc_battle)) return;
  std::memset(self + kBattleNewAffOff, 0xff, 64u * sizeof(int32_t));
}

void HookedBattleCtor(void* self) {
  if (g_reloc_battle && self == GamePtr<void>(kStaticBattleVa)) {
    self = g_reloc_battle;
  }
  if (self == g_reloc_battle && g_battle_constructed) {
    ClearBattleAllianceMap(static_cast<uint8_t*>(self));
    return;
  }
  if (self == g_reloc_battle) {
    g_battle_constructed = true;
    g_battle_destructed = false;
  }
  g_orig_battle_ctor(self);
  ClearBattleAllianceMap(static_cast<uint8_t*>(self));
}

void HookedBattleBundleCtor(void* bundle) {
  g_orig_battle_bundle_ctor(bundle);
  if (g_reloc_battle && bundle == GamePtr<void>(kStaticBattleBundleVa)) {
    *reinterpret_cast<void**>(static_cast<uint8_t*>(bundle) + 0x11508u) = g_reloc_battle;
  }
}

void HookedBattleDtor(void* self) {
  if (g_reloc_battle &&
      (self == GamePtr<void>(kStaticBattleVa) || self == g_reloc_battle)) {
    if (g_battle_destructed || !g_battle_constructed) return;  // never built (lazy) or already gone
    g_battle_constructed = false;
    g_battle_destructed = true;
    g_orig_battle_dtor(g_reloc_battle);
    return;
  }
  g_orig_battle_dtor(self);
}

void HookedBattleReset1(void* self) {
  g_orig_battle_reset1(self);
  ClearBattleAllianceMap(static_cast<uint8_t*>(self));
}

void HookedBattleReset2(uint8_t* self, void* a2, uint32_t a3, uint32_t a4,
                        uint32_t a5, uint32_t a6) {
  g_orig_battle_reset2(self, a2, a3, a4, a5, a6);
  ClearBattleAllianceMap(self);
}

extern "C" {
__attribute__((visibility("hidden"), used)) void HelperBattleMaskOr64(uint32_t* slot,
                                                                      uint64_t bit64) {
  if (!slot) return;
  const uint64_t m = GetFactionMask64(slot) | bit64;
  *slot = static_cast<uint32_t>(m);
  SetFactionMask64(slot, m);
}

__attribute__((visibility("hidden"), used)) uint32_t HelperBattleMaskCopy64(uint32_t* dst,
                                                                            const uint32_t* src) {
  const uint64_t m = GetFactionMask64(src);
  const uint32_t low = static_cast<uint32_t>(m);
  if (dst) {
    *dst = low;
    SetFactionMask64(dst, m);
  }
  return low;
}

using FindBestFormationFn = void* (*)(void* db, void* army_info, uint32_t flags);
FindBestFormationFn g_orig_find_best_formation = nullptr;

void* HookedFindBestFormation(void* db, void* army_info, uint32_t flags) {
  void* best = g_orig_find_best_formation(db, army_info, flags);
  if (!best && db != nullptr) {
    auto* const* node = *reinterpret_cast<void* const* const*>(db);
    if (node != nullptr && *node != nullptr) {
      best = *node;
    }
  }
  return best;
}

__attribute__((visibility("hidden"), used)) uintptr_t g_mfmtw_gf_11b231_resume = 0;
__attribute__((visibility("hidden"), used)) uintptr_t g_mfmtw_gf_23fe00_fn = 0;
__attribute__((visibility("hidden"), used)) uintptr_t g_mfmtw_gf_11b27f_resume = 0;
__attribute__((visibility("hidden"), used)) uintptr_t g_mfmtw_gf_11b391_resume = 0;
__attribute__((visibility("hidden"), used)) uintptr_t g_mfmtw_gf_7819fe_match = 0;
__attribute__((visibility("hidden"), used)) uintptr_t g_mfmtw_gf_7819fe_next = 0;

__attribute__((visibility("hidden"), used)) void MfmtwGroupFormClearMask64(uint32_t* mask_ptr) {
  if (!mask_ptr) return;
  *mask_ptr = 0u;
  SetFactionMask64(mask_ptr, 0ULL);
}

__attribute__((visibility("hidden"), used)) void MfmtwGroupFormOrBit64(uint32_t* mask_ptr,
                                                                       uint32_t fid) {
  if (!mask_ptr || fid >= 64u) return;
  const uint64_t m = GetFactionMask64(mask_ptr) | (1ULL << fid);
  *mask_ptr = static_cast<uint32_t>(m);
  SetFactionMask64(mask_ptr, m);
}

__attribute__((visibility("hidden"), used)) void MfmtwGroupFormStoreMask64(
    uint8_t* tmpl, const uint32_t* src_mask) {
  if (!tmpl || !src_mask) return;
  const uint64_t m = GetFactionMask64(src_mask);
  auto* dst = reinterpret_cast<uint32_t*>(tmpl + 0x1cu);
  *dst = static_cast<uint32_t>(m);
  SetFactionMask64(dst, m);
}

__attribute__((visibility("hidden"), used)) uint32_t MfmtwGroupFormTestMask64(
    const uint8_t* tmpl, uint64_t bit64) {
  if (!tmpl) return 0u;
  const uint64_t m = GetFactionMask64(reinterpret_cast<const uint32_t*>(tmpl + 0x1cu));
  if ((m & 0x7fffffffULL) == 0x7fffffffULL) return 1u;
  return (m & bit64) != 0ULL ? 1u : 0u;
}

__attribute__((naked)) void MfmtwGroupFormClear11b231Stub() {
  __asm__ volatile(
      "leaq -0x38(%%rbp), %%rdi\n\t"
      "callq _MfmtwGroupFormClearMask64\n\t"
      "movq %%rbx, %%rdi\n\t"
      "callq *_g_mfmtw_gf_23fe00_fn(%%rip)\n\t"
      "jmpq *_g_mfmtw_gf_11b231_resume(%%rip)\n\t"
      ::: "memory");
}

__attribute__((naked)) void MfmtwGroupFormOr11b27fStub() {
  __asm__ volatile(
      "movzbl (%%rax), %%esi\n\t"
      "leaq -0x38(%%rbp), %%rdi\n\t"
      "callq _MfmtwGroupFormOrBit64\n\t"
      "jmpq *_g_mfmtw_gf_11b27f_resume(%%rip)\n\t"
      ::: "memory");
}

__attribute__((naked)) void MfmtwGroupFormStore11b391Stub() {
  __asm__ volatile(
      "movq %%r12, -0x90(%%rbp)\n\t"
      "movq %%r14, %%rdi\n\t"
      "leaq -0x38(%%rbp), %%rsi\n\t"
      "callq _MfmtwGroupFormStoreMask64\n\t"
      "jmpq *_g_mfmtw_gf_11b391_resume(%%rip)\n\t"
      ::: "memory");
}

__attribute__((naked)) void MfmtwGroupFormTest7819feStub() {
  __asm__ volatile(
      "movq (%%r12), %%r13\n\t"
      "movq %%r13, %%rdi\n\t"
      "movq %%r15, %%rsi\n\t"
      "callq _MfmtwGroupFormTestMask64\n\t"
      "testl %%eax, %%eax\n\t"
      "jz 1f\n\t"
      "movl 0x14(%%r13), %%eax\n\t"
      "jmpq *_g_mfmtw_gf_7819fe_match(%%rip)\n\t"
      "1:\n\t"
      "jmpq *_g_mfmtw_gf_7819fe_next(%%rip)\n\t"
      ::: "memory");
}
}  // extern "C"

std::vector<uint8_t> BuildBattleMaskOrStub(int32_t rbp_disp, bool do_shl_cl_rax) {
  std::vector<uint8_t> s;
  auto push_u32 = [&](uint32_t v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    s.insert(s.end(), p, p + 4);
  };
  auto push_u64 = [&](uint64_t v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    s.insert(s.end(), p, p + 8);
  };
  if (do_shl_cl_rax) {
    s.insert(s.end(), {0x48, 0xd3, 0xe0});  // shlq %cl, %rax
  }
  // Save %rbx and all caller-saved registers + RFLAGS without touching %rbp.
  s.insert(s.end(), {
                        0x53,        // pushq %rbx
                        0x50,        // pushq %rax
                        0x51,        // pushq %rcx
                        0x52,        // pushq %rdx
                        0x56,        // pushq %rsi
                        0x57,        // pushq %rdi
                        0x41, 0x50,  // pushq %r8
                        0x41, 0x51,  // pushq %r9
                        0x41, 0x52,  // pushq %r10
                        0x41, 0x53,  // pushq %r11
                        0x9c,        // pushfq
                        0x48, 0x89, 0xe3,        // movq %rsp, %rbx
                        0x48, 0x83, 0xe4, 0xf0,  // andq $-16, %rsp
                    });
  s.insert(s.end(), {0x48, 0x89, 0xc6});  // movq %rax, %rsi (bit64)
  s.insert(s.end(), {0x48, 0x8d, 0xbd});  // leaq disp32(%rbp), %rdi
  push_u32(static_cast<uint32_t>(rbp_disp));
  s.insert(s.end(), {0x48, 0xb8});  // movabsq $HelperBattleMaskOr64, %rax
  push_u64(reinterpret_cast<uint64_t>(&HelperBattleMaskOr64));
  s.insert(s.end(), {
                        0xff, 0xd0,        // callq *%rax
                        0x48, 0x89, 0xdc,  // movq %rbx, %rsp
                        0x9d,              // popfq
                        0x41, 0x5b,        // popq %r11
                        0x41, 0x5a,        // popq %r10
                        0x41, 0x59,        // popq %r9
                        0x41, 0x58,        // popq %r8
                        0x5f,              // popq %rdi
                        0x5e,              // popq %rsi
                        0x5a,              // popq %rdx
                        0x59,              // popq %rcx
                        0x58,              // popq %rax
                        0x5b,              // popq %rbx
                        0xc3,              // retq
                    });
  return s;
}

std::vector<uint8_t> BuildBattleMaskCopyStub(int32_t dst_disp, int32_t src_disp) {
  std::vector<uint8_t> s;
  auto push_u32 = [&](uint32_t v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    s.insert(s.end(), p, p + 4);
  };
  auto push_u64 = [&](uint64_t v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    s.insert(s.end(), p, p + 8);
  };
  s.insert(s.end(), {
                        0x53,        // pushq %rbx
                        0x50,        // pushq %rax  (at +0x48(%rbx))
                        0x51,        // pushq %rcx
                        0x52,        // pushq %rdx
                        0x56,        // pushq %rsi
                        0x57,        // pushq %rdi
                        0x41, 0x50,  // pushq %r8
                        0x41, 0x51,  // pushq %r9
                        0x41, 0x52,  // pushq %r10
                        0x41, 0x53,  // pushq %r11
                        0x9c,        // pushfq      (at +0x00(%rbx))
                        0x48, 0x89, 0xe3,        // movq %rsp, %rbx
                        0x48, 0x83, 0xe4, 0xf0,  // andq $-16, %rsp
                    });
  s.insert(s.end(), {0x48, 0x8d, 0xbd});  // leaq dst_disp(%rbp), %rdi
  push_u32(static_cast<uint32_t>(dst_disp));
  s.insert(s.end(), {0x48, 0x8d, 0xb5});  // leaq src_disp(%rbp), %rsi
  push_u32(static_cast<uint32_t>(src_disp));
  s.insert(s.end(), {0x48, 0xb8});  // movabsq $HelperBattleMaskCopy64, %rax
  push_u64(reinterpret_cast<uint64_t>(&HelperBattleMaskCopy64));
  s.insert(s.end(), {
                        0xff, 0xd0,              // callq *%rax
                        0x48, 0x89, 0x43, 0x48,  // movq %rax, 0x48(%rbx) (low32 -> saved rax)
                        0x48, 0x89, 0xdc,        // movq %rbx, %rsp
                        0x9d,                    // popfq
                        0x41, 0x5b,              // popq %r11
                        0x41, 0x5a,              // popq %r10
                        0x41, 0x59,              // popq %r9
                        0x41, 0x58,              // popq %r8
                        0x5f,                    // popq %rdi
                        0x5e,                    // popq %rsi
                        0x5a,                    // popq %rdx
                        0x59,                    // popq %rcx
                        0x58,                    // popq %rax
                        0x5b,                    // popq %rbx
                        0xc3,                    // retq
                    });
  return s;
}

extern "C" uint64_t g_mfmtw_ret_battle_players_participating = 0;

extern "C" void MfmtwUpdateBattlePlayersParticipating(uint8_t* battle) {
  if (!battle) return;
  const uint32_t num_players = *reinterpret_cast<const uint32_t*>(battle + 0x11420u);
  const uint32_t num_alliances = *reinterpret_cast<const uint32_t*>(battle + 0x1101cu);
  for (uint32_t i = 0u; i < num_players; ++i) {
    uint8_t* player = battle + 0x11040u + static_cast<size_t>(i) * 0x20u;
    const uint32_t fid = player[0x04u];
    bool participating = false;
    if (fid < 64u) {
      const uint64_t bit = 1ULL << fid;
      for (uint32_t a = 0u; a < num_alliances; ++a) {
        const uint8_t* alliance = battle + 0xa0u + static_cast<size_t>(a) * 0x21e0u;
        const uint64_t mask = GetFactionMask64(
            reinterpret_cast<const uint32_t*>(alliance + 0x04u));
        if ((mask & bit) != 0ULL) {
          participating = true;
          break;
        }
      }
    }
    player[0] = participating ? 1u : 0u;
  }
}

__attribute__((naked)) void StubBattlePlayersParticipating() {
  __asm__ volatile(
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "pushq %rbx\n"
      "movq %rbx, %rdi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwUpdateBattlePlayersParticipating\n"
      "movq %rbx, %rsp\n"
      "popq %rbx\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "jmpq *_g_mfmtw_ret_battle_players_participating(%rip)\n");
}

uint8_t HookedBattleAllianceContainsOrHasRoom(const uint8_t* battle, uint32_t fid,
                                             uint32_t ref_fid) {
  if (!battle) return 0u;
  const int32_t max_armies = *reinterpret_cast<const int32_t*>(battle);
  if (max_armies > 4) return 1u;
  if (fid >= 64u || ref_fid >= 64u) return 0u;
  const int32_t a_idx = *reinterpret_cast<const int32_t*>(
      battle + kBattleNewAffOff + static_cast<size_t>(ref_fid) * 4u);
  if (a_idx < 0 || a_idx >= 8) return 0u;
  const uint8_t* alliance = battle + 0xa0u + static_cast<size_t>(a_idx) * 0x21e0u;
  if (((GetFactionMask64(reinterpret_cast<const uint32_t*>(alliance + 0x04u)) >> fid) & 1ULL) !=
      0ULL) {
    return 1u;
  }
  return (*reinterpret_cast<const int32_t*>(alliance + 0x7cu) < max_armies) ? 1u : 0u;
}

void* HookedQuickBattleLoad(void* a, void* b, void* c) {
  const std::array<uint64_t, 8> prev_masks = {
      g_quick_battle_alliance_masks[0], g_quick_battle_alliance_masks[1],
      g_quick_battle_alliance_masks[2], g_quick_battle_alliance_masks[3],
      g_quick_battle_alliance_masks[4], g_quick_battle_alliance_masks[5],
      g_quick_battle_alliance_masks[6], g_quick_battle_alliance_masks[7]};
  const bool prev_in = g_in_quick_battle_load;
  std::memset(g_quick_battle_alliance_masks, 0, sizeof(g_quick_battle_alliance_masks));
  g_in_quick_battle_load = true;
  void* res = g_orig_quick_battle_load(a, b, c);
  g_in_quick_battle_load = prev_in;
  for (size_t i = 0; i < 8u; ++i) {
    g_quick_battle_alliance_masks[i] = prev_masks[i];
  }
  return res;
}

uint32_t HookedBattleAddAlliance(uint8_t* self, const uint32_t* mask_ptr, void* arg3,
                                 int32_t arg4) {
  const uint64_t ret_va = static_cast<uint64_t>(
      reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide());
  uint64_t mask64 = 0ULL;
  int qb_slot = -1;
  if (g_in_quick_battle_load) {
    switch (ret_va) {
      case 0x100bee85dULL: case 0x100bee87aULL: qb_slot = 0; break;
      case 0x100bee8b5ULL: case 0x100bee8e3ULL: qb_slot = 1; break;
      case 0x100bee914ULL: case 0x100bee942ULL: qb_slot = 2; break;
      case 0x100bee973ULL: case 0x100bee9a1ULL: qb_slot = 3; break;
      case 0x100bee9d2ULL: case 0x100beea00ULL: qb_slot = 4; break;
      case 0x100beea31ULL: case 0x100beea5fULL: qb_slot = 5; break;
      case 0x100beea90ULL: case 0x100beeabeULL: qb_slot = 6; break;
      case 0x100beeaefULL: case 0x100beeb13ULL: qb_slot = 7; break;
      default: break;
    }
  }
  if (qb_slot >= 0 && g_quick_battle_alliance_masks[qb_slot] != 0ULL) {
    mask64 = g_quick_battle_alliance_masks[qb_slot];
    if (mask_ptr) SetFactionMask64(mask_ptr, mask64);
  } else if (ret_va == 0x100bf2f68ULL) {
    mask64 = ConsumeBattleAllianceMask64();
    if (mask64 == 0ULL && mask_ptr) mask64 = *mask_ptr;
    if (mask_ptr) SetFactionMask64(mask_ptr, mask64);
  } else {
    mask64 = GetFactionMask64(mask_ptr);
  }
  if (mask64 == 0ULL) {
    mfmtw::qol::DiagLog("factions", "BattleAddAlliance empty mask ret_va=0x%llx",
                        static_cast<unsigned long long>(ret_va));
  }
  uint32_t low32 = static_cast<uint32_t>(mask64);
  const uint32_t a_idx = *reinterpret_cast<uint32_t*>(self + 0x1101cu);
  uint8_t* alliance = self + 0xa0u + static_cast<size_t>(a_idx) * 0x21e0u;

  GameFn<void (*)(void*, const uint32_t*, uint32_t)>(kFnBattleAllianceInitMask)(
      alliance, &low32, a_idx);
  SetFactionMask64(reinterpret_cast<const uint32_t*>(alliance + 0x04u), mask64);
  GameFn<void (*)(void*, void*)>(kFnBattleAllianceInitRest)(alliance, arg3);
  alliance[0] = static_cast<uint8_t>(arg4);
  *reinterpret_cast<uint32_t*>(self + 0x1101cu) = a_idx + 1u;

  auto* aff_new = reinterpret_cast<int32_t*>(self + kBattleNewAffOff);
  auto* aff_old = reinterpret_cast<int32_t*>(self + kBattleOldAffOff);
  for (uint32_t bit = 0; bit < 64u; ++bit) {
    if ((mask64 >> bit) & 1ULL) {
      aff_new[bit] = static_cast<int32_t>(a_idx);
      if (bit < 31u) {
        aff_old[bit] = static_cast<int32_t>(a_idx);
      }
    }
  }
  return a_idx;
}

// SETTLEMENT::UpdateCulturalLoyalty (0x1006a2cc0) — stock allocates uint32_t[31] on stack
// (-0xb0(%rbp)..-0x34(%rbp)), overflowing saved %rbx/%r13 for faction_id >= 31 -> SIGSEGV at 0x100470799.
std::array<uint8_t, 64> ComputeSettlementInfluence(const uint8_t* settlement) {
  uint32_t scores[64]{};
  uint32_t total = 0u;
  const uint32_t num_bldgs = *reinterpret_cast<const uint32_t*>(settlement + 0xf90u);
  auto get_bldg = GameFn<uint8_t* (*)(const void*, uint32_t)>(0x1001c9e90ULL);
  auto get_weight = GameFn<uint32_t (*)(void*)>(0x100220cc0ULL);
  for (uint32_t i = 0u; i < num_bldgs; ++i) {
    uint8_t* bldg = get_bldg(settlement + 0x790u, i);
    if (!bldg) continue;
    const uint32_t w = get_weight(bldg);
    total += w;
    const uint32_t creator_fac = *reinterpret_cast<const uint32_t*>(bldg + 0x68u);
    if (creator_fac < 64u) {
      scores[creator_fac] = (scores[creator_fac] + w) & 0xFFu;
    }
  }
  const uint32_t orig_fac = *reinterpret_cast<const uint32_t*>(settlement + 0x2a0u);
  if (total != 0u) {
    for (uint32_t f = 0u; f < 64u; ++f) {
      scores[f] = (scores[f] * 60u) / total;
    }
    if (orig_fac < 64u) {
      scores[orig_fac] = std::min(scores[orig_fac] + 40u, 100u);
    }
  } else if (orig_fac < 64u) {
    scores[orig_fac] = 100u;
  }
  std::array<uint8_t, 64> packed{};
  for (uint32_t f = 0u; f < 64u; ++f) {
    packed[f] = static_cast<uint8_t>(std::min(scores[f], 100u));
  }
  return packed;
}

void HookedSettlementUpdateInfluence(uint8_t* settlement) {
  if (!settlement) return;
  const std::array<uint8_t, 64> packed = ComputeSettlementInfluence(settlement);
  std::memcpy(settlement + 0x27cu, packed.data(), 31u);
  std::lock_guard<std::mutex> lock(g_settlement_influence_mu);
  g_settlement_influence[reinterpret_cast<uintptr_t>(settlement)] = packed;
}

void HookedSpyingInfoCtor(void* self) {
  {
    std::lock_guard<std::mutex> lock(g_spying_extra_mu);
    g_spying_extra.erase(reinterpret_cast<uintptr_t>(self));
  }
  g_orig_spying_info_ctor(self);
}

int32_t HookedSpyingSetRet(uint8_t* self, uint32_t fac_id, int32_t level) {
  const int32_t clamped = std::min(level, 3);
  const int32_t cur = SpyingGetLevel(self, fac_id);
  if (clamped > cur) {
    SpyingSetLevelRaw(self, fac_id, static_cast<int8_t>(clamped));
    return clamped;
  }
  return cur;
}

void HookedSpyingSetVoid(uint8_t* self, uint32_t fac_id, int32_t level) {
  const int32_t clamped = std::min(level, 3);
  if (clamped > SpyingGetLevel(self, fac_id)) {
    SpyingSetLevelRaw(self, fac_id, static_cast<int8_t>(clamped));
  }
}

int32_t HookedSpyingSetOrDefault(uint8_t* self, uint32_t fac_id, int32_t level) {
  int32_t clamped = std::min(level, 3);
  if (clamped == 0 && self) {
    auto** vtbl = *reinterpret_cast<uint8_t (***)(void*)>(self);
    clamped = static_cast<int32_t>(vtbl[0x30u / 8u](self));
  }
  const int32_t cur = SpyingGetLevel(self, fac_id);
  if (clamped > cur) {
    SpyingSetLevelRaw(self, fac_id, static_cast<int8_t>(clamped));
    return clamped;
  }
  return cur;
}

std::mutex g_carousel_masks_mu;
std::unordered_map<uintptr_t, uint64_t> g_carousel_masks;

uint64_t ReadCampaignMask64() {
  const uint8_t* camp = *GamePtr<const uint8_t*>(addr::kCampaignAliasPtr);
  if (!camp) return 0ULL;
  const uint32_t count = *reinterpret_cast<const uint32_t*>(camp + 0x438u);
  const auto* const* facs = reinterpret_cast<const uint8_t* const*>(camp + 0x20c00u);
  uint64_t mask = 0ULL;
  const uint32_t capped = std::min(count, 64u);
  for (uint32_t i = 0u; i < capped; ++i) {
    if (!facs[i]) continue;
    const uint32_t fid = *reinterpret_cast<const uint32_t*>(facs[i] + 0x168u);
    if (fid < 64u) mask |= (1ULL << fid);
  }
  return mask;
}

uint64_t GetCarouselMask64(const uint8_t* self) {
  if (!self) return 0ULL;
  {
    std::lock_guard<std::mutex> lock(g_carousel_masks_mu);
    const auto it = g_carousel_masks.find(reinterpret_cast<uintptr_t>(self));
    if (it != g_carousel_masks.end()) return it->second;
  }
  return static_cast<uint64_t>(*reinterpret_cast<const uint32_t*>(self + 0x2b8u));
}

uint32_t StepMask64(uint64_t mask, uint32_t cur, int dir) {
  if (mask == 0ULL) return cur;
  uint32_t pos = cur;
  for (uint32_t step = 0u; step < 64u; ++step) {
    if (dir < 0) {
      pos = (pos > 0u) ? (pos - 1u) : 63u;
    } else {
      pos = (pos + 1u) & 63u;
    }
    if ((mask & (1ULL << pos)) != 0ULL) return pos;
  }
  return cur;
}

int32_t GetFactionSymbolIconField(int32_t fid, size_t field_off) {
  uint32_t symbol_fac = static_cast<uint32_t>(fid);
  void* const camp = *GamePtr<void*>(addr::kCampaignAliasPtr);
  if (camp && symbol_fac < 64u) {
    if (uint8_t* fac = GameFn<uint8_t* (*)(void*, uint32_t)>(addr::kFnCampaignGetFaction)(
            camp, symbol_fac)) {
      symbol_fac = *reinterpret_cast<const uint32_t*>(fac + 0xc10u);
    }
  }
  const uint32_t fcount = *GamePtr<uint32_t>(addr::kFactionDb + 0x0cu);
  if (fcount == 0u) return -1;
  if (symbol_fac >= fcount) symbol_fac = 0u;
  const uint8_t* rec =
      GameFn<const uint8_t* (*)(uint32_t)>(addr::kFnGetFactionDbRecord)(symbol_fac);
  return rec ? *reinterpret_cast<const int32_t*>(rec + field_off) : -1;
}

int32_t HookedGetFactionSymbolIcon(int32_t fid) {
  return GetFactionSymbolIconField(fid, 0xf0u);
}

int32_t HookedGetFactionSymbolIcon2(int32_t fid) {
  return GetFactionSymbolIconField(fid, 0xf4u);
}

void HookedCarouselSetMask(uint8_t* self, const uint32_t* mask_ptr) {
  if (!self) return;
  uint64_t mask = mask_ptr ? GetFactionMask64(mask_ptr) : 0ULL;
  if (mask_ptr && (mask >> 32) == 0ULL) {
    const uint64_t camp_mask = ReadCampaignMask64();
    if ((camp_mask >> 32) != 0ULL &&
        (camp_mask & 0xffffffffULL) == static_cast<uint64_t>(*mask_ptr)) {
      mask = camp_mask;
    }
  }
  {
    std::lock_guard<std::mutex> lock(g_carousel_masks_mu);
    g_carousel_masks[reinterpret_cast<uintptr_t>(self)] = mask;
  }
  *reinterpret_cast<uint32_t*>(self + 0x2b8u) = static_cast<uint32_t>(mask);
  uint32_t cur = *reinterpret_cast<const uint32_t*>(self + 0x2b4u);
  if (mask != 0ULL && (cur >= 64u || (mask & (1ULL << cur)) == 0ULL)) {
    cur = StepMask64(mask, cur, -1);
    *reinterpret_cast<uint32_t*>(self + 0x2b4u) = cur;
  }
  auto** vtbl = *reinterpret_cast<void (***)(void*, uint32_t)>(self);
  vtbl[0x350u / 8u](self, cur);
}

void HookedCarouselOnButton(uint8_t* self, void* btn, int32_t event_type) {
  if (event_type != 1 || !self) return;
  void* const prev_btn = *reinterpret_cast<void**>(self + 0x2c0u);
  void* const next_btn = *reinterpret_cast<void**>(self + 0x2c8u);
  int dir = 0;
  if (btn == prev_btn) {
    dir = -1;
  } else if (btn == next_btn) {
    dir = 1;
  } else {
    return;
  }
  GameFn<void (*)(int32_t)>(addr::kFnUiPlayClickSound)(0xc3);
  const uint32_t cur = *reinterpret_cast<const uint32_t*>(self + 0x2b4u);
  const uint64_t mask = GetCarouselMask64(self);
  const uint32_t next_fid = StepMask64(mask, cur, dir);
  *reinterpret_cast<uint32_t*>(self + 0x2b4u) = next_fid;
  auto** vtbl = *reinterpret_cast<void (***)(void*, uint32_t)>(self);
  vtbl[0x350u / 8u](self, next_fid);
}

extern "C" {
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_carousel_populated = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_carousel_few = 0;
__attribute__((visibility("hidden"), used)) bool MfmtwCarouselPopulateNeighbors(
    uint8_t* self, uint32_t center_fid) {
  const uint64_t mask = GetCarouselMask64(self);
  if (__builtin_popcountll(mask) < 5) {
    return false;
  }
  auto assign_slot = [&](size_t off, uint32_t fid) {
    const int32_t icon = HookedGetFactionSymbolIcon(static_cast<int32_t>(fid));
    GameFn<void (*)(void*, void*, int32_t)>(addr::kFnUiIconAtlasAssign)(
        GamePtr<void>(addr::kUiIconAtlasGlobal), self + off, icon);
  };
  const uint32_t p1 = StepMask64(mask, center_fid, -1);
  const uint32_t p2 = StepMask64(mask, p1, -1);
  const uint32_t n1 = StepMask64(mask, center_fid, 1);
  const uint32_t n2 = StepMask64(mask, n1, 1);
  assign_slot(0x150u, p1);
  assign_slot(0x100u, p2);
  assign_slot(0x1f0u, n1);
  assign_slot(0x240u, n2);
  return true;
}
}  // extern "C"

__attribute__((naked)) void StubCarouselPopulateNeighbors() {
  __asm__ volatile(
      "movq %rbx, %rdi\n"
      "movl %r15d, %esi\n"
      "callq _MfmtwCarouselPopulateNeighbors\n"
      "testb %al, %al\n"
      "je 1f\n"
      "jmpq *_g_mfmtw_ret_carousel_populated(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_carousel_few(%rip)\n");
}

HookStats ApplyExtendedFactionsPatches() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  // Each unit's 0x140-byte render record has only 31 sprite pointers at +0x28.
  // The lookup above this branch already resolved the *real* faction's sprite.
  // Use the existing broadcast path (sentinel 31) for all higher IDs as well.
  // Otherwise UNIT+0x58+0x28+35*8 overwrites the officer vector at +0x198.
  // The same routine also fills the officer, mount and secondary records.
  {
    static constexpr uint8_t kSpriteNotSentinel[6] = {0x0f, 0x85, 0xba, 0x00, 0x00, 0x00};
    static constexpr uint8_t kSpriteBelow31[6] = {0x0f, 0x82, 0xba, 0x00, 0x00, 0x00};
    record(PatchBytes(0x1002a1decULL, kSpriteNotSentinel, kSpriteBelow31, 6u,
                      "UnitSpriteBoundedWrite"));
  }

  // STRAT_BANNERS. The parser adds four symbols per texture. Entry 31 in
  // the inline table aliases the first rebel symbol (+0x3c4). Keep the
  // separate rebel base and use the same expanded table in both draw passes.
  {
    alignas(16) static uint8_t faction_symbols[64 * 0x1c]{};
    const uintptr_t table = reinterpret_cast<uintptr_t>(faction_symbols);
    // movabs table,r13/r14/r12, then replay the second displaced instruction.
    static constexpr uint8_t kBannerParse[7] = {0x4c,0x8d,0x6b,0x60,0x45,0x31,0xe4};
    static constexpr uint8_t kBannerDraw[11] = {0x4d,0x8d,0x72,0x60,0x49,0x8d,0x82,0xc4,3,0,0};
    static constexpr uint8_t kBannerDraw2[11] = {0x4d,0x8d,0x62,0x60,0x49,0x8d,0x8a,0xc4,3,0,0};
    uint8_t load[14] = {0x49,0xbd,0,0,0,0,0,0,0,0,0x45,0x31,0xe4,0xc3};
    uint8_t draw[18] = {0x49,0xbe,0,0,0,0,0,0,0,0,0x49,0x8d,0x82,0xc4,3,0,0,0xc3};
    uint8_t draw2[18] = {0x49,0xbc,0,0,0,0,0,0,0,0,0x49,0x8d,0x8a,0xc4,3,0,0,0xc3};
    for (uint8_t* code : {load, draw, draw2}) std::memcpy(code + 2, &table, sizeof(table));
    const bool relocated = InstallCallPatch(0x100bdae6fULL, sizeof(kBannerParse), kBannerParse,
                                             load, sizeof(load), "BannerParse64");
    record(relocated);
    if (relocated) {
      record(InstallCallPatch(0x100bdcb4bULL, sizeof(kBannerDraw), kBannerDraw,
                              draw, sizeof(draw), "BannerDraw64"));
      record(InstallCallPatch(0x100bdeaf4ULL, sizeof(kBannerDraw2), kBannerDraw2,
                              draw2, sizeof(draw2), "BannerDraw64Alt"));
      // r12d is always a multiple of four. Allow the last full quartet at
      // 60, then stop at 64. The stock special case for 30 is unreachable.
      static constexpr uint8_t kBannerLimit[4] = {0x41,0x83,0xfc,0x1f};
      static constexpr uint8_t kBannerLimit64[4] = {0x41,0x83,0xfc,0x40};
      static constexpr uint8_t kBannerTail[4] = {0x41,0x83,0xfc,0x1c};
      static constexpr uint8_t kBannerTail64[4] = {0x41,0x83,0xfc,0x3f};
      record(PatchBytes(0x100bdaef1ULL, kBannerLimit, kBannerLimit64, 4u, "BannerLimit64"));
      record(PatchBytes(0x100bdaf4aULL, kBannerTail, kBannerTail64, 4u, "BannerTail64"));
    }
  }

  // 1. Verify Phase 5A raised FACTION_DB cap (0x1e -> 0x3f) & install sentinel-31 guard
  {
    const uint8_t cur_cap = *GamePtr<uint8_t>(addr::kPatchFactionCap + 6u);
    if (cur_cap == 0x3fu) {
      ++stats.installed;
    } else {
      std::fprintf(stderr,
                   "[ironcrown-feral][factions] expected Phase 5A FactionDbCap (0x3f) at 0x%llx "
                   "(got 0x%02x)\n",
                   static_cast<unsigned long long>(addr::kPatchFactionCap), cur_cap);
      ++stats.failed;
    }

    g_mfmtw_ret_faction_sentinel = static_cast<uint64_t>(GameAddr(kRetFactionDbSentinel31));
    static constexpr uint8_t kMidSentinel[15] = {
        0x4c, 0x89, 0xff, 0xe8, 0xb0, 0x29, 0x00, 0x00,
        0x44, 0x89, 0xb5, 0xf8, 0xfd, 0xff, 0xff};
    record(InstallMidFunctionJump(kMidFactionDbSentinel31, sizeof(kMidSentinel), kMidSentinel,
                                  reinterpret_cast<void*>(&StubFactionDbSentinel31),
                                  "FactionDbSentinel31"));
  }

  // 1b. Front-end descr_strat preview: stack WORLD_INFO -> heap 64-slot WORLD_INFO.
  {
    g_mfmtw_ret_ui_strat_preview = static_cast<uint64_t>(GameAddr(0x1006f889eULL));
    static constexpr uint8_t kUiPreview[31] = {
        0x4c, 0x8d, 0xa5, 0x80, 0xf6, 0xff, 0xff, 0x4c, 0x89, 0xe7, 0xe8,
        0xf2, 0xff, 0xec, 0xff, 0x4c, 0x89, 0xe7, 0x4c, 0x89, 0xfe, 0xba,
        0x01, 0x00, 0x00, 0x00, 0xe8, 0x72, 0x0d, 0xed, 0xff};
    record(InstallMidFunctionJump(0x1006f887fULL, sizeof(kUiPreview), kUiPreview,
                                  reinterpret_cast<void*>(&StubUiReadStratPreview),
                                  "UiStratPreviewHeapWorldInfo"));
  }
  {
    // 1c. Strat terrain manager per-faction colour tables: cap at 31 (see StubTerrainFactionColourCap).
    g_mfmtw_ret_terrain_fac_colours = GameAddr(0x100b0e41bULL);
    static constexpr uint8_t kTerrainColLoop[14] = {0x49, 0xff, 0xc6, 0x41, 0x8b, 0x47, 0x0c,
                                                    0x49, 0x83, 0xc4, 0x44, 0x49, 0x39, 0xc6};
    record(InstallMidFunctionJump(0x100b0e40dULL, 14, kTerrainColLoop,
                                  reinterpret_cast<void*>(&StubTerrainFactionColourCap),
                                  "TerrainFactionColourCap31"));
  }
  {
    // 1d. Per-faction overlay manager: 31-slot child table @+0x388 -> 64 slots @+0x498.
    g_mfmtw_ret_fac_overlay_alloc = GameAddr(0x10005dbbbULL);
    static constexpr uint8_t kAlloc[16] = {0xbf, 0x98, 0x04, 0x00, 0x00, 0xe8, 0x24, 0xe9,
                                           0x9e, 0x01, 0x49, 0x89, 0xc4, 0x48, 0x89, 0xc7};
    const bool alloc_ok = InstallMidFunctionJump(0x10005dbabULL, sizeof(kAlloc), kAlloc,
                                                 reinterpret_cast<void*>(&StubFacOverlayAlloc),
                                                 "FacOverlayMgrAlloc0x698");
    record(alloc_ok);
    if (alloc_ok) {
      static constexpr uint64_t kFacOverlaySites[] = {
          0x10005c262ULL, 0x10005c330ULL, 0x10005c346ULL, 0x10005c490ULL,
          0x10005c4a6ULL, 0x10005c5feULL, 0x10005c65eULL, 0x10005ce2eULL,
          0x10005ce44ULL, 0x10005d1ebULL, 0x10005d2ddULL, 0x10005d2f6ULL,
          0x10005d3a4ULL, 0x10005d3b9ULL, 0x10005d7e0ULL, 0x10005d7faULL};
      static constexpr uint8_t kOldDisp[4] = {0x88, 0x03, 0x00, 0x00};
      static constexpr uint8_t kNewDisp[4] = {0x98, 0x04, 0x00, 0x00};
      for (size_t i = 0; i < sizeof(kFacOverlaySites) / sizeof(kFacOverlaySites[0]); ++i) {
        record(PatchBytes(kFacOverlaySites[i], kOldDisp, kNewDisp, 4u, "FacOverlayMgrTableDisp"));
      }
      // Same table seen through the secondary base (this+0x20) in the two destructors.
      static constexpr uint64_t kFacOverlaySubSites[] = {0x10005c3e0ULL, 0x10005c3f6ULL,
                                                         0x10005c550ULL, 0x10005c566ULL};
      static constexpr uint8_t kOldSubDisp[4] = {0x68, 0x03, 0x00, 0x00};
      static constexpr uint8_t kNewSubDisp[4] = {0x78, 0x04, 0x00, 0x00};
      for (size_t i = 0; i < sizeof(kFacOverlaySubSites) / sizeof(kFacOverlaySubSites[0]); ++i) {
        record(PatchBytes(kFacOverlaySubSites[i], kOldSubDisp, kNewSubDisp, 4u,
                          "FacOverlayMgrTableDispSub"));
      }
    }
  }
  {
    // 1e. Campaign per-faction child list (ctor 0x10005ba70, vtable 0x101dd7fd0, 0x1d0 bytes from
    // 0x10005dbcf; held at overlay-owner +0x3f0): 31-slot table @+0xd0 (count @+0x1c8) filled per
    // CAMPAIGN faction (0x10005bc30 loops CAMPAIGN+0x438) -> with >31 campaign factions it wrote
    // past the heap block; readers (0x10005eae1) then crashed on garbage (TESTWUP, 34 factions).
    // Allocate 0x3d0 zeroed bytes and move the table to +0x1d0 (64 slots).
    static constexpr uint8_t kSizeOld[4] = {0xd0, 0x01, 0x00, 0x00};
    static constexpr uint8_t kSizeNew[4] = {0xd0, 0x03, 0x00, 0x00};
    static constexpr uint8_t kNewCall[5] = {0xe8, 0x00, 0xe9, 0x9e, 0x01};
    uint8_t stub[12] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
    const uint64_t fn = reinterpret_cast<uint64_t>(&MfmtwOperatorNewZeroed);
    std::memcpy(stub + 2, &fn, sizeof(fn));
    const bool size_ok = PatchBytes(0x10005dbd0ULL, kSizeOld, kSizeNew, 4u, "CampFacChildListSize");
    record(size_ok);
    const bool call_ok = size_ok && InstallCallPatch(0x10005dbd4ULL, sizeof(kNewCall), kNewCall, stub,
                                                     sizeof(stub), "CampFacChildListZeroAlloc");
    record(call_ok);
    if (call_ok) {
      static constexpr uint64_t kCampChildSites[] = {
          0x10005bd58ULL, 0x10005bd6dULL, 0x10005bda2ULL, 0x10005be0aULL,
          0x10005eae5ULL, 0x10005ecefULL, 0x10005edcaULL, 0x10005f11eULL};
      static constexpr uint8_t kOldD0[4] = {0xd0, 0x00, 0x00, 0x00};
      static constexpr uint8_t kNewD0[4] = {0xd0, 0x01, 0x00, 0x00};
      for (size_t i = 0; i < sizeof(kCampChildSites) / sizeof(kCampChildSites[0]); ++i) {
        record(PatchBytes(kCampChildSites[i], kOldD0, kNewD0, 4u, "CampFacChildListDisp"));
      }
      // 0x10005bf80 walks the same table as base + r13*8 with r13 = 0x1a .. (0xd0/8).
      static constexpr uint8_t kOldStart[6] = {0x41, 0xbd, 0x1a, 0x00, 0x00, 0x00};
      static constexpr uint8_t kNewStart[6] = {0x41, 0xbd, 0x3a, 0x00, 0x00, 0x00};
      record(PatchBytes(0x10005bfa7ULL, kOldStart, kNewStart, 6u, "CampFacChildListWalkStart"));
      static constexpr uint8_t kOldBias[4] = {0x49, 0x8d, 0x75, 0xe7};
      static constexpr uint8_t kNewBias[4] = {0x49, 0x8d, 0x75, 0xc7};
      record(PatchBytes(0x10005bfdbULL, kOldBias, kNewBias, 4u, "CampFacChildListWalkBias"));
    }
  }
  {
    // 1f. Strat model per-faction textures: no writes past fid 30, readers clamp to the default.
    g_mfmtw_ret_model_tex_used_ok = GameAddr(0x10084d467ULL);
    g_mfmtw_ret_model_tex_used_skip = GameAddr(0x10084d63dULL);
    static constexpr uint8_t kTexUsedChk[22] = {
        0x44, 0x89, 0xe0, 0x48, 0x03, 0x85, 0xc0, 0xfc, 0xff, 0xff, 0x41,
        0x83, 0xfc, 0x1f, 0x48, 0x0f, 0x44, 0x85, 0xe0, 0xfb, 0xff, 0xff};
    record(InstallMidFunctionJump(0x10084d451ULL, sizeof(kTexUsedChk), kTexUsedChk,
                                  reinterpret_cast<void*>(&StubModelTexUsedCheck),
                                  "StratModelTexUsedCheckCap31"));

    g_mfmtw_ret_model_tex_write = GameAddr(0x10084d62fULL);
    g_mfmtw_ret_model_tex_read1 = GameAddr(0x100576a3dULL);
    g_mfmtw_ret_model_tex_read2 = GameAddr(0x100576bceULL);
    g_mfmtw_ret_model_tex_read2_none = GameAddr(0x100576c08ULL);
    static constexpr uint8_t kTexWrite[19] = {0x44, 0x89, 0xe0, 0x48, 0x8b, 0x8d, 0xc8,
                                              0xfc, 0xff, 0xff, 0x44, 0x89, 0x2c, 0xc1,
                                              0x44, 0x89, 0x7c, 0xc1, 0x04};
    record(InstallMidFunctionJump(0x10084d61cULL, sizeof(kTexWrite), kTexWrite,
                                  reinterpret_cast<void*>(&StubModelTexWrite),
                                  "StratModelTexWriteCap31"));
    static constexpr uint8_t kTexRead1[17] = {0x8b, 0x80, 0x68, 0x01, 0x00, 0x00, 0x8b, 0x5c, 0xc3,
                                              0x68, 0x48, 0x8b, 0xbd, 0x78, 0xff, 0xff, 0xff};
    record(InstallMidFunctionJump(0x100576a2cULL, sizeof(kTexRead1), kTexRead1,
                                  reinterpret_cast<void*>(&StubModelTexRead1),
                                  "StratModelTexRead1Clamp"));
    static constexpr uint8_t kTexRead2[14] = {0x43, 0x8b, 0x44, 0x34, 0x28, 0x8b, 0x5c,
                                              0xc3, 0x68, 0x83, 0xfb, 0xff, 0x74, 0x3a};
    record(InstallMidFunctionJump(0x100576bc0ULL, sizeof(kTexRead2), kTexRead2,
                                  reinterpret_cast<void*>(&StubModelTexRead2),
                                  "StratModelTexRead2Clamp"));
  }

  // 1c. Frontend UI >31 factions: expand UIP_SELECT_FACTION_MAP widgets (0x130 -> 0x238),
  //     grow CA_DISPLAY::SURFACE arena buffers, and relocate the 31-faction icon/art
  //     cache in .bss (0x103f28150..0x103f28f48) so mods like TESTWUP_Enhanced (39 factions)
  //     do not smash adjacent UI globals on boot or SURFACE trailers on campaign select.
  {
    static constexpr uint8_t kOldUipMapSize[5] = {0xbf, 0x30, 0x01, 0x00, 0x00};
    static constexpr uint8_t kNewUipMapSize[5] = {0xbf, 0x38, 0x02, 0x00, 0x00};
    record(PatchBytes(0x10037a138ULL, kOldUipMapSize, kNewUipMapSize, 5u,
                      "UIP_SELECT_FACTION_MAP_alloc_a"));
    record(PatchBytes(0x10037a184ULL, kOldUipMapSize, kNewUipMapSize, 5u,
                      "UIP_SELECT_FACTION_MAP_alloc_b"));

    static constexpr uint8_t kOldSurf0[5] = {0xbe, 0x00, 0x50, 0x00, 0x00};
    static constexpr uint8_t kNewSurf0[5] = {0xbe, 0x00, 0x00, 0x01, 0x00};
    static constexpr uint8_t kOldSurf12[5] = {0xbe, 0x50, 0xd7, 0x00, 0x00};
    static constexpr uint8_t kNewSurf12[5] = {0xbe, 0x00, 0x00, 0x02, 0x00};
    record(PatchBytes(0x10048daa8ULL, kOldSurf0, kNewSurf0, 5u, "SurfaceArena0"));
    record(PatchBytes(0x10048dac9ULL, kOldSurf12, kNewSurf12, 5u, "SurfaceArena1"));
    record(PatchBytes(0x10048daeaULL, kOldSurf12, kNewSurf12, 5u, "SurfaceArena2"));

    if (!g_ext_frontend_icons) {
      g_ext_frontend_icons = static_cast<ExtFrontendFactionIcons*>(
          AllocNearDataSlab(sizeof(ExtFrontendFactionIcons)));
    }
    if (g_ext_frontend_icons) {
      const uintptr_t icons_base = reinterpret_cast<uintptr_t>(g_ext_frontend_icons->fac_icons);
      const uintptr_t fb_base = reinterpret_cast<uintptr_t>(g_ext_frontend_icons->fac_icons_fb);
      const uintptr_t special_base =
          reinterpret_cast<uintptr_t>(g_ext_frontend_icons->fac_special_art);
      const uintptr_t special_fb =
          reinterpret_cast<uintptr_t>(&g_ext_frontend_icons->fac_special_art_fb);
      const uintptr_t map_base = reinterpret_cast<uintptr_t>(g_ext_frontend_icons->fac_map_art);
      const uintptr_t map_fb =
          reinterpret_cast<uintptr_t>(&g_ext_frontend_icons->fac_map_art_fb);

      static constexpr uint8_t kPfxLeaR15[3] = {0x4c, 0x8d, 0x3d};
      static constexpr uint8_t kPfxMovaps[3] = {0x0f, 0x29, 0x05};
      static constexpr uint8_t kPfxLeaRcx[3] = {0x48, 0x8d, 0x0d};
      static constexpr uint8_t kPfxMovRcx[3] = {0x48, 0x89, 0x0d};
      static constexpr uint8_t kPfxLeaRdi[3] = {0x48, 0x8d, 0x3d};
      static constexpr uint8_t kPfxLeaRsi[3] = {0x48, 0x8d, 0x35};

      record(PatchRipDisp32ToAddr(0x100a0d5a7ULL, 3, 7, kPfxLeaR15, 3, 0x103f28150ULL,
                                   icons_base, "UiFacIcons_init_base"));
      record(PatchRipDisp32ToAddr(0x100a0d6a0ULL, 3, 7, kPfxMovaps, 3, 0x103f28cf0ULL,
                                   fb_base + 0x00u, "UiFacIcons_fb0"));
      record(PatchRipDisp32ToAddr(0x100a0d74dULL, 3, 7, kPfxMovaps, 3, 0x103f28d00ULL,
                                   fb_base + 0x10u, "UiFacIcons_fb1"));
      record(PatchRipDisp32ToAddr(0x100a0d7faULL, 3, 7, kPfxMovaps, 3, 0x103f28d10ULL,
                                   fb_base + 0x20u, "UiFacIcons_fb2"));
      record(PatchRipDisp32ToAddr(0x100a0d8a7ULL, 3, 7, kPfxMovaps, 3, 0x103f28d20ULL,
                                   fb_base + 0x30u, "UiFacIcons_fb3"));
      record(PatchRipDisp32ToAddr(0x100a0d954ULL, 3, 7, kPfxMovaps, 3, 0x103f28d30ULL,
                                   fb_base + 0x40u, "UiFacIcons_fb4"));
      record(PatchRipDisp32ToAddr(0x100a0da01ULL, 3, 7, kPfxMovaps, 3, 0x103f28d40ULL,
                                   fb_base + 0x50u, "UiFacIcons_fb5"));
      record(PatchRipDisp32ToAddr(0x100a0da4fULL, 3, 7, kPfxLeaRcx, 3, 0x103f28d50ULL,
                                   special_base, "UiFacSpecial_init"));
      record(PatchRipDisp32ToAddr(0x100a0da9fULL, 3, 7, kPfxLeaRcx, 3, 0x103f28e50ULL,
                                   map_base, "UiFacMap_init"));
      record(PatchRipDisp32ToAddr(0x100a0dacfULL, 3, 7, kPfxLeaRcx, 3, 0x103f28d50ULL,
                                   special_base, "UiFacSpecial_fb_src"));
      record(PatchRipDisp32ToAddr(0x100a0dadaULL, 3, 7, kPfxMovRcx, 3, 0x103f28e48ULL,
                                   special_fb, "UiFacSpecial_fb_dst"));
      record(PatchRipDisp32ToAddr(0x100a0dae1ULL, 3, 7, kPfxLeaRcx, 3, 0x103f28e50ULL,
                                   map_base, "UiFacMap_fb_src"));
      record(PatchRipDisp32ToAddr(0x100a0daecULL, 3, 7, kPfxMovRcx, 3, 0x103f28f48ULL,
                                   map_fb, "UiFacMap_fb_dst"));
      record(PatchRipDisp32ToAddr(0x100a0dd40ULL, 3, 7, kPfxLeaRdi, 3, 0x103f28150ULL,
                                   icons_base, "UiFacIcons_clr"));
      record(PatchRipDisp32ToAddr(0x100a0dd50ULL, 3, 7, kPfxLeaRdi, 3, 0x103f28d50ULL,
                                   special_base, "UiFacSpecial_clr"));
      record(PatchRipDisp32ToAddr(0x100a0dd5fULL, 3, 7, kPfxLeaRdi, 3, 0x103f28e50ULL,
                                   map_base, "UiFacMap_clr"));
      record(PatchRipDisp32ToAddr(0x100a0df44ULL, 3, 7, kPfxLeaRsi, 3, 0x103f28150ULL,
                                   icons_base, "UiFacIcons_draw"));
      record(PatchRipDisp32ToAddr(0x100a0e1d5ULL, 3, 7, kPfxLeaRcx, 3, 0x103f28d50ULL,
                                   special_base, "UiFacSpecial_get"));
      record(PatchRipDisp32ToAddr(0x100a0e2abULL, 3, 7, kPfxLeaRcx, 3, 0x103f28150ULL,
                                   icons_base, "UiFacIcons_get"));
      record(PatchRipDisp32ToAddr(0x100a0e361ULL, 3, 7, kPfxLeaRcx, 3, 0x103f28e50ULL,
                                   map_base, "UiFacMap_get"));
    } else {
      ++stats.failed;
    }

    static constexpr uint8_t kOldUiFacGetCap[5] = {0x83, 0xf8, 0x1e, 0x7f, 0x39};
    static constexpr uint8_t kNewUiFacGetCap[5] = {0x83, 0xf8, 0x1f, 0x74, 0x39};
    record(PatchBytes(0x100a0e284ULL, kOldUiFacGetCap, kNewUiFacGetCap, 5u,
                      "UiFacIcons_get_fid64"));

    static constexpr uint8_t kPreGetFacSym1[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x89,
        0xfb, 0x48, 0x8d, 0x05, 0x50, 0xf1, 0x3e, 0x03};
    record(InstallDetour(addr::kFnGetFactionSymbolIcon, 16, kPreGetFacSym1,
                         sizeof(kPreGetFacSym1),
                         reinterpret_cast<void*>(&HookedGetFactionSymbolIcon), nullptr,
                         "GetFactionSymbolIcon"));

    static constexpr uint8_t kPreGetFacSym2[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x89,
        0xfb, 0x48, 0x8d, 0x05, 0x00, 0xf1, 0x3e, 0x03};
    record(InstallDetour(addr::kFnGetFactionSymbolIcon2, 16, kPreGetFacSym2,
                         sizeof(kPreGetFacSym2),
                         reinterpret_cast<void*>(&HookedGetFactionSymbolIcon2), nullptr,
                         "GetFactionSymbolIcon2"));

    static constexpr uint8_t kPreCarouselOnBtn[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x83,
        0xfa, 0x01, 0x75, 0x15, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnCarouselOnButton, 14, kPreCarouselOnBtn,
                         sizeof(kPreCarouselOnBtn),
                         reinterpret_cast<void*>(&HookedCarouselOnButton), nullptr,
                         "Carousel::OnButton"));

    static constexpr uint8_t kPreCarouselSetMask[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x8b, 0x06, 0x89, 0x87, 0xb8,
        0x02, 0x00, 0x00, 0x8b, 0x8f, 0xb4, 0x02, 0x00, 0x00};
    record(InstallDetour(addr::kFnCarouselSetMask, 18, kPreCarouselSetMask,
                         sizeof(kPreCarouselSetMask),
                         reinterpret_cast<void*>(&HookedCarouselSetMask), nullptr,
                         "Carousel::SetMask"));

    g_mfmtw_ret_carousel_populated = GameAddr(0x1001e454aULL);
    g_mfmtw_ret_carousel_few = GameAddr(0x1001e46c8ULL);
    static constexpr uint8_t kMidCarouselNeighbors[15] = {
        0x8b, 0x83, 0xb8, 0x02, 0x00, 0x00, 0x48, 0x85,
        0xc0, 0x0f, 0x84, 0xda, 0x02, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidCarouselPopulateNeighbors,
                                  sizeof(kMidCarouselNeighbors), kMidCarouselNeighbors,
                                  reinterpret_cast<void*>(&StubCarouselPopulateNeighbors),
                                  "Carousel::PopulateNeighbors"));
  }

  // 2. 64-bit FACTION_MASK primitives
  {
    static constexpr uint8_t kPreSingle[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf1, 0xb8,
        0x01, 0x00, 0x00, 0x00, 0x48, 0xd3, 0xe0};
    record(InstallDetour(kFnFactionMaskSetSingleOrAll, 14, kPreSingle, sizeof(kPreSingle),
                         reinterpret_cast<void*>(&HookedFactionMaskSetSingleOrAll), nullptr,
                         "FactionMask::SetSingleOrAll"));

    static constexpr uint8_t kPreInvert[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x8d, 0x05, 0x85,
        0x02, 0x85, 0x03, 0x0f, 0xb6, 0x48, 0x0c};
    record(InstallDetour(kFnFactionMaskInvert, 15, kPreInvert, sizeof(kPreInvert),
                         reinterpret_cast<void*>(&HookedFactionMaskInvert), nullptr,
                         "FactionMask::Invert"));

    static constexpr uint8_t kPreFirst[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x8b, 0x17, 0xb8, 0x1f,
        0x00, 0x00, 0x00, 0x48, 0x85, 0xd2, 0x74, 0x33};
    record(InstallDetour(kFnFactionMaskFirst, 16, kPreFirst, sizeof(kPreFirst),
                         reinterpret_cast<void*>(&HookedFactionMaskFirst), nullptr,
                         "FactionMask::First"));
  }

  // 3. WORLD_INFO relocations (49 entries) + 64-slot lifecycle/readers
  {
    for (size_t i = 0; i < relocs::kWorldInfoRelocsCount; ++i) {
      const auto& e = relocs::kWorldInfoRelocs[i];
      record(PatchBytes(e.patch_va, reinterpret_cast<const uint8_t*>(&e.expected_u32),
                        reinterpret_cast<const uint8_t*>(&e.new_u32), 4u, "WorldInfoReloc"));
    }

    static constexpr uint8_t kOldWiChk[3] = {0x83, 0xf8, 0x1f};
    static constexpr uint8_t kNewWiChk[3] = {0x83, 0xf8, 0x40};
    record(PatchBytes(kPatchWiCheck1, kOldWiChk, kNewWiChk, 3u, "WorldInfoCheck1"));
    record(PatchBytes(kPatchWiCheck2, kOldWiChk, kNewWiChk, 3u, "WorldInfoCheck2"));

    static constexpr uint8_t kPreWiInit[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53,
        0x50, 0x48, 0x89, 0xfb, 0xe8, 0x6e, 0xd3, 0xff, 0xff};
    record(InstallDetour(kFnWorldInfoInitSlots, 18, kPreWiInit, sizeof(kPreWiInit),
                         reinterpret_cast<void*>(&HookedWorldInfoInitSlots), nullptr,
                         "WORLD_INFO::InitSlots"));

    static constexpr uint8_t kPreWiReset[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48,
        0x89, 0xfb, 0x66, 0xc7, 0x07, 0x00, 0x00};
    record(InstallDetour(kFnWorldInfoReset, 14, kPreWiReset, sizeof(kPreWiReset),
                         reinterpret_cast<void*>(&HookedWorldInfoReset),
                         reinterpret_cast<void**>(&g_orig_world_info_reset),
                         "WORLD_INFO::Reset"));

    static constexpr uint8_t kPreWiPlayable[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x28};
    record(InstallDetour(kFnWorldInfoReadPlayable, 17, kPreWiPlayable, sizeof(kPreWiPlayable),
                         reinterpret_cast<void*>(&HookedWorldInfoReadPlayable),
                         reinterpret_cast<void**>(&g_orig_wi_read_playable),
                         "WORLD_INFO::ReadPlayableList"));

    static constexpr uint8_t kPreWiFacCamp[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xd3};
    record(InstallDetour(kFnWorldInfoReadFactionCamp, 17, kPreWiFacCamp, sizeof(kPreWiFacCamp),
                         reinterpret_cast<void*>(&HookedWorldInfoReadFactionCamp),
                         reinterpret_cast<void**>(&g_orig_wi_read_fac_camp),
                         "WORLD_INFO::ReadFactionCamp"));
  }

  // 3b. Frontend campaign faction picker (64 factions)
  {
    static constexpr uint8_t kOldBtnCap[3] = {0x83, 0xf8, 0x1f};
    static constexpr uint8_t kNewBtnCap[3] = {0x83, 0xf8, 0x40};
    record(PatchBytes(kPatchUiFacBtnCtorCap1, kOldBtnCap, kNewBtnCap, 3u,
                      "UiSelectFacBtn_CtorCap1"));
    record(PatchBytes(kPatchUiFacBtnCtorCap2, kOldBtnCap, kNewBtnCap, 3u,
                      "UiSelectFacBtn_CtorCap2"));

    static constexpr uint8_t kOldCtrlCap[4] = {0x49, 0x83, 0xff, 0x1f};
    static constexpr uint8_t kNewCtrlCap[4] = {0x49, 0x83, 0xff, 0x40};
    record(PatchBytes(kPatchUiFacCtrlRebuildCap, kOldCtrlCap, kNewCtrlCap, 4u,
                      "UiCampFacSelectCtrl_RebuildCap"));

    static constexpr uint8_t kPreUiFacBtnUpdate[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89,
        0xfb, 0x8b, 0x4f, 0x34, 0x83, 0xf9, 0x1f};
    record(InstallDetour(kFnUiFacBtnUpdate, 15, kPreUiFacBtnUpdate, sizeof(kPreUiFacBtnUpdate),
                         reinterpret_cast<void*>(&HookedUiSelectFactionButtonUpdate), nullptr,
                         "UI_SELECT_FACTION_BUTTON::update"));

    static constexpr uint8_t kPreUiFacBtnClick[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x83,
        0xec, 0x10, 0x48, 0x8d, 0x05, 0x62, 0x34, 0x01, 0x03};
    record(InstallDetour(kFnUiFacBtnOnClick, 18, kPreUiFacBtnClick, sizeof(kPreUiFacBtnClick),
                         reinterpret_cast<void*>(&HookedUiSelectFactionButtonOnClick), nullptr,
                         "UI_SELECT_FACTION_BUTTON::on_click"));

    static constexpr uint8_t kPreNextFac[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x8b, 0x0d, 0x5e, 0x79,
        0xc9, 0x01, 0x8d, 0x51, 0x01, 0x31, 0xc0};
    record(InstallDetour(kFnFrontendNextFaction, 15, kPreNextFac, sizeof(kPreNextFac),
                         reinterpret_cast<void*>(&HookedFrontendNextFaction), nullptr,
                         "Frontend_NextFaction"));

    static constexpr uint8_t kPrePrevFac[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x8b, 0x05, 0xde, 0x78,
        0xc9, 0x01, 0x8d, 0x48, 0xfe, 0x8d, 0x50, 0x1d};
    record(InstallDetour(kFnFrontendPrevFaction, 16, kPrePrevFac, sizeof(kPrePrevFac),
                         reinterpret_cast<void*>(&HookedFrontendPrevFaction), nullptr,
                         "Frontend_PrevFaction"));
  }

  const HookStats header = InstallCampaignHeaderChecks();
  stats.installed += header.installed;
  stats.failed += header.failed;

  // 4. CAMPAIGN relocations + DIPLOMACY_MATRIX 64x64 + CAMPAIGN lifecycle
  {
    for (size_t i = 0; i < relocs::kCampaignRelocsCount; ++i) {
      const auto& e = relocs::kCampaignRelocs[i];
      record(PatchBytes(e.patch_va, reinterpret_cast<const uint8_t*>(&e.expected_u32),
                        reinterpret_cast<const uint8_t*>(&e.new_u32), 4u, "CampaignReloc"));
    }

    for (size_t i = 0; i < relocs::kMatrix1CallSitesCount; ++i) {
      const auto& s = relocs::kMatrix1CallSites[i];
      record(InstallCallPatch(s.patch_va, s.insn_len, s.expected, s.stub, s.stub_len,
                              "Matrix1Stride"));
    }

    static constexpr uint8_t kOldTurn1[4] = {0x49, 0x83, 0xff, 0x1f};
    static constexpr uint8_t kNewTurn1[4] = {0x49, 0x83, 0xff, 0x40};
    record(PatchBytes(kPatchDiplTurnBound1, kOldTurn1, kNewTurn1, 4u, "DiplTurnBound1"));

    static constexpr uint8_t kOldTurn2[4] = {0x48, 0x83, 0xfb, 0x1f};
    static constexpr uint8_t kNewTurn2[4] = {0x48, 0x83, 0xfb, 0x40};
    record(PatchBytes(kPatchDiplTurnBound2, kOldTurn2, kNewTurn2, 4u, "DiplTurnBound2"));

    static constexpr uint8_t kOldCampLoop[4] = {0x49, 0x83, 0xfe, 0x1f};
    static constexpr uint8_t kNewCampLoop[4] = {0x49, 0x83, 0xfe, 0x40};
    record(PatchBytes(kPatchCampFacLoopBound, kOldCampLoop, kNewCampLoop, 4u,
                      "CampaignFacLoopBound64"));

    static constexpr uint8_t kPreDiplCtor[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48,
        0x89, 0xfb, 0xbe, 0x04, 0x0f, 0x00, 0x00};
    record(InstallDetour(kFnDiplomacyCtor, 14, kPreDiplCtor, sizeof(kPreDiplCtor),
                         reinterpret_cast<void*>(&HookedDiplomacyCtor), nullptr,
                         "DIPLOMACY_MATRIX::ctor"));

    static constexpr uint8_t kPreDiplSaveLoad[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x50, 0x48, 0x89, 0xf3, 0x49, 0x89, 0xfe};
    record(InstallDetour(kFnDiplomacySave, 16, kPreDiplSaveLoad, sizeof(kPreDiplSaveLoad),
                         reinterpret_cast<void*>(&HookedDiplomacySave), nullptr,
                         "DIPLOMACY_MATRIX::Save"));
    record(InstallDetour(kFnDiplomacyLoad, 16, kPreDiplSaveLoad, sizeof(kPreDiplSaveLoad),
                         reinterpret_cast<void*>(&HookedDiplomacyLoad), nullptr,
                         "DIPLOMACY_MATRIX::Load"));

    // 6 unrolled 31-faction DIPLOMACY_MATRIX helpers -> clean 64-faction detours.
    static constexpr uint8_t kPreDiplSumRow10[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53,
        0x50, 0x48, 0x8d, 0x05, 0xff, 0xa0, 0x15, 0x03};
    record(InstallDetour(0x1008c5c10ULL, 17, kPreDiplSumRow10, sizeof(kPreDiplSumRow10),
                         reinterpret_cast<void*>(&HookedDiplSumRow10), nullptr,
                         "DIPLOMACY_MATRIX::SumRow10"));

    static constexpr uint8_t kPreDiplCountCol[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf1, 0x48, 0x89, 0xc8,
        0x48, 0xc1, 0xe0, 0x07, 0x48, 0x8d, 0x04, 0x88};
    record(InstallDetour(0x1008c6060ULL, 17, kPreDiplCountCol, sizeof(kPreDiplCountCol),
                         reinterpret_cast<void*>(&HookedDiplCountAllied), nullptr,
                         "DIPLOMACY_MATRIX::CountAllied"));
    record(InstallDetour(0x1008c60d0ULL, 17, kPreDiplCountCol, sizeof(kPreDiplCountCol),
                         reinterpret_cast<void*>(&HookedDiplCountAtWar), nullptr,
                         "DIPLOMACY_MATRIX::CountAtWar"));
    record(InstallDetour(0x1008c6150ULL, 17, kPreDiplCountCol, sizeof(kPreDiplCountCol),
                         reinterpret_cast<void*>(&HookedDiplCountStance), nullptr,
                         "DIPLOMACY_MATRIX::CountStance"));

    static constexpr uint8_t kPreDiplMaskStance[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xc8, 0xc7, 0x07, 0x00,
        0x00, 0x00, 0x00, 0x41, 0x89, 0xd0, 0x4c, 0x89, 0xc1};
    record(InstallDetour(0x1008c61d0ULL, 18, kPreDiplMaskStance, sizeof(kPreDiplMaskStance),
                         reinterpret_cast<void*>(&HookedDiplMaskStance), nullptr,
                         "DIPLOMACY_MATRIX::MaskStance"));

    static constexpr uint8_t kPreDiplIsAtWarAny[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf0, 0x48, 0x89, 0xc1,
        0x48, 0xc1, 0xe1, 0x07, 0x48, 0x8d, 0x0c, 0x81};
    record(InstallDetour(0x1008c6270ULL, 17, kPreDiplIsAtWarAny, sizeof(kPreDiplIsAtWarAny),
                         reinterpret_cast<void*>(&HookedDiplIsAtWarAny), nullptr,
                         "DIPLOMACY_MATRIX::IsAtWarAny"));

    // 6 remaining 31-faction loop bounds inside DIPLOMACY_MATRIX methods.
    static constexpr uint8_t kOldDipl57f0[4] = {0x48, 0x83, 0xfb, 0x1e};
    static constexpr uint8_t kNewDipl57f0[4] = {0x48, 0x83, 0xfb, 0x3f};
    record(PatchBytes(0x1008c57f0ULL, kOldDipl57f0, kNewDipl57f0, 4u, "DiplLoopBound_57f0"));

    static constexpr uint8_t kOldDipl57fe[4] = {0x48, 0x83, 0xf9, 0x1f};
    static constexpr uint8_t kNewDipl57fe[4] = {0x48, 0x83, 0xf9, 0x40};
    record(PatchBytes(0x1008c57feULL, kOldDipl57fe, kNewDipl57fe, 4u, "DiplLoopBound_57fe"));

    static constexpr uint8_t kOldDipl59c0[4] = {0x49, 0x83, 0xff, 0x1e};
    static constexpr uint8_t kNewDipl59c0[4] = {0x49, 0x83, 0xff, 0x3f};
    record(PatchBytes(0x1008c59c0ULL, kOldDipl59c0, kNewDipl59c0, 4u, "DiplLoopBound_59c0"));

    static constexpr uint8_t kOldDipl59d5[4] = {0x48, 0x83, 0xf8, 0x1f};
    static constexpr uint8_t kNewDipl59d5[4] = {0x48, 0x83, 0xf8, 0x40};
    record(PatchBytes(0x1008c59d5ULL, kOldDipl59d5, kNewDipl59d5, 4u, "DiplLoopBound_59d5"));

    static constexpr uint8_t kOldDipl5a7a[4] = {0x49, 0x83, 0xff, 0x1f};
    static constexpr uint8_t kNewDipl5a7a[4] = {0x49, 0x83, 0xff, 0x40};
    record(PatchBytes(0x1008c5a7aULL, kOldDipl5a7a, kNewDipl5a7a, 4u, "DiplLoopBound_5a7a"));

    static constexpr uint8_t kOldDipl5b1d[4] = {0x49, 0x83, 0xfc, 0x1f};
    static constexpr uint8_t kNewDipl5b1d[4] = {0x49, 0x83, 0xfc, 0x40};
    record(PatchBytes(0x1008c5b1dULL, kOldDipl5b1d, kNewDipl5b1d, 4u, "DiplLoopBound_5b1d"));

    static constexpr uint8_t kPreCampCtor[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x58, 0x48, 0x89, 0xfb};
    record(InstallDetour(kFnCampaignCtor, 20, kPreCampCtor, sizeof(kPreCampCtor),
                         reinterpret_cast<void*>(&HookedCampaignCtor),
                         reinterpret_cast<void**>(&g_orig_camp_ctor), "CAMPAIGN::ctor"));

    static constexpr uint8_t kPreCampDtor[24] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x50, 0x48, 0x89,
        0xfb, 0x48, 0xc7, 0x05, 0x30, 0x81, 0x38, 0x03, 0x00, 0x00, 0x00, 0x00};
    static constexpr RipRelFixup kCampDtorFixup{16, 24};
    record(InstallDetourRelocated(kFnCampaignDtor, 24, kPreCampDtor, sizeof(kPreCampDtor),
                                  &kCampDtorFixup, 1,
                                  reinterpret_cast<void*>(&HookedCampaignDtor),
                                  reinterpret_cast<void**>(&g_orig_camp_dtor),
                                  "CAMPAIGN::dtor"));

    static constexpr uint8_t kPreCampInitSlots[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x83,
        0xec, 0x10, 0x48, 0x89, 0xf3, 0x49, 0x89, 0xfe};
    record(InstallDetour(kFnCampaignInitPlayerSlots, 17, kPreCampInitSlots,
                         sizeof(kPreCampInitSlots),
                         reinterpret_cast<void*>(&HookedCampaignInitPlayerSlots),
                         reinterpret_cast<void**>(&g_orig_camp_init_slots),
                         "CAMPAIGN::InitPlayerSlots"));

    static constexpr uint8_t kPreCampUpdatePtrs[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x48, 0x49, 0x89, 0xfe};
    record(InstallDetour(kFnCampaignUpdateFacPtrs, 20, kPreCampUpdatePtrs,
                         sizeof(kPreCampUpdatePtrs),
                         reinterpret_cast<void*>(&HookedCampaignUpdateFacPtrs),
                         reinterpret_cast<void**>(&g_orig_camp_update_fac_ptrs),
                         "CAMPAIGN::UpdateFactionPtrs"));

    static constexpr uint8_t kPreCampSave[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xb8, 0x00, 0x00, 0x00};
    record(InstallDetour(kFnCampaignSave, 20, kPreCampSave, sizeof(kPreCampSave),
                         reinterpret_cast<void*>(&HookedCampaignSave),
                         reinterpret_cast<void**>(&g_orig_camp_save), "CAMPAIGN::Save"));

    static constexpr uint8_t kPreCampLoad[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x01, 0x00, 0x00};
    record(InstallDetour(kFnCampaignLoad, 20, kPreCampLoad, sizeof(kPreCampLoad),
                         reinterpret_cast<void*>(&HookedCampaignLoad),
                         reinterpret_cast<void**>(&g_orig_camp_load), "CAMPAIGN::Load"));
  }

  // 5. BATTLE zero-shift tail relocations + lifecycle + add_alliance
  {
    for (size_t i = 0; i < relocs::kBattleRelocsCount; ++i) {
      const auto& e = relocs::kBattleRelocs[i];
      record(PatchBytes(e.patch_va, reinterpret_cast<const uint8_t*>(&e.expected_u32),
                        reinterpret_cast<const uint8_t*>(&e.new_u32), 4u, "BattleReloc"));
    }

    static constexpr uint8_t kPreBattleCtor[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
        0x56, 0x41, 0x54, 0x53, 0x49, 0x89, 0xfe};
    record(InstallDetour(kFnBattleCtor, 14, kPreBattleCtor, sizeof(kPreBattleCtor),
                         reinterpret_cast<void*>(&HookedBattleCtor),
                         reinterpret_cast<void**>(&g_orig_battle_ctor), "BATTLE::ctor"));

    static constexpr uint8_t kPreBattleBundleCtor[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x68};
    record(InstallDetour(kFnBattleBundleCtor, 17, kPreBattleBundleCtor,
                         sizeof(kPreBattleBundleCtor),
                         reinterpret_cast<void*>(&HookedBattleBundleCtor),
                         reinterpret_cast<void**>(&g_orig_battle_bundle_ctor),
                         "BATTLE_BUNDLE::ctor"));

    static constexpr uint8_t kPreBattleDtor[21] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x89, 0xfb, 0x48,
        0xc7, 0x05, 0x5b, 0xea, 0x8d, 0x03, 0x00, 0x00, 0x00, 0x00};
    static constexpr RipRelFixup kBattleDtorFixup{13, 21};
    record(InstallDetourRelocated(kFnBattleDtor, 21, kPreBattleDtor, sizeof(kPreBattleDtor),
                                  &kBattleDtorFixup, 1,
                                  reinterpret_cast<void*>(&HookedBattleDtor),
                                  reinterpret_cast<void**>(&g_orig_battle_dtor),
                                  "BATTLE::dtor"));

    static constexpr uint8_t kPreBattleReset1[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x50,
        0x48, 0x89, 0xfb, 0x83, 0xbf, 0x1c, 0x10, 0x01, 0x00, 0x00};
    record(InstallDetour(kFnBattleReset1, 20, kPreBattleReset1, sizeof(kPreBattleReset1),
                         reinterpret_cast<void*>(&HookedBattleReset1),
                         reinterpret_cast<void**>(&g_orig_battle_reset1), "BATTLE::reset1"));

    static constexpr uint8_t kPreBattleReset2[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
    record(InstallDetour(kFnBattleReset2, 17, kPreBattleReset2, sizeof(kPreBattleReset2),
                         reinterpret_cast<void*>(&HookedBattleReset2),
                         reinterpret_cast<void**>(&g_orig_battle_reset2), "BATTLE::reset2"));

    static constexpr uint8_t kPreBattleAddAlliance[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
    record(InstallDetour(kFnBattleAddAlliance, 17, kPreBattleAddAlliance,
                         sizeof(kPreBattleAddAlliance),
                         reinterpret_cast<void*>(&HookedBattleAddAlliance), nullptr,
                         "BATTLE::add_alliance"));

    static constexpr uint8_t kPreQuickBattleLoad[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x38, 0x02, 0x00, 0x00};
    record(InstallDetour(0x100bed990ULL, 20, kPreQuickBattleLoad, sizeof(kPreQuickBattleLoad),
                         reinterpret_cast<void*>(&HookedQuickBattleLoad),
                         reinterpret_cast<void**>(&g_orig_quick_battle_load), "QuickBattleLoad"));

    g_mfmtw_ret_quick_battle_mask = GameAddr(0x100bedd75ULL);
    static constexpr uint8_t kExpQuickBattleMask[29] = {
        0x42, 0x8b, 0x5c, 0x3f, 0x04, 0x42, 0x8b, 0x54, 0x3f, 0x0c,
        0x41, 0xb8, 0x01, 0x00, 0x00, 0x00, 0x89, 0xd9, 0x49, 0xd3,
        0xe0, 0x44, 0x09, 0x84, 0x95, 0x10, 0xff, 0xff, 0xff};
    record(InstallMidFunctionJump(0x100bedd58ULL, sizeof(kExpQuickBattleMask), kExpQuickBattleMask,
                                  reinterpret_cast<void*>(&StubQuickBattleAllianceMask),
                                  "QuickBattleAllianceMask64"));

    // Preserve 64-bit faction masks across 32-bit stack ORs and 32-bit stack copies in
    // campaign battle / autoresolve callers of BATTLE::add_alliance (0x10012d620).
    static constexpr uint8_t kExpBatC1Or1[6] = {0x09, 0x85, 0x68, 0xff, 0xff, 0xff};
    const auto stub_bat_c1_or1 = BuildBattleMaskOrStub(-0x98, false);
    record(InstallCallPatch(0x10012c0a9ULL, sizeof(kExpBatC1Or1), kExpBatC1Or1,
                            stub_bat_c1_or1.data(), stub_bat_c1_or1.size(),
                            "BattleMask64_c1_or1"));

    static constexpr uint8_t kExpBatC1Or2[6] = {0x09, 0x85, 0x70, 0xff, 0xff, 0xff};
    const auto stub_bat_c1_or2 = BuildBattleMaskOrStub(-0x90, false);
    record(InstallCallPatch(0x10012c118ULL, sizeof(kExpBatC1Or2), kExpBatC1Or2,
                            stub_bat_c1_or2.data(), stub_bat_c1_or2.size(),
                            "BattleMask64_c1_or2"));

    static constexpr uint8_t kExpBatC1Copy1[12] = {
        0x8b, 0x85, 0x68, 0xff, 0xff, 0xff, 0x89, 0x85, 0x20, 0xff, 0xff, 0xff};
    const auto stub_bat_c1_copy1 = BuildBattleMaskCopyStub(-0xe0, -0x98);
    record(InstallCallPatch(0x10012c156ULL, sizeof(kExpBatC1Copy1), kExpBatC1Copy1,
                            stub_bat_c1_copy1.data(), stub_bat_c1_copy1.size(),
                            "BattleMask64_c1_copy1"));

    static constexpr uint8_t kExpBatC1Copy2[12] = {
        0x8b, 0x85, 0x70, 0xff, 0xff, 0xff, 0x89, 0x85, 0x28, 0xff, 0xff, 0xff};
    const auto stub_bat_c1_copy2 = BuildBattleMaskCopyStub(-0xd8, -0x90);
    record(InstallCallPatch(0x10012c17dULL, sizeof(kExpBatC1Copy2), kExpBatC1Copy2,
                            stub_bat_c1_copy2.data(), stub_bat_c1_copy2.size(),
                            "BattleMask64_c1_copy2"));

    static constexpr uint8_t kExpBatC2Or1[6] = {0x48, 0xd3, 0xe0, 0x09, 0x45, 0x90};
    const auto stub_bat_c2_or1 = BuildBattleMaskOrStub(-0x70, true);
    record(InstallCallPatch(0x10012f25aULL, sizeof(kExpBatC2Or1), kExpBatC2Or1,
                            stub_bat_c2_or1.data(), stub_bat_c2_or1.size(),
                            "BattleMask64_c2_or1"));

    static constexpr uint8_t kExpBatC2Or2[6] = {0x48, 0xd3, 0xe0, 0x09, 0x45, 0x98};
    const auto stub_bat_c2_or2 = BuildBattleMaskOrStub(-0x68, true);
    record(InstallCallPatch(0x10012f29aULL, sizeof(kExpBatC2Or2), kExpBatC2Or2,
                            stub_bat_c2_or2.data(), stub_bat_c2_or2.size(),
                            "BattleMask64_c2_or2"));

    static constexpr uint8_t kExpBatC2Copy1[9] = {
        0x8b, 0x45, 0x90, 0x89, 0x85, 0x70, 0xff, 0xff, 0xff};
    const auto stub_bat_c2_copy1 = BuildBattleMaskCopyStub(-0x90, -0x70);
    record(InstallCallPatch(0x10012f2b5ULL, sizeof(kExpBatC2Copy1), kExpBatC2Copy1,
                            stub_bat_c2_copy1.data(), stub_bat_c2_copy1.size(),
                            "BattleMask64_c2_copy1"));

    static constexpr uint8_t kExpBatC2Copy2[9] = {
        0x8b, 0x45, 0x98, 0x89, 0x85, 0x78, 0xff, 0xff, 0xff};
    const auto stub_bat_c2_copy2 = BuildBattleMaskCopyStub(-0x88, -0x68);
    record(InstallCallPatch(0x10012f2d6ULL, sizeof(kExpBatC2Copy2), kExpBatC2Copy2,
                            stub_bat_c2_copy2.data(), stub_bat_c2_copy2.size(),
                            "BattleMask64_c2_copy2"));

    static constexpr uint8_t kExpBatC3Or1[6] = {0x09, 0x85, 0x50, 0xff, 0xff, 0xff};
    const auto stub_bat_c3_or1 = BuildBattleMaskOrStub(-0xb0, false);
    record(InstallCallPatch(0x10012ff93ULL, sizeof(kExpBatC3Or1), kExpBatC3Or1,
                            stub_bat_c3_or1.data(), stub_bat_c3_or1.size(),
                            "BattleMask64_c3_or1"));

    static constexpr uint8_t kExpBatC3Or2[6] = {0x09, 0x85, 0x58, 0xff, 0xff, 0xff};
    const auto stub_bat_c3_or2 = BuildBattleMaskOrStub(-0xa8, false);
    record(InstallCallPatch(0x100130013ULL, sizeof(kExpBatC3Or2), kExpBatC3Or2,
                            stub_bat_c3_or2.data(), stub_bat_c3_or2.size(),
                            "BattleMask64_c3_or2"));

    static constexpr uint8_t kExpBatC3Copy1[12] = {
        0x8b, 0x85, 0x50, 0xff, 0xff, 0xff, 0x89, 0x85, 0x10, 0xff, 0xff, 0xff};
    const auto stub_bat_c3_copy1 = BuildBattleMaskCopyStub(-0xf0, -0xb0);
    record(InstallCallPatch(0x100130051ULL, sizeof(kExpBatC3Copy1), kExpBatC3Copy1,
                            stub_bat_c3_copy1.data(), stub_bat_c3_copy1.size(),
                            "BattleMask64_c3_copy1"));

    static constexpr uint8_t kExpBatC3Copy2[12] = {
        0x8b, 0x85, 0x58, 0xff, 0xff, 0xff, 0x89, 0x85, 0x18, 0xff, 0xff, 0xff};
    const auto stub_bat_c3_copy2 = BuildBattleMaskCopyStub(-0xe8, -0xa8);
    record(InstallCallPatch(0x100130075ULL, sizeof(kExpBatC3Copy2), kExpBatC3Copy2,
                            stub_bat_c3_copy2.data(), stub_bat_c3_copy2.size(),
                            "BattleMask64_c3_copy2"));

    static constexpr uint8_t kPreBattleAllianceContainsOrHasRoom[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x44, 0x8b, 0x07, 0xb0,
        0x01, 0x41, 0x83, 0xf8, 0x04, 0x7f, 0x25};
    record(InstallDetour(addr::kFnBattleAllianceContainsOrHasRoom, 15,
                         kPreBattleAllianceContainsOrHasRoom,
                         sizeof(kPreBattleAllianceContainsOrHasRoom),
                         reinterpret_cast<void*>(&HookedBattleAllianceContainsOrHasRoom),
                         nullptr, "BATTLE::alliance_contains_or_has_room"));

    // BATTLE::StartBattle (0x100132990) player-participation loop tests alliance->faction_mask
    // with 32-bit `testl`, leaving player->is_participating=0 for fid>=32 and skipping deployment.
    g_mfmtw_ret_battle_players_participating = GameAddr(0x100132b1dULL);
    static constexpr uint8_t kMidBattlePlayersPart[20] = {
        0x48, 0x8d, 0xb3, 0x40, 0x10, 0x01, 0x00,
        0x8b, 0xbb, 0xa4, 0x00, 0x00, 0x00,
        0x4c, 0x8d, 0x83, 0x84, 0x22, 0x00, 0x00};
    record(InstallMidFunctionJump(0x100132a1cULL, sizeof(kMidBattlePlayersPart),
                                  kMidBattlePlayersPart,
                                  reinterpret_cast<void*>(&StubBattlePlayersParticipating),
                                  "BATTLE::StartBattle_players_participating64"));
  }

  // 7. Crusades, diplomacy deals and scouting for factions 32..63.
  {
    auto jump_to = [](void (*target)()) {
      std::array<uint8_t, 16> s{0x50, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0x87, 0x04, 0x24, 0xc3};
      const auto p = reinterpret_cast<uintptr_t>(target);
      std::memcpy(s.data() + 3, &p, sizeof(p));
      return s;
    };
    {
      static constexpr uint8_t kOld_b77476[7] = {0x41, 0x85, 0x85, 0x90, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeJoinedR13);
      record(InstallCallPatch(0x100b77476ULL, sizeof(kOld_b77476), kOld_b77476, kStub.data(), kStub.size(), "CrusadeJoinedR13_b77476"));
    }
    {
      static constexpr uint8_t kOld_b774ab[9] = {0x41, 0x8b, 0x85, 0x98, 0x01, 0x00, 0x00, 0x21, 0xd0};
      const auto kStub = jump_to(&StubCrusadeField198);
      record(InstallCallPatch(0x100b774abULL, sizeof(kOld_b774ab), kOld_b774ab, kStub.data(), kStub.size(), "CrusadeField198_b774ab"));
    }
    {
      static constexpr uint8_t kOld_b774bc[7] = {0x41, 0x23, 0x95, 0x9c, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeField19cEdx);
      record(InstallCallPatch(0x100b774bcULL, sizeof(kOld_b774bc), kOld_b774bc, kStub.data(), kStub.size(), "CrusadeField19cEdx_b774bc"));
    }
    {
      static constexpr uint8_t kOld_b778c3[6] = {0x85, 0x83, 0x9c, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeField19cRbx);
      record(InstallCallPatch(0x100b778c3ULL, sizeof(kOld_b778c3), kOld_b778c3, kStub.data(), kStub.size(), "CrusadeField19cRbx_b778c3"));
    }
    {
      static constexpr uint8_t kOld_b77939[6] = {0x09, 0x83, 0x9c, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeOr19c);
      record(InstallCallPatch(0x100b77939ULL, sizeof(kOld_b77939), kOld_b77939, kStub.data(), kStub.size(), "CrusadeOr19c_b77939"));
    }
    {
      static constexpr uint8_t kOld_b77953[7] = {0x83, 0xbb, 0x94, 0x01, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeAny194);
      record(InstallCallPatch(0x100b77953ULL, sizeof(kOld_b77953), kOld_b77953, kStub.data(), kStub.size(), "CrusadeAny194_b77953"));
    }
    {
      static constexpr uint8_t kOld_b77a36[7] = {0x83, 0xbb, 0x94, 0x01, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeAny194);
      record(InstallCallPatch(0x100b77a36ULL, sizeof(kOld_b77a36), kOld_b77a36, kStub.data(), kStub.size(), "CrusadeAny194_b77a36"));
    }
    {
      static constexpr uint8_t kOld_b779b4[19] = {0x41, 0x0f, 0xb6, 0x8e, 0x68, 0x01, 0x00, 0x00, 0xb8, 0x01, 0x00, 0x00, 0x00, 0x48, 0xd3, 0xe0, 0x41, 0x85, 0x07};
      const auto kStub = jump_to(&StubCrusadeTestR15);
      record(InstallCallPatch(0x100b779b4ULL, sizeof(kOld_b779b4), kOld_b779b4, kStub.data(), kStub.size(), "CrusadeTestR15_b779b4"));
    }
    {
      static constexpr uint8_t kOld_b77980[21] = {0x41, 0x0f, 0xb6, 0x8e, 0x68, 0x01, 0x00, 0x00, 0xb8, 0x01, 0x00, 0x00, 0x00, 0x48, 0xd3, 0xe0, 0xf7, 0xd0, 0x41, 0x21, 0x07};
      const auto kStub = jump_to(&StubCrusadeClearR15);
      record(InstallCallPatch(0x100b77980ULL, sizeof(kOld_b77980), kOld_b77980, kStub.data(), kStub.size(), "CrusadeClearR15_b77980"));
    }
    {
      static constexpr uint8_t kOld_b77a48[8] = {0x41, 0x83, 0x3f, 0x00, 0x44, 0x8b, 0x75, 0xd4};
      const auto kStub = jump_to(&StubCrusadeAnyR15);
      record(InstallCallPatch(0x100b77a48ULL, sizeof(kOld_b77a48), kOld_b77a48, kStub.data(), kStub.size(), "CrusadeAnyR15_b77a48"));
    }
    {
      static constexpr uint8_t kOld_b77a8b[7] = {0x41, 0xc7, 0x07, 0x00, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeZeroR15);
      record(InstallCallPatch(0x100b77a8bULL, sizeof(kOld_b77a8b), kOld_b77a8b, kStub.data(), kStub.size(), "CrusadeZeroR15_b77a8b"));
    }
    {
      static constexpr uint8_t kOld_b77c12[19] = {0x8b, 0x83, 0x90, 0x01, 0x00, 0x00, 0xba, 0x01, 0x00, 0x00, 0x00, 0x44, 0x89, 0xe9, 0x48, 0xd3, 0xe2, 0x85, 0xc2};
      const auto kStub = jump_to(&StubCrusadeAlreadyJoined);
      record(InstallCallPatch(0x100b77c12ULL, sizeof(kOld_b77c12), kOld_b77c12, kStub.data(), kStub.size(), "CrusadeAlreadyJoined_b77c12"));
    }
    {
      static constexpr uint8_t kOld_b77c2b[14] = {0x09, 0xd0, 0x89, 0x83, 0x90, 0x01, 0x00, 0x00, 0x09, 0x93, 0x94, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeJoin);
      record(InstallCallPatch(0x100b77c2bULL, sizeof(kOld_b77c2b), kOld_b77c2b, kStub.data(), kStub.size(), "CrusadeJoin_b77c2b"));
    }
    {
      static constexpr uint8_t kOld_b76e41[7] = {0x0f, 0x11, 0x87, 0x90, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeReset);
      record(InstallCallPatch(0x100b76e41ULL, sizeof(kOld_b76e41), kOld_b76e41, kStub.data(), kStub.size(), "CrusadeReset_b76e41"));
    }
    {
      static constexpr uint8_t kOld_b78c92[7] = {0x0f, 0x11, 0x87, 0x90, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeReset);
      record(InstallCallPatch(0x100b78c92ULL, sizeof(kOld_b78c92), kOld_b78c92, kStub.data(), kStub.size(), "CrusadeReset_b78c92"));
    }
    {
      static constexpr uint8_t kOld_b79b23[7] = {0x0f, 0x11, 0x87, 0x90, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusadeReset);
      record(InstallCallPatch(0x100b79b23ULL, sizeof(kOld_b79b23), kOld_b79b23, kStub.data(), kStub.size(), "CrusadeReset_b79b23"));
    }
    {
      static constexpr uint8_t kOld_654285[7] = {0x41, 0x85, 0x86, 0x10, 0x07, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusade710R14);
      record(InstallCallPatch(0x100654285ULL, sizeof(kOld_654285), kOld_654285, kStub.data(), kStub.size(), "Crusade710R14_654285"));
    }
    {
      static constexpr uint8_t kOld_8e0a5c[7] = {0x41, 0x85, 0x86, 0x10, 0x07, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusade710R14);
      record(InstallCallPatch(0x1008e0a5cULL, sizeof(kOld_8e0a5c), kOld_8e0a5c, kStub.data(), kStub.size(), "Crusade710R14_8e0a5c"));
    }
    {
      static constexpr uint8_t kOld_8e0a01[7] = {0x41, 0x85, 0x86, 0xd0, 0x08, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusade8d0R14);
      record(InstallCallPatch(0x1008e0a01ULL, sizeof(kOld_8e0a01), kOld_8e0a01, kStub.data(), kStub.size(), "Crusade8d0R14_8e0a01"));
    }
    {
      static constexpr uint8_t kOld_8e2170[7] = {0x41, 0x85, 0x85, 0xd0, 0x08, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusade8d0R13);
      record(InstallCallPatch(0x1008e2170ULL, sizeof(kOld_8e2170), kOld_8e2170, kStub.data(), kStub.size(), "Crusade8d0R13_8e2170"));
    }
    {
      static constexpr uint8_t kOld_8e21b6[7] = {0x41, 0x85, 0x85, 0x10, 0x07, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusade710R13);
      record(InstallCallPatch(0x1008e21b6ULL, sizeof(kOld_8e21b6), kOld_8e21b6, kStub.data(), kStub.size(), "Crusade710R13_8e21b6"));
    }
    {
      static constexpr uint8_t kOld_bfded6[6] = {0x85, 0x93, 0x10, 0x07, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusade710RbxEdx);
      record(InstallCallPatch(0x100bfded6ULL, sizeof(kOld_bfded6), kOld_bfded6, kStub.data(), kStub.size(), "Crusade710RbxEdx_bfded6"));
    }
    {
      static constexpr uint8_t kOld_bfdeff[6] = {0x85, 0x83, 0xd0, 0x08, 0x00, 0x00};
      const auto kStub = jump_to(&StubCrusade8d0RbxEax);
      record(InstallCallPatch(0x100bfdeffULL, sizeof(kOld_bfdeff), kOld_bfdeff, kStub.data(), kStub.size(), "Crusade8d0RbxEax_bfdeff"));
    }
    {
      static constexpr uint8_t kOld_4836d5[7] = {0x44, 0x85, 0xab, 0xe0, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealApplyHasB);
      record(InstallCallPatch(0x1004836d5ULL, sizeof(kOld_4836d5), kOld_4836d5, kStub.data(), kStub.size(), "DealApplyHasB_4836d5"));
    }
    {
      static constexpr uint8_t kOld_4836e9[8] = {0x42, 0x8b, 0x84, 0xbb, 0x60, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealApplyValueB);
      record(InstallCallPatch(0x1004836e9ULL, sizeof(kOld_4836e9), kOld_4836e9, kStub.data(), kStub.size(), "DealApplyValueB_4836e9"));
    }
    {
      static constexpr uint8_t kOld_4836ff[7] = {0x44, 0x85, 0xab, 0xdc, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealApplyHasA);
      record(InstallCallPatch(0x1004836ffULL, sizeof(kOld_4836ff), kOld_4836ff, kStub.data(), kStub.size(), "DealApplyHasA_4836ff"));
    }
    {
      static constexpr uint8_t kOld_48371a[8] = {0x42, 0x8b, 0x84, 0xbb, 0xe4, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealApplyValueA);
      record(InstallCallPatch(0x10048371aULL, sizeof(kOld_48371a), kOld_48371a, kStub.data(), kStub.size(), "DealApplyValueA_48371a"));
    }
    {
      static constexpr uint8_t kOld_1d6397[6] = {0x85, 0x98, 0xe0, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealListHasB);
      record(InstallCallPatch(0x1001d6397ULL, sizeof(kOld_1d6397), kOld_1d6397, kStub.data(), kStub.size(), "DealListHasB_1d6397"));
    }
    {
      static constexpr uint8_t kOld_1d63a3[8] = {0x47, 0x8b, 0xac, 0xbe, 0x60, 0x01, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealListValueB);
      record(InstallCallPatch(0x1001d63a3ULL, sizeof(kOld_1d63a3), kOld_1d63a3, kStub.data(), kStub.size(), "DealListValueB_1d63a3"));
    }
    {
      static constexpr uint8_t kOld_1d63f6[6] = {0x85, 0x98, 0xdc, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealListHasA);
      record(InstallCallPatch(0x1001d63f6ULL, sizeof(kOld_1d63f6), kOld_1d63f6, kStub.data(), kStub.size(), "DealListHasA_1d63f6"));
    }
    {
      static constexpr uint8_t kOld_1d6406[8] = {0x43, 0x8b, 0x9c, 0xbe, 0xe4, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealListValueA);
      record(InstallCallPatch(0x1001d6406ULL, sizeof(kOld_1d6406), kOld_1d6406, kStub.data(), kStub.size(), "DealListValueA_1d6406"));
    }
    {
      static constexpr uint8_t kOld_47d8e2[6] = {0x85, 0x83, 0xdc, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealAllowedA);
      record(InstallCallPatch(0x10047d8e2ULL, sizeof(kOld_47d8e2), kOld_47d8e2, kStub.data(), kStub.size(), "DealAllowedA_47d8e2"));
    }
    {
      static constexpr uint8_t kOld_47d8ff[6] = {0x85, 0x83, 0xe0, 0x00, 0x00, 0x00};
      const auto kStub = jump_to(&StubDealAllowedB);
      record(InstallCallPatch(0x10047d8ffULL, sizeof(kOld_47d8ff), kOld_47d8ff, kStub.data(), kStub.size(), "DealAllowedB_47d8ff"));
    }
    {
      static constexpr uint8_t kOld_bc63d0[6] = {0x42, 0xc6, 0x44, 0x38, 0x20, 0xff};
      const auto kStub = jump_to(&StubSpyResetUnitRaxR15);
      record(InstallCallPatch(0x100bc63d0ULL, sizeof(kOld_bc63d0), kOld_bc63d0, kStub.data(), kStub.size(), "SpyResetUnitRaxR15_bc63d0"));
    }
    {
      static constexpr uint8_t kOld_bc649b[5] = {0xc6, 0x44, 0x0e, 0x20, 0xff};
      const auto kStub = jump_to(&StubSpyResetUnitRsiRcx);
      record(InstallCallPatch(0x100bc649bULL, sizeof(kOld_bc649b), kOld_bc649b, kStub.data(), kStub.size(), "SpyResetUnitRsiRcx_bc649b"));
    }
    {
      static constexpr uint8_t kOld_bc675d[7] = {0x44, 0x89, 0xf1, 0x88, 0x44, 0x0b, 0x20};
      const auto kStub = jump_to(&StubSpySetArmyRbxR14);
      record(InstallCallPatch(0x100bc675dULL, sizeof(kOld_bc675d), kOld_bc675d, kStub.data(), kStub.size(), "SpySetArmyRbxR14_bc675d"));
    }
    {
      static constexpr uint8_t kOld_bc68ad[5] = {0x41, 0x88, 0x5c, 0x06, 0x20};
      const auto kStub = jump_to(&StubSpySetArmyR14Rax);
      record(InstallCallPatch(0x100bc68adULL, sizeof(kOld_bc68ad), kOld_bc68ad, kStub.data(), kStub.size(), "SpySetArmyR14Rax_bc68ad"));
    }
    {
      static constexpr uint8_t kOld_bc6a79[6] = {0x44, 0x0f, 0xbe, 0x6c, 0x07, 0x20};
      const auto kStub = jump_to(&StubSpyGetArmyRdiRax);
      record(InstallCallPatch(0x100bc6a79ULL, sizeof(kOld_bc6a79), kOld_bc6a79, kStub.data(), kStub.size(), "SpyGetArmyRdiRax_bc6a79"));
    }
    {
      static constexpr uint8_t kOld_0b8e17[9] = {0x41, 0x80, 0xbc, 0x04, 0xf0, 0x01, 0x00, 0x00, 0xff};
      const auto kStub = jump_to(&StubSpyUnknownSettlement);
      record(InstallCallPatch(0x1000b8e17ULL, sizeof(kOld_0b8e17), kOld_0b8e17, kStub.data(), kStub.size(), "SpyUnknownSettlement_b8e17"));
    }
    {
      static constexpr uint8_t kOld_0b8e49[9] = {0x41, 0x80, 0xbc, 0x04, 0x30, 0x01, 0x00, 0x00, 0xff};
      const auto kStub = jump_to(&StubSpyUnknownFort);
      record(InstallCallPatch(0x1000b8e49ULL, sizeof(kOld_0b8e49), kOld_0b8e49, kStub.data(), kStub.size(), "SpyUnknownFort_b8e49"));
    }
    static constexpr uint8_t kOld1fR15[4] = {0x49, 0x83, 0xff, 0x1f};
    static constexpr uint8_t kNew40R15[4] = {0x49, 0x83, 0xff, 0x40};
    record(PatchBytes(0x1004836c3ULL, kOld1fR15, kNew40R15, 4u, "DealApplyLoop64"));
    record(PatchBytes(0x1001d637eULL, kOld1fR15, kNew40R15, 4u, "DealListLoop64"));

    static constexpr uint8_t kPreDealTerm[14] = {0x55, 0x48, 0x89, 0xe5, 0x89, 0xf1, 0xb8,
                                                 0x01, 0x00, 0x00, 0x00, 0x48, 0xd3, 0xe0};
    record(InstallDetour(0x100481af0ULL, 14, kPreDealTerm, sizeof(kPreDealTerm),
                         reinterpret_cast<void*>(&HookedDealSetB), nullptr, "Deal::SetTermB"));
    record(InstallDetour(0x100481b20ULL, 14, kPreDealTerm, sizeof(kPreDealTerm),
                         reinterpret_cast<void*>(&HookedDealClearB), nullptr, "Deal::ClearTermB"));
    record(InstallDetour(0x100481b50ULL, 14, kPreDealTerm, sizeof(kPreDealTerm),
                         reinterpret_cast<void*>(&HookedDealSetA), nullptr, "Deal::SetTermA"));
    record(InstallDetour(0x100481b80ULL, 14, kPreDealTerm, sizeof(kPreDealTerm),
                         reinterpret_cast<void*>(&HookedDealClearA), nullptr, "Deal::ClearTermA"));

    static constexpr uint8_t kPreCrusade198[17] = {0x55, 0x48, 0x89, 0xe5, 0x0f, 0xb6, 0x8e, 0x68, 0x01,
                                                   0x00, 0x00, 0x8b, 0x87, 0x98, 0x01, 0x00, 0x00};
    record(InstallDetour(0x100b77bb0ULL, 17, kPreCrusade198, sizeof(kPreCrusade198),
                         reinterpret_cast<void*>(&HookedCrusadeSetField198), nullptr, "Crusade::SetField198"));
    static constexpr uint8_t kPreBldSpyReset[16] = {0x55, 0x48, 0x89, 0xe5, 0x89, 0xf0, 0xc6, 0x44,
                                                    0x07, 0x08, 0xff, 0x5d, 0xc3, 0x0f, 0x1f, 0x00};
    record(InstallDetour(0x100220100ULL, 16, kPreBldSpyReset, sizeof(kPreBldSpyReset),
                         reinterpret_cast<void*>(&HookedBuildingSpyReset), nullptr, "BUILDING::SpyReset"));

    {
      static constexpr uint8_t kPre_2b7600[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x58};
      record(InstallDetour(0x1002b7600ULL, 17, kPre_2b7600, sizeof(kPre_2b7600), reinterpret_cast<void*>(&HookedSpyOwnerSave<kSpyUnit>),
                           reinterpret_cast<void**>(&g_orig_spy_save[kSpyUnit]), "Unit::Save_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_2b6a10[20] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xf8, 0x00, 0x00, 0x00};
      record(InstallDetour(0x1002b6a10ULL, 20, kPre_2b6a10, sizeof(kPre_2b6a10), reinterpret_cast<void*>(&HookedSpyOwnerLoad<kSpyUnit>),
                           reinterpret_cast<void**>(&g_orig_spy_load[kSpyUnit]), "Unit::Load_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_69d410[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x78};
      record(InstallDetour(0x10069d410ULL, 17, kPre_69d410, sizeof(kPre_69d410), reinterpret_cast<void*>(&HookedSpyOwnerSave<kSpySettlement>),
                           reinterpret_cast<void**>(&g_orig_spy_save[kSpySettlement]), "Settlement::Save_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_69e290[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x68};
      record(InstallDetour(0x10069e290ULL, 17, kPre_69e290, sizeof(kPre_69e290), reinterpret_cast<void*>(&HookedSpyOwnerLoad<kSpySettlement>),
                           reinterpret_cast<void**>(&g_orig_spy_load[kSpySettlement]), "Settlement::Load_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_8a8380[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x68};
      record(InstallDetour(0x1008a8380ULL, 17, kPre_8a8380, sizeof(kPre_8a8380), reinterpret_cast<void*>(&HookedSpyOwnerSave<kSpyCharacter>),
                           reinterpret_cast<void**>(&g_orig_spy_save[kSpyCharacter]), "Character::Save_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_8a8f90[20] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00};
      record(InstallDetour(0x1008a8f90ULL, 20, kPre_8a8f90, sizeof(kPre_8a8f90), reinterpret_cast<void*>(&HookedSpyOwnerLoad<kSpyCharacter>),
                           reinterpret_cast<void**>(&g_orig_spy_load[kSpyCharacter]), "Character::Load_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_9b57c0[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x58};
      record(InstallDetour(0x1009b57c0ULL, 17, kPre_9b57c0, sizeof(kPre_9b57c0), reinterpret_cast<void*>(&HookedSpyOwnerSave<kSpyFort>),
                           reinterpret_cast<void**>(&g_orig_spy_save[kSpyFort]), "Fort::Save_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_9b5360[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x38};
      record(InstallDetour(0x1009b5360ULL, 17, kPre_9b5360, sizeof(kPre_9b5360), reinterpret_cast<void*>(&HookedSpyOwnerLoad<kSpyFort>),
                           reinterpret_cast<void**>(&g_orig_spy_load[kSpyFort]), "Fort::Load_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_bceda0[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x68};
      record(InstallDetour(0x100bceda0ULL, 17, kPre_bceda0, sizeof(kPre_bceda0), reinterpret_cast<void*>(&HookedSpyOwnerSave<kSpyArmy>),
                           reinterpret_cast<void**>(&g_orig_spy_save[kSpyArmy]), "Army::Save_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_bce540[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x48};
      record(InstallDetour(0x100bce540ULL, 17, kPre_bce540, sizeof(kPre_bce540), reinterpret_cast<void*>(&HookedSpyOwnerLoad<kSpyArmy>),
                           reinterpret_cast<void**>(&g_orig_spy_load[kSpyArmy]), "Army::Load_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_2207c0[15] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x50};
      record(InstallDetour(0x1002207c0ULL, 15, kPre_2207c0, sizeof(kPre_2207c0), reinterpret_cast<void*>(&HookedSpyOwnerSave<kSpyBuilding>),
                           reinterpret_cast<void**>(&g_orig_spy_save[kSpyBuilding]), "Building::Save_late_scouting"));
    }
    {
      static constexpr uint8_t kPre_220160[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x38};
      record(InstallDetour(0x100220160ULL, 17, kPre_220160, sizeof(kPre_220160), reinterpret_cast<void*>(&HookedSpyOwnerLoad<kSpyBuilding>),
                           reinterpret_cast<void**>(&g_orig_spy_load[kSpyBuilding]), "Building::Load_late_scouting"));
    }
  }

  // 6. Uncovered 31-faction UI & MP table overflows (Tables 4 & 5; Tables 1/3 are in 1c, Table 2 in hooks_limits)
  {
    // Table 4: UI Per-Faction Icon/String Loader (0x100a49b40, cap loop at 31)
    static constexpr uint8_t kExpBdgIconsLoop[13] = {
        0x48, 0x8d, 0x05, 0x93, 0x9a, 0x04, 0x03,
        0x8b, 0x40, 0x0c, 0x48, 0x39, 0xc7};
    std::array<uint8_t, 25> stub_bdg_icons{
        0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0,  // movabsq $FACTION_DB.count, %rax
        0x8b, 0x00,                          // movl (%rax), %eax
        0x83, 0xf8, 0x1f,                    // cmpl $31, %eax
        0x76, 0x05,                          // jbe +5
        0xb8, 0x1f, 0x00, 0x00, 0x00,        // movl $31, %eax
        0x48, 0x39, 0xc7,                    // cmpq %rax, %rdi
    };
    std::array<uint8_t, 26> kStubBdgIcons{};
    std::memcpy(kStubBdgIcons.data(), stub_bdg_icons.data(), 25u);
    kStubBdgIcons[25] = 0xc3u;
    const uint64_t fac_count_addr = static_cast<uint64_t>(GameAddr(0x103a9381cULL));
    std::memcpy(kStubBdgIcons.data() + 2, &fac_count_addr, sizeof(fac_count_addr));
    record(InstallCallPatch(0x100a49d76ULL, sizeof(kExpBdgIconsLoop), kExpBdgIconsLoop,
                            kStubBdgIcons.data(), kStubBdgIcons.size(),
                            "UiBuildingFacIconsCap31"));

    // Table 5: Custom-Battle/MP UI Faction Row (0x1c8 -> 0x2d0 + 0x1038ce760+0x20 read guards)
    static constexpr uint8_t kOldMpRowSz[5] = {0xbf, 0xc8, 0x01, 0x00, 0x00};
    static constexpr uint8_t kNewMpRowSz[5] = {0xbf, 0xd0, 0x02, 0x00, 0x00};
    record(PatchBytes(0x100996280ULL, kOldMpRowSz, kNewMpRowSz, 5u, "MpFacRowAlloc1"));
    record(PatchBytes(0x100996edaULL, kOldMpRowSz, kNewMpRowSz, 5u, "MpFacRowAlloc2"));

    static constexpr uint8_t kExpMpReadR15[6] = {0x4a, 0x83, 0x7c, 0xf8, 0x20, 0x00};
    static constexpr uint8_t kStubMpReadR15[] = {
        0x49, 0x83, 0xff, 0x1f,              // cmpq $31, %r15
        0x72, 0x03,                          // jb +3
        0x31, 0xf6,                          // xorl %esi, %esi
        0xc3,                                // retq
        0x4a, 0x83, 0x7c, 0xf8, 0x20, 0x00,  // cmpq $0, 0x20(%rax,%r15,8)
        0xc3,                                // retq
    };
    record(InstallCallPatch(0x100994c84ULL, sizeof(kExpMpReadR15), kExpMpReadR15,
                            kStubMpReadR15, sizeof(kStubMpReadR15), "MpFacRowReadGuard_4c84"));

    static constexpr uint8_t kExpMpReadR14[6] = {0x4a, 0x83, 0x7c, 0xf0, 0x20, 0x00};
    static constexpr uint8_t kStubMpReadR14[] = {
        0x49, 0x83, 0xfe, 0x1f,              // cmpq $31, %r14
        0x72, 0x03,                          // jb +3
        0x31, 0xf6,                          // xorl %esi, %esi
        0xc3,                                // retq
        0x4a, 0x83, 0x7c, 0xf0, 0x20, 0x00,  // cmpq $0, 0x20(%rax,%r14,8)
        0xc3,                                // retq
    };
    record(InstallCallPatch(0x100994d6aULL, sizeof(kExpMpReadR14), kExpMpReadR14,
                            kStubMpReadR14, sizeof(kStubMpReadR14), "MpFacRowReadGuard_4d6a"));

    // Event notification stack int32_t[31] OOB read guard (0x100600a1c).
    static constexpr uint8_t kExpEventNotifRead[11] = {
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00, 0x41, 0x8b, 0x44, 0x87, 0x18};
    static constexpr uint8_t kStubEventNotifRead[] = {
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00,  // movl 0x168(%rax), %eax
        0x83, 0xf8, 0x1f,                    // cmpl $31, %eax
        0x72, 0x03,                          // jb +3
        0x31, 0xc0,                          // xorl %eax, %eax
        0xc3,                                // retq
        0x41, 0x8b, 0x44, 0x87, 0x18,        // movl 0x18(%r15,%rax,4), %eax
        0xc3,                                // retq
    };
    record(InstallCallPatch(0x100600a1cULL, sizeof(kExpEventNotifRead), kExpEventNotifRead,
                            kStubEventNotifRead, sizeof(kStubEventNotifRead),
                            "EventNotifFacArrGuard31"));

    // Custom/Historical Battle 0x1038ce760 unchecked pointer read guard (0x1008d7c83).
    static constexpr uint8_t kExpCustomBatPtrRead[5] = {0x48, 0x8b, 0x7c, 0xc1, 0x20};
    static constexpr uint8_t kStubCustomBatPtrRead[] = {
        0x83, 0xf8, 0x1f,              // cmpl $31, %eax
        0x72, 0x03,                    // jb +3
        0x31, 0xff,                    // xorl %edi, %edi
        0xc3,                          // retq
        0x48, 0x8b, 0x7c, 0xc1, 0x20,  // movq 0x20(%rcx,%rax,8), %rdi
        0xc3,                          // retq
    };
    record(InstallCallPatch(0x1008d7c83ULL, sizeof(kExpCustomBatPtrRead), kExpCustomBatPtrRead,
                            kStubCustomBatPtrRead, sizeof(kStubCustomBatPtrRead),
                            "CustomBattleFacPtrReadGuard31"));
  }

  // 7. Additional 31-faction stack/heap overflow fixes (Settlement, Disaster, Spying, Crusade, Region)
  {
    // 7a. SETTLEMENT::UpdateCulturalLoyalty (0x1006a2cc0) & SETTLEMENT+0x27c reader (0x1006a28a9)
    static constexpr uint8_t kPreSettlInfluence[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00};
    record(InstallDetour(0x1006a2cc0ULL, 20, kPreSettlInfluence,
                         sizeof(kPreSettlInfluence),
                         reinterpret_cast<void*>(&HookedSettlementUpdateInfluence), nullptr,
                         "SettlementUpdateCulturalLoyalty64"));

    g_mfmtw_ret_settl_inf_read = static_cast<uint64_t>(GameAddr(0x1006a28beULL));
    static constexpr uint8_t kMidSettlInfRead[21] = {
        0x48, 0x8b, 0x83, 0x70, 0x02, 0x00, 0x00,
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00,
        0x0f, 0xb6, 0x84, 0x03, 0x7c, 0x02, 0x00, 0x00};
    record(InstallMidFunctionJump(0x1006a28a9ULL, sizeof(kMidSettlInfRead), kMidSettlInfRead,
                                  reinterpret_cast<void*>(&StubSettlementInfluenceRead),
                                  "SettlementInfluenceRead64"));

    // 7b. DISASTER_REPORT+0x18[31] stack/heap guards (5 writers + 1 reader)
    static constexpr uint8_t kExpDisasterStackWrite[13] = {
        0x8b, 0x8b, 0x68, 0x01, 0x00, 0x00, 0x01, 0x84, 0x8d, 0x20, 0xff, 0xff, 0xff};
    static constexpr uint8_t kStubDisasterStackWrite[] = {
        0x8b, 0x8b, 0x68, 0x01, 0x00, 0x00,        // movl 0x168(%rbx), %ecx
        0x83, 0xf9, 0x1f,                          // cmpl $31, %ecx
        0x73, 0x07,                                // jae +7
        0x01, 0x84, 0x8d, 0x20, 0xff, 0xff, 0xff,  // addl %eax, -0xe0(%rbp,%rcx,4)
        0xc3,                                      // retq
    };
    record(InstallCallPatch(0x1002042c0ULL, sizeof(kExpDisasterStackWrite), kExpDisasterStackWrite,
                            kStubDisasterStackWrite, sizeof(kStubDisasterStackWrite),
                            "DisasterReportWriteGuard_42c0"));
    record(InstallCallPatch(0x100204460ULL, sizeof(kExpDisasterStackWrite), kExpDisasterStackWrite,
                            kStubDisasterStackWrite, sizeof(kStubDisasterStackWrite),
                            "DisasterReportWriteGuard_4460"));
    record(InstallCallPatch(0x100204673ULL, sizeof(kExpDisasterStackWrite), kExpDisasterStackWrite,
                            kStubDisasterStackWrite, sizeof(kStubDisasterStackWrite),
                            "DisasterReportWriteGuard_4673"));

    static constexpr uint8_t kExpDisasterHeapWriteBba5[11] = {
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00, 0x44, 0x01, 0x7c, 0x83, 0x18};
    static constexpr uint8_t kStubDisasterHeapWriteBba5[] = {
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00,  // movl 0x168(%rax), %eax
        0x83, 0xf8, 0x1f,                    // cmpl $31, %eax
        0x73, 0x05,                          // jae +5
        0x44, 0x01, 0x7c, 0x83, 0x18,        // addl %r15d, 0x18(%rbx,%rax,4)
        0xc3,                                // retq
    };
    record(InstallCallPatch(0x1006abba5ULL, sizeof(kExpDisasterHeapWriteBba5),
                            kExpDisasterHeapWriteBba5, kStubDisasterHeapWriteBba5,
                            sizeof(kStubDisasterHeapWriteBba5), "DisasterReportWriteGuard_bba5"));

    static constexpr uint8_t kExpDisasterHeapWrite81ad[5] = {0x42, 0x01, 0x44, 0xb3, 0x18};
    static constexpr uint8_t kStubDisasterHeapWrite81ad[] = {
        0x41, 0x83, 0xfe, 0x1f,        // cmpl $31, %r14d
        0x73, 0x05,                    // jae +5
        0x42, 0x01, 0x44, 0xb3, 0x18,  // addl %eax, 0x18(%rbx,%r14,4)
        0xc3,                          // retq
    };
    record(InstallCallPatch(0x100bc81adULL, sizeof(kExpDisasterHeapWrite81ad),
                            kExpDisasterHeapWrite81ad, kStubDisasterHeapWrite81ad,
                            sizeof(kStubDisasterHeapWrite81ad), "DisasterReportWriteGuard_81ad"));

    static constexpr uint8_t kExpDisasterRead11c8[11] = {
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00, 0x41, 0x8b, 0x44, 0x86, 0x18};
    static constexpr uint8_t kStubDisasterRead11c8[] = {
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00,  // movl 0x168(%rax), %eax
        0x83, 0xf8, 0x1f,                    // cmpl $31, %eax
        0x72, 0x03,                          // jb +3
        0x31, 0xc0,                          // xorl %eax, %eax
        0xc3,                                // retq
        0x41, 0x8b, 0x44, 0x86, 0x18,        // movl 0x18(%r14,%rax,4), %eax
        0xc3,                                // retq
    };
    record(InstallCallPatch(0x1006011c8ULL, sizeof(kExpDisasterRead11c8), kExpDisasterRead11c8,
                            kStubDisasterRead11c8, sizeof(kStubDisasterRead11c8),
                            "DisasterReportReadGuard_11c8"));

    // 7c. SPYING_INFO+0x08[31] ctor + 5 setters + 4 resets + 6 queries
    static constexpr uint8_t kPreSpyingCtor[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x8d, 0x05, 0xa5,
        0x11, 0x87, 0x01, 0x48, 0x83, 0xc0, 0x10};
    static constexpr RipRelFixup kSpyingCtorFixup{7, 11};
    record(InstallDetourRelocated(0x1005f1e80ULL, 15, kPreSpyingCtor,
                                  sizeof(kPreSpyingCtor), &kSpyingCtorFixup, 1,
                                  reinterpret_cast<void*>(&HookedSpyingInfoCtor),
                                  reinterpret_cast<void**>(&g_orig_spying_info_ctor),
                                  "SPYING_INFO::ctor"));

    static constexpr uint8_t kPreSpyingSetRet[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x83, 0xfa, 0x03, 0xb9,
        0x03, 0x00, 0x00, 0x00, 0x0f, 0x4c, 0xca};
    record(InstallDetour(0x1005f1f20ULL, 15, kPreSpyingSetRet,
                         sizeof(kPreSpyingSetRet),
                         reinterpret_cast<void*>(&HookedSpyingSetRet), nullptr,
                         "SPYING_INFO::set_ret"));

    static constexpr uint8_t kPreSpyingSetVoid[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x83, 0xfa, 0x03, 0xb8,
        0x03, 0x00, 0x00, 0x00, 0x0f, 0x4c, 0xc2};
    record(InstallDetour(0x1005f2070ULL, 15, kPreSpyingSetVoid,
                         sizeof(kPreSpyingSetVoid),
                         reinterpret_cast<void*>(&HookedSpyingSetVoid), nullptr,
                         "SPYING_INFO::set_void_2070"));
    record(InstallDetour(0x1005f2170ULL, 15, kPreSpyingSetVoid,
                         sizeof(kPreSpyingSetVoid),
                         reinterpret_cast<void*>(&HookedSpyingSetVoid), nullptr,
                         "SPYING_INFO::set_void_2170"));
    record(InstallDetour(0x1005f2210ULL, 15, kPreSpyingSetVoid,
                         sizeof(kPreSpyingSetVoid),
                         reinterpret_cast<void*>(&HookedSpyingSetVoid), nullptr,
                         "SPYING_INFO::set_void_2210"));

    static constexpr uint8_t kPreSpyingSetDef[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x41,
        0x89, 0xf6, 0x48, 0x89, 0xfb, 0x83, 0xfa, 0x03};
    record(InstallDetour(0x1005f24a0ULL, 16, kPreSpyingSetDef,
                         sizeof(kPreSpyingSetDef),
                         reinterpret_cast<void*>(&HookedSpyingSetOrDefault), nullptr,
                         "SPYING_INFO::set_or_default"));

    auto make_jump_stub = [](void* target) {
      std::array<uint8_t, 16> s{
          0x50,
          0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0,
          0x48, 0x87, 0x04, 0x24,
          0xc3,
      };
      std::memcpy(s.data() + 3, &target, sizeof(target));
      return s;
    };

    static constexpr uint8_t kExpSpyReset[5] = {0xc6, 0x44, 0x03, 0x08, 0xff};
    const auto kStubSpyReset = make_jump_stub(reinterpret_cast<void*>(&StubSpyingReset));
    record(InstallCallPatch(0x1005f1fa4ULL, sizeof(kExpSpyReset), kExpSpyReset,
                            kStubSpyReset.data(), kStubSpyReset.size(), "SpyingReset_1fa4"));
    record(InstallCallPatch(0x1005f20e4ULL, sizeof(kExpSpyReset), kExpSpyReset,
                            kStubSpyReset.data(), kStubSpyReset.size(), "SpyingReset_20e4"));
    record(InstallCallPatch(0x1005f2284ULL, sizeof(kExpSpyReset), kExpSpyReset,
                            kStubSpyReset.data(), kStubSpyReset.size(), "SpyingReset_2284"));
    record(InstallCallPatch(0x1005f2424ULL, sizeof(kExpSpyReset), kExpSpyReset,
                            kStubSpyReset.data(), kStubSpyReset.size(), "SpyingReset_2424"));

    static constexpr uint8_t kExpSpyQuery[6] = {0x41, 0x0f, 0xb6, 0x44, 0x06, 0x08};
    const auto kStubSpyQuery = make_jump_stub(reinterpret_cast<void*>(&StubSpyingQueryU8));
    record(InstallCallPatch(0x1005f202aULL, sizeof(kExpSpyQuery), kExpSpyQuery,
                            kStubSpyQuery.data(), kStubSpyQuery.size(), "SpyingQuery_202a"));
    record(InstallCallPatch(0x1005f2129ULL, sizeof(kExpSpyQuery), kExpSpyQuery,
                            kStubSpyQuery.data(), kStubSpyQuery.size(), "SpyingQuery_2129"));
    record(InstallCallPatch(0x1005f21d2ULL, sizeof(kExpSpyQuery), kExpSpyQuery,
                            kStubSpyQuery.data(), kStubSpyQuery.size(), "SpyingQuery_21d2"));
    record(InstallCallPatch(0x1005f22c9ULL, sizeof(kExpSpyQuery), kExpSpyQuery,
                            kStubSpyQuery.data(), kStubSpyQuery.size(), "SpyingQuery_22c9"));
    record(InstallCallPatch(0x1005f2469ULL, sizeof(kExpSpyQuery), kExpSpyQuery,
                            kStubSpyQuery.data(), kStubSpyQuery.size(), "SpyingQuery_2469"));
    record(InstallCallPatch(0x1005f2514ULL, sizeof(kExpSpyQuery), kExpSpyQuery,
                            kStubSpyQuery.data(), kStubSpyQuery.size(), "SpyingQuery_2514"));

    // 7d. CRUSADE_INFO+0x80[31] linked-list corruption guards (2 writers)
    static constexpr uint8_t kExpCrusadeCount[8] = {
        0x41, 0xff, 0x84, 0xc7, 0x84, 0x00, 0x00, 0x00};
    static constexpr uint8_t kStubCrusadeCount[] = {
        0x83, 0xf8, 0x1f,                                // cmpl $31, %eax
        0x73, 0x08,                                      // jae +8
        0x41, 0xff, 0x84, 0xc7, 0x84, 0x00, 0x00, 0x00,  // incl 0x84(%r15,%rax,8)
        0xc3,                                            // retq
    };
    record(InstallCallPatch(0x100b775d1ULL, sizeof(kExpCrusadeCount), kExpCrusadeCount,
                            kStubCrusadeCount, sizeof(kStubCrusadeCount),
                            "CrusadeFacCountWriteGuard_75d1"));

    static constexpr uint8_t kExpCrusadeScore[8] = {
        0x41, 0x89, 0xb4, 0xc5, 0x80, 0x00, 0x00, 0x00};
    static constexpr uint8_t kStubCrusadeScore[] = {
        0x83, 0xf8, 0x1f,                                // cmpl $31, %eax
        0x73, 0x08,                                      // jae +8
        0x41, 0x89, 0xb4, 0xc5, 0x80, 0x00, 0x00, 0x00,  // movl %esi, 0x80(%r13,%rax,8)
        0xc3,                                            // retq
    };
    record(InstallCallPatch(0x100b77676ULL, sizeof(kExpCrusadeScore), kExpCrusadeScore,
                            kStubCrusadeScore, sizeof(kStubCrusadeScore),
                            "CrusadeFacScoreWriteGuard_7676"));

    // 7e. REGION+0x1d8[31] military presence OOB read guard (0x1004e3308)
    static constexpr uint8_t kExpRegionMilRead[14] = {
        0x41, 0x8b, 0xb1, 0x68, 0x01, 0x00, 0x00,
        0x8b, 0x8c, 0xb1, 0xd8, 0x01, 0x00, 0x00};
    static constexpr uint8_t kStubRegionMilRead[] = {
        0x41, 0x8b, 0xb1, 0x68, 0x01, 0x00, 0x00,  // movl 0x168(%r9), %esi
        0x83, 0xfe, 0x1f,                          // cmpl $31, %esi
        0x72, 0x03,                                // jb +3
        0x31, 0xc9,                                // xorl %ecx, %ecx
        0xc3,                                      // retq
        0x8b, 0x8c, 0xb1, 0xd8, 0x01, 0x00, 0x00,  // movl 0x1d8(%rcx,%rsi,4), %ecx
        0xc3,                                      // retq
    };
    record(InstallCallPatch(0x1004e3308ULL, sizeof(kExpRegionMilRead), kExpRegionMilRead,
                            kStubRegionMilRead, sizeof(kStubRegionMilRead),
                            "RegionMilPresenceReadGuard_3308"));

    // -------------------------------------------------------------------------
    // 8. AI_LTGD (AI_FACTION+0x68, stock 0x590 -> 0xd90): relocate entry[64]
    // from +0x18 to +0x590 (delta +0x578) while keeping +0x3f8..+0x58f in place.
    // Fixes pid 30751 crash at 0x1009b2b2e (g_slave_faction_id=38 smashed +0x4f0).
    // -------------------------------------------------------------------------
    static constexpr uint8_t kOldLtgdSz[5] = {0xbf, 0x90, 0x05, 0x00, 0x00};
    static constexpr uint8_t kNewLtgdSz[5] = {0xbf, 0x90, 0x0d, 0x00, 0x00};
    record(PatchBytes(0x1005db320ULL, kOldLtgdSz, kNewLtgdSz, 5u, "AiLtgdAlloc0xd90"));

    static constexpr uint8_t kOldLtgdCtorInit[5] = {0xb8, 0x36, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewLtgdCtorInit[5] = {0xb8, 0xae, 0x05, 0x00, 0x00};
    record(PatchBytes(0x1004561e6ULL, kOldLtgdCtorInit, kNewLtgdCtorInit, 5u, "AiLtgdCtorInit"));

    static constexpr uint8_t kOldLtgdCtorEnd[6] = {0x48, 0x3d, 0x16, 0x04, 0x00, 0x00};
    static constexpr uint8_t kNewLtgdCtorEnd[6] = {0x48, 0x3d, 0xae, 0x0d, 0x00, 0x00};
    record(PatchBytes(0x100456222ULL, kOldLtgdCtorEnd, kNewLtgdCtorEnd, 6u, "AiLtgdCtorEnd"));

    // Internal AI_LTGD base pointers, loops, and getters
    static constexpr uint8_t kExpLtgdBase5d9[8] = {0x48, 0x8d, 0x47, 0x18, 0x48, 0x89, 0x45, 0xc0};
    static constexpr uint8_t kStubLtgdBase5d9[] = {
        0x48, 0x8d, 0x87, 0x90, 0x05, 0x00, 0x00,  // leaq 0x590(%rdi), %rax
        0x48, 0x89, 0x45, 0xc0,                    // movq %rax, -0x40(%rbp)
        0xc3,
    };
    record(InstallCallPatch(0x1004585d9ULL, sizeof(kExpLtgdBase5d9), kExpLtgdBase5d9,
                            kStubLtgdBase5d9, sizeof(kStubLtgdBase5d9), "AiLtgdBase_5d9"));

    static constexpr uint8_t kExpLtgdBase5f7[8] = {0x4c, 0x8d, 0x7f, 0x1c, 0x49, 0x83, 0xc5, 0x44};
    static constexpr uint8_t kStubLtgdBase5f7[] = {
        0x4c, 0x8d, 0xbf, 0x94, 0x05, 0x00, 0x00,  // leaq 0x594(%rdi), %r15
        0x49, 0x83, 0xc5, 0x44,                    // addq $0x44, %r13
        0xc3,
    };
    record(InstallCallPatch(0x1004585f7ULL, sizeof(kExpLtgdBase5f7), kExpLtgdBase5f7,
                            kStubLtgdBase5f7, sizeof(kStubLtgdBase5f7), "AiLtgdBase_5f7"));

    static constexpr uint8_t kExpLtgdBase9ea[8] = {0x4c, 0x8d, 0x7b, 0x18, 0x48, 0x83, 0xc2, 0x3c};
    static constexpr uint8_t kStubLtgdBase9ea[] = {
        0x4c, 0x8d, 0xbb, 0x90, 0x05, 0x00, 0x00,  // leaq 0x590(%rbx), %r15
        0x48, 0x83, 0xc2, 0x3c,                    // addq $0x3c, %rdx
        0xc3,
    };
    record(InstallCallPatch(0x1004589eaULL, sizeof(kExpLtgdBase9ea), kExpLtgdBase9ea,
                            kStubLtgdBase9ea, sizeof(kStubLtgdBase9ea), "AiLtgdBase_9ea"));

    static constexpr uint8_t kExpLtgdCmpbB29[9] = {
        0x48, 0xc1, 0xe0, 0x05, 0x80, 0x7c, 0x03, 0x34, 0x00};
    static constexpr uint8_t kStubLtgdCmpbB29[] = {
        0x48, 0xc1, 0xe0, 0x05,
        0x80, 0xbc, 0x03, 0xac, 0x05, 0x00, 0x00, 0x00,  // cmpb $0, 0x5ac(%rbx,%rax)
        0xc3,
    };
    record(InstallCallPatch(0x100458b29ULL, sizeof(kExpLtgdCmpbB29), kExpLtgdCmpbB29,
                            kStubLtgdCmpbB29, sizeof(kStubLtgdCmpbB29), "AiLtgdCmpb_b29"));

    static constexpr uint8_t kExpLtgdBaseC07[8] = {0x48, 0x8d, 0x4b, 0x18, 0x48, 0x89, 0x4d, 0xc0};
    static constexpr uint8_t kStubLtgdBaseC07[] = {
        0x48, 0x8d, 0x8b, 0x90, 0x05, 0x00, 0x00,  // leaq 0x590(%rbx), %rcx
        0x48, 0x89, 0x4d, 0xc0,                    // movq %rcx, -0x40(%rbp)
        0xc3,
    };
    record(InstallCallPatch(0x100458c07ULL, sizeof(kExpLtgdBaseC07), kExpLtgdBaseC07,
                            kStubLtgdBaseC07, sizeof(kStubLtgdBaseC07), "AiLtgdBase_c07"));

    static constexpr uint8_t kExpLtgdCmpbDc2[10] = {
        0x48, 0xc1, 0xe0, 0x05, 0x41, 0x80, 0x7c, 0x05, 0x36, 0x00};
    static constexpr uint8_t kStubLtgdCmpbDc2[] = {
        0x48, 0xc1, 0xe0, 0x05,
        0x41, 0x80, 0xbc, 0x05, 0xae, 0x05, 0x00, 0x00, 0x00,  // cmpb $0, 0x5ae(%r13,%rax)
        0xc3,
    };
    record(InstallCallPatch(0x100458dc2ULL, sizeof(kExpLtgdCmpbDc2), kExpLtgdCmpbDc2,
                            kStubLtgdCmpbDc2, sizeof(kStubLtgdCmpbDc2), "AiLtgdCmpb_dc2"));

    static constexpr uint8_t kExpLtgdCmpbDce[6] = {0x41, 0x80, 0x7c, 0x05, 0x34, 0x00};
    static constexpr uint8_t kStubLtgdCmpbDce[] = {
        0x41, 0x80, 0xbc, 0x05, 0xac, 0x05, 0x00, 0x00, 0x00,  // cmpb $0, 0x5ac(%r13,%rax)
        0xc3,
    };
    record(InstallCallPatch(0x100458dceULL, sizeof(kExpLtgdCmpbDce), kExpLtgdCmpbDce,
                            kStubLtgdCmpbDce, sizeof(kStubLtgdCmpbDce), "AiLtgdCmpb_dce"));

    static constexpr uint8_t kExpLtgdBaseE9a[12] = {
        0x48, 0x8d, 0x58, 0x18, 0x45, 0x8b, 0xb4, 0x24, 0xf4, 0x01, 0x00, 0x00};
    static constexpr uint8_t kStubLtgdBaseE9a[] = {
        0x48, 0x8d, 0x98, 0x90, 0x05, 0x00, 0x00,              // leaq 0x590(%rax), %rbx
        0x45, 0x8b, 0xb4, 0x24, 0xf4, 0x01, 0x00, 0x00,        // movl 0x1f4(%r12), %r14d
        0xc3,
    };
    record(InstallCallPatch(0x100458e9aULL, sizeof(kExpLtgdBaseE9a), kExpLtgdBaseE9a,
                            kStubLtgdBaseE9a, sizeof(kStubLtgdBaseE9a), "AiLtgdBase_e9a"));

    static constexpr uint8_t kExpLtgdBase957f[8] = {0x48, 0x8d, 0x41, 0x36, 0x48, 0x89, 0x45, 0x88};
    static constexpr uint8_t kStubLtgdBase957f[] = {
        0x48, 0x8d, 0x81, 0xae, 0x05, 0x00, 0x00,  // leaq 0x5ae(%rcx), %rax
        0x48, 0x89, 0x45, 0x88,                    // movq %rax, -0x78(%rbp)
        0xc3,
    };
    record(InstallCallPatch(0x10045957fULL, sizeof(kExpLtgdBase957f), kExpLtgdBase957f,
                            kStubLtgdBase957f, sizeof(kStubLtgdBase957f), "AiLtgdBase_957f"));

    static constexpr uint8_t kExpLtgdBase9ef2[7] = {0x48, 0x83, 0xc3, 0x28, 0x45, 0x31, 0xe4};
    static constexpr uint8_t kStubLtgdBase9ef2[] = {
        0x48, 0x81, 0xc3, 0xa0, 0x05, 0x00, 0x00,  // addq $0x5a0, %rbx
        0x45, 0x31, 0xe4,                          // xorl %r12d, %r12d
        0xc3,
    };
    record(InstallCallPatch(0x100459ef2ULL, sizeof(kExpLtgdBase9ef2), kExpLtgdBase9ef2,
                            kStubLtgdBase9ef2, sizeof(kStubLtgdBase9ef2), "AiLtgdBase_9ef2"));

    static constexpr uint8_t kExpLtgdBaseA10d[7] = {0x4c, 0x8d, 0x6b, 0x34, 0x45, 0x31, 0xff};
    static constexpr uint8_t kStubLtgdBaseA10d[] = {
        0x4c, 0x8d, 0xab, 0xac, 0x05, 0x00, 0x00,  // leaq 0x5ac(%rbx), %r13
        0x45, 0x31, 0xff,                          // xorl %r15d, %r15d
        0xc3,
    };
    record(InstallCallPatch(0x10045a10dULL, sizeof(kExpLtgdBaseA10d), kExpLtgdBaseA10d,
                            kStubLtgdBaseA10d, sizeof(kStubLtgdBaseA10d), "AiLtgdBase_a10d"));

    static constexpr uint8_t kExpLtgdBaseA18e[8] = {0x49, 0x83, 0xc4, 0x50, 0x4c, 0x8d, 0x73, 0x36};
    static constexpr uint8_t kStubLtgdBaseA18e[] = {
        0x49, 0x83, 0xc4, 0x50,                    // addq $0x50, %r12
        0x4c, 0x8d, 0xb3, 0xae, 0x05, 0x00, 0x00,  // leaq 0x5ae(%rbx), %r14
        0xc3,
    };
    record(InstallCallPatch(0x10045a18eULL, sizeof(kExpLtgdBaseA18e), kExpLtgdBaseA18e,
                            kStubLtgdBaseA18e, sizeof(kStubLtgdBaseA18e), "AiLtgdBase_a18e"));

    static constexpr uint8_t kOldR12Cmp31[4] = {0x49, 0x83, 0xfc, 0x1f};
    static constexpr uint8_t kNewR12Cmp64[4] = {0x49, 0x83, 0xfc, 0x40};
    record(PatchBytes(0x10045861bULL, kOldR12Cmp31, kNewR12Cmp64, 4u, "AiLtgdLoop_861b"));
    record(PatchBytes(0x100459f17ULL, kOldR12Cmp31, kNewR12Cmp64, 4u, "AiLtgdLoop_9f17"));

    static constexpr uint8_t kOldR15Cmp31[4] = {0x49, 0x83, 0xff, 0x1f};
    static constexpr uint8_t kNewR15Cmp64[4] = {0x49, 0x83, 0xff, 0x40};
    record(PatchBytes(0x10045a12eULL, kOldR15Cmp31, kNewR15Cmp64, 4u, "AiLtgdLoop_a12e"));
    record(PatchBytes(0x10045a202ULL, kOldR15Cmp31, kNewR15Cmp64, 4u, "AiLtgdLoop_a202"));

    static constexpr uint8_t kExpLtgdReadA8c1[11] = {
        0x48, 0xc1, 0xe0, 0x05, 0xf3, 0x41, 0x0f, 0x10, 0x44, 0x07, 0x30};
    static constexpr uint8_t kStubLtgdReadA8c1[] = {
        0x48, 0xc1, 0xe0, 0x05,
        0xf3, 0x41, 0x0f, 0x10, 0x84, 0x07, 0xa8, 0x05, 0x00, 0x00,  // movss 0x5a8(%r15,%rax), %xmm0
        0xc3,
    };
    record(InstallCallPatch(0x10045a8c1ULL, sizeof(kExpLtgdReadA8c1), kExpLtgdReadA8c1,
                            kStubLtgdReadA8c1, sizeof(kStubLtgdReadA8c1), "AiLtgdRead_a8c1"));

    static constexpr uint8_t kExpLtgdReadA9b6[10] = {
        0x48, 0xc1, 0xe1, 0x05, 0xf3, 0x0f, 0x10, 0x4c, 0x0f, 0x2c};
    static constexpr uint8_t kStubLtgdReadA9b6[] = {
        0x48, 0xc1, 0xe1, 0x05,
        0xf3, 0x0f, 0x10, 0x8c, 0x0f, 0xa4, 0x05, 0x00, 0x00,  // movss 0x5a4(%rdi,%rcx), %xmm1
        0xc3,
    };
    record(InstallCallPatch(0x10045a9b6ULL, sizeof(kExpLtgdReadA9b6), kExpLtgdReadA9b6,
                            kStubLtgdReadA9b6, sizeof(kStubLtgdReadA9b6), "AiLtgdRead_a9b6"));

    static constexpr uint8_t kExpLtgdReadA9e6[10] = {
        0x48, 0xc1, 0xe0, 0x05, 0xf3, 0x0f, 0x10, 0x4c, 0x07, 0x30};
    static constexpr uint8_t kStubLtgdReadA9e6[] = {
        0x48, 0xc1, 0xe0, 0x05,
        0xf3, 0x0f, 0x10, 0x8c, 0x07, 0xa8, 0x05, 0x00, 0x00,  // movss 0x5a8(%rdi,%rax), %xmm1
        0xc3,
    };
    record(InstallCallPatch(0x10045a9e6ULL, sizeof(kExpLtgdReadA9e6), kExpLtgdReadA9e6,
                            kStubLtgdReadA9e6, sizeof(kStubLtgdReadA9e6), "AiLtgdRead_a9e6"));

    static constexpr uint8_t kExpLtgdAddrA9fb[7] = {0x48, 0x01, 0xf8, 0x48, 0x83, 0xc0, 0x30};
    static constexpr uint8_t kStubLtgdAddrA9fb[] = {
        0x48, 0x01, 0xf8,                    // addq %rdi, %rax
        0x48, 0x05, 0xa8, 0x05, 0x00, 0x00,  // addq $0x5a8, %rax
        0xc3,
    };
    record(InstallCallPatch(0x10045a9fbULL, sizeof(kExpLtgdAddrA9fb), kExpLtgdAddrA9fb,
                            kStubLtgdAddrA9fb, sizeof(kStubLtgdAddrA9fb), "AiLtgdAddr_a9fb"));

    static constexpr uint8_t kExpLtgdCmpbAb2f[10] = {
        0x48, 0xc1, 0xe0, 0x05, 0x41, 0x80, 0x7c, 0x06, 0x36, 0x00};
    static constexpr uint8_t kStubLtgdCmpbAb2f[] = {
        0x48, 0xc1, 0xe0, 0x05,
        0x41, 0x80, 0xbc, 0x06, 0xae, 0x05, 0x00, 0x00, 0x00,  // cmpb $0, 0x5ae(%r14,%rax)
        0xc3,
    };
    record(InstallCallPatch(0x10045ab2fULL, sizeof(kExpLtgdCmpbAb2f), kExpLtgdCmpbAb2f,
                            kStubLtgdCmpbAb2f, sizeof(kStubLtgdCmpbAb2f), "AiLtgdCmpb_ab2f"));

    static constexpr uint8_t kExpLtgdGetAc04[11] = {
        0x89, 0xf0, 0x48, 0xc1, 0xe0, 0x05, 0x0f, 0xb6, 0x44, 0x07, 0x36};
    static constexpr uint8_t kStubLtgdGetAc04[] = {
        0x83, 0xfe, 0x40,                                      // cmpl $64, %esi
        0x72, 0x03,                                            // jb +3
        0x31, 0xc0,                                            // xorl %eax, %eax
        0xc3,
        0x89, 0xf0,                                            // movl %esi, %eax
        0x48, 0xc1, 0xe0, 0x05,                                // shlq $5, %rax
        0x0f, 0xb6, 0x84, 0x07, 0xae, 0x05, 0x00, 0x00,        // movzbl 0x5ae(%rdi,%rax), %eax
        0xc3,
    };
    record(InstallCallPatch(0x10045ac04ULL, sizeof(kExpLtgdGetAc04), kExpLtgdGetAc04,
                            kStubLtgdGetAc04, sizeof(kStubLtgdGetAc04), "AiLtgdGet_ac04"));

    static constexpr uint8_t kExpLtgdGetAc24[11] = {
        0x89, 0xf0, 0x48, 0xc1, 0xe0, 0x05, 0x0f, 0xb6, 0x44, 0x07, 0x34};
    static constexpr uint8_t kStubLtgdGetAc24[] = {
        0x83, 0xfe, 0x40,                                      // cmpl $64, %esi
        0x72, 0x03,                                            // jb +3
        0x31, 0xc0,                                            // xorl %eax, %eax
        0xc3,
        0x89, 0xf0,                                            // movl %esi, %eax
        0x48, 0xc1, 0xe0, 0x05,                                // shlq $5, %rax
        0x0f, 0xb6, 0x84, 0x07, 0xac, 0x05, 0x00, 0x00,        // movzbl 0x5ac(%rdi,%rax), %eax
        0xc3,
    };
    record(InstallCallPatch(0x10045ac24ULL, sizeof(kExpLtgdGetAc24), kExpLtgdGetAc24,
                            kStubLtgdGetAc24, sizeof(kStubLtgdGetAc24), "AiLtgdGet_ac24"));

    // External AI_LTGD readers (1 base ptr + 18 cmpb $0, 0x34/0x35/0x36(%base,%idx))
    static constexpr uint8_t kExpLtgdExtAceb[8] = {0x48, 0x8b, 0x71, 0x68, 0x48, 0x83, 0xc6, 0x18};
    static constexpr uint8_t kStubLtgdExtAceb[] = {
        0x48, 0x8b, 0x71, 0x68,                    // movq 0x68(%rcx), %rsi
        0x48, 0x81, 0xc6, 0x90, 0x05, 0x00, 0x00,  // addq $0x590, %rsi
        0xc3,
    };
    record(InstallCallPatch(0x10092acebULL, sizeof(kExpLtgdExtAceb), kExpLtgdExtAceb,
                            kStubLtgdExtAceb, sizeof(kStubLtgdExtAceb), "AiLtgdExt_92aceb"));

    auto make_ltgd_cmpb_stub = [](const uint8_t* exp, size_t elen,
                                 std::array<uint8_t, 10>& stub) -> size_t {
      const uint32_t new_off = static_cast<uint32_t>(exp[elen - 2]) + 0x578u;
      size_t si = 0;
      if (elen == 6u) stub[si++] = exp[0];
      stub[si++] = 0x80;
      stub[si++] = 0xbc;
      stub[si++] = exp[elen - 3];
      std::memcpy(stub.data() + si, &new_off, 4u);
      si += 4u;
      stub[si++] = 0x00;
      stub[si++] = 0xc3;
      return si;
    };
    std::array<uint8_t, 10> ltgd_stub{};
    static constexpr uint8_t kExpLtgd_caf18[6] = {0x41, 0x80, 0x7c, 0x05, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_cb416[5] = {0x80, 0x7c, 0x08, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_222381[6] = {0x41, 0x80, 0x7c, 0x05, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_222548[6] = {0x41, 0x80, 0x7c, 0x04, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_509140[5] = {0x80, 0x7c, 0x11, 0x36, 0x00};
    static constexpr uint8_t kExpLtgd_5091c7[6] = {0x42, 0x80, 0x7c, 0x06, 0x36, 0x00};
    static constexpr uint8_t kExpLtgd_509363[5] = {0x80, 0x7c, 0x32, 0x36, 0x00};
    static constexpr uint8_t kExpLtgd_50938f[5] = {0x80, 0x7c, 0x01, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_50aad4[6] = {0x41, 0x80, 0x7c, 0x07, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_8e209c[6] = {0x41, 0x80, 0x7c, 0x05, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_8e236d[5] = {0x80, 0x7c, 0x03, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_8e23b1[6] = {0x41, 0x80, 0x7c, 0x06, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_8e63a7[5] = {0x80, 0x7c, 0x03, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_8e6478[6] = {0x41, 0x80, 0x7c, 0x07, 0x34, 0x00};
    static constexpr uint8_t kExpLtgd_9b35f6[6] = {0x42, 0x80, 0x7c, 0x07, 0x35, 0x00};
    static constexpr uint8_t kExpLtgd_9c22c8[5] = {0x80, 0x7c, 0x17, 0x36, 0x00};
    static constexpr uint8_t kExpLtgd_9c2c72[5] = {0x80, 0x7c, 0x07, 0x36, 0x00};
    static constexpr uint8_t kExpLtgd_af6af3[5] = {0x80, 0x7c, 0x01, 0x34, 0x00};
    record(InstallCallPatch(0x1000caf18ULL, sizeof(kExpLtgd_caf18), kExpLtgd_caf18, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_caf18, sizeof(kExpLtgd_caf18), ltgd_stub),
                            "AiLtgdExt_caf18"));
    record(InstallCallPatch(0x1000cb416ULL, sizeof(kExpLtgd_cb416), kExpLtgd_cb416, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_cb416, sizeof(kExpLtgd_cb416), ltgd_stub),
                            "AiLtgdExt_cb416"));
    record(InstallCallPatch(0x100222381ULL, sizeof(kExpLtgd_222381), kExpLtgd_222381, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_222381, sizeof(kExpLtgd_222381), ltgd_stub),
                            "AiLtgdExt_222381"));
    record(InstallCallPatch(0x100222548ULL, sizeof(kExpLtgd_222548), kExpLtgd_222548, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_222548, sizeof(kExpLtgd_222548), ltgd_stub),
                            "AiLtgdExt_222548"));
    record(InstallCallPatch(0x100509140ULL, sizeof(kExpLtgd_509140), kExpLtgd_509140, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_509140, sizeof(kExpLtgd_509140), ltgd_stub),
                            "AiLtgdExt_509140"));
    record(InstallCallPatch(0x1005091c7ULL, sizeof(kExpLtgd_5091c7), kExpLtgd_5091c7, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_5091c7, sizeof(kExpLtgd_5091c7), ltgd_stub),
                            "AiLtgdExt_5091c7"));
    record(InstallCallPatch(0x100509363ULL, sizeof(kExpLtgd_509363), kExpLtgd_509363, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_509363, sizeof(kExpLtgd_509363), ltgd_stub),
                            "AiLtgdExt_509363"));
    record(InstallCallPatch(0x10050938fULL, sizeof(kExpLtgd_50938f), kExpLtgd_50938f, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_50938f, sizeof(kExpLtgd_50938f), ltgd_stub),
                            "AiLtgdExt_50938f"));
    record(InstallCallPatch(0x10050aad4ULL, sizeof(kExpLtgd_50aad4), kExpLtgd_50aad4, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_50aad4, sizeof(kExpLtgd_50aad4), ltgd_stub),
                            "AiLtgdExt_50aad4"));
    record(InstallCallPatch(0x1008e209cULL, sizeof(kExpLtgd_8e209c), kExpLtgd_8e209c, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_8e209c, sizeof(kExpLtgd_8e209c), ltgd_stub),
                            "AiLtgdExt_8e209c"));
    record(InstallCallPatch(0x1008e236dULL, sizeof(kExpLtgd_8e236d), kExpLtgd_8e236d, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_8e236d, sizeof(kExpLtgd_8e236d), ltgd_stub),
                            "AiLtgdExt_8e236d"));
    record(InstallCallPatch(0x1008e23b1ULL, sizeof(kExpLtgd_8e23b1), kExpLtgd_8e23b1, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_8e23b1, sizeof(kExpLtgd_8e23b1), ltgd_stub),
                            "AiLtgdExt_8e23b1"));
    record(InstallCallPatch(0x1008e63a7ULL, sizeof(kExpLtgd_8e63a7), kExpLtgd_8e63a7, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_8e63a7, sizeof(kExpLtgd_8e63a7), ltgd_stub),
                            "AiLtgdExt_8e63a7"));
    record(InstallCallPatch(0x1008e6478ULL, sizeof(kExpLtgd_8e6478), kExpLtgd_8e6478, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_8e6478, sizeof(kExpLtgd_8e6478), ltgd_stub),
                            "AiLtgdExt_8e6478"));
    record(InstallCallPatch(0x1009b35f6ULL, sizeof(kExpLtgd_9b35f6), kExpLtgd_9b35f6, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_9b35f6, sizeof(kExpLtgd_9b35f6), ltgd_stub),
                            "AiLtgdExt_9b35f6"));
    record(InstallCallPatch(0x1009c22c8ULL, sizeof(kExpLtgd_9c22c8), kExpLtgd_9c22c8, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_9c22c8, sizeof(kExpLtgd_9c22c8), ltgd_stub),
                            "AiLtgdExt_9c22c8"));
    record(InstallCallPatch(0x1009c2c72ULL, sizeof(kExpLtgd_9c2c72), kExpLtgd_9c2c72, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_9c2c72, sizeof(kExpLtgd_9c2c72), ltgd_stub),
                            "AiLtgdExt_9c2c72"));
    record(InstallCallPatch(0x100af6af3ULL, sizeof(kExpLtgd_af6af3), kExpLtgd_af6af3, ltgd_stub.data(),
                            make_ltgd_cmpb_stub(kExpLtgd_af6af3, sizeof(kExpLtgd_af6af3), ltgd_stub),
                            "AiLtgdExt_af6af3"));

    // -------------------------------------------------------------------------
    // 9. AI_DIPLOMACY (AI_FACTION+0x38, stock 0x618 -> 0xc48): expand +0x3c[31]
    // to 64*0x30 bytes in place and shift trailing fields 0x60c->0xc3c, 0x610->0xc40.
    // -------------------------------------------------------------------------
    static constexpr uint8_t kOldAiDiplSz[5] = {0xbf, 0x18, 0x06, 0x00, 0x00};
    static constexpr uint8_t kNewAiDiplSz[5] = {0xbf, 0x48, 0x0c, 0x00, 0x00};
    record(PatchBytes(0x1005db304ULL, kOldAiDiplSz, kNewAiDiplSz, 5u, "AiDiplAlloc1"));
    record(PatchBytes(0x1005dba50ULL, kOldAiDiplSz, kNewAiDiplSz, 5u, "AiDiplAlloc2"));

    static constexpr uint8_t kOldDiplCtor1[6] = {0x48, 0x3d, 0x38, 0x06, 0x00, 0x00};
    static constexpr uint8_t kNewDiplCtor1[6] = {0x48, 0x3d, 0x68, 0x0c, 0x00, 0x00};
    record(PatchBytes(0x10092a1c5ULL, kOldDiplCtor1, kNewDiplCtor1, 6u, "AiDiplCtor1End"));

    static constexpr uint8_t kOldDiplCtor2[7] = {0x48, 0x81, 0xf9, 0xd0, 0x05, 0x00, 0x00};
    static constexpr uint8_t kNewDiplCtor2[7] = {0x48, 0x81, 0xf9, 0x00, 0x0c, 0x00, 0x00};
    record(PatchBytes(0x1009263a5ULL, kOldDiplCtor2, kNewDiplCtor2, 7u, "AiDiplCtor2End"));

    static constexpr uint8_t kOld60c[4] = {0x0c, 0x06, 0x00, 0x00};
    static constexpr uint8_t kNewC3c[4] = {0x3c, 0x0c, 0x00, 0x00};
    static constexpr uint64_t kAiDipl60cSites[] = {
        0x1009263b1ULL, 0x100926ad4ULL, 0x100926ae9ULL, 0x100926afeULL,
        0x100926b0aULL, 0x10092a1d0ULL, 0x10092a83bULL, 0x100b0aeebULL,
    };
    for (size_t i = 0; i < sizeof(kAiDipl60cSites) / sizeof(kAiDipl60cSites[0]); ++i) {
      record(PatchBytes(kAiDipl60cSites[i], kOld60c, kNewC3c, 4u, "AiDiplOff60c"));
    }

    static constexpr uint8_t kOld610[4] = {0x10, 0x06, 0x00, 0x00};
    static constexpr uint8_t kNewC40[4] = {0x40, 0x0c, 0x00, 0x00};
    static constexpr uint64_t kAiDipl610Sites[] = {
        0x10092695eULL, 0x100926977ULL, 0x100926990ULL, 0x10092699cULL,
        0x10092ac76ULL, 0x10092ac8fULL, 0x10092aca8ULL, 0x10092acb4ULL,
        0x100b0b77bULL,
    };
    for (size_t i = 0; i < sizeof(kAiDipl610Sites) / sizeof(kAiDipl610Sites[0]); ++i) {
      record(PatchBytes(kAiDipl610Sites[i], kOld610, kNewC40, 4u, "AiDiplOff610"));
    }

    static constexpr uint8_t kOldR13Cmp31[4] = {0x49, 0x83, 0xfd, 0x1f};
    static constexpr uint8_t kNewR13Cmp64[4] = {0x49, 0x83, 0xfd, 0x40};
    record(PatchBytes(0x10092908cULL, kOldR13Cmp31, kNewR13Cmp64, 4u, "AiDiplLoop_908c"));
    record(PatchBytes(0x10092ac11ULL, kOldR13Cmp31, kNewR13Cmp64, 4u, "AiDiplLoop_ac11"));
    record(PatchBytes(0x10092af9fULL, kOldR13Cmp31, kNewR13Cmp64, 4u, "AiDiplLoop_af9f"));

    record(PatchBytes(0x10092a2c9ULL, kOldR12Cmp31, kNewR12Cmp64, 4u, "AiDiplLoop_a2c9"));
    record(PatchBytes(0x10092b0faULL, kOldR12Cmp31, kNewR12Cmp64, 4u, "AiDiplLoop_b0fa"));

    static constexpr uint8_t kOldRdxCmp31[4] = {0x48, 0x83, 0xfa, 0x1f};
    static constexpr uint8_t kNewRdxCmp64[4] = {0x48, 0x83, 0xfa, 0x40};
    record(PatchBytes(0x10092a7e9ULL, kOldRdxCmp31, kNewRdxCmp64, 4u, "AiDiplLoop_a7e9"));

    record(PatchBytes(0x10092a8b3ULL, kOldR15Cmp31, kNewR15Cmp64, 4u, "AiDiplLoop_a8b3"));

    static constexpr uint8_t kOldR10Cmp31[4] = {0x49, 0x83, 0xfa, 0x1f};
    static constexpr uint8_t kNewR10Cmp64[4] = {0x49, 0x83, 0xfa, 0x40};
    record(PatchBytes(0x10092ae5aULL, kOldR10Cmp31, kNewR10Cmp64, 4u, "AiDiplLoop_ae5a"));

    // -------------------------------------------------------------------------
    // 10. Relocate BSS global 0x103a85820 (uint8_t[31][8] -> 64*8 near slab).
    // -------------------------------------------------------------------------
    if (!g_bss_103a85820_slab) {
      g_bss_103a85820_slab = static_cast<uint8_t*>(AllocNearDataSlab(64u * 8u));
      if (g_bss_103a85820_slab) {
        std::memset(g_bss_103a85820_slab, 0x01, 64u * 8u);
        std::memcpy(g_bss_103a85820_slab,
                    reinterpret_cast<const void*>(GameAddr(0x103a85820ULL)), 31u * 8u);
      }
    }
    static constexpr uint8_t kPfx488d05[3] = {0x48, 0x8d, 0x05};
    static constexpr uint8_t kPfx488d0d[3] = {0x48, 0x8d, 0x0d};
    static constexpr uint8_t kPfx488d15[3] = {0x48, 0x8d, 0x15};
    static constexpr uint8_t kPfx488d1d[3] = {0x48, 0x8d, 0x1d};
    static constexpr uint8_t kPfx488d35[3] = {0x48, 0x8d, 0x35};
    static constexpr uint8_t kPfx488d3d[3] = {0x48, 0x8d, 0x3d};
    static constexpr uint8_t kPfx4c8d05[3] = {0x4c, 0x8d, 0x05};
    static constexpr uint8_t kPfx4c8d1d[3] = {0x4c, 0x8d, 0x1d};
    static constexpr uint8_t kPfx4c8d25[3] = {0x4c, 0x8d, 0x25};
    static constexpr uint8_t kPfx4c8d2d[3] = {0x4c, 0x8d, 0x2d};
    static constexpr uint8_t kPfx4c8d35[3] = {0x4c, 0x8d, 0x35};
    static constexpr uint8_t kPfx4c8d3d[3] = {0x4c, 0x8d, 0x3d};
    if (g_bss_103a85820_slab) {
      const uintptr_t slab = reinterpret_cast<uintptr_t>(g_bss_103a85820_slab);
      record(PatchRipDisp32ToAddr(0x1001bff3bULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1001c012bULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1001c033bULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1001c052bULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1001c071bULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1001c090bULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1001c0e65ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1001c1199ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x100351a68ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x100351ed5ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1003522a5ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10035267eULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1004efa18ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1004efb04ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1006015caULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x100829fc4ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082a342ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082a6b4ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082a9f4ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082ac0fULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082ada2ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082af94ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082b2ebULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082b5fbULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082b8baULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082bdc7ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x10082bfb7ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x100830349ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x1008306c8ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x100830ac7ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x100830e17ULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
      record(PatchRipDisp32ToAddr(0x100831fffULL, 3u, 7u, kPfx488d05, 3u, 0x103a85820ULL, slab, "Reloc_103a85820"));
    } else {
      ++stats.failed;
    }

    // -------------------------------------------------------------------------
    // 11. Relocate BSS global 0x103a09cd8 (AI_GLOBAL_FACTION_STATS 64*0x40).
    // -------------------------------------------------------------------------
    if (!g_bss_103a09cd8_slab) {
      g_bss_103a09cd8_slab = static_cast<uint8_t*>(AllocNearDataSlab(64u * 0x40u));
      if (g_bss_103a09cd8_slab) {
        for (size_t i = 0; i < 64u; ++i) {
          const uint32_t kInvalidFid = 0x1fu;
          std::memcpy(g_bss_103a09cd8_slab + i * 0x40u + 0x3cu, &kInvalidFid, 4u);
        }
        std::memcpy(g_bss_103a09cd8_slab,
                    reinterpret_cast<const void*>(GameAddr(0x103a09cd8ULL)), 31u * 0x40u);
      }
    }
    if (g_bss_103a09cd8_slab) {
      const uintptr_t slab = reinterpret_cast<uintptr_t>(g_bss_103a09cd8_slab);
      record(PatchRipDisp32ToAddr(0x1000b655cULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1000b6c10ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1000b6d28ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1000b7031ULL, 3u, 7u, kPfx4c8d05, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100175434ULL, 3u, 7u, kPfx488d1d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100175728ULL, 3u, 7u, kPfx488d1d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1001757b2ULL, 3u, 7u, kPfx488d05, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100175825ULL, 3u, 7u, kPfx4c8d35, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10017596cULL, 3u, 7u, kPfx488d05, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1001759ebULL, 3u, 7u, kPfx488d05, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100175e40ULL, 3u, 7u, kPfx488d3d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100175f42ULL, 3u, 7u, kPfx488d05, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100175f74ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100176053ULL, 3u, 7u, kPfx488d05, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10017bc6aULL, 3u, 7u, kPfx488d15, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1004590f1ULL, 3u, 7u, kPfx488d35, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10050b064ULL, 3u, 7u, kPfx488d15, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1007d7654ULL, 3u, 7u, kPfx488d35, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10090f9ffULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10092692fULL, 3u, 7u, kPfx488d15, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1009269f3ULL, 3u, 7u, kPfx488d05, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100926a7dULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100926b98ULL, 3u, 7u, kPfx4c8d25, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100926d92ULL, 3u, 7u, kPfx4c8d2d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100926f0fULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100928a86ULL, 3u, 7u, kPfx488d15, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1009293d6ULL, 3u, 7u, kPfx4c8d3d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10092ac3fULL, 3u, 7u, kPfx488d15, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10092ad25ULL, 3u, 7u, kPfx488d35, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10092ad3bULL, 3u, 7u, kPfx488d15, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x10092ad70ULL, 3u, 7u, kPfx4c8d1d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100951893ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100951973ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1009cd5f1ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x1009cd728ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100b0b7bbULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100bbcb07ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a09cd8ULL, slab, "Reloc_103a09cd8"));
      record(PatchRipDisp32ToAddr(0x100176295ULL, 3u, 7u, kPfx488d1d, 3u, 0x103a09d04ULL, slab + 0x2cu, "Reloc_103a09cd8"));
    } else {
      ++stats.failed;
    }

    // -------------------------------------------------------------------------
    // 12. Relocate BSS global 0x1039ff0f4 (AI_DIFFICULTY_FLAGS 64*6).
    // -------------------------------------------------------------------------
    if (!g_bss_1039ff0f4_slab) {
      g_bss_1039ff0f4_slab = static_cast<uint8_t*>(AllocNearDataSlab(64u * 6u));
      if (g_bss_1039ff0f4_slab) {
        std::memcpy(g_bss_1039ff0f4_slab,
                    reinterpret_cast<const void*>(GameAddr(0x1039ff0f4ULL)), 31u * 6u);
      }
    }
    if (g_bss_1039ff0f4_slab) {
      const uintptr_t slab = reinterpret_cast<uintptr_t>(g_bss_1039ff0f4_slab);
      record(PatchRipDisp32ToAddr(0x1000b6d7aULL, 3u, 7u, kPfx488d15, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b6dbaULL, 3u, 7u, kPfx488d15, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b6dfaULL, 3u, 7u, kPfx488d15, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b6e31ULL, 3u, 7u, kPfx4c8d25, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b6eeaULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b6f37ULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b6f6aULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b6faaULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b7002ULL, 3u, 7u, kPfx488d35, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b701fULL, 3u, 7u, kPfx488d3d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b707aULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b70d3ULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b7113ULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b718aULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b71aaULL, 3u, 7u, kPfx488d0d, 3u, 0x1039ff0f4ULL, slab, "Reloc_1039ff0f4"));
      record(PatchRipDisp32ToAddr(0x1000b6a32ULL, 3u, 7u, kPfx4c8d25, 3u, 0x1039ff0f9ULL, slab + 5u, "Reloc_1039ff0f4"));
      g_mfmtw_ret_clear_ai_diff = GameAddr(0x1000b69efULL);
      static constexpr uint8_t kExpClearAiDiff[14] = {
          0x48, 0x89, 0xdf, 0x31, 0xf6, 0xe8, 0x20, 0x48, 0xb4, 0x00, 0x84, 0xc0, 0x74, 0x13};
      record(InstallMidFunctionJump(0x1000b6596ULL, sizeof(kExpClearAiDiff), kExpClearAiDiff,
                                    reinterpret_cast<void*>(&StubClearAiDifficultyFlags),
                                    "ClearAiDifficultyFlags64"));
    } else {
      ++stats.failed;
    }

    // -------------------------------------------------------------------------
    // 13. GENERAL_SPEECH (0x100accb6b) guard: clamp fid >= 31 before +0x3f.
    // -------------------------------------------------------------------------
    static constexpr uint8_t kExpSpeechClamp[9] = {
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00, 0x83, 0xc0, 0x3f};
    static constexpr uint8_t kStubSpeechClamp[] = {
        0x8b, 0x80, 0x68, 0x01, 0x00, 0x00,  // movl 0x168(%rax), %eax
        0x83, 0xf8, 0x1f,                    // cmpl $31, %eax
        0x72, 0x02,                          // jb +2
        0x31, 0xc0,                          // xorl %eax, %eax
        0x83, 0xc0, 0x3f,                    // addl $0x3f, %eax
        0xc3,
    };
    record(InstallCallPatch(0x100accb6bULL, sizeof(kExpSpeechClamp), kExpSpeechClamp,
                            kStubSpeechClamp, sizeof(kStubSpeechClamp), "SpeechFacIdGuard_cb6b"));

    // -------------------------------------------------------------------------
    // 14. Relocate BSS global 0x103a0a498 (AI_GLOBAL_FACTION_PAIR_STATS 64x64x12),
    //     enable 64-faction updates in 0x1001753d0, and guard divl at 0x10090fa23.
    // -------------------------------------------------------------------------
    if (!g_bss_103a0a498_slab) {
      g_bss_103a0a498_slab = static_cast<uint8_t*>(AllocNearDataSlab(64u * 64u * 12u));
      if (g_bss_103a0a498_slab) {
        std::memset(g_bss_103a0a498_slab, 0, 64u * 64u * 12u);
      }
    }
    if (g_bss_103a0a498_slab) {
      const uintptr_t pair_slab = reinterpret_cast<uintptr_t>(g_bss_103a0a498_slab);
      record(PatchRipDisp32ToAddr(0x1000b6aecULL, 3u, 7u, kPfx488d3d, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x1000b7094ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x1001760a0ULL, 3u, 7u, kPfx488d05, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x10017623fULL, 3u, 7u, kPfx488d05, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x10017626dULL, 3u, 7u, kPfx488d05, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x100176355ULL, 3u, 7u, kPfx488d35, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x100176370ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x100926a64ULL, 3u, 7u, kPfx488d15, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x100926b6eULL, 3u, 7u, kPfx488d15, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x100926c84ULL, 3u, 7u, kPfx488d05, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x100926f2fULL, 3u, 7u, kPfx488d0d, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));
      record(PatchRipDisp32ToAddr(0x1009271d8ULL, 3u, 7u, kPfx488d0d, 3u, 0x103a0a498ULL, pair_slab, "Reloc_103a0a498"));

      // 7 row-stride (* 31 -> * 64) sites
      static constexpr uint8_t kOldPairB6a0b[6] = {0xc1, 0xe0, 0x05, 0x44, 0x29, 0xf0};
      static constexpr uint8_t kNewPairB6a0b[6] = {0xc1, 0xe0, 0x06, 0x90, 0x90, 0x90};
      record(PatchBytes(0x1000b6a0bULL, kOldPairB6a0b, kNewPairB6a0b, 6u, "PairStride_b6a0b"));

      static constexpr uint8_t kOldPairB7089[5] = {0xc1, 0xe0, 0x05, 0x29, 0xf0};
      static constexpr uint8_t kNewPairB7089[5] = {0xc1, 0xe0, 0x06, 0x90, 0x90};
      record(PatchBytes(0x1000b7089ULL, kOldPairB7089, kNewPairB7089, 5u, "PairStride_b7089"));

      static constexpr uint8_t kOldPair17573f[7] = {0x49, 0xc1, 0xe4, 0x05, 0x4d, 0x29, 0xf4};
      static constexpr uint8_t kNewPair17573f[7] = {0x49, 0xc1, 0xe4, 0x06, 0x90, 0x90, 0x90};
      record(PatchBytes(0x10017573fULL, kOldPair17573f, kNewPair17573f, 7u, "PairStride_17573f"));

      static constexpr uint8_t kOldPair176343[7] = {0x48, 0xc1, 0xe1, 0x05, 0x4c, 0x29, 0xf1};
      static constexpr uint8_t kNewPair176343[7] = {0x48, 0xc1, 0xe1, 0x06, 0x90, 0x90, 0x90};
      record(PatchBytes(0x100176343ULL, kOldPair176343, kNewPair176343, 7u, "PairStride_176343"));

      static constexpr uint8_t kOldPair926a55[5] = {0xc1, 0xe1, 0x05, 0x29, 0xc1};
      static constexpr uint8_t kNewPair926a55[5] = {0xc1, 0xe1, 0x06, 0x90, 0x90};
      record(PatchBytes(0x100926a55ULL, kOldPair926a55, kNewPair926a55, 5u, "PairStride_926a55"));

      static constexpr uint8_t kOldPair926b62[6] = {0xc1, 0xe1, 0x05, 0x44, 0x29, 0xf9};
      static constexpr uint8_t kNewPair926b62[6] = {0xc1, 0xe1, 0x06, 0x90, 0x90, 0x90};
      record(PatchBytes(0x100926b62ULL, kOldPair926b62, kNewPair926b62, 6u, "PairStride_926b62"));

      static constexpr uint8_t kOldPair926bb3[5] = {0xc1, 0xe0, 0x05, 0x29, 0xd8};
      static constexpr uint8_t kNewPair926bb3[5] = {0xc1, 0xe0, 0x06, 0x90, 0x90};
      record(PatchBytes(0x100926bb3ULL, kOldPair926bb3, kNewPair926bb3, 5u, "PairStride_926bb3"));

      // 5 safe loop bounds in 0x1001753d0 (31 -> 64)
      static constexpr uint8_t kOldAiStatsR14Cmp31[4] = {0x49, 0x83, 0xfe, 0x1f};
      static constexpr uint8_t kNewAiStatsR14Cmp64[4] = {0x49, 0x83, 0xfe, 0x40};
      static constexpr uint8_t kOldAiStatsR13Cmp31[4] = {0x49, 0x83, 0xfd, 0x1f};
      static constexpr uint8_t kNewAiStatsR13Cmp64[4] = {0x49, 0x83, 0xfd, 0x40};
      record(PatchBytes(0x100175724ULL, kOldAiStatsR14Cmp31, kNewAiStatsR14Cmp64, 4u, "AiStatsLoop_5724"));
      record(PatchBytes(0x100175efaULL, kOldAiStatsR14Cmp31, kNewAiStatsR14Cmp64, 4u, "AiStatsLoop_5efa"));
      record(PatchBytes(0x10017608eULL, kOldAiStatsR13Cmp31, kNewAiStatsR13Cmp64, 4u, "AiStatsLoop_608e"));
      record(PatchBytes(0x100176283ULL, kOldAiStatsR13Cmp31, kNewAiStatsR13Cmp64, 4u, "AiStatsLoop_6283"));
      record(PatchBytes(0x1001762a3ULL, kOldAiStatsR14Cmp31, kNewAiStatsR14Cmp64, 4u, "AiStatsLoop_62a3"));

      // Row clear & full clear replacements
      g_mfmtw_ret_clear_pair_row = GameAddr(0x10017570fULL);
      static constexpr uint8_t kExpClearPairRow[19] = {
          0x4b, 0x8d, 0x04, 0x64, 0x48, 0x8d, 0x0d, 0x0f, 0x50, 0x89,
          0x03, 0xc7, 0x44, 0x81, 0x07, 0x00, 0x00, 0x00, 0x00};
      record(InstallMidFunctionJump(0x10017547eULL, sizeof(kExpClearPairRow), kExpClearPairRow,
                                    reinterpret_cast<void*>(&StubClearPairStatsRow),
                                    "ClearPairStatsRow64"));

      g_mfmtw_ret_clear_all_ai_stats = GameAddr(0x10017c597ULL);
      static constexpr uint8_t kExpClearAllAiStats[17] = {
          0x31, 0xc0, 0x48, 0x8d, 0x0d, 0xc1, 0xdf, 0x88, 0x03,
          0xc7, 0x44, 0x08, 0x07, 0x00, 0x00, 0x00, 0x00};
      record(InstallMidFunctionJump(0x10017c4ceULL, sizeof(kExpClearAllAiStats), kExpClearAllAiStats,
                                    reinterpret_cast<void*>(&StubClearAllAiGlobalStats),
                                    "ClearAllAiGlobalStats64"));
    } else {
      ++stats.failed;
    }

    // Divisor-zero guard before divl %r14d at 0x10090fa23
    static constexpr uint8_t kExpDivGuard90fa1b[6] = {0xff, 0x90, 0x18, 0x01, 0x00, 0x00};
    static constexpr uint8_t kStubDivGuard90fa1b[17] = {
        0x45, 0x85, 0xf6,                          // testl %r14d, %r14d
        0x7f, 0x06,                                // jg +6
        0x41, 0xbe, 0x01, 0x00, 0x00, 0x00,        // movl $1, %r14d
        0xff, 0xa0, 0x18, 0x01, 0x00, 0x00,        // jmpq *0x118(%rax)
    };
    record(InstallCallPatch(0x10090fa1bULL, sizeof(kExpDivGuard90fa1b), kExpDivGuard90fa1b,
                            kStubDivGuard90fa1b, sizeof(kStubDivGuard90fa1b),
                            "AiLtgdDivZeroGuard_90fa1b"));
  }

  // -------------------------------------------------------------------------
  // 15. CAMPAIGN_SETUP_DESC 31-slot adapter, LocalPlayerMgr bounds/guards,
  //     64-bit hotseat mask sites, and local-player battle alliance checks.
  // -------------------------------------------------------------------------
  {
    static constexpr uint8_t kPreSetupDescInit[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xd8, 0x06, 0x00, 0x00};
    record(InstallDetour(kFnSetupDescInitFromMasks, 20, kPreSetupDescInit,
                         sizeof(kPreSetupDescInit),
                         reinterpret_cast<void*>(&HookedSetupDescInitFromMasks),
                         reinterpret_cast<void**>(&g_orig_setup_desc_init),
                         "SetupDesc::InitFromMasks"));

    static constexpr uint8_t kPreSetupDescHuman[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x89, 0xf8, 0xc7,
        0x07, 0x00, 0x00, 0x00, 0x00, 0x31, 0xd2};
    record(InstallDetour(kFnSetupDescGetHumanMask, 15, kPreSetupDescHuman,
                         sizeof(kPreSetupDescHuman),
                         reinterpret_cast<void*>(&HookedSetupDescGetHumanMask), nullptr,
                         "SetupDesc::GetHumanMask"));

    static constexpr uint8_t kPreSetupDescAll[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x89, 0xf8, 0xc7,
        0x07, 0x00, 0x00, 0x00, 0x00, 0x31, 0xd2};
    record(InstallDetour(kFnSetupDescGetAllMask, 15, kPreSetupDescAll,
                         sizeof(kPreSetupDescAll),
                         reinterpret_cast<void*>(&HookedSetupDescGetAllMask), nullptr,
                         "SetupDesc::GetAllMask"));

    static constexpr uint8_t kPreSetupDescSetDiff[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf0, 0x48, 0x69, 0xc0,
        0x48, 0x02, 0x00, 0x00, 0xc6, 0x04, 0x07, 0x01};
    record(InstallDetour(kFnSetupDescSetDiff, 17, kPreSetupDescSetDiff,
                         sizeof(kPreSetupDescSetDiff),
                         reinterpret_cast<void*>(&HookedSetupDescSetDiff), nullptr,
                         "SetupDesc::SetDiff"));

    static constexpr uint8_t kPreLocalPlayerMgrInit[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x89, 0xd3, 0x49, 0x89, 0xf7};
    record(InstallDetour(kFnLocalPlayerMgrInit, 16, kPreLocalPlayerMgrInit,
                         sizeof(kPreLocalPlayerMgrInit),
                         reinterpret_cast<void*>(&HookedLocalPlayerMgrInit),
                         reinterpret_cast<void**>(&g_orig_local_player_mgr_init),
                         "LocalPlayerMgr::Init"));

    static constexpr uint8_t kOldLocalFid4229a6[5] = {0x83, 0xf8, 0x1e, 0x0f, 0x8f};
    static constexpr uint8_t kNewLocalFid4229a6[5] = {0x83, 0xf8, 0x1f, 0x0f, 0x84};
    record(PatchBytes(0x1004229a6ULL, kOldLocalFid4229a6, kNewLocalFid4229a6,
                      sizeof(kOldLocalFid4229a6), "LocalFidGuard_4229a6"));

    static constexpr uint8_t kOldLocalFid631dd7[4] = {0x83, 0xf8, 0x1e, 0x7f};
    static constexpr uint8_t kNewLocalFid631dd7[4] = {0x83, 0xf8, 0x1f, 0x74};
    record(PatchBytes(0x100631dd7ULL, kOldLocalFid631dd7, kNewLocalFid631dd7,
                      sizeof(kOldLocalFid631dd7), "LocalFidGuard_631dd7"));

    static constexpr uint8_t kOldHsLoopBf8d03[4] = {0x49, 0x83, 0xfd, 0x1f};
    static constexpr uint8_t kNewHsLoopBf8d03[4] = {0x49, 0x83, 0xfd, 0x40};
    record(PatchBytes(0x100bf8d03ULL, kOldHsLoopBf8d03, kNewHsLoopBf8d03,
                      sizeof(kOldHsLoopBf8d03), "HotseatUpdateLoop64_bf8d03"));

    g_mfmtw_pmgr2_ptr_va = GameAddr(kLocalPlayerMgrPtr2Va);

    g_mfmtw_ret_hs_bf8d09 = GameAddr(0x100bf8d1dULL);
    static constexpr uint8_t kExpHsBf8d09[20] = {
        0xb8, 0x01, 0x00, 0x00, 0x00, 0x44, 0x89, 0xe9, 0x48, 0xd3,
        0xe0, 0x48, 0x8d, 0x0d, 0xa9, 0xcd, 0xe2, 0x02, 0x85, 0x01};
    record(InstallMidFunctionJump(0x100bf8d09ULL, sizeof(kExpHsBf8d09), kExpHsBf8d09,
                                  reinterpret_cast<void*>(&StubTestHotseatR13_bf8d09),
                                  "TestHotseatR13_bf8d09"));

    g_mfmtw_ret_hs_bfa844 = GameAddr(0x100bfa858ULL);
    static constexpr uint8_t kExpHsBfa844[20] = {
        0xb8, 0x01, 0x00, 0x00, 0x00, 0x44, 0x89, 0xf1, 0x48, 0xd3,
        0xe0, 0x48, 0x8d, 0x0d, 0x6e, 0xb2, 0xe2, 0x02, 0x85, 0x01};
    record(InstallMidFunctionJump(0x100bfa844ULL, sizeof(kExpHsBfa844), kExpHsBfa844,
                                  reinterpret_cast<void*>(&StubTestHotseatR14_bfa844),
                                  "TestHotseatR14_bfa844"));

    g_mfmtw_ret_hs_a07d56 = GameAddr(0x100a07d7bULL);
    static constexpr uint8_t kExpHsA07d56[37] = {
        0x48, 0x8d, 0x05, 0x67, 0xdd, 0x01, 0x03, 0x48, 0x8b, 0x0d, 0xa4, 0x82, 0x3c,
        0x01, 0x8b, 0x51, 0x38, 0x23, 0x10, 0xbe, 0x01, 0x00, 0x00, 0x00, 0x44, 0x89,
        0xf1, 0x48, 0xd3, 0xe6, 0x85, 0xd2, 0x0f, 0x45, 0xf2, 0x89, 0x30};
    record(InstallMidFunctionJump(0x100a07d56ULL, sizeof(kExpHsA07d56), kExpHsA07d56,
                                  reinterpret_cast<void*>(&StubRefreshHotseat_a07d56),
                                  "RefreshHotseat_a07d56"));

    g_mfmtw_ret_hs_48c2c6 = GameAddr(0x10048c2dbULL);
    static constexpr uint8_t kExpHs48c2c6[21] = {
        0x48, 0x8d, 0x05, 0xf7, 0x97, 0x59, 0x03, 0x8b, 0x00, 0x89, 0x45,
        0xb0, 0x48, 0x8d, 0x7d, 0xb0, 0xe8, 0xd5, 0x72, 0xdb, 0xff};
    record(InstallMidFunctionJump(0x10048c2c6ULL, sizeof(kExpHs48c2c6), kExpHs48c2c6,
                                  reinterpret_cast<void*>(&StubHotseatFirst_48c2c6),
                                  "HotseatFirst_48c2c6"));

    g_mfmtw_ret_hs_9f2118 = GameAddr(0x1009f212cULL);
    static constexpr uint8_t kExpHs9f2118[20] = {
        0x8b, 0x03, 0x89, 0x85, 0x00, 0xff, 0xff, 0xff, 0x48, 0x8d,
        0xbd, 0x00, 0xff, 0xff, 0xff, 0xe8, 0x84, 0x14, 0x85, 0xff};
    record(InstallMidFunctionJump(0x1009f2118ULL, sizeof(kExpHs9f2118), kExpHs9f2118,
                                  reinterpret_cast<void*>(&StubHotseatFirst_9f2118),
                                  "HotseatFirst_9f2118"));

    g_mfmtw_ret_al_4f09d6 = GameAddr(0x1004f09f8ULL);
    static constexpr uint8_t kExpAl4f09d6[34] = {
        0x41, 0x8b, 0x5e, 0x04, 0x48, 0x8d, 0x05, 0x77, 0xf3, 0x52, 0x03, 0x4c,
        0x8b, 0x30, 0x4c, 0x89, 0xf7, 0xe8, 0x44, 0x67, 0x19, 0x00, 0xba, 0x01,
        0x00, 0x00, 0x00, 0x89, 0xc1, 0x48, 0xd3, 0xe2, 0x85, 0xda};
    record(InstallMidFunctionJump(0x1004f09d6ULL, sizeof(kExpAl4f09d6), kExpAl4f09d6,
                                  reinterpret_cast<void*>(&StubAllianceLocal_4f09d6),
                                  "AllianceLocal_4f09d6"));

    g_mfmtw_ret_al_50ea8e = GameAddr(0x10050eaa5ULL);
    static constexpr uint8_t kExpAl50ea8e[23] = {
        0x48, 0x89, 0xdf, 0x8b, 0x58, 0x04, 0xe8, 0x97, 0x86, 0x17, 0x00, 0xba,
        0x01, 0x00, 0x00, 0x00, 0x89, 0xc1, 0x48, 0xd3, 0xe2, 0x85, 0xda};
    record(InstallMidFunctionJump(0x10050ea8eULL, sizeof(kExpAl50ea8e), kExpAl50ea8e,
                                  reinterpret_cast<void*>(&StubAllianceLocal_50ea8e),
                                  "AllianceLocal_50ea8e"));

    g_mfmtw_ret_al_50ed03 = GameAddr(0x10050ed1cULL);
    static constexpr uint8_t kExpAl50ed03[25] = {
        0x44, 0x8b, 0x60, 0x04, 0x4c, 0x89, 0xff, 0xe8, 0x21, 0x84, 0x17, 0x00, 0xba,
        0x01, 0x00, 0x00, 0x00, 0x89, 0xc1, 0x48, 0xd3, 0xe2, 0x44, 0x85, 0xe2};
    record(InstallMidFunctionJump(0x10050ed03ULL, sizeof(kExpAl50ed03), kExpAl50ed03,
                                  reinterpret_cast<void*>(&StubAllianceLocal_50ed03),
                                  "AllianceLocal_50ed03"));

    g_mfmtw_ret_al_71cd6f = GameAddr(0x10071cd86ULL);
    static constexpr uint8_t kExpAl71cd6f[23] = {
        0x8b, 0x58, 0x04, 0x4c, 0x89, 0xe7, 0xe8, 0xb6, 0xa3, 0xf6, 0xff, 0xba,
        0x01, 0x00, 0x00, 0x00, 0x89, 0xc1, 0x48, 0xd3, 0xe2, 0x85, 0xda};
    record(InstallMidFunctionJump(0x10071cd6fULL, sizeof(kExpAl71cd6f), kExpAl71cd6f,
                                  reinterpret_cast<void*>(&StubAllianceLocal_71cd6f),
                                  "AllianceLocal_71cd6f"));

    g_mfmtw_ret_al_71da23 = GameAddr(0x10071da3eULL);
    static constexpr uint8_t kExpAl71da23[27] = {
        0x48, 0x8b, 0x45, 0xd0, 0x8b, 0x58, 0x04, 0x4c, 0x89, 0xf7, 0xe8, 0xfe, 0x96, 0xf6,
        0xff, 0xba, 0x01, 0x00, 0x00, 0x00, 0x89, 0xc1, 0x48, 0xd3, 0xe2, 0x85, 0xda};
    record(InstallMidFunctionJump(0x10071da23ULL, sizeof(kExpAl71da23), kExpAl71da23,
                                  reinterpret_cast<void*>(&StubAllianceLocal_71da23),
                                  "AllianceLocal_71da23"));

    g_mfmtw_ret_al_a8d011 = GameAddr(0x100a8d034ULL);
    static constexpr uint8_t kExpAla8d011[35] = {
        0x44, 0x8b, 0x6e, 0x04, 0x48, 0x8d, 0x05, 0x3c, 0x2d, 0xf9, 0x02, 0x48,
        0x8b, 0x18, 0x48, 0x89, 0xdf, 0xe8, 0x09, 0xa1, 0xbf, 0xff, 0xba, 0x01,
        0x00, 0x00, 0x00, 0x89, 0xc1, 0x48, 0xd3, 0xe2, 0x44, 0x85, 0xea};
    record(InstallMidFunctionJump(0x100a8d011ULL, sizeof(kExpAla8d011), kExpAla8d011,
                                  reinterpret_cast<void*>(&StubAllianceLocal_a8d011),
                                  "AllianceLocal_a8d011"));
  }

  // Group formation 64-faction supported_factions mask + FindBestFormation NULL fallback.
  {
    g_mfmtw_gf_11b231_resume = GameAddr(0x10011b240ULL);
    g_mfmtw_gf_23fe00_fn = GameAddr(0x10023fe00ULL);
    static constexpr uint8_t kExpGf11b231[15] = {
        0xc7, 0x45, 0xc8, 0x00, 0x00, 0x00, 0x00, 0x48,
        0x89, 0xdf, 0xe8, 0xc0, 0x4b, 0x12, 0x00};
    record(InstallMidFunctionJump(0x10011b231ULL, sizeof(kExpGf11b231), kExpGf11b231,
                                  reinterpret_cast<void*>(&MfmtwGroupFormClear11b231Stub),
                                  "GroupFormClearMask64"));

    g_mfmtw_gf_11b27f_resume = GameAddr(0x10011b28dULL);
    static constexpr uint8_t kExpGf11b27f[14] = {
        0x0f, 0xb6, 0x08, 0xb8, 0x01, 0x00, 0x00,
        0x00, 0x48, 0xd3, 0xe0, 0x09, 0x45, 0xc8};
    record(InstallMidFunctionJump(0x10011b27fULL, sizeof(kExpGf11b27f), kExpGf11b27f,
                                  reinterpret_cast<void*>(&MfmtwGroupFormOr11b27fStub),
                                  "GroupFormOrBit64"));

    g_mfmtw_gf_11b391_resume = GameAddr(0x10011b3a4ULL);
    static constexpr uint8_t kExpGf11b391[19] = {
        0x4c, 0x89, 0xa5, 0x70, 0xff, 0xff, 0xff, 0x48, 0x8d, 0x75,
        0xc8, 0x4c, 0x89, 0xf7, 0xe8, 0x3c, 0x5c, 0x66, 0x00};
    record(InstallMidFunctionJump(0x10011b391ULL, sizeof(kExpGf11b391), kExpGf11b391,
                                  reinterpret_cast<void*>(&MfmtwGroupFormStore11b391Stub),
                                  "GroupFormStoreMask64"));

    g_mfmtw_gf_7819fe_match = GameAddr(0x100781a0cULL);
    g_mfmtw_gf_7819fe_next = GameAddr(0x1007819f0ULL);
    static constexpr uint8_t kExpGf7819fe[14] = {
        0x4d, 0x8b, 0x2c, 0x24, 0x45, 0x85, 0x7d,
        0x1c, 0x74, 0xe8, 0x41, 0x8b, 0x45, 0x14};
    record(InstallMidFunctionJump(0x1007819feULL, sizeof(kExpGf7819fe), kExpGf7819fe,
                                  reinterpret_cast<void*>(&MfmtwGroupFormTest7819feStub),
                                  "GroupFormTestMask64"));

    static constexpr uint8_t kPreFindBestFormation[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00};
    record(InstallDetour(0x100781990ULL, 20, kPreFindBestFormation,
                         sizeof(kPreFindBestFormation),
                         reinterpret_cast<void*>(&HookedFindBestFormation),
                         reinterpret_cast<void**>(&g_orig_find_best_formation),
                         "FORMATIONS_AI::FindBestFormation"));
  }

  return stats;
}

using AvfMovieLoadFromUrlFn = void (*)(void* self, void* nsurl);
using MoviePlayerPlayFn = void (*)(void* self, void* std_str_name, uint32_t fid);
AvfMovieLoadFromUrlFn g_orig_avf_movie_load = nullptr;
MoviePlayerPlayFn g_orig_movie_player_play = nullptr;
thread_local std::chrono::steady_clock::time_point g_avf_load_start{};

void HookedAvfMovieLoadFromUrl(void* self, void* nsurl) {
  g_avf_load_start = std::chrono::steady_clock::now();
  g_orig_avf_movie_load(self, nsurl);
}

void HookedMoviePlayerPlay(void* self, void* std_str_name, uint32_t fid) {
  if (fid != 0x1Fu) {
    const uint32_t n = FactionCountLive();
    const bool ext_fac = mfmtw::qol::GetConfig().extended_factions && n > 31u;
    bool valid = (fid < n) && !(ext_fac && fid == 31u);
    if (valid) {
      const auto* rec =
          GameFn<const uint8_t* (*)(uint32_t)>(addr::kFnGetFactionDbRecord)(fid);
      const char* fname =
          rec ? *reinterpret_cast<const char* const*>(rec + 0x08u) : nullptr;
      if (!fname || !fname[0]) valid = false;
    }
    if (!valid) {
      mfmtw::qol::DiagLog("movies",
                          "MoviePlayer::Play coerced invalid fid=%u (count=%u) -> generic",
                          fid, n);
      fid = 0x1Fu;
    }
  }
  g_orig_movie_player_play(self, std_str_name, fid);
}

}  // namespace

extern "C" {
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_avf_spin_done = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_avf_spin_wait = 0;

__attribute__((visibility("hidden"), used)) uint8_t MfmtwAvfPollLoadedOrTimeout(
    const uint8_t* avf_movie, void* sel_is_loaded, void* objc_msg_send) {
  if (!avf_movie || !objc_msg_send) return 1u;
  void* asset = *reinterpret_cast<void* const*>(avf_movie + 0x08u);
  if (!asset) return 1u;
  using PollFn = uint8_t (*)(void*, void*);
  if (reinterpret_cast<PollFn>(objc_msg_send)(asset, sel_is_loaded) != 0u) {
    return 1u;
  }
  const auto elapsed = std::chrono::steady_clock::now() - g_avf_load_start;
  if (elapsed >= std::chrono::milliseconds(3000)) {
    std::fprintf(stderr,
                 "[ironcrown-feral][movies] AVFMovie isLoaded timed out after 3000ms; "
                 "aborting wait to prevent freeze\n");
    std::fflush(stderr);
    return 1u;
  }
  return 0u;
}

__attribute__((naked)) void StubAvfIsLoadedSpin() {
  __asm__ volatile(
      "movq %rbx, %rdi\n"
      "movq %r14, %rsi\n"
      "movq %r15, %rdx\n"
      "callq _MfmtwAvfPollLoadedOrTimeout\n"
      "testb %al, %al\n"
      "jnz 1f\n"
      "jmpq *_g_mfmtw_ret_avf_spin_wait(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_avf_spin_done(%rip)\n");
}
}  // extern "C"

void RecordCampaignHeaderMask(uint64_t caller, uint64_t mask) {
  if (!g_reloc_campaign) return;
  auto* header = reinterpret_cast<CampaignHeader*>(
      static_cast<uint8_t*>(g_reloc_campaign) + kCampHeaderOff);
  header->record(caller, mask, *GamePtr<uint32_t>(addr::kHotseatActive) == 1u,
                 *GamePtr<uint8_t>(addr::kSlaveFactionIdx));
  if (caller == kAfterNonplayable) {
    mfmtw::qol::DiagLog("factions", "campaign header listed=%016llx playable=%016llx",
                        header->listed, header->playable);
  }
}

bool IsExtendedFactionsActive() { return g_factions_hooks_installed; }

// CAMPAIGN::next_faction (0x100bfd0b0): returns the next existing faction id after `fid`, but
// the stock code wraps modulo 31 ((fid+1) % 31 via the 0x84210843 magic), so factions 32..63 are
// never "next" and a start id >= 31 can never be reached again by a caller cycling through it.
// Full replacement: cycle modulo 64 (skipping the empty sentinel 31) over the relocated
// factions-by-id table when Phase 5B is active, else the stock 31-slot table at +0x340.
uint32_t HookedCampaignNextFaction(uint8_t* camp, uint32_t fid) {
  if (!camp) return fid;
  const bool reloc = g_reloc_campaign != nullptr && camp == g_reloc_campaign;
  const uint32_t n = reloc ? 64u : 31u;
  void* const* by_id = reinterpret_cast<void* const*>(camp + (reloc ? kCampNewFacByIdOff : 0x340u));
  uint32_t cur = fid % n;
  for (uint32_t step = 0; step < n; ++step) {
    cur = (cur + 1u) % n;
    if (cur == 31u) continue;
    if (const auto* fac = static_cast<const uint8_t*>(by_id[cur])) {
      return *reinterpret_cast<const uint32_t*>(fac + 0x168u);
    }
  }
  return fid;
}

HookStats InstallExtendedFactionsHooks() {
  HookStats stats{};
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode) {
    return stats;
  }
  // Always guard BATTLE::get_alliance / BATTLE::get_opposing_alliance under M2EX Mode
  // so mods with <=31 factions (e.g. Tsardoms-3.0) also avoid AI end-turn trigger crashes on idx=-1.
  stats = InstallBattleAllianceSafetyHooks();
  {
    static constexpr uint8_t kPreAvfLoad[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x48, 0x83, 0xec, 0x28, 0x49, 0x89, 0xf6};
    if (InstallDetour(addr::kFnAvfMovieLoadFromUrl, 16, kPreAvfLoad, sizeof(kPreAvfLoad),
                      reinterpret_cast<void*>(&HookedAvfMovieLoadFromUrl),
                      reinterpret_cast<void**>(&g_orig_avf_movie_load),
                      "CAVFMovie::LoadFromURL")) {
      ++stats.installed;
    } else {
      ++stats.failed;
    }

    g_mfmtw_ret_avf_spin_done = GameAddr(0x100ecd3e3ULL);
    g_mfmtw_ret_avf_spin_wait = GameAddr(0x100ecd3ceULL);
    static constexpr uint8_t kExpAvfSpin[14] = {
        0x48, 0x8b, 0x7b, 0x08, 0x4c, 0x89, 0xf6, 0x41, 0xff, 0xd7, 0x84, 0xc0, 0x75, 0x15};
    if (InstallMidFunctionJump(addr::kMidAvfMovieIsLoadedSpin, sizeof(kExpAvfSpin), kExpAvfSpin,
                               reinterpret_cast<void*>(&StubAvfIsLoadedSpin),
                               "AVFMovieIsLoadedTimeout")) {
      ++stats.installed;
    } else {
      ++stats.failed;
    }

    static constexpr uint8_t kPreMoviePlay[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x48, 0x81, 0xec, 0xc8, 0x00, 0x00, 0x00};
    if (InstallDetour(addr::kFnMoviePlayerPlay, 16, kPreMoviePlay, sizeof(kPreMoviePlay),
                      reinterpret_cast<void*>(&HookedMoviePlayerPlay),
                      reinterpret_cast<void**>(&g_orig_movie_player_play),
                      "MoviePlayer::Play")) {
      ++stats.installed;
    } else {
      ++stats.failed;
    }
  }
  if (!cfg.extended_compat || !cfg.extended_limits || !cfg.extended_factions) {
    return stats;
  }
  {
    static constexpr uint8_t kPreCampNextFac64[16] = {0x55, 0x48, 0x89, 0xe5, 0x66, 0x66, 0x66, 0x2e,
                                                0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
    const bool ok = InstallDetour(0x100bfd0b0ULL, 16, kPreCampNextFac64, sizeof(kPreCampNextFac64),
                                  reinterpret_cast<void*>(&HookedCampaignNextFaction), nullptr,
                                  "CampaignNextFaction64");
    if (ok) ++stats.installed; else ++stats.failed;
  }
  // Defer layout patches until GameMain so __mod_init_func safely constructs the stock
  // static WORLD_INFO / CAMPAIGN / BATTLE objects without overflowing __DATA,__bss.
  std::fprintf(stderr,
               "[ironcrown-feral][factions] Phase 5B factions deferred to GameMain (64 factions)\n");
  return stats;
}

void OnGameMainEnterFactions() {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.extended_compat || !cfg.extended_limits || !cfg.extended_factions ||
      g_factions_hooks_installed) {
    return;
  }
  HookStats verify_stats{};
  {
    ScopedPatchVerifyOnly verify_guard;
    verify_stats = ApplyExtendedFactionsPatches();
  }
  if (verify_stats.failed > 0) {
    std::fprintf(stderr,
                 "[ironcrown-feral][factions] Phase 5B factions pre-check failed "
                 "(ok=%d failed=%d); 0 bytes written, aborting relocation\n",
                 verify_stats.installed, verify_stats.failed);
    return;
  }
  const HookStats patch_stats = ApplyExtendedFactionsPatches();
  if (patch_stats.failed > 0) {
    std::fprintf(stderr,
                 "[ironcrown-feral][factions] Phase 5B factions patch failed "
                 "(installed=%d failed=%d); aborting relocation\n",
                 patch_stats.installed, patch_stats.failed);
    return;
  }
  g_factions_hooks_installed = true;

  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  // 1. Allocate & construct 64-slot WORLD_INFO, swap GOT pointer 0x101dd0008.
  if (void* wi = std::calloc(1u, kWorldInfoAllocSize)) {
    g_reloc_world_info = wi;
    GameFn<void (*)(void*)>(kFnWorldInfoCtor)(wi);
    record(WriteMemory(GameAddr(kWorldInfoGotVa), &g_reloc_world_info, sizeof(void*), false));
  } else {
    ++stats.failed;
  }

  // 2. Allocate & construct 64-faction CAMPAIGN (zero-shift tail + 64x64 DIPLOMACY_MATRIX).
  if (g_orig_camp_ctor) {
    if (void* camp = std::calloc(1u, kCampaignAllocSize)) {
      g_reloc_campaign = camp;
      g_camp_destructed = false;
      HookedCampaignCtor(camp);
      static constexpr uint64_t kCampSlots[3] = {kCampSlot1Va, kCampSlot2Va, kCampSlot3Va};
      for (uint64_t slot_va : kCampSlots) {
        record(WriteMemory(GameAddr(slot_va), &g_reloc_campaign, sizeof(void*), false));
      }
    } else {
      ++stats.failed;
    }
  } else {
    ++stats.failed;
  }

  // 3. Allocate the 64-faction BATTLE (alliance_for_faction[64] @ +0x11500) and point the
  //    static BATTLE* slots at it. Do NOT construct it here: Feral builds BATTLE_BUNDLE lazily
  //    (0x1001d07a0 -> BATTLE_BUNDLE::ctor 0x1001d0a70 -> BATTLE::ctor), and BATTLE::ctor looks up
  //    the "Settlement" registry (0x10013cca0) which does not exist yet at GameMain entry ->
  //    SIGSEGV at 0x8 (crash 2026-12-17 01:01/01:44). HookedBattleCtor redirects that lazy
  //    construction of the static BATTLE (0x102033798) into g_reloc_battle, and
  //    HookedBattleBundleCtor re-points bundle+0x11508. Until then the zeroed allocation mirrors
  //    the zeroed static BATTLE the stock game has at this point.
  if (g_orig_battle_ctor) {
    if (void* bat = std::calloc(1u, kBattleAllocSize)) {
      g_reloc_battle = bat;
      g_battle_constructed = false;
      g_battle_destructed = false;
      static constexpr uint64_t kBattleSlots[3] = {
          kBattleSlot1Va, kBattleSlot2Va, kBattleSlot3Va};
      for (uint64_t slot_va : kBattleSlots) {
        record(WriteMemory(GameAddr(slot_va), &g_reloc_battle, sizeof(void*), false));
      }
      if (*GamePtr<uint8_t>(kBattleBundleInitedFlagVa) != 0u) {
        // Bundle already built (engine past init): construct now and re-point the bundle.
        HookedBattleCtor(bat);
        *GamePtr<void*>(kStaticBattleBundleVa + 0x11508ULL) = g_reloc_battle;
      }
    } else {
      ++stats.failed;
    }
  } else {
    ++stats.failed;
  }

  std::fprintf(stderr,
               "[ironcrown-feral][factions] GameMain patches installed=%d failed=%d; "
               "relocation wi=%p camp=%p battle=%p installed=%d failed=%d\n",
               patch_stats.installed, patch_stats.failed,
               g_reloc_world_info, g_reloc_campaign, g_reloc_battle,
               stats.installed, stats.failed);
}

}  // namespace mfmtw::feral
