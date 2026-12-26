#include "hooks_modules.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <strings.h>
#include <unordered_map>
#include <unordered_set>

#include "engine_safety_helpers.h"
#include "feral_addresses.h"
#include "qol_features.h"
#include "stability.h"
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

// ---------------------------------------------------------------------------------------------
// 6. Battle formation template lookups. Mods with custom battle AI (e.g. SSHIP, The Elder Scrolls)
// reference custom formation names in config_ai_battle.xml (like ai_infantry_on_flanks), or custom
// purpose/unit-count combinations. The stock lookup routines return nullptr on a miss, and nearly
// every caller (8/9 for find-by-name, 7/8 for find-by-index, all 20+ for find-by-purpose) passes
// the result straight into ApplyFormation (0x100415280) or FormationGetId (0x100781010) without a
// null check -> SIGSEGV at 0x10. Guard all four entry points and fall back cleanly.
// ---------------------------------------------------------------------------------------------
struct FormationHashedName {
  const char* str;
  uint32_t hash;
};

struct FormationListNode {
  void* tmpl;
  FormationListNode* prev;
  FormationListNode* next;
};

struct FormationListDb {
  FormationListNode* head;
  FormationListNode* tail;
  uint32_t count;
};

constexpr uint64_t kFormationDbPlayerVa = 0x103a9ddc0ULL;
constexpr uint64_t kFormationDbAiVa = 0x103a9ddd8ULL;

using FindBestFormationFn = void* (*)(const FormationListDb*, void*, uint32_t);
using ApplyFormationFn = uint8_t (*)(void*, void*, uint32_t);

FindBestFormationFn g_orig_find_best_formation = nullptr;
ApplyFormationFn g_orig_apply_formation = nullptr;

std::mutex g_formation_log_mu;
std::unordered_set<std::string> g_formation_logged_keys;

const char* FormationDbLabel(const FormationListDb* db) {
  const auto addr = reinterpret_cast<uintptr_t>(db);
  if (addr == GameAddr(kFormationDbAiVa)) return "ai";
  if (addr == GameAddr(kFormationDbPlayerVa)) return "player";
  return "other";
}

const char* FormationTemplateName(const void* tmpl) {
  if (!tmpl) return "<null>";
  const auto* name = reinterpret_cast<const FormationHashedName*>(tmpl);
  return (name->str && name->str[0] != '\0') ? name->str : "<unnamed>";
}

void* FallbackFormationInDb(const FormationListDb* db) {
  if (!db || !db->head || db->count == 0u) return nullptr;
  const bool is_ai_db = (reinterpret_cast<uintptr_t>(db) == GameAddr(kFormationDbAiVa));
  void* first_valid = nullptr;
  const FormationListNode* node = db->head;
  for (uint32_t i = 0; i < db->count && node != nullptr; ++i, node = node->next) {
    if (!node->tmpl) continue;
    if (!first_valid) first_valid = node->tmpl;
    if (is_ai_db) {
      const auto* name = reinterpret_cast<const FormationHashedName*>(node->tmpl);
      if (name->str && strcasecmp(name->str, "ai_triple_missiles_in_front") == 0) {
        return node->tmpl;
      }
    }
  }
  return first_valid;
}

bool ShouldLogFormationFallbackOnce(const std::string& key) {
  std::lock_guard<std::mutex> lock(g_formation_log_mu);
  return g_formation_logged_keys.insert(key).second;
}

void* HookedFindFormationByName(const FormationListDb* db, const FormationHashedName* needle) {
  if (!db || !db->head || db->count == 0u) return nullptr;

  const char* want = (needle && needle->str && needle->str[0] != '\0') ? needle->str : nullptr;
  if (want) {
    // 1. Exact match (matching stock hash + byte comparison).
    const FormationListNode* node = db->head;
    for (uint32_t i = 0; i < db->count && node != nullptr; ++i, node = node->next) {
      void* tmpl = node->tmpl;
      if (!tmpl) continue;
      const auto* entry = reinterpret_cast<const FormationHashedName*>(tmpl);
      if (entry->str && entry->str[0] != '\0' && entry->hash == needle->hash &&
          std::strcmp(entry->str, want) == 0) {
        return tmpl;
      }
    }
    // 2. Case-insensitive fallback for mod config casing mismatches.
    node = db->head;
    for (uint32_t i = 0; i < db->count && node != nullptr; ++i, node = node->next) {
      void* tmpl = node->tmpl;
      if (!tmpl) continue;
      const auto* entry = reinterpret_cast<const FormationHashedName*>(tmpl);
      if (entry->str && entry->str[0] != '\0' && strcasecmp(entry->str, want) == 0) {
        ironstats::Record(ironstats::FormationGuard);
        return tmpl;
      }
    }
  }

  void* fallback = FallbackFormationInDb(db);
  ironstats::Record(ironstats::FormationGuard);
  const char* db_label = FormationDbLabel(db);
  std::string key = std::string("name:") + db_label + ":" + (want ? want : "<null>");
  if (ShouldLogFormationFallbackOnce(key)) {
    std::fprintf(stderr,
                 "[ironcrown-feral][safety] missing formation '%s' in %s db; falling back to '%s'\n",
                 want ? want : "<null>", db_label, FormationTemplateName(fallback));
  }
  return fallback;
}

void* HookedFindFormationByIndex(const FormationListDb* db, uint32_t idx) {
  if (!db || !db->head) return nullptr;
  const FormationListNode* node = db->head;
  uint32_t count = 0u;
  while (node != nullptr) {
    if (count == idx) {
      if (node->tmpl) return node->tmpl;
      ironstats::Record(ironstats::FormationGuard);
      return FallbackFormationInDb(db);
    }
    node = node->next;
    ++count;
  }

  void* fallback = FallbackFormationInDb(db);
  ironstats::Record(ironstats::FormationGuard);
  const char* db_label = FormationDbLabel(db);
  std::string key = std::string("idx:") + db_label + ":" + std::to_string(idx);
  if (ShouldLogFormationFallbackOnce(key)) {
    std::fprintf(stderr,
                 "[ironcrown-feral][safety] out-of-range formation index %u (count=%u) in %s db; "
                 "falling back to '%s'\n",
                 idx, count, db_label, FormationTemplateName(fallback));
  }
  return fallback;
}

void* HookedFindBestFormationByPurpose(const FormationListDb* db, void* group,
                                       uint32_t purpose_flags) {
  if (!g_orig_find_best_formation) return FallbackFormationInDb(db);
  void* res = g_orig_find_best_formation(db, group, purpose_flags);
  if (res) return res;
  ironstats::Record(ironstats::FormationGuard);

  if (purpose_flags != 0u) {
    res = g_orig_find_best_formation(db, group, 0u);
    if (res) {
      const char* db_label = FormationDbLabel(db);
      std::string key = std::string("purpose-relax:") + db_label + ":" + std::to_string(purpose_flags);
      if (ShouldLogFormationFallbackOnce(key)) {
        std::fprintf(stderr,
                     "[ironcrown-feral][safety] no formation matched purpose=0x%x in %s db; "
                     "relaxed to '%s'\n",
                     purpose_flags, db_label, FormationTemplateName(res));
      }
      return res;
    }
  }

  void* fallback = FallbackFormationInDb(db);
  const char* db_label = FormationDbLabel(db);
  std::string key = std::string("purpose:") + db_label + ":" + std::to_string(purpose_flags);
  if (ShouldLogFormationFallbackOnce(key)) {
    std::fprintf(stderr,
                 "[ironcrown-feral][safety] no formation matched purpose=0x%x in %s db; "
                 "falling back to '%s'\n",
                 purpose_flags, db_label, FormationTemplateName(fallback));
  }
  return fallback;
}

uint8_t HookedApplyFormation(void* group, void* tmpl, uint32_t force) {
  if (!group || !tmpl || !g_orig_apply_formation) {
    ironstats::Record(ironstats::FormationGuard);
    if (ShouldLogFormationFallbackOnce("apply:null")) {
      std::fprintf(stderr, "[ironcrown-feral][safety] blocked null formation template in ApplyFormation\n");
    }
    return 0u;
  }
  return g_orig_apply_formation(group, tmpl, force);
}

void ApplyFormationSafetyPatches(HookStats* stats) {
  Recorder record{stats};

  static constexpr uint8_t kPreFindByName[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x8b, 0x4f, 0x10, 0x85, 0xc9,
      0x74, 0x64, 0x48, 0x8b, 0x16, 0x48, 0x85, 0xd2};
  record(InstallDetour(0x100781870ULL, 17, kPreFindByName,
                       sizeof(kPreFindByName), reinterpret_cast<void*>(&HookedFindFormationByName),
                       nullptr, "FormationDb_find_by_name"));

  static constexpr uint8_t kPreFindByIndex[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x0f, 0x31, 0xc0,
      0x48, 0x85, 0xc9, 0x74, 0x7a, 0x48, 0x89, 0xca};
  record(InstallDetour(0x1007818f0ULL, 17, kPreFindByIndex,
                       sizeof(kPreFindByIndex), reinterpret_cast<void*>(&HookedFindFormationByIndex),
                       nullptr, "FormationDb_find_by_index"));

  static constexpr uint8_t kPreFindBest[20] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
      0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00};
  record(InstallDetour(0x100781990ULL, 20, kPreFindBest, sizeof(kPreFindBest),
                       reinterpret_cast<void*>(&HookedFindBestFormationByPurpose),
                       reinterpret_cast<void**>(&g_orig_find_best_formation),
                       "FormationDb_find_by_purpose"));

  static constexpr uint8_t kPreApplyFormation[16] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
      0x53, 0x50, 0x49, 0x89, 0xf6, 0x48, 0x89, 0xfb};
  record(InstallDetour(0x100415280ULL, 16, kPreApplyFormation,
                       sizeof(kPreApplyFormation), reinterpret_cast<void*>(&HookedApplyFormation),
                       reinterpret_cast<void**>(&g_orig_apply_formation),
                       "Formation_apply"));
}

// ---------------------------------------------------------------------------------------------
// 7. Engine-wide mod asset path resolution for bare "data/..." opens:
// Many engine loaders (including projectile rigid models in descr_projectile.txt via 0x1000b49f0
// and other .cas / FileReader callers) pass raw "data/..." paths straight to CasRead::Open
// (0x1019ce7e0) or FileReader::Open (0x101a0abe0) without calling ResolveDataPath (0x1000fba10).
// On Windows some mods worked around this with .bat scripts that copy mod files into the base
// game's data/ directory. Resolve them cleanly inside the active mod folder instead:
//  - CasRead::Open (0x1019ce7e0): mod-first for "data/..." so mod .cas models load & override.
//  - FileReader::Open (0x101a0abe0): fallback-to-mod when opening "data/..." fails in base Data.
// ---------------------------------------------------------------------------------------------
using CasReadOpenFn = uint8_t (*)(void* cas_obj, const char* path, uint32_t flags);
using FileReaderOpenFn = uint8_t (*)(void* reader, const char* path);

CasReadOpenFn g_orig_cas_read_open = nullptr;
FileReaderOpenFn g_orig_file_reader_open = nullptr;
thread_local const char* g_cas_fallback_path = nullptr;

struct ScopedCasFallbackPath {
  const char* prev;
  explicit ScopedCasFallbackPath(const char* path) : prev(g_cas_fallback_path) {
    g_cas_fallback_path = path;
  }
  ~ScopedCasFallbackPath() { g_cas_fallback_path = prev; }
};

std::mutex g_safety_log_mu;
std::unordered_set<std::string> g_safety_logged;

bool ShouldLogSafetyOnce(const std::string& key, size_t cap = 64u) {
  std::lock_guard<std::mutex> lock(g_safety_log_mu);
  if (g_safety_logged.size() >= cap) return false;
  return g_safety_logged.insert(key).second;
}

std::string ReadGameLibcxxStringSafety(uint64_t unslid_va) {
  const auto* raw = reinterpret_cast<const uint8_t*>(GameAddr(unslid_va));
  if (!raw) return {};
  if ((raw[0] & 1u) == 0u) {
    const size_t len = std::min<size_t>(raw[0] >> 1, 22u);
    return std::string(reinterpret_cast<const char*>(raw + 1), len);
  }
  const uint64_t len = *reinterpret_cast<const uint64_t*>(raw + 8);
  const char* ptr = *reinterpret_cast<const char* const*>(raw + 16);
  if (!ptr || len == 0u) return {};
  return std::string(ptr, std::min<size_t>(static_cast<size_t>(len), 512u));
}

bool TryBuildActiveModDataPath(const char* path, std::string* out) {
  if (!path || !out) return false;
  const auto* has_mod = GamePtr<uint8_t>(addr::kHasModFlag);
  if (!has_mod || *has_mod == 0u) return false;
  const std::string mod_dir = ReadGameLibcxxStringSafety(addr::kFeaturesModStr);
  return safety::BuildModPrefixedDataPath(mod_dir, path, out);
}

uint8_t HookedCasReadOpen(void* cas_obj, const char* path, uint32_t flags) {
  if (!g_orig_cas_read_open) return 0u;

  std::string mod_path;
  if (TryBuildActiveModDataPath(path, &mod_path)) {
    const uint8_t ok = g_orig_cas_read_open(cas_obj, mod_path.c_str(), flags);
    if (ok != 0u) {
      ironstats::Record(ironstats::AssetResolved);
      if (ShouldLogSafetyOnce(std::string("cas-mod:") + mod_path, 24u)) {
        std::fprintf(stderr, "[ironcrown-feral][safety] resolved mod .cas '%s' -> '%s'\n", path,
                     mod_path.c_str());
      }
      return ok;
    }
    // Mod did not provide this .cas; fall back to vanilla without re-checking the exact
    // same .cas path in FileReader::Open (while still allowing nested material textures to
    // fall back to the mod, and remaining exception-safe if CasRead::Open throws).
    ScopedCasFallbackPath guard(path);
    return g_orig_cas_read_open(cas_obj, path, flags);
  }

  return g_orig_cas_read_open(cas_obj, path, flags);
}

uint8_t HookedFileReaderOpen(void* reader, const char* path) {
  if (!g_orig_file_reader_open) return 0u;
  const uint8_t ok = g_orig_file_reader_open(reader, path);
  if (ok != 0u) return ok;
  if (path && g_cas_fallback_path &&
      (path == g_cas_fallback_path || std::strcmp(path, g_cas_fallback_path) == 0)) {
    return 0u;
  }

  std::string mod_path;
  if (TryBuildActiveModDataPath(path, &mod_path)) {
    const uint8_t mod_ok = g_orig_file_reader_open(reader, mod_path.c_str());
    if (mod_ok != 0u) {
      ironstats::Record(ironstats::AssetResolved);
      if (ShouldLogSafetyOnce(std::string("file-mod:") + mod_path, 24u)) {
        std::fprintf(stderr, "[ironcrown-feral][safety] resolved mod data file '%s' -> '%s'\n",
                     path, mod_path.c_str());
      }
      return mod_ok;
    }
  }
  return 0u;
}

void ApplyModDataPathResolutionPatches(HookStats* stats) {
  Recorder record{stats};

  static constexpr uint8_t kPreCasReadOpen[20] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
      0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00};
  record(InstallDetour(0x1019ce7e0ULL, 20, kPreCasReadOpen, sizeof(kPreCasReadOpen),
                       reinterpret_cast<void*>(&HookedCasReadOpen),
                       reinterpret_cast<void**>(&g_orig_cas_read_open), "CasRead_open_mod_path"));

  static constexpr uint8_t kPreFileReaderOpen[19] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48,
      0x83, 0xec, 0x28, 0x48, 0x89, 0xf2, 0x48, 0x89, 0xfb};
  record(InstallDetour(0x101a0abe0ULL, 19, kPreFileReaderOpen, sizeof(kPreFileReaderOpen),
                       reinterpret_cast<void*>(&HookedFileReaderOpen),
                       reinterpret_cast<void**>(&g_orig_file_reader_open),
                       "FileReader_open_mod_fallback"));
}

// ---------------------------------------------------------------------------------------------
// 8. Projectile model loader, rigid-model LOD selection, and rigid-model renderer null guards:
//  - PROJECTILE_DB::LoadModels (0x10063c3e0) marked each projectile loaded (+0x508 = 1) BEFORE
//    calling LodSet::Load (0x1000b49f0), and aborted the entire loop on the first failed model.
//    That left the failed entry marked loaded with nullptr LODs and skipped all later projectiles.
//  - LodSet::SelectLOD (0x1000b4950) underflows count-1 (0xffffffff) when count==0 in low/med
//    detail and returns nullptr when a LOD slot failed to load.
//  - RigidModelRenderer::Add1 (0x1007a6180, 36 callers), Add2 (0x1007a6610, 11 callers), and
//    AddSub (0x1007a6470) dereference model+0x174/+0x1b0 without checking model != nullptr.
// ---------------------------------------------------------------------------------------------
using RigidRendererAdd1Fn = void (*)(void* renderer, void* model, const void* matrix);
using RigidRendererAdd2Fn = void (*)(void* renderer, void* model, const void* matrix,
                                     uint32_t pass_idx);
using RigidRendererAddSubFn = void (*)(void* renderer, void* model, const void* matrix);
using LodSetLoadFn = uint8_t (*)(void* lod_set);
using ProjectileSpriteTexFn = uint32_t (*)(void* tex_mgr, void* name_ptr, uint32_t a3, uint32_t a4);

RigidRendererAdd1Fn g_orig_rigid_renderer_add1 = nullptr;
RigidRendererAdd2Fn g_orig_rigid_renderer_add2 = nullptr;
RigidRendererAddSubFn g_orig_rigid_renderer_add_sub = nullptr;

uint8_t HookedProjectileDbLoadModels(void* db_raw) {
  if (!db_raw) return 0u;
  auto* db = static_cast<uint8_t*>(db_raw);
  uint32_t count = *reinterpret_cast<const uint32_t*>(db + 0xc1cu);
  if (count == 0u) return 1u;

  auto* entry = *reinterpret_cast<uint8_t* const*>(db + 0xc00u);
  if (!entry) return 1u;
  auto* next_chunk = *reinterpret_cast<uint8_t* const*>(db + 0xc08u);
  uint8_t* end = entry + static_cast<size_t>(count) * 0x510u;

  auto load_lod_set = GameFn<LodSetLoadFn>(0x1000b49f0ULL);
  auto load_sprite_tex = GameFn<ProjectileSpriteTexFn>(0x100125a20ULL);
  void* tex_mgr = GamePtr<void>(0x103a09680ULL);

  for (;;) {
    if (entry[0] != 0u) {
      if (entry[0x1f1u] != 0u) {
        const uint8_t has_fiery = entry[0x1f2u];
        auto* primary_set = reinterpret_cast<safety::RigidLodSet*>(entry + 0x218u);
        auto* fiery_set = reinterpret_cast<safety::RigidLodSet*>(entry + 0x410u);

        const uint8_t ok1 = load_lod_set(primary_set);
        uint8_t ok2 = 1u;
        if (has_fiery != 0u) {
          ok2 = load_lod_set(fiery_set);
        }

        const bool any_loaded =
            safety::HasAnyLoadedRigidLod(primary_set) ||
            (has_fiery != 0u && safety::HasAnyLoadedRigidLod(fiery_set));
        entry[0x508u] = any_loaded ? 1u : 0u;

        if (ok1 == 0u || ok2 == 0u) {
          ironstats::Record(ironstats::ModelLoadFailed, (ok1 == 0u) + (ok2 == 0u));
          const char* raw_name = reinterpret_cast<const char*>(entry);
          const std::string proj_name(raw_name, ::strnlen(raw_name, 64u));
          if (ShouldLogSafetyOnce(std::string("proj-model:") + proj_name, 32u)) {
            std::fprintf(
                stderr,
                "[ironcrown-feral][safety] projectile '%s' failed to load rigid model "
                "(primary=%u fiery=%u loaded=%u); continuing\n",
                proj_name.c_str(), static_cast<unsigned>(ok1), static_cast<unsigned>(ok2),
                static_cast<unsigned>(entry[0x508u]));
          }
        }
      } else {
        entry[0x508u] = 1u;
        if (entry[0x1f0u] == 0u) {
          void* sprite_name = *reinterpret_cast<void* const*>(entry + 0x1f8u);
          *reinterpret_cast<uint32_t*>(entry + 0x208u) =
              load_sprite_tex(tex_mgr, sprite_name, 0u, 2u);
        }
      }
    }

    entry += 0x510u;
    if (entry == end) {
      if (!next_chunk) break;
      count = *reinterpret_cast<const uint32_t*>(next_chunk + 0x1cu);
      if (count == 0u) break;
      entry = *reinterpret_cast<uint8_t* const*>(next_chunk + 0x0u);
      next_chunk = *reinterpret_cast<uint8_t* const*>(next_chunk + 0x8u);
      if (!entry) break;
      end = entry + static_cast<size_t>(count) * 0x510u;
    }
  }
  return 1u;
}

void* HookedSelectRigidLod(const safety::RigidLodSet* set, float dist_sq) {
  const auto* detail_ptr = GamePtr<uint32_t>(0x101faefa4ULL);
  const uint32_t detail = detail_ptr ? *detail_ptr : 5u;
  if (mfmtw::qol::GetConfig().enhanced_graphics) {
    dist_sq *= 0.3025f;  // 0.55^2: keep high-detail rigid models ~1.82x further out without CPU stutter.
  }
  bool guarded;
  void* model = safety::SelectRigidLodSafe(set, dist_sq, detail, &guarded);
  if (guarded) ironstats::Record(ironstats::LodGuard);
  return model;
}

void HookedRigidRendererAdd1(void* renderer, void* model, const void* matrix) {
  if (!renderer || !model || !matrix || !g_orig_rigid_renderer_add1) {
    ironstats::Record(ironstats::RenderBlocked);
    if (ShouldLogSafetyOnce("rigid-add1:null")) {
      std::fprintf(stderr,
                   "[ironcrown-feral][safety] blocked null model in RigidModelRenderer::Add1\n");
    }
    return;
  }
  g_orig_rigid_renderer_add1(renderer, model, matrix);
}

void HookedRigidRendererAdd2(void* renderer, void* model, const void* matrix, uint32_t pass_idx) {
  if (!renderer || !model || !matrix || !g_orig_rigid_renderer_add2) {
    ironstats::Record(ironstats::RenderBlocked);
    if (ShouldLogSafetyOnce("rigid-add2:null")) {
      std::fprintf(stderr,
                   "[ironcrown-feral][safety] blocked null model in RigidModelRenderer::Add2\n");
    }
    return;
  }
  g_orig_rigid_renderer_add2(renderer, model, matrix, pass_idx);
}

void HookedRigidRendererAddSub(void* renderer, void* model, const void* matrix) {
  // Note: stock 0x1007a6470 never reads rdi (renderer) — its callers (Add1/Add2) leave
  // unrelated values (including 0 when pass_idx==0 or mesh_count==0) in rdi. Only guard
  // model and matrix, and forward rdi untouched.
  if (!model || !matrix || !g_orig_rigid_renderer_add_sub) {
    ironstats::Record(ironstats::RenderBlocked);
    if (ShouldLogSafetyOnce("rigid-addsub:null")) {
      std::fprintf(stderr,
                   "[ironcrown-feral][safety] blocked null model in RigidModelRenderer::AddSub\n");
    }
    return;
  }
  g_orig_rigid_renderer_add_sub(renderer, model, matrix);
}

void ApplyRigidModelSafetyPatches(HookStats* stats) {
  Recorder record{stats};

  static constexpr uint8_t kPreProjLoadModels[20] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
      0x41, 0x54, 0x53, 0x50, 0x8b, 0x87, 0x1c, 0x0c, 0x00, 0x00};
  record(InstallDetour(0x10063c3e0ULL, 20, kPreProjLoadModels, sizeof(kPreProjLoadModels),
                       reinterpret_cast<void*>(&HookedProjectileDbLoadModels), nullptr,
                       "ProjectileDb_load_models"));

  static constexpr uint8_t kPreSelectRigidLod[15] = {
      0x55, 0x48, 0x89, 0xe5, 0x48, 0x8d, 0x05, 0x49,
      0xa6, 0xef, 0x01, 0x8b, 0x08, 0x31, 0xc0};
  record(InstallDetour(0x1000b4950ULL, 15, kPreSelectRigidLod, sizeof(kPreSelectRigidLod),
                       reinterpret_cast<void*>(&HookedSelectRigidLod), nullptr,
                       "RigidLodSet_select_lod"));

  static constexpr uint8_t kPreRigidRendererAdd1[21] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53,
      0x48, 0x83, 0xec, 0x50, 0x48, 0x89, 0xd3, 0x49, 0x89, 0xf6};
  record(InstallDetour(0x1007a6180ULL, 21, kPreRigidRendererAdd1, sizeof(kPreRigidRendererAdd1),
                       reinterpret_cast<void*>(&HookedRigidRendererAdd1),
                       reinterpret_cast<void**>(&g_orig_rigid_renderer_add1),
                       "RigidModelRenderer_add1"));

  static constexpr uint8_t kPreRigidRendererAdd2[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
      0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x58};
  record(InstallDetour(0x1007a6610ULL, 17, kPreRigidRendererAdd2, sizeof(kPreRigidRendererAdd2),
                       reinterpret_cast<void*>(&HookedRigidRendererAdd2),
                       reinterpret_cast<void**>(&g_orig_rigid_renderer_add2),
                       "RigidModelRenderer_add2"));

  static constexpr uint8_t kPreRigidRendererAddSub[20] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48,
      0x83, 0xec, 0x28, 0x83, 0xbe, 0xb0, 0x01, 0x00, 0x00, 0x00};
  record(InstallDetour(0x1007a6470ULL, 20, kPreRigidRendererAddSub, sizeof(kPreRigidRendererAddSub),
                       reinterpret_cast<void*>(&HookedRigidRendererAddSub),
                       reinterpret_cast<void**>(&g_orig_rigid_renderer_add_sub),
                       "RigidModelRenderer_add_sub"));
}

// ---------------------------------------------------------------------------------------------
// 9. Pack-file (.idx / .dat) & binary MEM_STREAM bounds guards (engine-wide):
//  - All three PACK_FILE::load instantiations (ANIM.PACK 0x1004b4bd0, SKEL.PACK 0x1004b3ec0,
//    EVT.PACK 0x1003cb9e0) never check MapViewOfFile for nullptr, never check .idx or .dat file
//    sizes, and blindly trust entry metadata. On 64-bit macOS, Feral's ANIM::ANIM (0x1004b54b0)
//    eagerly allocates 5 std::vectors and memcpys every pack.idx entry at startup without
//    checking dat_size: a raw .CAS file packed into pack.dat (e.g. FireAndBlood med_elephant
//    scale 1.0, header 3.2f -> w4=52429, w6=16460) allocates 13.8 GB and SIGSEGVs past pack.dat.
//  - Validate .idx/.dat bounds and per-entry payload formats across ANIM.PACK, SKEL.PACK,
//    EVT.PACK and SND.PACK, skipping corrupt entries cleanly while preserving all valid entries.
//  - Bound-check all three MEM_STREAM string readers (0x100243e10, 0x100243ed0, 0x100243f40)
//    so truncated/unterminated strings inside binary streams can never overrun mapped buffers.
// ---------------------------------------------------------------------------------------------
struct PackFileHandles {
  void* idx_file;
  void* dat_file;
  void* idx_mapping;
  void* dat_mapping;
  const uint8_t* idx_view;
  const uint8_t* dat_view;
};

struct MemStream {
  const uint8_t* data;
  uint32_t size;
  uint32_t cursor;
  uint8_t external;
};

struct SndPackEntry {
  void* vtable;
  const uint8_t* idx_entry;
  void* dat_mapping;
  uint32_t aligned_offset;
  uint32_t refcount;
  void* mapped_view;
};

using GetFileSizeFn = uint32_t (*)(void* handle, uint32_t* high_out);
using PackEntryCallbackFn = void (*)(void* cb_ctx, const uint8_t* idx_entry, uint32_t entry_len,
                                     const uint8_t* dat_ptr, uint32_t dat_size);
using MemStreamReadStrFn = MemStream* (*)(MemStream* stream, void* out);
using SndPackEntryMapFn = void (*)(SndPackEntry* entry);

MemStreamReadStrFn g_orig_mem_stream_read_str = nullptr;
MemStreamReadStrFn g_orig_mem_stream_read_hstr = nullptr;
MemStreamReadStrFn g_orig_mem_stream_read_utf16 = nullptr;
SndPackEntryMapFn g_orig_snd_entry_map = nullptr;
using AnimDbNewInstanceFn = void* (*)(void* db, void* anim, const void* params);
AnimDbNewInstanceFn g_orig_anim_db_new_instance = nullptr;

bool QueryPackFileSize(void* handle, uint64_t* out_size) {
  if (!handle || handle == reinterpret_cast<void*>(-1) || !out_size) return false;
  uint32_t hi = 0u;
  const uint32_t lo = GameFn<GetFileSizeFn>(0x1013a0ed0ULL)(handle, &hi);
  if ((lo == 0xffffffffu && (hi == 0u || hi == 0xffffffffu)) || (hi & 0x80000000u) != 0u) {
    return false;
  }
  *out_size = (static_cast<uint64_t>(hi) << 32) | static_cast<uint64_t>(lo);
  return true;
}

enum class PackKind : uint32_t {
  kAnim = 0u,
  kSkel = 1u,
  kEvt = 2u,
};

const char* PackKindLabel(PackKind kind) {
  switch (kind) {
    case PackKind::kAnim:
      return "ANIM.PACK";
    case PackKind::kSkel:
      return "SKEL.PACK";
    case PackKind::kEvt:
      return "EVT.PACK";
  }
  return "PACK";
}

std::string SafePackEntryLabel(PackKind kind, const uint8_t* idx_entry, uint32_t entry_len) {
  if (!idx_entry) return "<null>";
  if (kind == PackKind::kAnim && entry_len > 9u) {
    const size_t max_len = std::min<size_t>(entry_len - 9u, 160u);
    const size_t len = ::strnlen(reinterpret_cast<const char*>(idx_entry + 9u), max_len);
    return std::string(reinterpret_cast<const char*>(idx_entry + 9u), len);
  }
  if (kind == PackKind::kSkel && entry_len > 0u) {
    const size_t max_len = std::min<size_t>(entry_len, 160u);
    const size_t len = ::strnlen(reinterpret_cast<const char*>(idx_entry), max_len);
    return std::string(reinterpret_cast<const char*>(idx_entry), len);
  }
  if (kind == PackKind::kEvt && entry_len >= 4u) {
    return "type=" + std::to_string(safety::ReadLe32(idx_entry));
  }
  return "<invalid>";
}

uint32_t SafeLoadPackCommon(PackFileHandles* pack, uint32_t count, void* cb_ctx, PackKind kind) {
  if (count == 0u) return 0u;
  const char* label = PackKindLabel(kind);

  uint64_t idx_size = 0u;
  uint64_t dat_size_file = 0u;
  if (!pack || !pack->idx_view || !pack->dat_view ||
      !QueryPackFileSize(pack->idx_file, &idx_size) ||
      !QueryPackFileSize(pack->dat_file, &dat_size_file) ||
      idx_size < safety::kPackHeaderSize) {
    ironstats::Record(ironstats::BoundsGuard);
    std::fprintf(stderr,
                 "[ironcrown-feral][safety] %s: invalid mapping or header (idx=%p dat=%p "
                 "idx_size=%llu dat_size=%llu); aborting pack load\n",
                 label, static_cast<const void*>(pack ? pack->idx_view : nullptr),
                 static_cast<const void*>(pack ? pack->dat_view : nullptr),
                 static_cast<unsigned long long>(idx_size),
                 static_cast<unsigned long long>(dat_size_file));
    return 2u;
  }

  PackEntryCallbackFn cb = nullptr;
  switch (kind) {
    case PackKind::kAnim:
      cb = GameFn<PackEntryCallbackFn>(0x1004b51d0ULL);
      break;
    case PackKind::kSkel:
      cb = GameFn<PackEntryCallbackFn>(0x1004b3c90ULL);
      break;
    case PackKind::kEvt:
      cb = GameFn<PackEntryCallbackFn>(0x1003ce660ULL);
      break;
  }

  uint64_t pos = safety::kPackHeaderSize;
  uint32_t loaded = 0u;
  uint32_t skipped = 0u;
  bool idx_truncated = false;

  for (uint32_t i = 0u; i < count; ++i) {
    uint32_t entry_len = 0u;
    uint32_t dat_off = 0u;
    uint32_t dat_size = 0u;
    uint64_t next_pos = pos;
    bool idx_ok = false;

    const bool span_ok = safety::ValidatePackEntryRecord(
        pack->idx_view, idx_size, dat_size_file, pos, &entry_len, &dat_off, &dat_size, &next_pos,
        &idx_ok);
    if (!idx_ok) {
      ironstats::Record(ironstats::BoundsGuard);
      idx_truncated = true;
      skipped += (count - i);
      std::fprintf(stderr,
                   "[ironcrown-feral][safety] %s: truncated .idx at entry %u/%u (pos=%llu "
                   "idx_size=%llu); stopping scan\n",
                   label, i, count, static_cast<unsigned long long>(pos),
                   static_cast<unsigned long long>(idx_size));
      break;
    }

    const uint8_t* idx_entry = pack->idx_view + pos + 12u;
    pos = next_pos;

    if (!span_ok) {
      ironstats::Record(ironstats::BoundsGuard);
      ++skipped;
      if (skipped <= 5u) {
        const std::string name = SafePackEntryLabel(kind, idx_entry, entry_len);
        std::fprintf(stderr,
                     "[ironcrown-feral][safety] %s: skipping OOB .dat entry #%u '%s' "
                     "(off=0x%x size=%u dat_file=%llu)\n",
                     label, i, name.c_str(), dat_off, dat_size,
                     static_cast<unsigned long long>(dat_size_file));
      }
      continue;
    }

    const uint8_t* dat_ptr = pack->dat_view + dat_off;
    bool payload_ok = false;
    switch (kind) {
      case PackKind::kAnim:
        payload_ok = safety::ValidateAnimPackEntry(idx_entry, entry_len, dat_ptr, dat_size);
        break;
      case PackKind::kSkel:
        payload_ok = safety::ValidateSkeletonPackEntry(idx_entry, entry_len, dat_ptr, dat_size);
        break;
      case PackKind::kEvt:
        payload_ok = safety::ValidateEvtPackEntry(idx_entry, entry_len, dat_ptr, dat_size);
        break;
    }

    if (!payload_ok) {
      ironstats::Record(ironstats::BoundsGuard);
      ++skipped;
      if (skipped <= 5u) {
        const std::string name = SafePackEntryLabel(kind, idx_entry, entry_len);
        std::fprintf(stderr,
                     "[ironcrown-feral][safety] %s: skipping corrupt entry #%u '%s' "
                     "(entry_len=%u dat_off=0x%x dat_size=%u)\n",
                     label, i, name.c_str(), entry_len, dat_off, dat_size);
      }
      continue;
    }

    try {
      cb(cb_ctx, idx_entry, entry_len, dat_ptr, dat_size);
      ++loaded;
    } catch (...) {
      ironstats::Record(ironstats::Exceptions);
      ++skipped;
      if (skipped <= 5u) {
        try {
          const std::string name = SafePackEntryLabel(kind, idx_entry, entry_len);
          std::fprintf(stderr,
                       "[ironcrown-feral][safety] %s: caught exception loading entry #%u '%s' "
                       "(entry_len=%u dat_off=0x%x dat_size=%u)\n",
                       label, i, name.c_str(), entry_len, dat_off, dat_size);
        } catch (...) {
        }
      }
    }
  }

  if (skipped > 0u) {
    std::fprintf(stderr,
                 "[ironcrown-feral][safety] %s: skipped %u corrupt/out-of-bounds %s "
                 "(loaded %u/%u%s)\n",
                 label, skipped, skipped == 1u ? "entry" : "entries", loaded, count,
                 idx_truncated ? ", idx truncated" : "");
  }
  return 0u;
}

// ANIM_DB::new_instance (0x1004b1330) builds one skeleton slot from an animation. When a mod's
// skeletons name an animation its packs do not hold, the lookup returns nullptr, and the skeleton
// pack reader (0x100879f93) passes that on: the constructor then reads the vtable at 0 and the game
// dies while starting. The other two callers (0x1004b2dd1, 0x100759cb9) already treat a null result
// as "no animation here", and the reader itself writes nullptr for a slot without a name, so
// returning nullptr leaves that one slot empty like any other unused slot.
void* HookedAnimDbNewInstance(void* db, void* anim, const void* params) {
  if (anim && g_orig_anim_db_new_instance) return g_orig_anim_db_new_instance(db, anim, params);
  ironstats::Record(ironstats::BoundsGuard);
  if (ShouldLogSafetyOnce("anim-db:missing-animation")) {
    std::fprintf(stderr,
                 "[ironcrown-feral][safety] a skeleton names an animation that is not in the mod's "
                 "packs; leaving that slot empty (see the \"is missing\" lines for the names)\n");
  }
  return nullptr;
}

MemStream* HookedMemStreamReadCString(MemStream* s, void* out, MemStreamReadStrFn orig,
                                      const char* tag) {
  if (!orig) return s;
  if (!s) return nullptr;
  if (safety::FindMemStreamCString(s->data, s->size, s->cursor, nullptr)) {
    return orig(s, out);
  }

  ironstats::Record(ironstats::BoundsGuard);
  if (ShouldLogSafetyOnce(std::string("memstream:") + tag, 16u)) {
    std::fprintf(stderr,
                 "[ironcrown-feral][safety] bounded unterminated/OOB MEM_STREAM string in %s "
                 "(cursor=%u size=%u)\n",
                 tag, s->cursor, s->size);
  }
  char tmp_buf[4097];
  size_t copy_len = 0u;
  if (s->data && s->cursor < s->size) {
    copy_len = std::min<size_t>(static_cast<size_t>(s->size - s->cursor), sizeof(tmp_buf) - 1u);
    std::memcpy(tmp_buf, s->data + s->cursor, copy_len);
  }
  tmp_buf[copy_len] = '\0';
  MemStream tmp{reinterpret_cast<const uint8_t*>(tmp_buf), static_cast<uint32_t>(copy_len + 1u),
                0u, 1u};
  orig(&tmp, out);
  s->cursor = s->size;
  return s;
}

MemStream* HookedMemStreamReadString(MemStream* s, void* out) {
  return HookedMemStreamReadCString(s, out, g_orig_mem_stream_read_str, "read_string");
}

MemStream* HookedMemStreamReadHashedString(MemStream* s, void* out) {
  return HookedMemStreamReadCString(s, out, g_orig_mem_stream_read_hstr, "read_hashed_string");
}

MemStream* HookedMemStreamReadUtf16String(MemStream* s, void* out) {
  if (!g_orig_mem_stream_read_utf16) return s;
  if (!s) return nullptr;
  if (safety::FindMemStreamUtf16String(s->data, s->size, s->cursor, nullptr)) {
    return g_orig_mem_stream_read_utf16(s, out);
  }

  ironstats::Record(ironstats::BoundsGuard);
  if (ShouldLogSafetyOnce("memstream:read_utf16_string", 16u)) {
    std::fprintf(stderr,
                 "[ironcrown-feral][safety] bounded unterminated/OOB MEM_STREAM UTF-16 string "
                 "(cursor=%u size=%u)\n",
                 s->cursor, s->size);
  }
  uint16_t tmp_buf[2049];
  size_t copy_units = 0u;
  if (s->data && s->cursor < s->size) {
    copy_units =
        std::min<size_t>(static_cast<size_t>(s->size - s->cursor) / 2u, (sizeof(tmp_buf) / 2u) - 1u);
    if (copy_units > 0u) {
      std::memcpy(tmp_buf, s->data + s->cursor, copy_units * sizeof(uint16_t));
    }
  }
  tmp_buf[copy_units] = 0u;
  MemStream tmp{reinterpret_cast<const uint8_t*>(tmp_buf),
                static_cast<uint32_t>((copy_units + 1u) * sizeof(uint16_t)), 0u, 1u};
  g_orig_mem_stream_read_utf16(&tmp, out);
  s->cursor = s->size;
  return s;
}

void HookedSndPackEntryMap(SndPackEntry* entry) {
  if (!entry || !g_orig_snd_entry_map) return;
  if (entry->mapped_view != nullptr) {
    g_orig_snd_entry_map(entry);
    return;
  }
  if (!entry->idx_entry || !entry->dat_mapping) {
    ++entry->refcount;
    ironstats::Record(ironstats::BoundsGuard);
    return;
  }
  const uint32_t offset = safety::ReadLe32(entry->idx_entry);
  const uint32_t size = safety::ReadLe32(entry->idx_entry + 4u);
  if (!safety::ValidateSoundMapRange(offset, size, entry->aligned_offset)) {
    ++entry->refcount;
    ironstats::Record(ironstats::BoundsGuard);
    if (ShouldLogSafetyOnce("snd-pack:bad-map-range", 16u)) {
      std::fprintf(stderr,
                   "[ironcrown-feral][safety] SND.PACK: blocked invalid MapViewOfFile range "
                   "(offset=0x%x size=%u aligned=0x%x)\n",
                   offset, size, entry->aligned_offset);
    }
    return;
  }
  g_orig_snd_entry_map(entry);
}

extern "C" {
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_anim_pack_exit = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_skel_pack_exit = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_evt_pack_exit = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_snd_pre0_cont = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_snd_loop_cont = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_snd_loop_exit = 0;

__attribute__((visibility("hidden"), used)) uint32_t MfmtwSafeLoadAnimPack(PackFileHandles* pack,
                                                                           uint32_t count,
                                                                           void* cb_ctx) {
  return SafeLoadPackCommon(pack, count, cb_ctx, PackKind::kAnim);
}

__attribute__((visibility("hidden"), used)) uint32_t MfmtwSafeLoadSkelPack(PackFileHandles* pack,
                                                                           uint32_t count,
                                                                           void* cb_ctx) {
  return SafeLoadPackCommon(pack, count, cb_ctx, PackKind::kSkel);
}

__attribute__((visibility("hidden"), used)) uint32_t MfmtwSafeLoadEvtPack(PackFileHandles* pack,
                                                                          uint32_t count,
                                                                          void* cb_ctx) {
  return SafeLoadPackCommon(pack, count, cb_ctx, PackKind::kEvt);
}

__attribute__((visibility("hidden"), used)) const uint8_t* MfmtwSndPackStartEntry(
    PackFileHandles* pack, uint32_t count) {
  if (count == 0u) return nullptr;
  uint64_t idx_size = 0u;
  if (!pack || !pack->idx_view || !QueryPackFileSize(pack->idx_file, &idx_size) ||
      !safety::ValidateSoundPackIdxEntry(pack->idx_view, idx_size, 0x18u, nullptr)) {
    ironstats::Record(ironstats::BoundsGuard);
    if (ShouldLogSafetyOnce("snd-pack:truncated-start", 8u)) {
      std::fprintf(stderr,
                   "[ironcrown-feral][safety] SND.PACK: truncated .idx before entry 0 "
                   "(count=%u idx_size=%llu)\n",
                   count, static_cast<unsigned long long>(idx_size));
    }
    return nullptr;
  }
  return pack->idx_view + 0x18u;
}

__attribute__((visibility("hidden"), used)) const uint8_t* MfmtwSndPackNextEntry(
    PackFileHandles* pack, const uint8_t* cur_entry, uint32_t next_idx, uint32_t count) {
  if (next_idx >= count) return nullptr;
  uint64_t idx_size = 0u;
  if (!pack || !pack->idx_view || !cur_entry || cur_entry < pack->idx_view ||
      !QueryPackFileSize(pack->idx_file, &idx_size)) {
    ironstats::Record(ironstats::BoundsGuard);
    return nullptr;
  }
  const uint64_t cur_pos = static_cast<uint64_t>(cur_entry - pack->idx_view);
  uint64_t next_pos = 0u;
  if (!safety::ValidateSoundPackIdxEntry(pack->idx_view, idx_size, cur_pos, &next_pos) ||
      !safety::ValidateSoundPackIdxEntry(pack->idx_view, idx_size, next_pos, nullptr)) {
    ironstats::Record(ironstats::BoundsGuard);
    if (ShouldLogSafetyOnce("snd-pack:truncated-mid", 8u)) {
      std::fprintf(stderr,
                   "[ironcrown-feral][safety] SND.PACK: truncated .idx at entry %u/%u "
                   "(pos=%llu idx_size=%llu)\n",
                   next_idx, count, static_cast<unsigned long long>(cur_pos),
                   static_cast<unsigned long long>(idx_size));
    }
    return nullptr;
  }
  return pack->idx_view + next_pos;
}

void StubSafeLoadAnimPack();
void StubSafeLoadSkelPack();
void StubSafeLoadEvtPack();
void StubSndPackStartEntry();
void StubSndPackNextEntry();

__asm__(
    ".text\n"
    ".p2align 4\n"
    "_StubSafeLoadAnimPack:\n"
    "  movq -0x170(%rbp), %rdi\n"
    "  movl -0x38(%rbp), %esi\n"
    "  leaq -0x1e0(%rbp), %rdx\n"
    "  callq _MfmtwSafeLoadAnimPack\n"
    "  movl %eax, %r15d\n"
    "  jmpq *_g_mfmtw_ret_anim_pack_exit(%rip)\n"
    ".p2align 4\n"
    "_StubSafeLoadSkelPack:\n"
    "  movq -0x170(%rbp), %rdi\n"
    "  movl -0x38(%rbp), %esi\n"
    "  leaq -0x1e0(%rbp), %rdx\n"
    "  callq _MfmtwSafeLoadSkelPack\n"
    "  movl %eax, %r15d\n"
    "  jmpq *_g_mfmtw_ret_skel_pack_exit(%rip)\n"
    ".p2align 4\n"
    "_StubSafeLoadEvtPack:\n"
    "  movq -0x170(%rbp), %rdi\n"
    "  movl -0x38(%rbp), %esi\n"
    "  leaq -0x178(%rbp), %rdx\n"
    "  callq _MfmtwSafeLoadEvtPack\n"
    "  movl %eax, %r15d\n"
    "  jmpq *_g_mfmtw_ret_evt_pack_exit(%rip)\n"
    ".p2align 4\n"
    "_StubSndPackStartEntry:\n"
    "  movq %r13, %rdi\n"
    "  movl -0x154(%rbp), %esi\n"
    "  callq _MfmtwSndPackStartEntry\n"
    "  testq %rax, %rax\n"
    "  je 1f\n"
    "  movq %rax, %r12\n"
    "  jmpq *_g_mfmtw_ret_snd_pre0_cont(%rip)\n"
    "1:\n"
    "  jmpq *_g_mfmtw_ret_snd_loop_exit(%rip)\n"
    ".p2align 4\n"
    "_StubSndPackNextEntry:\n"
    "  incl %r14d\n"
    "  movq %r13, %rdi\n"
    "  movq %r12, %rsi\n"
    "  movl %r14d, %edx\n"
    "  movl -0x154(%rbp), %ecx\n"
    "  callq _MfmtwSndPackNextEntry\n"
    "  testq %rax, %rax\n"
    "  je 2f\n"
    "  movq %rax, %r12\n"
    "  jmpq *_g_mfmtw_ret_snd_loop_cont(%rip)\n"
    "2:\n"
    "  jmpq *_g_mfmtw_ret_snd_loop_exit(%rip)\n");
}  // extern "C"

void ApplyPackSafetyPatches(HookStats* stats) {
  Recorder record{stats};

  g_mfmtw_ret_anim_pack_exit = static_cast<uint64_t>(GameAddr(0x1004b4f2cULL));
  g_mfmtw_ret_skel_pack_exit = static_cast<uint64_t>(GameAddr(0x1004b421cULL));
  g_mfmtw_ret_evt_pack_exit = static_cast<uint64_t>(GameAddr(0x1003cbd35ULL));
  g_mfmtw_ret_snd_pre0_cont = static_cast<uint64_t>(GameAddr(0x1003a12b5ULL));
  g_mfmtw_ret_snd_loop_cont = static_cast<uint64_t>(GameAddr(0x1003a1432ULL));
  g_mfmtw_ret_snd_loop_exit = static_cast<uint64_t>(GameAddr(0x1003a153cULL));

  static constexpr uint8_t kMidPackLoop[17] = {
      0x83, 0x7d, 0xc8, 0x00, 0x0f, 0x84, 0x82, 0xfe, 0xff,
      0xff, 0x48, 0x8b, 0x85, 0x90, 0xfe, 0xff, 0xff};
  record(InstallMidFunctionJump(0x1004b50a0ULL, sizeof(kMidPackLoop), kMidPackLoop,
                                reinterpret_cast<void*>(&StubSafeLoadAnimPack),
                                "AnimPack_safe_load"));
  record(InstallMidFunctionJump(0x1004b4390ULL, sizeof(kMidPackLoop), kMidPackLoop,
                                reinterpret_cast<void*>(&StubSafeLoadSkelPack),
                                "SkelPack_safe_load"));
  record(InstallMidFunctionJump(0x1003cbea9ULL, sizeof(kMidPackLoop), kMidPackLoop,
                                reinterpret_cast<void*>(&StubSafeLoadEvtPack),
                                "EvtPack_safe_load"));

  static constexpr uint8_t kPreAnimDbNew[15] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
      0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x10};
  record(InstallDetour(0x1004b1330ULL, 15, kPreAnimDbNew, sizeof(kPreAnimDbNew),
                       reinterpret_cast<void*>(&HookedAnimDbNewInstance),
                       reinterpret_cast<void**>(&g_orig_anim_db_new_instance),
                       "AnimDb_new_instance"));

  static constexpr uint8_t kMidSndPre0[17] = {
      0x83, 0xbd, 0xac, 0xfe, 0xff, 0xff, 0x00, 0x0f, 0x84,
      0x8b, 0x02, 0x00, 0x00, 0x49, 0x83, 0xc4, 0x18};
  record(InstallMidFunctionJump(0x1003a12a4ULL, sizeof(kMidSndPre0), kMidSndPre0,
                                reinterpret_cast<void*>(&StubSndPackStartEntry),
                                "SndPack_safe_start"));

  static constexpr uint8_t kMidSndStep[19] = {
      0x41, 0xff, 0xc6, 0x49, 0x8d, 0x7c, 0x24, 0x18, 0xe8, 0x69,
      0xbb, 0x6a, 0x01, 0x83, 0xc0, 0x1c, 0x49, 0x01, 0xc4};
  record(InstallMidFunctionJump(0x1003a141fULL, sizeof(kMidSndStep), kMidSndStep,
                                reinterpret_cast<void*>(&StubSndPackNextEntry),
                                "SndPack_safe_step"));

  static constexpr uint8_t kPreSndEntryMap[14] = {
      0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0xff, 0x47,
      0x1c, 0x48, 0x83, 0x7f, 0x20, 0x00};
  record(InstallDetour(0x1003a18a0ULL, 14, kPreSndEntryMap,
                       sizeof(kPreSndEntryMap), reinterpret_cast<void*>(&HookedSndPackEntryMap),
                       reinterpret_cast<void**>(&g_orig_snd_entry_map), "SndPackEntry_map"));

  static constexpr uint8_t kPreMemReadStr[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
      0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x28};
  record(InstallDetour(0x100243e10ULL, 17, kPreMemReadStr,
                       sizeof(kPreMemReadStr), reinterpret_cast<void*>(&HookedMemStreamReadString),
                       reinterpret_cast<void**>(&g_orig_mem_stream_read_str),
                       "MemStream_read_string"));

  static constexpr uint8_t kPreMemReadHStr[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
      0x54, 0x53, 0x49, 0x89, 0xf6, 0x48, 0x89, 0xfb};
  record(InstallDetour(0x100243ed0ULL, 17, kPreMemReadHStr,
                       sizeof(kPreMemReadHStr),
                       reinterpret_cast<void*>(&HookedMemStreamReadHashedString),
                       reinterpret_cast<void**>(&g_orig_mem_stream_read_hstr),
                       "MemStream_read_hashed_string"));

  static constexpr uint8_t kPreMemReadUtf16[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
      0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
  record(InstallDetour(0x100243f40ULL, 17, kPreMemReadUtf16,
                       sizeof(kPreMemReadUtf16),
                       reinterpret_cast<void*>(&HookedMemStreamReadUtf16String),
                       reinterpret_cast<void**>(&g_orig_mem_stream_read_utf16),
                       "MemStream_read_utf16_string"));
}

// Checks every site of a group before writing any of them: a half-moved table would be worse than
// the stock one.
// Quick Battle time-of-day roll (0x1006cb9bc inside CustomBattleConfig::RandomiseQuickBattle):
// Stock passes max=5 to rand_int(rng, 0, 5), where 0..4 are {7:00 Sunrise, 8:00 Morning,
// 12:00 Midday, 17:00 Afternoon, 18:00 Sunset} and 5 selects 22:00 pitch-black Night.
// Lowering the upper bound to 4 keeps Quick Battles in readable lighting while leaving Custom
// Battle's manual Time of Day dropdown untouched.
void ApplyQuickBattleNoNightPatch(HookStats* s) {
  static constexpr uint8_t kExpMax5[5] = {0xba, 0x05, 0x00, 0x00, 0x00};
  static constexpr uint8_t kPatMax4[5] = {0xba, 0x04, 0x00, 0x00, 0x00};
  if (PatchBytes(0x1006cb9bcULL, kExpMax5, kPatMax4, sizeof(kExpMax5), "QuickBattle_NoNight")) {
    ++s->installed;
  } else {
    ++s->failed;
  }
}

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
  ApplyAllOrNothing(&stats, "formation template lookup guards", ApplyFormationSafetyPatches);
  ApplyAllOrNothing(&stats, "mod data path resolution", ApplyModDataPathResolutionPatches);
  ApplyAllOrNothing(&stats, "rigid model & projectile safety guards", ApplyRigidModelSafetyPatches);
  ApplyAllOrNothing(&stats, "pack file & binary stream bounds guards", ApplyPackSafetyPatches);
  ApplyAllOrNothing(&stats, "quick battle no pitch-black night", ApplyQuickBattleNoNightPatch);

  std::fprintf(stderr, "[ironcrown-feral][safety] engine overflow fixes: installed=%d failed=%d\n",
               stats.installed, stats.failed);
  return stats;
}

}  // namespace mfmtw::feral
