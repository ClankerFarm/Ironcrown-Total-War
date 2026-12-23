#include "hooks_modules.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include "unit_group_relocs.h"

// Overflows in the stock engine that do not depend on a mod exceeding the faction, region or unit
// caps. Installed for every launch that loads the full extender, with M2EX Mode on or off.

namespace mfmtw::feral {
namespace {

struct Recorder {
  HookStats* stats;
  bool ok = true;
  void operator()(bool result) {
    if (result) ++stats->installed;
    else ++stats->failed;
    ok = ok && result;
  }
};

// ---------------------------------------------------------------------------------------------
// 1. Units visible this frame: 200 pointers at 0x103a92c70+0x18 with the count straight after them.
// 0x1006db270 appends without a check, so unit 201 lands on the count and 0x1006db290 then uses
// that slot as a unit. Move the object to a slab with 4096 slots.
// ---------------------------------------------------------------------------------------------
constexpr size_t kUnitListSlots = 4096u;
constexpr size_t kUnitListCountOff = 0x18u + kUnitListSlots * 8u;
static_assert(kUnitListCountOff == 0x8018u);

void ApplyUnitListPatches(HookStats* stats, uintptr_t list) {
  Recorder record{stats};
  {
    static constexpr uint8_t kPfx_26aa54[3] = {0x48, 0x8d, 0x3d};
    record(PatchRipDisp32ToAddr(0x10026aa54ULL, 3, 7, kPfx_26aa54, 3, 0x103a92c70ULL, list, "UnitList_26aa54"));
  }
  {
    static constexpr uint8_t kPfx_26ac93[3] = {0x48, 0x8d, 0x35};
    record(PatchRipDisp32ToAddr(0x10026ac93ULL, 3, 7, kPfx_26ac93, 3, 0x103a92c70ULL, list, "UnitList_26ac93"));
  }
  {
    static constexpr uint8_t kPfx_26ad90[3] = {0x48, 0x8d, 0x35};
    record(PatchRipDisp32ToAddr(0x10026ad90ULL, 3, 7, kPfx_26ad90, 3, 0x103a92c70ULL, list, "UnitList_26ad90"));
  }
  {
    static constexpr uint8_t kPfx_26b0ef[3] = {0x48, 0x8d, 0x3d};
    record(PatchRipDisp32ToAddr(0x10026b0efULL, 3, 7, kPfx_26b0ef, 3, 0x103a92c70ULL, list, "UnitList_26b0ef"));
  }
  {
    static constexpr uint8_t kPfx_26b498[3] = {0x48, 0x8d, 0x3d};
    record(PatchRipDisp32ToAddr(0x10026b498ULL, 3, 7, kPfx_26b498, 3, 0x103a92c70ULL, list, "UnitList_26b498"));
  }
  {
    static constexpr uint8_t kPfx_bc70d0[3] = {0x48, 0x8d, 0x3d};
    record(PatchRipDisp32ToAddr(0x100bc70d0ULL, 3, 7, kPfx_bc70d0, 3, 0x103a92c70ULL, list, "UnitList_bc70d0"));
  }
  {
    static constexpr uint8_t kPfx_6db83c[3] = {0x48, 0x8d, 0x35};
    record(PatchRipDisp32ToAddr(0x1006db83cULL, 3, 7, kPfx_6db83c, 3, 0x103a92c70ULL, list, "UnitList_6db83c"));
  }
  {
    static constexpr uint8_t kPfx_6db84a[3] = {0x48, 0x89, 0x05};
    record(PatchRipDisp32ToAddr(0x1006db84aULL, 3, 7, kPfx_6db84a, 3, 0x103a92c70ULL, list, "UnitList_6db84a"));
  }
  {
    static constexpr uint8_t kPfx_6db835[2] = {0xc6, 0x05};
    record(PatchRipDisp32ToAddr(0x1006db835ULL, 2, 7, kPfx_6db835, 2, 0x103a92c78ULL, list + 8u, "UnitList_enabled"));
  }
  {
    static constexpr uint8_t kPfx_6db851[2] = {0xc7, 0x05};
    record(PatchRipDisp32ToAddr(0x1006db851ULL, 2, 10, kPfx_6db851, 2, 0x103a932c8ULL, list + kUnitListCountOff, "UnitList_ctor_count"));
  }
  static constexpr uint8_t kOldCount[4] = {0x58, 0x06, 0x00, 0x00};
  static constexpr uint8_t kNewCount[4] = {0x18, 0x80, 0x00, 0x00};
  record(PatchBytes(0x1006db266ULL, kOldCount, kNewCount, 4u, "UnitListCount_reset"));
  record(PatchBytes(0x1006db276ULL, kOldCount, kNewCount, 4u, "UnitListCount_append_load"));
  record(PatchBytes(0x1006db283ULL, kOldCount, kNewCount, 4u, "UnitListCount_append_store"));
  record(PatchBytes(0x1006db340ULL, kOldCount, kNewCount, 4u, "UnitListCount_read_first"));
  record(PatchBytes(0x1006db38dULL, kOldCount, kNewCount, 4u, "UnitListCount_read_loop"));
}

// ---------------------------------------------------------------------------------------------
// 2. Model names wanted by the current load: 255 entries of 0x30 bytes at 0x103e8a6f8, count at
// 0x103e8d6c8, appended by 0x10084ca20 without a check. The two references in the static
// initialiser stay on the old table; it is simply left empty.
// ---------------------------------------------------------------------------------------------
constexpr size_t kModelFilterSlots = 4096u;

void ApplyModelFilterPatches(HookStats* stats, uintptr_t count, uintptr_t table) {
  Recorder record{stats};
  {
    static constexpr uint8_t kPfx_84ca4f[2] = {0x8b, 0x05};
    record(PatchRipDisp32ToAddr(0x10084ca4fULL, 2, 6, kPfx_84ca4f, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84ca4f"));
  }
  {
    static constexpr uint8_t kPfx_84cb14[2] = {0x8b, 0x05};
    record(PatchRipDisp32ToAddr(0x10084cb14ULL, 2, 6, kPfx_84cb14, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84cb14"));
  }
  {
    static constexpr uint8_t kPfx_84cb34[2] = {0x8b, 0x05};
    record(PatchRipDisp32ToAddr(0x10084cb34ULL, 2, 6, kPfx_84cb34, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84cb34"));
  }
  {
    static constexpr uint8_t kPfx_84cb70[2] = {0x89, 0x05};
    record(PatchRipDisp32ToAddr(0x10084cb70ULL, 2, 6, kPfx_84cb70, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84cb70"));
  }
  {
    static constexpr uint8_t kPfx_84cbbd[2] = {0x8b, 0x05};
    record(PatchRipDisp32ToAddr(0x10084cbbdULL, 2, 6, kPfx_84cbbd, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84cbbd"));
  }
  {
    static constexpr uint8_t kPfx_84cbd2[2] = {0x89, 0x05};
    record(PatchRipDisp32ToAddr(0x10084cbd2ULL, 2, 6, kPfx_84cbd2, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84cbd2"));
  }
  {
    static constexpr uint8_t kPfx_84cbe8[2] = {0x8b, 0x05};
    record(PatchRipDisp32ToAddr(0x10084cbe8ULL, 2, 6, kPfx_84cbe8, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84cbe8"));
  }
  {
    static constexpr uint8_t kPfx_84cf95[2] = {0x8b, 0x05};
    record(PatchRipDisp32ToAddr(0x10084cf95ULL, 2, 6, kPfx_84cf95, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84cf95"));
  }
  {
    static constexpr uint8_t kPfx_84f34e[2] = {0x8b, 0x0d};
    record(PatchRipDisp32ToAddr(0x10084f34eULL, 2, 6, kPfx_84f34e, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84f34e"));
  }
  {
    static constexpr uint8_t kPfx_84f37b[2] = {0x8b, 0x0d};
    record(PatchRipDisp32ToAddr(0x10084f37bULL, 2, 6, kPfx_84f37b, 2, 0x103e8d6c8ULL, count, "ModelFilterCount_84f37b"));
  }
  {
    static constexpr uint8_t kPfx_84ca71[3] = {0x4c, 0x8d, 0x3d};
    record(PatchRipDisp32ToAddr(0x10084ca71ULL, 3, 7, kPfx_84ca71, 3, 0x103e8a6f8ULL, table, "ModelFilterTable_84ca71"));
  }
  {
    static constexpr uint8_t kPfx_84cb22[3] = {0x4c, 0x8d, 0x3d};
    record(PatchRipDisp32ToAddr(0x10084cb22ULL, 3, 7, kPfx_84cb22, 3, 0x103e8a6f8ULL, table, "ModelFilterTable_84cb22"));
  }
  {
    static constexpr uint8_t kPfx_84cbc7[3] = {0x48, 0x8d, 0x1d};
    record(PatchRipDisp32ToAddr(0x10084cbc7ULL, 3, 7, kPfx_84cbc7, 3, 0x103e8a6f8ULL, table, "ModelFilterTable_84cbc7"));
  }
  {
    static constexpr uint8_t kPfx_84cfd0[3] = {0x48, 0x8d, 0x35};
    record(PatchRipDisp32ToAddr(0x10084cfd0ULL, 3, 7, kPfx_84cfd0, 3, 0x103e8a6f8ULL, table, "ModelFilterTable_84cfd0"));
  }
  {
    static constexpr uint8_t kPfx_84cfea[3] = {0x4c, 0x8d, 0x05};
    record(PatchRipDisp32ToAddr(0x10084cfeaULL, 3, 7, kPfx_84cfea, 3, 0x103e8a6f8ULL, table, "ModelFilterTable_84cfea"));
  }
  {
    static constexpr uint8_t kPfx_84d39b[3] = {0x48, 0x8d, 0x0d};
    record(PatchRipDisp32ToAddr(0x10084d39bULL, 3, 7, kPfx_84d39b, 3, 0x103e8a6f8ULL, table, "ModelFilterTable_84d39b"));
  }
  {
    static constexpr uint8_t kPfx_84f397[3] = {0x48, 0x8d, 0x15};
    record(PatchRipDisp32ToAddr(0x10084f397ULL, 3, 7, kPfx_84f397, 3, 0x103e8a6f8ULL, table, "ModelFilterTable_84f397"));
  }
}

// ---------------------------------------------------------------------------------------------
// 3. Unit-group bounds: 160-entry stack array indexed by the group's unit count.
// ---------------------------------------------------------------------------------------------
void ApplyUnitGroupPatches(HookStats* stats) {
  Recorder record{stats};
  for (size_t i = 0; i < relocs::kUnitGroupRelocsCount; ++i) {
    const auto& e = relocs::kUnitGroupRelocs[i];
    record(PatchBytes(e.patch_va, reinterpret_cast<const uint8_t*>(&e.expected_u32),
                      reinterpret_cast<const uint8_t*>(&e.new_u32), 4u, "UnitGroupReloc"));
  }
}

// ---------------------------------------------------------------------------------------------
// 4. Sound event pack. Feral's writers store string-list, int-list and bit-vector counts as 8
// bytes; every reader takes 4 (the format the shipped packs use), so a pack the Mac game wrote
// itself runs off the end of the file on the next launch (0x100243e36). Store 4 bytes instead.
// 0x1003f46ef and 0x1004b6d66 write genuine 8-byte records and stay as they are.
// ---------------------------------------------------------------------------------------------
void ApplySoundPackPatches(HookStats* stats) {
  Recorder record{stats};
  static constexpr uint8_t kOldIntCount[8] = {0x4c, 0x89, 0x34, 0x08, 0x83, 0x43, 0x0c, 0x08};
  static constexpr uint8_t kNewIntCount[8] = {0x44, 0x89, 0x34, 0x08, 0x83, 0x43, 0x0c, 0x04};
  record(PatchBytes(0x1003cf59aULL, kOldIntCount, kNewIntCount, 8u, "SoundPack_intsA_count32"));
  record(PatchBytes(0x1003cf621ULL, kOldIntCount, kNewIntCount, 8u, "SoundPack_intsB_count32"));
  static constexpr uint8_t kOldStrCount[9] = {0x48, 0x89, 0x1c, 0x08, 0x41, 0x83, 0x46, 0x0c, 0x08};
  static constexpr uint8_t kNewStrCount[9] = {0x40, 0x89, 0x1c, 0x08, 0x41, 0x83, 0x46, 0x0c, 0x04};
  record(PatchBytes(0x1003cf821ULL, kOldStrCount, kNewStrCount, 9u, "SoundPack_strings_count32"));
  static constexpr uint8_t kOldBitCount[8] = {0x4c, 0x89, 0x3c, 0x08, 0x83, 0x43, 0x0c, 0x08};
  static constexpr uint8_t kNewBitCount[8] = {0x44, 0x89, 0x3c, 0x08, 0x83, 0x43, 0x0c, 0x04};
  record(PatchBytes(0x1003fc693ULL, kOldBitCount, kNewBitCount, 8u, "SoundPack_bits1_count32"));
  record(PatchBytes(0x1003fe764ULL, kOldBitCount, kNewBitCount, 8u, "SoundPack_bits2_count32"));
  record(PatchBytes(0x1003ffef4ULL, kOldBitCount, kNewBitCount, 8u, "SoundPack_bits3_count32"));
  record(PatchBytes(0x1004003a4ULL, kOldBitCount, kNewBitCount, 8u, "SoundPack_bits4_count32"));
  record(PatchBytes(0x100400634ULL, kOldBitCount, kNewBitCount, 8u, "SoundPack_bits5_count32"));
  record(PatchBytes(0x100400854ULL, kOldBitCount, kNewBitCount, 8u, "SoundPack_bits6_count32"));
  record(PatchBytes(0x100400ed4ULL, kOldBitCount, kNewBitCount, 8u, "SoundPack_bits7_count32"));
}

// ---------------------------------------------------------------------------------------------
// 5. Campaign intro samples. The parser 0x1003f8d60 marks each listed faction in a bool[31] on
// the stack; id 32 is the stack guard. Ids above 31 go to a side mask that is attached to the
// sample when its events are parsed, and the lookup 0x1003f9330 consults it.
// ---------------------------------------------------------------------------------------------
std::mutex g_intro_mu;
std::unordered_map<const void*, uint64_t> g_intro_masks;
uint64_t g_intro_pending = 0;  // Written by the generated stub below, parser thread only.

using IntroParseEventsFn = void (*)(void* bank, void* stream, void* sample, uint32_t flag);

void HookedIntroParseEvents(void* bank, void* stream, void* sample, uint32_t flag) {
  {
    std::lock_guard<std::mutex> lock(g_intro_mu);
    if (g_intro_pending != 0u) g_intro_masks[sample] = g_intro_pending;
    else g_intro_masks.erase(sample);
    g_intro_pending = 0;
  }
  GameFn<IntroParseEventsFn>(0x1003c9660ULL)(bank, stream, sample, flag);
}

const uint8_t* HookedIntroFindSample(const uint8_t* bank, uint32_t fid) {
  const uint32_t count = *reinterpret_cast<const uint32_t*>(bank + 0x14);
  auto* const* samples = *reinterpret_cast<const uint8_t* const* const*>(bank + 0x08);
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* sample = samples[i];
    if (fid < 31u) {
      if (sample[0x80u + fid] != 0u) return sample;
    } else if (fid > 31u && fid < 64u) {
      std::lock_guard<std::mutex> lock(g_intro_mu);
      const auto it = g_intro_masks.find(sample);
      if (it != g_intro_masks.end() && ((it->second >> fid) & 1u) != 0u) return sample;
    }
  }
  return nullptr;
}

void ApplyIntroSoundPatches(HookStats* stats) {
  Recorder record{stats};
  // cmp $31,%eax; jae 1f; movb $1,-0x50(%rbp,%rax); ret; 1: push %rcx; movabs $pending,%rcx;
  // bts %rax,(%rcx); pop %rcx; ret
  uint8_t mark_stub[] = {0x83, 0xf8, 0x1f, 0x73, 0x06, 0xc6, 0x44, 0x05, 0xb0, 0x01, 0xc3,
                         0x51, 0x48, 0xb9, 0, 0, 0, 0, 0, 0, 0, 0,
                         0x48, 0x0f, 0xab, 0x01, 0x59, 0xc3};
  const auto pending = reinterpret_cast<uintptr_t>(&g_intro_pending);
  std::memcpy(mark_stub + 14, &pending, sizeof(pending));
  static constexpr uint8_t kOldMark[5] = {0xc6, 0x44, 0x05, 0xb0, 0x01};
  record(InstallCallPatch(0x1003f8e3eULL, sizeof(kOldMark), kOldMark, mark_stub, sizeof(mark_stub),
                          "IntroSamples_mark_faction"));

  uint8_t events_stub[12] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
  const auto events_fn = reinterpret_cast<uintptr_t>(&HookedIntroParseEvents);
  std::memcpy(events_stub + 2, &events_fn, sizeof(events_fn));
  static constexpr uint8_t kOldEvents[5] = {0xe8, 0xf8, 0x06, 0xfd, 0xff};
  record(InstallCallPatch(0x1003f8f63ULL, sizeof(kOldEvents), kOldEvents, events_stub,
                          sizeof(events_stub), "IntroSamples_attach_mask"));

  static constexpr uint8_t kPreFind[16] = {0x55, 0x48, 0x89, 0xe5, 0x8b, 0x4f, 0x14, 0x48,
                                           0x85, 0xc9, 0x74, 0x2a, 0x48, 0x8b, 0x57, 0x08};
  record(InstallDetour(0x1003f9330ULL, 16, kPreFind, sizeof(kPreFind),
                       reinterpret_cast<void*>(&HookedIntroFindSample), nullptr,
                       "IntroSamples_find"));
}

// Checks every site of a group before writing any of them: a half-moved table would be worse than
// the stock one.
template <typename Apply>
void ApplyAllOrNothing(HookStats* total, const char* what, Apply apply) {
  HookStats check{};
  {
    ScopedPatchVerifyOnly verify_only;
    apply(&check);
  }
  if (check.failed > 0) {
    total->failed += check.failed;
    std::fprintf(stderr, "[ironcrown-feral][safety] %s: %d site(s) differ, left as stock\n", what,
                 check.failed);
    return;
  }
  HookStats done{};
  apply(&done);
  total->installed += done.installed;
  total->failed += done.failed;
}

}  // namespace

HookStats InstallEngineSafetyHooks() {
  HookStats stats{};

  if (auto* list = static_cast<uint8_t*>(AllocNearDataSlab(kUnitListCountOff + 0x10u))) {
    // The game's own initialiser fills this in as well; do it here so the order does not matter.
    *reinterpret_cast<uintptr_t*>(list) = GameAddr(0x101e6d6c8ULL);
    list[8] = 1u;
    ApplyAllOrNothing(&stats, "visible-unit list 200 -> 4096", [&](HookStats* s) {
      ApplyUnitListPatches(s, reinterpret_cast<uintptr_t>(list));
    });
  } else {
    ++stats.failed;
  }

  if (auto* slab = static_cast<uint8_t*>(AllocNearDataSlab(0x10u + kModelFilterSlots * 0x30u))) {
    const auto count = reinterpret_cast<uintptr_t>(slab);
    ApplyAllOrNothing(&stats, "battle model list 255 -> 4096", [&](HookStats* s) {
      ApplyModelFilterPatches(s, count, count + 0x10u);
    });
  } else {
    ++stats.failed;
  }

  ApplyAllOrNothing(&stats, "unit-group bounds 160 -> 2048", ApplyUnitGroupPatches);
  ApplyAllOrNothing(&stats, "sound event pack counts", ApplySoundPackPatches);
  ApplyAllOrNothing(&stats, "campaign intro samples", ApplyIntroSoundPatches);

  std::fprintf(stderr, "[ironcrown-feral][safety] engine overflow fixes: installed=%d failed=%d\n",
               stats.installed, stats.failed);
  return stats;
}

}  // namespace mfmtw::feral
