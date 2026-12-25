#include "hooks_modules.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <pthread.h>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "feralex_config.h"
#include "qol_features.h"

namespace mfmtw::feral {

namespace {

// ============================================================================
// Runtime State & Shared Types
// ============================================================================

struct HashedString16 {
  const char* str = nullptr;
  uint32_t hash = 0;
  uint32_t pad = 0;
};
static_assert(sizeof(HashedString16) == 16);

struct NameVec {
  void** data = nullptr;
  uint32_t cap = 0;
  uint32_t count = 0;
  uint32_t* shuffle = nullptr;
  uint32_t shuffle_cnt = 0;
  uint32_t pad = 0;
};
static_assert(sizeof(NameVec) == 0x20);

struct EduMaskInfo {
  uint64_t own = 0;
  std::array<uint64_t, 3> era{{0, 0, 0}};
  std::array<bool, 3> era_seen{{false, false, false}};
};

// EDU relocation constants
constexpr size_t kOldEduSize = 0xA12B0u;
constexpr size_t kEduTrailingOffsetOld = 0xA0288u;
constexpr size_t kEduTrailingBytes = 0x1028u;
constexpr size_t kEduTrailingShift = 0x1F0000u;  // (2048 - 500) * 0x520
constexpr size_t kNewEduSize = kOldEduSize + kEduTrailingShift;
constexpr uint32_t kNewEduCap = 2048u;
constexpr size_t kEduEntryStride = 0x520u;

void* g_new_edu_db = nullptr;
bool g_edu_relocated = false;

std::unordered_map<void*, EduMaskInfo> g_edu_masks;
std::unordered_map<void*, uint64_t> g_edb_cond_masks;
std::unordered_map<void*, std::vector<uint64_t>> g_chain_avail64;
struct ExtraBuildingLevelPics {
  std::array<std::array<const char*, 3>, 25> by_cul{};  // cid 7..31 x {normal, constructed, construction}
};
struct ExtraBuildingLevelNames {
  std::array<std::array<void*, 3>, 33> by_fac{};  // fid 31..63 x {name, desc, desc_short}
};
std::deque<std::string> g_extra_bldg_pic_strings;
std::unordered_map<const void*, ExtraBuildingLevelPics> g_extra_bldg_pics;
std::unordered_map<const void*, ExtraBuildingLevelNames> g_extra_bldg_names;
uint32_t g_extra_pics_direct = 0;
uint32_t g_extra_pics_stock_fb = 0;
uint32_t g_extra_pics_generic_fb = 0;
std::vector<HashedString16> g_extra_hidden_res;
// Hidden resources 64..255 per region, by the region's internal name. The name is the only key both
// sides share: descr_regions is read in file order, but the regions on the map are numbered in the
// order their colours turn up in map_regions.tga (0x10054344d copies the record found by colour).
struct RegionNameHash {
  using is_transparent = void;
  size_t operator()(std::string_view name) const { return std::hash<std::string_view>{}(name); }
};
std::unordered_map<std::string, std::array<uint32_t, 6>, RegionNameHash, std::equal_to<>>
    g_region_extra_hidden_res;

struct EventDescExtra {
  void* cul_pics[32]{};
  void* fac_pics[64]{};
  void* titles[64]{};
};
std::mutex g_event_desc_mu;
std::unordered_map<const void*, EventDescExtra> g_event_desc_extra;

alignas(16) uint8_t g_extra_culture_chars[25][0x298]{};
alignas(16) uint8_t g_extra_char_entries[12][33][0x68]{};
bool g_extra_char_entries_inited[12][33]{};
alignas(16) uint8_t g_extra_char_entry_scratch[0x68]{};
bool g_extra_char_scratch_inited = false;
void* g_extra_char_faction_ptrs[12][33]{};

uintptr_t g_live_regions_db_base = 0;
struct TrackedFactionMask64 {
  uint64_t mask64 = 0ULL;
  uint32_t low32 = 0u;
  bool on_stack = false;
};
std::unordered_map<const uint32_t*, TrackedFactionMask64> g_faction_masks64;
std::mutex g_faction_masks_mu;

bool IsOnCurrentThreadStack(const void* ptr) {
  if (!ptr) return false;
  const auto p = reinterpret_cast<uintptr_t>(ptr);
  const pthread_t self = ::pthread_self();
  const auto top = reinterpret_cast<uintptr_t>(::pthread_get_stackaddr_np(self));
  const size_t sz = ::pthread_get_stacksize_np(self);
  return top >= sz && p >= (top - sz) && p < top;
}
thread_local uint64_t g_strat_mask_accum64 = 0ULL;
thread_local uint64_t g_battle_alliance_mask_accum64 = 0ULL;

NameVec g_extra_names[3][33]{};
NameVec g_extra_names_scratch{};
bool g_extra_names_inited = false;

alignas(16) uint8_t g_extra_resources[4][0x50]{};
std::vector<std::string> g_extra_res_names;

thread_local void* g_edu_active_entry = nullptr;
thread_local uint64_t g_edu_pending_own = 0;
thread_local std::array<uint64_t, 3> g_edu_pending_era{{0, 0, 0}};
thread_local bool g_edu_last_token_was_faction = false;
thread_local bool g_in_edb_req = false;
thread_local uint64_t g_edb_req_mask64 = 0;
thread_local std::vector<std::string> g_building_level_names;

std::unordered_set<uint64_t> g_logged_high_fid_callers;
std::unordered_set<uint64_t> g_logged_high_cid_callers;
std::mutex g_log_mu;

using EventImageReadFn = uint8_t (*)(void* entry, void* lexer);
using EventImageGetFormatFn = void* (*)(void* db, int32_t ev_id, void* faction, void* ctx);
using BuildingDbClearFn = void (*)(void* bdb);
using BuildingDbLoadFn = uint8_t (*)(void* bdb, void* lexer, void* chain);
using BuildingDbLoadLevelFn = uint8_t (*)(void* bdb, void* lexer, void* chain, uint32_t lvl_idx);
using LookupHiddenResByNameFn = int32_t (*)(void* bdb, const HashedString16* hs);
using LoadBuildingLevelPicsNamesFn = uint8_t (*)(void* a, void* b, const char* c, void* d,
                                                 void* e, uint8_t f);
using PopulateBuildOptionsFn = void (*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                                        uintptr_t, uintptr_t);
using BuildingBrowserCollectFn = void (*)(uintptr_t, uintptr_t);
using EdbParseRequiresFactionsFn = uint8_t (*)(void* self, void* lexer, void* cond);
using EdbFactionReqSetMasksFn = void (*)(void* cond, uint32_t* fac_mask, uint32_t* cul_mask,
                                         uint8_t negate);
using InitCultureCharSlotFn = uint8_t (*)(void* slot, void* culture_entry);
using ReadCultureCharSlotFn = uint8_t (*)(void* slot, void* ch, int32_t action);
using DescrNamesLoadFn = void (*)();
using DescrNamesLookupByStrFn = void* (*)(uint32_t cat, uint32_t fid, const char* name);
using DescrNamesLookupByWideFn = int32_t (*)(uint32_t cat, uint32_t fid, const void* wide_str);
using EduGetUnitEraFn = int32_t (*)(void* edu, uint32_t fid);
using LoadResourceModelsFn = uint8_t (*)();
using ClearCharTypesFn = void (*)();
using ValidateCharActionsFn = uint8_t (*)();
using ResolveCharLocsFn = uint8_t (*)();
using ResetCharCountersFn = void (*)();
using ResetCultureCharCountersFn = void (*)();
using SaveCultureCharTableFn = void (*)(void* stream);
using LoadCultureCharTableFn = void (*)(void* stream);
using DescrNamesInitPoolsFn = void (*)();
using DescrNamesLoadSaveFn = void (*)(void* stream);
using ParseStratMaskFn = uint8_t (*)(void* lexer, void* ctx, void* name, uint32_t* mask_out,
                                     uint8_t required);

EventImageReadFn g_orig_event_image_read = nullptr;
EventImageGetFormatFn g_orig_event_image_get_format = nullptr;
BuildingDbClearFn g_orig_building_db_clear = nullptr;
BuildingDbLoadFn g_orig_building_db_load = nullptr;
BuildingDbLoadLevelFn g_orig_building_db_load_level = nullptr;
LookupHiddenResByNameFn g_orig_lookup_hidden_res = nullptr;
LoadBuildingLevelPicsNamesFn g_orig_load_bldg_pics = nullptr;
PopulateBuildOptionsFn g_orig_populate_build_options = nullptr;
BuildingBrowserCollectFn g_orig_building_browser_collect = nullptr;
EdbParseRequiresFactionsFn g_orig_edb_parse_req = nullptr;
EdbFactionReqSetMasksFn g_orig_edb_set_masks = nullptr;
InitCultureCharSlotFn g_orig_init_culture_char_slot = nullptr;
ReadCultureCharSlotFn g_orig_read_culture_char_slot = nullptr;
DescrNamesLoadFn g_orig_descr_names_load = nullptr;
DescrNamesLookupByStrFn g_orig_descr_names_lookup_by_str = nullptr;
DescrNamesLookupByWideFn g_orig_descr_names_lookup_by_wide = nullptr;
EduGetUnitEraFn g_orig_edu_get_unit_era = nullptr;
LoadResourceModelsFn g_orig_load_resource_models = nullptr;
ClearCharTypesFn g_orig_clear_char_types = nullptr;
ValidateCharActionsFn g_orig_validate_char_actions = nullptr;
ResolveCharLocsFn g_orig_resolve_char_locs = nullptr;
ResetCharCountersFn g_orig_reset_char_counters = nullptr;
ResetCultureCharCountersFn g_orig_reset_culture_char_counters = nullptr;
SaveCultureCharTableFn g_orig_save_culture_char_table = nullptr;
LoadCultureCharTableFn g_orig_load_culture_char_table = nullptr;
DescrNamesInitPoolsFn g_orig_descr_names_init_pools = nullptr;
DescrNamesLoadSaveFn g_orig_descr_names_load_save = nullptr;
DescrNamesLoadSaveFn g_orig_descr_names_save_save = nullptr;
ParseStratMaskFn g_orig_parse_strat_mask = nullptr;

// Return targets for mid-function naked stubs (populated with GameAddr() on init).
extern "C" {
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hidden_res_loop = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_region_ok = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_region_err = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_edb_levels_read = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_edb_levels_copy = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_edb_levels_zero = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_char_entry_alloc = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_char_fac_next = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_char_fac_err = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_descr_names = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_res_load = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_res_db_base = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_rebel_ok = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_rebel_fail = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_collect_units_ok = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_collect_units_skip = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_owned_list_ok = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_owned_list_skip = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_army_disband_chk = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_army_disband_keep = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_ai_score_bonus = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_ai_score_nobonus = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_unit_own_ok = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_unit_own_fail = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_army_count_owned = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_loop64_edu_ok = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_loop64_edu_skip = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hist_ev_show = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hist_ev_skip = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_hist_ev_pic = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_fn_hist_ev_exists = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_chain_cul_mask = 0;
}

// ============================================================================
// Low-Level Helpers
// ============================================================================

uint32_t CultureCount() {
  return *GamePtr<uint32_t>(addr::kCultureDb + 0x0Cu);
}

uint32_t FactionCount() {
  return *GamePtr<uint32_t>(addr::kFactionDb + 0x0Cu);
}

uint64_t AllFactionsMask64() {
  const uint32_t n = FactionCount();
  if (n == 0u) return 0ULL;
  uint64_t mask = (n >= 64u) ? ~0ULL : ((1ULL << n) - 1ULL);
  if (IsExtendedFactionsActive() && n > 31u) {
    // Bit 31 is reserved for the sentinel-31 dummy record preserving INVALID_FACTION (0x1F).
    mask &= ~(1ULL << 31);
  }
  return mask;
}

uint64_t CultureFactionMask64(uint32_t cid) {
  const auto* facs = *GamePtr<const char* const>(addr::kFactionDb);
  const uint32_t n = std::min<uint32_t>(FactionCount(), 64u);
  uint64_t mask = 0ULL;
  for (uint32_t fid = 0; fid < n && facs; ++fid) {
    const auto* f = facs + static_cast<size_t>(fid) * 0x170u;
    const auto* cul_ptr = *reinterpret_cast<const uint32_t* const*>(f + 0x80u);
    if (cul_ptr && *cul_ptr == cid) {
      mask |= (1ULL << fid);
    }
  }
  return mask;
}

uint32_t CurrentEduEraIdx(void* edu) {
  if (!edu) return 0u;
  const auto* begin = *reinterpret_cast<const uint32_t* const*>(static_cast<const char*>(edu) + 0x4B0u);
  const auto* end = *reinterpret_cast<const uint32_t* const*>(static_cast<const char*>(edu) + 0x4B8u);
  if (!begin || end <= begin) return 0u;
  const ptrdiff_t len = end - begin;
  return static_cast<uint32_t>(std::min<ptrdiff_t>(len - 1, 2));
}

void LogHighCallerOnce(std::unordered_set<uint64_t>& set, const char* kind, uint64_t ret_va,
                       uint32_t idx) {
  if (ret_va == 0) return;
  std::lock_guard<std::mutex> lock(g_log_mu);
  if (set.insert(ret_va).second) {
    std::fprintf(stderr, "[ironcrown-feral][limits] unpatched %s caller VA 0x%llx got idx=%u\n",
                 kind, static_cast<unsigned long long>(ret_va), idx);
  }
}

void EnsureExtraNamesInit() {
  if (g_extra_names_inited) return;
  g_extra_names_inited = true;
  auto op_new_arr = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNewArray);
  auto init_vec = [&](NameVec& v) {
    v.cap = 8u;
    v.count = 0u;
    v.data = static_cast<void**>(op_new_arr(8u * sizeof(void*)));
    if (v.data) std::memset(v.data, 0, 8u * sizeof(void*));
    v.shuffle = nullptr;
    v.shuffle_cnt = 0u;
  };
  for (size_t c = 0; c < 3; ++c) {
    for (size_t f = 0; f < 33; ++f) {
      init_vec(g_extra_names[c][f]);
    }
  }
  init_vec(g_extra_names_scratch);
}

uint8_t* GetResourceSlot(uint32_t idx) {
  if (idx < 28u) {
    return GamePtr<uint8_t>(addr::kResourceDb) + static_cast<size_t>(idx) * 0x50u;
  }
  if (idx >= 29u && idx <= 32u) {
    return &g_extra_resources[idx - 29u][0];
  }
  return &g_extra_resources[3][0];
}

// ============================================================================
// 0c. CAMPAIGN_AI_DB per-faction personality table (descr_campaign_ai_db.xml)
// ============================================================================
// The DB object (global 0x101fad468, created at 0x1000adf50) keeps a std::map<label, AI*> at
// +0x08..+0x18 and a std::vector<AI*> indexed by faction id at +0x20/+0x28/+0x30. The loader
// (0x1000adfd0) pushes exactly 31 NULLs into the vector (cmpl $0x1f at 0x1000ae022), then
// descr_strat's `ai_label` handler (0x1000b01f0) stores vec[fid] for every faction - for
// fid >= 32 that write lands past the 31-slot heap block, and the getter (0x1000b03d0) later
// returns NULL / garbage. 0x100928570 (campaign AI tick) passes that straight to 0x1000adbe0
// -> SIGSEGV reading 0x28 as soon as a TESTWUP campaign (volkiharclan = 35) starts.
// Fix: the loader pushes 64 slots, and the getter is bounds-checked and falls back to the
// "default" personality for an existing faction that has none (never NULL for a live faction).
namespace {
void* CampAiDbFindLabel(const uint8_t* node, const char* label, int depth) {
  if (node == nullptr || depth > 64) {
    return nullptr;
  }
  const char* key = *reinterpret_cast<const char* const*>(node + 0x20);
  if (key != nullptr && std::strcmp(key, label) == 0) {
    return *reinterpret_cast<void* const*>(node + 0x30);
  }
  if (void* l = CampAiDbFindLabel(*reinterpret_cast<const uint8_t* const*>(node + 0x00), label,
                                  depth + 1)) {
    return l;
  }
  return CampAiDbFindLabel(*reinterpret_cast<const uint8_t* const*>(node + 0x08), label,
                           depth + 1);
}
}  // namespace

void* HookedCampAiDbGetFactionAi(uint8_t* db, uint32_t fid) {
  if (db == nullptr) {
    return nullptr;
  }
  void** const begin = *reinterpret_cast<void***>(db + 0x20);
  void** const end = *reinterpret_cast<void***>(db + 0x28);
  const size_t n = (begin != nullptr && end > begin) ? static_cast<size_t>(end - begin) : 0u;
  void* ai = (fid < n) ? begin[fid] : nullptr;
  if (ai != nullptr || fid == 31u || fid >= 64u) {
    return ai;
  }
  // Only substitute for a faction that actually exists in the running campaign.
  uint8_t* const campaign = *GamePtr<uint8_t*>(addr::kCampaignPtr);
  if (campaign == nullptr ||
      GameFn<void* (*)(uint8_t*, uint32_t)>(addr::kFnGetFactionByIdx)(campaign, fid) == nullptr) {
    return nullptr;
  }
  const uint8_t* const root = *reinterpret_cast<const uint8_t* const*>(db + 0x10);
  ai = CampAiDbFindLabel(root, "default", 0);
  for (size_t i = 0; ai == nullptr && i < n; ++i) {
    ai = begin[i];
  }
  if (ai != nullptr && fid < n) {
    begin[fid] = ai;  // cache so every later caller sees the same personality
  }
  static std::atomic<uint64_t> warned{0};
  if (fid < 64u && (warned.fetch_or(1ULL << fid) & (1ULL << fid)) == 0u) {
    std::fprintf(stderr,
                 "[ironcrown-feral][limits] campaign_ai_db: faction %u had no AI personality -> %s\n",
                 fid, ai != nullptr ? "using 'default'" : "none available");
  }
  return ai;
}

// ============================================================================
// 0f. Character wage (0x1008b0ae0) - sanity-checked replacement
// ============================================================================
// Per-turn "character wages" expense = sum over FACTION+0x1e8 records of
// CHAR_TYPES[*(rec+0xd0)].wage (+0xdd4, stride 0xde0, 12 types). In TESTWUP the player's
// treasury lost 42,931,414 per turn in exactly this category (decoded from Autosave.sav), and
// several AI factions swung by 1e8..1.4e9: a record whose type index / wage is out of range.
// Out-of-range records cost 0 (logged once each) instead of corrupting the economy.
int32_t HookedCharacterWage(const uint8_t* rec) {
  if (!rec) return 0;
  const auto* const* facpp = *reinterpret_cast<const uint8_t* const* const*>(rec + 0xc8u);
  const uint8_t* fac = facpp ? *facpp : nullptr;
  if (fac && fac[0xb74u] != 0u) return 0;
  const auto* tp = *reinterpret_cast<const uint32_t* const*>(rec + 0xd0u);
  if (!tp) return 0;
  const uint32_t idx = *tp;
  int32_t wage = 0;
  bool bad = idx >= 12u;
  if (!bad) {
    wage = *reinterpret_cast<const int32_t*>(GamePtr<uint8_t>(addr::kCharTypes) +
                                             static_cast<size_t>(idx) * 0xDE0u + 0xDD4u);
    bad = wage < 0 || wage > 1000000;
  }
  if (bad) {
    static std::mutex mu;
    static std::set<const void*> seen;
    std::lock_guard<std::mutex> lock(mu);
    if (seen.size() < 200u && seen.insert(rec).second) {
      std::fprintf(stderr,
                   "[ironcrown-feral][limits] character wage: faction %d record %p type %u wage %d -> 0\n",
                   fac ? static_cast<int>(*reinterpret_cast<const uint32_t*>(fac + 0x168u)) : -1,
                   static_cast<const void*>(rec), idx, wage);
    }
    return 0;
  }
  return wage;
}

// ============================================================================
// 0g. Region route cache (object at *0x1038e6f10, 0x4b20 bytes, ctor 0x1004e2a00)
// ============================================================================
// 3 route-type blocks of 200 region slots x 0x20 (stride 0x1900) and per-slot route vectors
// resized to exactly 200 (0x1004e2eac). Maps with > 200 regions (TESTWUP Stormcloak/4Crisis:
// 224) index slots 200+ into the next block and write routes past the 200-entry vector ->
// garbage "previous region" walk -> SIGSEGV 0x1004e3b03 on the first turn. Route vectors now hold
// 512 entries; a source region >= 200 gets "no cached route" (both callers 0x1004e3890/0x1004e38ea
// already handle nullptr) instead of overflowing the fixed slot block.
namespace {
void* g_orig_route_cache_get = nullptr;
}  // namespace

void* HookedRouteCacheGet(void* cache, int32_t type, uint32_t region, void* faction) {
  if (region >= 200u) return nullptr;
  return reinterpret_cast<void* (*)(void*, int32_t, uint32_t, void*)>(g_orig_route_cache_get)(
      cache, type, region, faction);
}

// ============================================================================
// 0h. Agent / unit card fallback (0x1004123b0 "ui/units/<fac>/<card>" &
//     0x1004124c0 "ui/unit_info/<fac>/<card>")
// ============================================================================
// When the faction folder has no file for the requested card name the game shows the generic
// card. TESTWUP ships e.g. ui/units/volkiharclan/priest.tga & ui/unit_info/.../priest_info.tga,
// while the engine asks for a religion/culture-prefixed name. If missing, strip prefix tokens
// separated by '_' (using strictly the mod's native files) before falling back to engine default.
namespace {
void* g_orig_agent_card_path = nullptr;
void* g_orig_agent_info_card_path = nullptr;

void RunAgentCardWithNativeFallback(void* orig_fn, uint8_t* obj, size_t name_off, uint32_t fid,
                                    void* out, const char* dir_prefix, bool is_info_card) {
  using Fn = void (*)(uint8_t*, uint32_t, void*);
  auto orig = reinterpret_cast<Fn>(orig_fn);
  const char* name = obj ? *reinterpret_cast<const char* const*>(obj + name_off) : nullptr;
  const char* fac = (name && fid < 64u)
                        ? GameFn<const char* (*)(uint32_t)>(addr::kFnGetFactionName)(fid)
                        : nullptr;
  if (!fac || !name[0]) {
    orig(obj, fid, out);
    return;
  }
  auto norm = GameFn<const char* (*)(const char*)>(addr::kFnVfsResolvePath);
  auto exists = GameFn<uint8_t (*)(const char*)>(addr::kFnVfsFileExists);
  char path[512];
  std::snprintf(path, sizeof(path), "%s/%s/%s", dir_prefix, fac, name);
  const char* np = norm(path);
  if (np && exists(np)) {
    orig(obj, fid, out);
    return;
  }
  for (const char* p = std::strchr(name, '_'); p && p[1]; p = std::strchr(p + 1, '_')) {
    const std::string alt(p + 1);
    if (is_info_card && (alt == "info.tga" || alt == "info")) continue;
    std::snprintf(path, sizeof(path), "%s/%s/%s", dir_prefix, fac, alt.c_str());
    const char* np2 = norm(path);
    if (np2 && exists(np2)) {
      alignas(8) uint8_t fake[0x28];
      std::memcpy(fake, obj, sizeof(fake));
      *reinterpret_cast<const char**>(fake + name_off) = alt.c_str();
      if (mfmtw::qol::GetConfig().diagnostic_log) {
        static std::mutex mu;
        static std::set<std::string> seen;
        std::lock_guard<std::mutex> lock(mu);
        if (seen.size() < 200u &&
            seen.insert(std::string(dir_prefix) + "/" + fac + "/" + name).second) {
          std::fprintf(stderr,
                       "[ironcrown-feral][limits] %s: %s/%s missing -> using %s/%s\n",
                       is_info_card ? "unit_info card" : "unit card", fac, name, fac,
                       alt.c_str());
        }
      }
      orig(fake, fid, out);
      return;
    }
  }
  if (mfmtw::qol::GetConfig().diagnostic_log) {
    static std::mutex mu2;
    static std::set<std::string> seen2;
    std::lock_guard<std::mutex> lock(mu2);
    if (seen2.size() < 200u &&
        seen2.insert(std::string(dir_prefix) + "/" + fac + "/" + name).second) {
      std::fprintf(stderr, "[ironcrown-feral][limits] %s: %s/%s missing (generic card)\n",
                   is_info_card ? "unit_info card" : "unit card", fac, name);
    }
  }
  orig(obj, fid, out);
}
}  // namespace

void HookedAgentCardPath(uint8_t* obj, uint32_t fid, void* out) {
  RunAgentCardWithNativeFallback(g_orig_agent_card_path, obj, 0x20u, fid, out, "ui/units", false);
}

void HookedAgentInfoCardPath(uint8_t* obj, uint32_t fid, void* out) {
  RunAgentCardWithNativeFallback(g_orig_agent_info_card_path, obj, 0x10u, fid, out, "ui/unit_info",
                                 true);
}

// ============================================================================
// 0e. Event picture resolver & native fallback (0x100bb6290) + Portrait resolver (0x10089dbe0)
// ============================================================================
namespace {
void* g_orig_event_pic_resolve = nullptr;
using ResolvePortraitPathFn = void* (*)(void* out_hs, const char* const* culture_name_ptr,
                                        uint32_t age_type, uint32_t category_id, uint32_t idx);
ResolvePortraitPathFn g_orig_resolve_portrait_path = nullptr;

const char* TryNativeEventPicRel(const char* rel) {
  if (!rel || !rel[0]) return nullptr;
  const char* resolved = GameFn<const char* (*)(const char*)>(addr::kFnVfsResolvePath)(rel);
  if (!resolved || !resolved[0]) return nullptr;
  return GameFn<uint8_t (*)(const char*)>(0x100242f80ULL)(resolved) != 0 ? resolved : nullptr;
}

const char* TryNativePortraitRel(const char* rel) {
  if (!rel || !rel[0]) return nullptr;
  const char* resolved = GameFn<const char* (*)(const char*)>(addr::kFnVfsResolvePath)(rel);
  if (!resolved || !resolved[0]) return nullptr;
  return GameFn<uint8_t (*)(const char*)>(addr::kFnVfsFileExists)(resolved) != 0 ? resolved
                                                                                : nullptr;
}
}  // namespace

void HookedEventPicResolve(void* str_obj, uint32_t fid) {
  const char* const* sp = static_cast<const char* const*>(str_obj);
  char before[160] = {0};
  if (sp && *sp) std::snprintf(before, sizeof(before), "%s", *sp);

  if (before[0] != '\0' && std::strchr(before, '/') == nullptr) {
    const uint32_t cid = GameFn<uint32_t (*)(uint32_t)>(addr::kFnGetFactionCulture)(fid);
    const char* cul = GameFn<const char* (*)(uint32_t)>(addr::kFnGetCultureName)(cid);
    const char* cul0 = GameFn<const char* (*)(uint32_t)>(addr::kFnGetCultureName)(0u);
    std::array<std::array<char, 512>, 8> candidates{};
    std::snprintf(candidates[0].data(), 512u, "ui/%s/eventpics/%s.tga", cul ? cul : "", before);
    std::snprintf(candidates[1].data(), 512u, "ui/generic/eventpics/%s.tga", before);
    std::snprintf(candidates[2].data(), 512u, "ui/%s/eventpics/%s.tga", cul0 ? cul0 : "", before);
    std::snprintf(candidates[3].data(), 512u, "ui/%s/eventpics/messenger.tga", cul ? cul : "");
    std::snprintf(candidates[4].data(), 512u, "ui/%s/eventpics/messenger.tga", cul0 ? cul0 : "");
    std::snprintf(candidates[5].data(), 512u, "ui/%s/eventpics/historic_event.tga",
                  cul ? cul : "");
    std::snprintf(candidates[6].data(), 512u, "ui/%s/eventpics/historic_event.tga",
                  cul0 ? cul0 : "");
    std::snprintf(candidates[7].data(), 512u, "ui/generic/eventpics/historic_event.tga");

    for (size_t i = 0; i < candidates.size(); ++i) {
      if (const char* hit = TryNativeEventPicRel(candidates[i].data())) {
        GameFn<void (*)()>(0x100bb64a0ULL)();
        GameFn<void (*)(void*, const char*)>(addr::kFnHashedStrAssignCstr)(str_obj, hit);
        if (i >= 3u && mfmtw::qol::GetConfig().diagnostic_log) {
          static std::mutex mu;
          static std::set<std::string> seen;
          std::lock_guard<std::mutex> lock(mu);
          if (seen.size() <= 400u &&
              seen.insert(std::string(before) + "#" + std::to_string(fid)).second) {
            std::fprintf(stderr,
                         "[ironcrown-feral][limits] event pic '%s' (f=%u c=%u) fallback -> %s\n",
                         before, fid, cid, hit);
          }
        }
        return;
      }
    }
  }

  reinterpret_cast<void (*)(void*, uint32_t)>(g_orig_event_pic_resolve)(str_obj, fid);
  if (!mfmtw::qol::GetConfig().diagnostic_log) return;
  if (fid < 31u || before[0] == '\0' || std::strchr(before, '/') != nullptr) return;
  static std::mutex mu;
  static std::set<std::string> seen;
  std::lock_guard<std::mutex> lock(mu);
  if (seen.size() > 400u || !seen.insert(std::string(before) + "#" + std::to_string(fid)).second) {
    return;
  }
  const uint32_t cid = GameFn<uint32_t (*)(uint32_t)>(addr::kFnGetFactionCulture)(fid);
  const char* path = (sp && *sp) ? *sp : "(null)";
  std::fprintf(stderr, "[ironcrown-feral][limits] event pic '%s' faction %u culture %u -> %s\n",
               before, fid, cid, path);
}

void* HookedResolvePortraitPath(void* out_hs, const char* const* culture_name_ptr,
                                uint32_t age_type, uint32_t category_id, uint32_t idx) {
  if (!out_hs) return out_hs;
  *reinterpret_cast<uint64_t*>(out_hs) = 0ULL;
  *reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(out_hs) + 8u) = 0u;

  const char* cul = (culture_name_ptr && *culture_name_ptr && (*culture_name_ptr)[0])
                        ? *culture_name_ptr
                        : nullptr;
  const char* cul0 = GameFn<const char* (*)(uint32_t)>(addr::kFnGetCultureName)(0u);
  if (!cul) cul = cul0 ? cul0 : "";
  if (!cul0) cul0 = cul;
  const char* cat = GameFn<const char* (*)(uint32_t)>(0x100843610ULL)(category_id);
  if (!cat) cat = "generals";

  char rel[512];
  const char* hit = nullptr;
  auto try_fmt = [&](const char* fmt, const char* c, const char* g, uint32_t n) -> bool {
    if (!c || !c[0]) return false;
    if (g) {
      std::snprintf(rel, sizeof(rel), fmt, c, g, n);
    } else {
      std::snprintf(rel, sizeof(rel), fmt, c, n);
    }
    hit = TryNativePortraitRel(rel);
    return hit != nullptr;
  };

  if (age_type == 0u) {
    try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul, cat, idx);
  } else if (age_type == 1u) {
    try_fmt("ui/%s/portraits/portraits/old/%s/%03d.tga", cul, cat, idx);
  } else if (age_type == 2u) {
    if (category_id == 3u) {
      try_fmt("ui/%s/portraits/portraits/dead/%s/%03d.tga", cul, cat, idx) ||
          try_fmt("ui/%s/portraits/portraits/dead/%s/%03d.tga", cul0, cat, idx);
    } else {
      try_fmt("ui/%s/portraits/portraits/dead/%03d.tga", cul, nullptr, idx);
    }
  }

  if (!hit) {
    try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul, cat, idx) ||
        try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul, cat, 0u) ||
        try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul0, cat, idx) ||
        try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul0, cat, 0u) ||
        try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul, "generals", 0u) ||
        try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul, "civilians", 0u) ||
        try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul0, "generals", 0u) ||
        try_fmt("ui/%s/portraits/portraits/young/%s/%03d.tga", cul0, "civilians", 0u);
  }

  if (hit) {
    GameFn<void (*)(void*, const char*)>(addr::kFnHashedStrAssignCstr)(out_hs, hit);
    return out_hs;
  }
  return g_orig_resolve_portrait_path(out_hs, culture_name_ptr, age_type, category_id, idx);
}

// ============================================================================
// 0d. Treasury sanity guard (TESTWUP: player treasury swinging by ~1e9 per turn)
// ============================================================================
// Every treasury change goes through 4 functions on FACTION+0xC60 (money at +0x08):
//   0x1007d4470 turn-start kings purse, 0x1007d4550 add income(amount, cat),
//   0x1007d45d0 spend(amount, cat), 0x1007d4640 refund expense(amount, cat).
// Vanilla never moves more than a few hundred thousand in one transaction, so any single
// change of more than kTreasuryCap is garbage from an unrelocated >31-faction read. It is
// dropped (logged with the calling game VA so the real source can be fixed). The extender's
// own console add_money/set_money bypasses this (g_treasury_guard_bypass).
namespace {
constexpr int64_t kTreasuryCap = 10000000;
void* g_orig_treasury_turn_start = nullptr;
void* g_orig_treasury_add = nullptr;

int32_t SatAdd32(int32_t a, int64_t b) {
  const int64_t r = static_cast<int64_t>(a) + b;
  return static_cast<int32_t>(std::clamp<int64_t>(r, INT32_MIN, INT32_MAX));
}

uint32_t TreasuryFid(const uint8_t* treasury) {
  const uint8_t* fac = *reinterpret_cast<const uint8_t* const*>(treasury);
  return fac ? *reinterpret_cast<const uint32_t*>(fac + 0x168) : 0xffffffffu;
}

void LogTreasuryBlocked(const char* what, const uint8_t* treasury, int64_t amount, uint32_t cat,
                        void* ret) {
  static std::atomic<int> lines{0};
  if (lines.fetch_add(1) >= 200) return;
  const uintptr_t slide = GameAddr(0x100000000ULL) - 0x100000000ULL;
  std::fprintf(stderr,
               "[ironcrown-feral][limits] treasury guard: blocked %s of %lld (cat %u) for faction %u, "
               "money=%d, caller VA 0x%llx\n",
               what, static_cast<long long>(amount), cat, TreasuryFid(treasury),
               *reinterpret_cast<const int32_t*>(treasury + 0x8),
               static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(ret) - slide));
}

bool TreasuryBlocks(int64_t amount) {
  return g_treasury_guard_bypass == 0 && (amount > kTreasuryCap || amount < -kTreasuryCap);
}

using LookupSiegeEngineFn = void* (*)(void* db, uint32_t engine_type, uint32_t culture_id,
                                      uint32_t level);
LookupSiegeEngineFn g_orig_lookup_siege_engine = nullptr;

void* HookedLookupSiegeEngine(void* db, uint32_t engine_type, uint32_t culture_id,
                              uint32_t level) {
  void* res = g_orig_lookup_siege_engine(db, engine_type, culture_id, level);
  if (!res && db != nullptr) {
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) < 20) {
      std::fprintf(stderr,
                   "[ironcrown-feral][limits] siege engine fallback: type=%u culture=%u level=%u "
                   "has no exact entry\n",
                   engine_type, culture_id, level);
    }
    res = g_orig_lookup_siege_engine(db, engine_type, 0u, level);
  }
  if (!res && db != nullptr) {
    const auto* base = static_cast<const uint8_t*>(db);
    int32_t count = *reinterpret_cast<const int32_t*>(base + 0x43408u);
    constexpr int32_t kMaxEntries = static_cast<int32_t>(0x43400u / 0x868u);
    if (count > kMaxEntries) count = kMaxEntries;
    for (int pass = 0; pass < 2 && !res; ++pass) {
      for (int32_t i = 0; i < count; ++i) {
        const uint8_t* entry = base + 8u + static_cast<size_t>(i) * 0x868u;
        if (*reinterpret_cast<const uint32_t*>(entry + 0xf0u) != engine_type) continue;
        const uint32_t elvl = *reinterpret_cast<const uint32_t*>(entry + 0xf4u);
        if (pass == 0 && elvl != 0u && elvl != level) continue;
        res = const_cast<uint8_t*>(entry);
        break;
      }
    }
  }
  return res;
}

using CreateSiegeEngineFn = void* (*)(void* mgr, void* desc, void* army);
CreateSiegeEngineFn g_orig_create_siege_engine = nullptr;

void* HookedCreateSiegeEngine(void* mgr, void* desc, void* army) {
  if (!desc) return nullptr;
  return g_orig_create_siege_engine(mgr, desc, army);
}
}  // namespace

void HookedTreasuryTurnStart(uint8_t* treasury) {
  const int32_t before = *reinterpret_cast<int32_t*>(treasury + 0x8);
  // The turn-start applies TREASURY+0x10 (projected net from 0x1007d3d60), built from the current
  // 0x60-byte slot (12 income + 12 expense ints at +0x14 + slot*0x60). Snapshot it before the
  // original zeroes it, so a garbage category can be removed instead of the whole turn's income.
  int32_t comps[24]{};
  const uint32_t slot = *reinterpret_cast<const uint32_t*>(treasury + 0x3d8);
  if (slot < 11u) {
    std::memcpy(comps, treasury + 0x14u + static_cast<size_t>(slot) * 0x60u, sizeof(comps));
  }
  const int32_t projected = *reinterpret_cast<const int32_t*>(treasury + 0x10);
  reinterpret_cast<void (*)(uint8_t*)>(g_orig_treasury_turn_start)(treasury);
  const int64_t delta = static_cast<int64_t>(*reinterpret_cast<int32_t*>(treasury + 0x8)) - before;
  if (!TreasuryBlocks(delta)) return;
  int64_t garbage = 0;
  char which[256] = {0};
  size_t wp = 0;
  for (int i = 0; i < 24; ++i) {
    if (comps[i] > kTreasuryCap || comps[i] < -kTreasuryCap) {
      garbage += (i < 12) ? static_cast<int64_t>(comps[i]) : -static_cast<int64_t>(comps[i]);
      wp += static_cast<size_t>(std::snprintf(which + wp, sizeof(which) - wp, " [%d]=%d", i,
                                              comps[i]));
      if (wp >= sizeof(which)) wp = sizeof(which) - 1;
    }
  }
  const int64_t sane = delta - garbage;
  static std::atomic<int> lines{0};
  if (lines.fetch_add(1) < 200) {
    std::fprintf(stderr,
                 "[ironcrown-feral][limits] treasury turn-start: faction %u delta %lld projected %d "
                 "garbage categories:%s -> applying %lld\n",
                 TreasuryFid(treasury), static_cast<long long>(delta), projected,
                 which[0] ? which : " none found",
                 static_cast<long long>(TreasuryBlocks(sane) ? 0 : sane));
  }
  if (mfmtw::qol::GetConfig().extended_factions) {
    uint8_t* camp = *GamePtr<uint8_t*>(0x103a1fd20ULL);
    const uint32_t fid = TreasuryFid(treasury);
    if (camp != nullptr && fid < 64u) {
      uint8_t* matrix2 = camp + 0x21000u + 0x4000u;
      static std::atomic<int> dipl_lines{0};
      auto check_cell = [&](uint32_t r, uint32_t c) {
        uint8_t* cell = matrix2 + static_cast<size_t>(r) * 0x2100u + static_cast<size_t>(c) * 0x84u;
        const int32_t v10 = *reinterpret_cast<const int32_t*>(cell + 0x10u);
        const uint32_t v50 = *reinterpret_cast<const uint32_t*>(cell + 0x50u);
        if (v50 > 7u || v10 > 100000000 || v10 < -100000000) {
          if (dipl_lines.fetch_add(1) < 20) {
            std::fprintf(stderr,
                         "[ironcrown-feral][limits] dipl-cell corrupt [%u][%u] @ %p: "
                         "+0x10=%d (0x%x) +0x50=0x%x\n",
                         r, c, static_cast<void*>(cell), v10, static_cast<uint32_t>(v10), v50);
          }
          if (v50 > 7u) {
            *reinterpret_cast<uint32_t*>(cell + 0x50u) = 7u;
          }
        }
      };
      for (uint32_t i = 0u; i < 64u; ++i) {
        check_cell(fid, i);
        if (i != fid) check_cell(i, fid);
      }
    }
  }
  *reinterpret_cast<int32_t*>(treasury + 0x8) =
      TreasuryBlocks(sane) ? before : SatAdd32(before, sane);
}

void HookedTreasuryAdd(uint8_t* treasury, int32_t amount, uint32_t cat) {
  if (TreasuryBlocks(amount)) {
    LogTreasuryBlocked("income", treasury, amount, cat, __builtin_return_address(0));
    return;
  }
  reinterpret_cast<void (*)(uint8_t*, int32_t, uint32_t)>(g_orig_treasury_add)(treasury, amount,
                                                                                cat);
}

// Full re-implementations (their prologues start with a short branch, so no trampoline).
void HookedTreasurySpend(uint8_t* treasury, int32_t amount, uint32_t cat) {
  if (TreasuryBlocks(amount)) {
    LogTreasuryBlocked("expense", treasury, amount, cat, __builtin_return_address(0));
    return;
  }
  auto* money = reinterpret_cast<int32_t*>(treasury + 0x8);
  *money = SatAdd32(*money, -static_cast<int64_t>(amount));
  const uint32_t slot = *reinterpret_cast<const uint32_t*>(treasury + 0x3d8);
  *reinterpret_cast<int32_t*>(treasury + slot * 0x60u + 0x44u + cat * 4u) += amount;
  GameFn<void (*)(uint8_t*)>(0x1007d41a0ULL)(treasury);
}

void HookedTreasuryRefund(uint8_t* treasury, int32_t amount, uint32_t cat) {
  if (TreasuryBlocks(amount)) {
    LogTreasuryBlocked("expense refund", treasury, amount, cat, __builtin_return_address(0));
    return;
  }
  auto* money = reinterpret_cast<int32_t*>(treasury + 0x8);
  *money = SatAdd32(*money, amount);
  const uint32_t slot = *reinterpret_cast<const uint32_t*>(treasury + 0x3d8);
  *reinterpret_cast<int32_t*>(treasury + slot * 0x60u + 0x44u + cat * 4u) -= amount;
  GameFn<void (*)(uint8_t*)>(0x1007d41a0ULL)(treasury);
}

// ============================================================================
// 1. Faction, Culture & AllFactionsMask Hooks (with 64-bit caller routing)
// ============================================================================

uint32_t HookedLookupFactionIdx(const char* name) {
  const uint64_t ret_va =
      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide());

  const auto* facs = *GamePtr<const char* const>(addr::kFactionDb);
  const uint32_t n = FactionCount();
  auto eq_ci = GameFn<uint8_t (*)(const char*, const char*)>(addr::kFnStrEqCaseInsensitive);

  uint32_t matched = 0xFFFFFFFFu;
  if (name && facs) {
    for (uint32_t i = 0; i < n; ++i) {
      const char* fname = *reinterpret_cast<const char* const*>(facs + static_cast<size_t>(i) * 0x170u + 0x08u);
      if (fname && eq_ci(fname, name)) {
        matched = i;
        break;
      }
    }
  }

  // Note: __builtin_return_address(0) points to the instruction AFTER `callq`.
  const bool in_edu_own = (ret_va == 0x1007e46e4ULL);
  const bool in_edu_era = (ret_va == 0x1007e494dULL);
  const bool in_edb_req = (ret_va == 0x100a47ff1ULL);
  const bool ext_fac_active = IsExtendedFactionsActive();
  const bool is_patched_caller =
      (ret_va == 0x10089effcULL || ret_va == 0x100a4d0e4ULL || ret_va == 0x100a4d609ULL ||
       ret_va == 0x100a68230ULL || ret_va == 0x100a68257ULL || ret_va == 0x100a79f98ULL ||
       ret_va == 0x100a7b1a9ULL || ret_va == 0x100890761ULL || ret_va == 0x100285fc3ULL ||
       ret_va == 0x1005ea293ULL || ret_va == 0x100be4f78ULL ||
       (ext_fac_active && (ret_va == 0x1005c9487ULL || ret_va == 0x1005c94d8ULL)));

  if (matched < 64u) {
    // Skip synthetic sentinel slot 31 if queried by name.
    if (ext_fac_active && matched == 31u) {
      return is_patched_caller ? 64u : 0x1Fu;
    }
    if (ret_va == 0x100be4f78ULL) {
      g_strat_mask_accum64 |= (1ULL << matched);
    }
    if (ret_va == 0x100bf2ef5ULL) {
      g_battle_alliance_mask_accum64 = (1ULL << matched);
    } else if (ret_va == 0x100bf2f2cULL) {
      g_battle_alliance_mask_accum64 |= (1ULL << matched);
    }
    if (in_edu_own) {
      g_edu_last_token_was_faction = true;
      g_edu_pending_own |= (1ULL << matched);
      return matched >= 31u ? 0u : matched;
    }
    if (in_edu_era) {
      g_edu_last_token_was_faction = true;
      const uint32_t e = CurrentEduEraIdx(g_edu_active_entry);
      g_edu_pending_era[e] |= (1ULL << matched);
      return matched >= 31u ? 0u : matched;
    }
    if (in_edb_req) {
      g_edb_req_mask64 |= (1ULL << matched);
      return matched >= 31u ? 0u : matched;
    }
    // Custom/Historical Battle, strat/battle editor & descr_offmap_models callers:
    // Fixed 31-slot tables inside 0x1038ce760 or unchecked direct indexing -> clamp >= 31.
    if (matched >= 31u) {
      if (ret_va == 0x100306bd1ULL || ret_va == 0x100197dadULL || ret_va == 0x1008d7d6cULL ||
          ret_va == 0x100306abfULL || ret_va == 0x10030de36ULL || ret_va == 0x1008d7d14ULL ||
          ret_va == 0x1008d7ea3ULL || ret_va == 0x1008d7f00ULL || ret_va == 0x1008d7f74ULL ||
          ret_va == 0x1008d8f36ULL) {
        return 0x1Fu;
      }
      if (ret_va == 0x10030641bULL || ret_va == 0x100306975ULL || ret_va == 0x1008d7c77ULL) {
        return 0u;
      }
    }
    const bool offmap_handled = (ret_va == 0x100764bd6ULL);
    // Verified non-fixed-array / relocated callers (suppress false unpatched logs).
    const bool verified_safe =
        (ret_va == 0x100bebb0cULL || ret_va == 0x100bebb8bULL || ret_va == 0x100bebcdbULL ||
         ret_va == 0x100bebe18ULL || ret_va == 0x100bebf3aULL || ret_va == 0x100bec06cULL ||
         ret_va == 0x100bec0d8ULL || ret_va == 0x100bec1d7ULL || ret_va == 0x1005c9bb7ULL ||
         ret_va == 0x1005c9d7dULL || ret_va == 0x1005ca0c7ULL || ret_va == 0x1005ca0fcULL ||
         ret_va == 0x1005cab87ULL || ret_va == 0x1005cac33ULL || ret_va == 0x100be68d0ULL ||
         ret_va == 0x100be6a4dULL || ret_va == 0x100bf0428ULL || ret_va == 0x100bf31aaULL ||
         ret_va == 0x10013ab03ULL || ret_va == 0x100195a69ULL || ret_va == 0x1003c2984ULL ||
         ret_va == 0x1003f19adULL || ret_va == 0x1004c2ff8ULL || ret_va == 0x1004c918fULL ||
         ret_va == 0x1004cefd1ULL || ret_va == 0x1004d17efULL || ret_va == 0x10008346fULL ||
         ret_va == 0x1008595bfULL || ret_va == 0x100ab3aefULL || ret_va == 0x10083dabcULL);
    // The campaign body still compares unknown names with sentinel 31.
    const bool campaign_body = ext_fac_active && ret_va == 0x100bf0b04ULL;
    const bool battle_alliance_loop = (ret_va == 0x100bf2ef5ULL || ret_va == 0x100bf2f2cULL);
    const bool handled_model_tex = (ret_va == 0x10084d43dULL);
    if (matched >= 31u && !is_patched_caller && !campaign_body && !battle_alliance_loop &&
        !handled_model_tex && !offmap_handled && !verified_safe) {
      LogHighCallerOnce(g_logged_high_fid_callers, "LookupFactionIdx", ret_va, matched);
    }
    return matched;
  }

  if (in_edu_own || in_edu_era) {
    g_edu_last_token_was_faction = false;
  }

  if (ret_va == 0x100764bd6ULL) {
    // OFFMAP_MODELS_DB navy parser indexes 0..63 without sentinel check; return safe unused slot 31.
    return 31u;
  }
  return is_patched_caller ? 64u : 0x1Fu;
}

uint32_t HookedLookupFactionByHashedStr(const void* hashed_str) {
  const char* name = hashed_str ? *reinterpret_cast<const char* const*>(hashed_str) : nullptr;
  if (!name || name[0] == '\0') return 0x1Fu;
  const auto* facs = *GamePtr<const char* const>(addr::kFactionDb);
  const uint32_t n = FactionCount();
  if (!facs || n == 0u) return 0x1Fu;
  const bool ext_fac = IsExtendedFactionsActive();
  const uint32_t hash =
      *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(hashed_str) + 8u);
  for (uint32_t i = 0u; i < n; ++i) {
    if (ext_fac && i == 31u) continue;
    const uint8_t* rec = reinterpret_cast<const uint8_t*>(facs) + static_cast<size_t>(i) * 0x170u;
    const char* fname = *reinterpret_cast<const char* const*>(rec + 0x08u);
    if (!fname || fname[0] == '\0') continue;
    if (*reinterpret_cast<const uint32_t*>(rec + 0x10u) == hash && std::strcmp(fname, name) == 0) {
      return i;
    }
  }
  return 0x1Fu;
}

uint32_t HookedLookupCultureIdx(const char* name) {
  const uint64_t ret_va =
      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide());

  const auto* culs = *GamePtr<const char* const>(addr::kCultureDb);
  const uint32_t n = CultureCount();
  auto eq_ci = GameFn<uint8_t (*)(const char*, const char*)>(addr::kFnStrEqCaseInsensitive);

  uint32_t matched = 0xFFFFFFFFu;
  if (name && culs) {
    for (uint32_t i = 0; i < n; ++i) {
      const char* cname = *reinterpret_cast<const char* const*>(culs + static_cast<size_t>(i) * 0x3600u + 0x08u);
      if (cname && eq_ci(cname, name)) {
        matched = i;
        break;
      }
    }
  }

  const bool in_edu_own = (ret_va == 0x1007e46f0ULL);
  const bool in_edu_era = (ret_va == 0x1007e4959ULL);
  const bool in_edb_req = (ret_va == 0x100a48006ULL);
  // 4 descr_sounds_*.txt parsers index a stack bool[7]; map cultures 7+ to culture 0's sound bank
  // so neither stack overflow nor INVALID_CULTURE (7) aborts occur.
  const bool is_sound_bool7_caller =
      (ret_va == 0x1003eb29fULL || ret_va == 0x1003ebeefULL || ret_va == 0x1003ef07fULL ||
       ret_va == 0x1003f71cfULL);
  const bool is_patched_caller =
      (ret_va == 0x100890863ULL || ret_va == 0x100285fd7ULL || ret_va == 0x1000835afULL ||
       ret_va == 0x10010d2ddULL || ret_va == 0x100192bd2ULL || ret_va == 0x10027945dULL ||
       ret_va == 0x1003602c3ULL || ret_va == 0x1006e5a6dULL || ret_va == 0x10071976dULL ||
       ret_va == 0x10085947fULL || ret_va == 0x10085983fULL || ret_va == 0x1008d826fULL ||
       ret_va == 0x1009c5f3dULL || ret_va == 0x100ab3f4fULL || ret_va == 0x100ab408fULL ||
       ret_va == 0x100ab4d23ULL || ret_va == 0x100be67efULL);

  if (matched < 32u) {
    if (in_edu_own) {
      const bool was_fac = g_edu_last_token_was_faction;
      g_edu_last_token_was_faction = false;
      if (!was_fac) g_edu_pending_own |= CultureFactionMask64(matched);
      return matched >= 7u ? 0u : matched;
    }
    if (in_edu_era) {
      const bool was_fac = g_edu_last_token_was_faction;
      g_edu_last_token_was_faction = false;
      if (!was_fac) {
        const uint32_t e = CurrentEduEraIdx(g_edu_active_entry);
        g_edu_pending_era[e] |= CultureFactionMask64(matched);
      }
      return matched >= 7u ? 0u : matched;
    }
    if (in_edb_req) {
      g_edb_req_mask64 |= CultureFactionMask64(matched);
      return matched >= 7u ? 0u : matched;
    }
    if (is_sound_bool7_caller) {
      return matched >= 7u ? 0u : matched;
    }
    const bool offmap_cul = (ret_va == 0x100764fcaULL || ret_va == 0x10076544aULL);
    const bool verified_cul = (ret_va == 0x1003dd9b4ULL);
    if (matched >= 7u && !is_patched_caller && !offmap_cul && !verified_cul) {
      LogHighCallerOnce(g_logged_high_cid_callers, "LookupCultureIdx", ret_va, matched);
    }
    return matched;
  }

  if (in_edu_own || in_edu_era) {
    g_edu_last_token_was_faction = false;
  }
  if (ret_va == 0x100764fcaULL || ret_va == 0x10076544aULL) {
    // OFFMAP_MODELS_DB settlement/port parsers index 0..31 directly; return safe slot 31 on miss.
    return 31u;
  }
  return is_patched_caller ? 32u : 7u;
}

void HookedSetAllFactionsMask(uint32_t* mask_out) {
  const uint64_t full64 = AllFactionsMask64();
  if (mask_out) {
    *mask_out = static_cast<uint32_t>(full64 & 0xFFFFFFFFULL);
    SetFactionMask64(mask_out, full64);
  }
  const uint64_t ret_va =
      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide());

  if (ret_va == 0x1007e471eULL) {
    g_edu_pending_own |= full64;
  } else if (ret_va == 0x1007e499dULL) {
    const uint32_t e = CurrentEduEraIdx(g_edu_active_entry);
    g_edu_pending_era[e] |= full64;
  } else if (ret_va == 0x100a47f21ULL || ret_va == 0x100a47f89ULL) {
    g_edb_req_mask64 |= full64;
  } else if (ret_va == 0x100be5054ULL || ret_va == 0x100be50b0ULL ||
             (ret_va >= 0x100be4f30ULL && ret_va <= 0x100be5200ULL)) {
    g_strat_mask_accum64 |= full64;
  }
}

// ============================================================================
// 2. EDU_DB Relocation (500 -> 2048) & 64-bit Ownership / Era
// ============================================================================

void HookedEduDbDtor(void* self) {
  (void)self;
  // Intentional no-op at process exit to avoid tearing down relocated / BSS tables out of order.
}

void LogHighFactionDecision(const char* what, uint32_t fid, const void* obj, uint64_t mask,
                            bool from_map, uint8_t result);

uint8_t HookedEduIsOwnedByFaction(void* edu, uint32_t fid, uint32_t era) {
  if (!edu || era > 3u || fid >= 64u) return 0u;
  if (const auto it = g_edu_masks.find(edu); it != g_edu_masks.end()) {
    const uint64_t mask = (era == 3u) ? it->second.own : it->second.era[era];
    const uint8_t r = ((mask >> fid) & 1ULL) != 0ULL ? 1u : 0u;
    LogHighFactionDecision(era == 3u ? "edu-own" : "edu-era", fid, edu, mask, true, r);
    return r;
  }
  if (fid >= 32u) {
    LogHighFactionDecision("edu-own-MISSING", fid, edu, 0ULL, false, 0u);
    return 0u;
  }
  const uint32_t* word_ptr = nullptr;
  if (era == 3u) {
    word_ptr = reinterpret_cast<const uint32_t*>(static_cast<const char*>(edu) + 0x4A8u);
  } else {
    const auto* eras = *reinterpret_cast<const uint32_t* const*>(static_cast<const char*>(edu) + 0x4B0u);
    word_ptr = eras ? &eras[era] : nullptr;
  }
  return (word_ptr && ((*word_ptr >> fid) & 1u) != 0u) ? 1u : 0u;
}

int32_t HookedEduGetUnitEra(void* edu, uint32_t fid) {
  if (edu && fid < 64u) {
    if (const auto it = g_edu_masks.find(edu); it != g_edu_masks.end()) {
      int32_t era = -1;
      for (size_t e = 0; e < 3u && era < 0; ++e) {
        if (((it->second.era[e] >> fid) & 1ULL) != 0ULL) era = static_cast<int32_t>(e);
      }
      if (era < 0 && ((it->second.own >> fid) & 1ULL) != 0ULL) era = 3;
      LogHighFactionDecision(era >= 0 ? "edu-getera" : "edu-getera-none", fid, edu,
                             it->second.own, true, era >= 0 ? 1u : 0u);
      return era;
    }
    LogHighFactionDecision("edu-getera-MISSING", fid, edu, 0ULL, false, 0u);
  }
  if (fid >= 32u) return -1;
  return g_orig_edu_get_unit_era(edu, fid);
}

bool RelocateEduDb(HookStats* stats) {
  const uintptr_t text_start = TextStart();
  const uintptr_t text_end = TextEnd();
  if (text_start == 0 || text_end <= text_start) return false;

  static constexpr uint32_t kEduTrailingOffsets[14] = {
      0xA0288u, 0xA0290u, 0xA0298u, 0xA02A8u, 0xA02B0u, 0xA02B8u, 0xA02BCu,
      0xA125Cu, 0xA1260u, 0xA1268u, 0xA1278u, 0xA1280u, 0xA1288u, 0xA12A8u,
  };

  const auto* base = reinterpret_cast<const uint8_t*>(text_start);
  const size_t text_len = static_cast<size_t>(text_end - text_start);
  const uintptr_t false_pos = GameAddr(addr::kEduFalsePosVa);

  struct OffsetHit {
    uintptr_t addr;
    uint32_t old_val;
  };
  std::vector<OffsetHit> hits;
  hits.reserve(140);

  for (size_t pos = 2; pos + 4 <= text_len; ++pos) {
    uint32_t val = 0;
    std::memcpy(&val, base + pos, sizeof(val));
    bool matched_off = false;
    for (uint32_t off : kEduTrailingOffsets) {
      if (val == off) {
        matched_off = true;
        break;
      }
    }
    if (!matched_off) continue;

    const uintptr_t va = text_start + pos;
    if (va == false_pos) continue;

    const uint8_t b1 = base[pos - 1];
    const uint8_t b2 = base[pos - 2];
    const bool is_addq_rdi = (b2 == 0x81 && b1 == 0xC7);
    const bool is_rel_branch = (b1 == 0xE8 || b1 == 0xE9) || (b2 == 0x0F && b1 >= 0x80 && b1 <= 0x8F);
    const bool is_modrm_disp32 =
        (b1 >= 0x80 && b1 <= 0xBF) || (b2 >= 0x80 && b2 <= 0xBF && (b2 & 0x07u) == 0x04u);

    if (is_addq_rdi || (!is_rel_branch && is_modrm_disp32)) {
      hits.push_back({va, val});
    }
  }

  if (hits.size() != 137u) {
    std::fprintf(stderr,
                 "[ironcrown-feral] limit-hook RelocateEduDb aborted: expected 137 offset hits, got %zu\n",
                 hits.size());
    if (stats) ++stats->failed;
    return false;
  }

  auto* old_edu = GamePtr<uint8_t>(addr::kEduDb);
  auto* new_edu = static_cast<uint8_t*>(std::calloc(1u, kNewEduSize));
  if (!new_edu) {
    if (stats) ++stats->failed;
    return false;
  }

  // Copy vtable pointer & construct all 2048 UNIT_DESCRIPTION slots.
  std::memcpy(new_edu, old_edu, sizeof(uint64_t));
  auto entry_ctor = GameFn<void (*)(void*)>(addr::kFnEduEntryCtor);
  for (uint32_t i = 0; i < kNewEduCap; ++i) {
    entry_ctor(new_edu + 0x08u + static_cast<size_t>(i) * kEduEntryStride);
  }

  // Copy static-initialized trailing block (count, name_map, mutex, enum_map, checksum).
  std::memcpy(new_edu + kEduTrailingOffsetOld + kEduTrailingShift,
              old_edu + kEduTrailingOffsetOld, kEduTrailingBytes);

  // Give name_map (+0x290290) and dict_map (+0x291260) fresh 4096-bucket arrays.
  constexpr uint32_t kNewBucketsCap = 4096u;
  auto op_new_arr = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNewArray);
  void* fresh_buckets = op_new_arr(kNewBucketsCap * 16u);
  if (fresh_buckets) {
    std::memset(fresh_buckets, 0, kNewBucketsCap * 16u);
    *reinterpret_cast<uint32_t*>(new_edu + 0xA0290u + kEduTrailingShift) = kNewBucketsCap;
    *reinterpret_cast<void**>(new_edu + 0xA0298u + kEduTrailingShift) = fresh_buckets;
  }
  void* fresh_dict_buckets = op_new_arr(kNewBucketsCap * 32u);
  if (fresh_dict_buckets) {
    std::memset(fresh_dict_buckets, 0, kNewBucketsCap * 32u);
    *reinterpret_cast<uint32_t*>(new_edu + 0xA1260u + kEduTrailingShift) = kNewBucketsCap;
    *reinterpret_cast<void**>(new_edu + 0xA1268u + kEduTrailingShift) = fresh_dict_buckets;
  }

  for (const auto& h : hits) {
    const uint32_t shifted = h.old_val + static_cast<uint32_t>(kEduTrailingShift);
    if (!WriteMemory(h.addr, &shifted, sizeof(shifted), true)) {
      std::fprintf(stderr, "[ironcrown-feral] limit-hook RelocateEduDb write failed at 0x%lx\n",
                   static_cast<unsigned long>(h.addr));
      if (stats) ++stats->failed;
      return false;
    }
  }

  void** edu_got = GamePtr<void*>(addr::kEduDbGot);
  if (!WriteMemory(reinterpret_cast<uintptr_t>(edu_got), &new_edu, sizeof(new_edu), false)) {
    if (stats) ++stats->failed;
    return false;
  }

  g_new_edu_db = new_edu;
  g_edu_relocated = true;
  if (stats) ++stats->installed;

  static constexpr uint8_t kCapOld[5] = {0x3d, 0xf3, 0x01, 0x00, 0x00};
  static constexpr uint8_t kCapNew[5] = {0x3d, 0xff, 0x07, 0x00, 0x00};
  if (PatchBytes(addr::kPatchEduCap1, kCapOld, kCapNew, 5, "EduCap1")) {
    if (stats) ++stats->installed;
  } else {
    if (stats) ++stats->failed;
  }
  if (PatchBytes(addr::kPatchEduCap2, kCapOld, kCapNew, 5, "EduCap2")) {
    if (stats) ++stats->installed;
  } else {
    if (stats) ++stats->failed;
  }

  static constexpr uint8_t kPreEduDtor[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x89,
      0xfb, 0x48, 0x8d, 0x05, 0x97, 0x47, 0x6a, 0x01};
  if (InstallDetour(addr::kFnEduDbDtor, 17, kPreEduDtor, sizeof(kPreEduDtor),
                    reinterpret_cast<void*>(&HookedEduDbDtor), nullptr, "UNIT_DB::~UNIT_DB")) {
    if (stats) ++stats->installed;
  } else {
    if (stats) ++stats->failed;
  }

  return true;
}

// ============================================================================
// 3. EVENT_IMAGE_DB Safe Bounds Wrapper + 32-Culture / 64-Faction Side Table
// ============================================================================

extern "C" {
__attribute__((visibility("hidden"), used)) void MfmtwEventDescSetCulPic(
    uint8_t* desc, uint64_t cid, void* ptr) {
  if (!desc) return;
  if (cid < 32u) {
    std::lock_guard<std::mutex> lock(g_event_desc_mu);
    g_event_desc_extra[desc].cul_pics[cid] = ptr;
  }
  if (cid < 7u) {
    *reinterpret_cast<void**>(desc + 0x120u + static_cast<size_t>(cid) * 8u) = ptr;
  }
}

__attribute__((visibility("hidden"), used)) void MfmtwEventDescSetFacPic(
    uint8_t* desc, uint64_t fid, void* ptr) {
  if (!desc) return;
  if (fid < 64u) {
    std::lock_guard<std::mutex> lock(g_event_desc_mu);
    g_event_desc_extra[desc].fac_pics[fid] = ptr;
  }
  if (fid < 31u) {
    *reinterpret_cast<void**>(desc + 0x120u + static_cast<size_t>(7u + fid) * 8u) = ptr;
  }
}

__attribute__((visibility("hidden"), used)) void MfmtwEventDescSetFacTitle(
    uint8_t* desc, uint64_t fid, void* ptr) {
  if (!desc) return;
  if (fid < 64u) {
    std::lock_guard<std::mutex> lock(g_event_desc_mu);
    g_event_desc_extra[desc].titles[fid] = ptr;
  }
  if (fid < 31u) {
    *reinterpret_cast<void**>(desc + 0x28u + static_cast<size_t>(fid) * 8u) = ptr;
  }
}

__attribute__((naked)) void StubEventDescSetCulPic() {
  __asm__ volatile(
      "pushq %rax\n"
      "pushq %rbx\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movq -0x140(%rbp), %rdi\n"
      "movq %rbx, %rsi\n"
      "movq %r14, %rdx\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwEventDescSetCulPic\n"
      "movq %rbx, %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rbx\n"
      "popq %rax\n"
      "retq\n");
}

__attribute__((naked)) void StubEventDescSetFacPic() {
  __asm__ volatile(
      "pushq %rax\n"
      "pushq %rbx\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movq -0x140(%rbp), %rdi\n"
      "movq %r14, %rsi\n"
      "movq %rbx, %rdx\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwEventDescSetFacPic\n"
      "movq %rbx, %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rbx\n"
      "popq %rax\n"
      "retq\n");
}

__attribute__((naked)) void StubEventDescSetFacTitle() {
  __asm__ volatile(
      "pushq %rax\n"
      "pushq %rbx\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movq -0x140(%rbp), %rdi\n"
      "movq %r14, %rsi\n"
      "movq %rbx, %rdx\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwEventDescSetFacTitle\n"
      "movq %rbx, %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rbx\n"
      "popq %rax\n"
      "retq\n");
}
}  // extern "C"

uint8_t HookedEventImageRead(void* entry, void* lexer) {
  {
    std::lock_guard<std::mutex> lock(g_event_desc_mu);
    g_event_desc_extra.erase(entry);
  }
  auto* cul_cnt = GamePtr<uint32_t>(addr::kCultureDb + 0x0Cu);
  auto* fac_cnt = GamePtr<uint32_t>(addr::kFactionDb + 0x0Cu);
  const uint32_t saved_cul = *cul_cnt;
  const uint32_t saved_fac = *fac_cnt;
  if (saved_cul > 32u) *cul_cnt = 32u;
  if (saved_fac > 64u) *fac_cnt = 64u;
  const uint8_t rc = g_orig_event_image_read(entry, lexer);
  *cul_cnt = saved_cul;
  *fac_cnt = saved_fac;
  return rc;
}

void* HookedEventImageGetFormat(void* db_raw, int32_t ev_id, void* faction_raw, void* ctx) {
  const auto* db = static_cast<const uint8_t*>(db_raw);
  const auto* faction = static_cast<const uint8_t*>(faction_raw);
  if (!db || !faction || ev_id < 0 || ev_id > 0xDE) {
    return nullptr;
  }
  const uint32_t fid = *reinterpret_cast<const uint32_t*>(faction + 0x168u);
  const uint32_t cid = *reinterpret_cast<const uint32_t*>(faction + 0x16Cu);
  if (fid < 31u && cid < 7u) {
    return g_orig_event_image_get_format(db_raw, ev_id, faction_raw, ctx);
  }
  const uint32_t idx =
      *reinterpret_cast<const uint32_t*>(db + 0x20B30u + static_cast<size_t>(ev_id) * 4u);
  if (idx >= 0xDFu) {
    return nullptr;
  }
  const uint8_t* entry = db + 0x08u + static_cast<size_t>(idx) * 0x250u;
  void* body_text = *reinterpret_cast<void* const*>(entry + 0x18u);
  if (!body_text) {
    return nullptr;
  }
  void* title_text = *reinterpret_cast<void* const*>(entry + 0x20u);
  void* pic_str = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_event_desc_mu);
    const auto it = g_event_desc_extra.find(entry);
    if (it != g_event_desc_extra.end()) {
      const EventDescExtra& ex = it->second;
      if (fid < 64u && ex.titles[fid]) {
        title_text = ex.titles[fid];
      }
      if (fid < 64u) {
        pic_str = ex.fac_pics[fid];
      }
      if (!pic_str && cid < 32u) {
        pic_str = ex.cul_pics[cid];
      }
      if (!pic_str) {
        pic_str = ex.cul_pics[0];
      }
    }
  }
  if (!pic_str) {
    pic_str = *reinterpret_cast<void* const*>(entry + 0x120u);
  }
  if (!pic_str) {
    static std::once_flag s_fb_once;
    alignas(8) static uint8_t s_fb_str[32]{};
    std::call_once(s_fb_once, []() {
      GameFn<void (*)(void*, const char*)>(0x101a05d70ULL)(
          s_fb_str, GamePtr<const char>(0x101cde8a4ULL));
    });
    pic_str = s_fb_str;
  }
  GameFn<void (*)(void*, void*, void*, uint32_t)>(0x100a806c0ULL)(
      body_text, pic_str, title_text, fid);
  return body_text;
}

// ============================================================================
// 4. BUILDING_DB Extenders (hidden_resources, levels, pics/names, requires)
// ============================================================================

void HookedBuildingDbClear(void* bdb) {
  auto hs_dtor = GameFn<void (*)(void*)>(addr::kFnHashedStrDtor);
  for (auto& hs : g_extra_hidden_res) {
    hs_dtor(&hs);
  }
  g_extra_hidden_res.clear();
  g_region_extra_hidden_res.clear();
  g_edb_cond_masks.clear();
  g_chain_avail64.clear();
  g_extra_bldg_pics.clear();
  g_extra_bldg_names.clear();
  g_extra_bldg_pic_strings.clear();
  g_extra_pics_direct = 0;
  g_extra_pics_stock_fb = 0;
  g_extra_pics_generic_fb = 0;
  g_orig_building_db_clear(bdb);
}

int32_t HookedLookupHiddenResByName(void* bdb, const HashedString16* hs) {
  const int32_t stock = g_orig_lookup_hidden_res(bdb, hs);
  if (stock >= 0 || !hs || !hs->str) return stock;
  for (size_t i = 0; i < g_extra_hidden_res.size(); ++i) {
    const auto& cur = g_extra_hidden_res[i];
    if (cur.str && cur.hash == hs->hash && std::strcmp(cur.str, hs->str) == 0) {
      // Only these callers can take a number above 63: the readers of descr_regions, of the EDB
      // requirements and of descr_events. The others test a fixed engine name straight in the
      // 64-bit field of the region (0x100204215, 0x1005277be, ...) and would read past it.
      const uint64_t caller =
          static_cast<uint64_t>(reinterpret_cast<uintptr_t>(__builtin_return_address(0))) -
          MainSlide();
      const bool wide = caller == 0x100890c05ULL || caller == 0x100a4b82fULL ||
                        caller == 0x10036df2eULL;
      return wide ? static_cast<int32_t>(64u + i) : -1;
    }
  }
  return -1;
}

const HashedString16* HookedGetHiddenResByIdx(void* bdb, uint32_t idx) {
  if (idx >= 64u) {
    const size_t extra = static_cast<size_t>(idx - 64u);
    if (extra < g_extra_hidden_res.size()) {
      return &g_extra_hidden_res[extra];
    }
  } else if (bdb && idx < *reinterpret_cast<const uint32_t*>(static_cast<const char*>(bdb) + 0x400u)) {
    return reinterpret_cast<const HashedString16*>(static_cast<const char*>(bdb) +
                                                   static_cast<size_t>(idx) * 16u);
  }
  static const HashedString16 kEmpty{nullptr, 0u, 0u};
  return &kEmpty;
}

uint8_t EvalHiddenResForObj(void* cond, void* obj) {
  if (!cond || !obj) return 0u;
  void** vt = *reinterpret_cast<void***>(obj);
  if (!vt) return 0u;
  const uint32_t region_id = reinterpret_cast<uint32_t (*)(void*)>(vt[0x110 / 8])(obj);
  const char* map = *GamePtr<const char*>(addr::kStratMapPtrAlias);
  if (!map) return 0u;
  const uintptr_t bitfield_base =
      reinterpret_cast<uintptr_t>(map + static_cast<size_t>(region_id) * 0x318u + 0x35Cu);
  const uint32_t idx = *reinterpret_cast<const uint32_t*>(static_cast<const char*>(cond) + 0x08u);
  if (idx < 64u) {
    const auto* words = reinterpret_cast<const uint32_t*>(bitfield_base);
    return ((words[idx >> 5] >> (idx & 31u)) & 1u) != 0u ? 1u : 0u;
  }
  const uint32_t extra = idx - 64u;
  if (extra >= 192u) return 0u;
  // The region record starts with its name (HashedString), copied from descr_regions.
  const char* name =
      *reinterpret_cast<const char* const*>(map + 0xB0u + static_cast<size_t>(region_id) * 0x318u);
  if (!name) return 0u;
  const auto it = g_region_extra_hidden_res.find(std::string_view(name));
  if (it == g_region_extra_hidden_res.end()) return 0u;
  return ((it->second[extra >> 5] >> (extra & 31u)) & 1u) != 0u ? 1u : 0u;
}

uint8_t HookedEdbHiddenResEval1(void* cond, void* ctx) {
  void* obj = ctx ? *reinterpret_cast<void* const*>(ctx) : nullptr;
  return EvalHiddenResForObj(cond, obj);
}

uint8_t HookedEdbHiddenResEval2(void* cond, void* obj) {
  return EvalHiddenResForObj(cond, obj);
}

uint64_t ChainInitMask64(void* chain);

uint8_t HookedBuildingDbLoadBuilding(void* bdb, void* lexer, void* chain) {
  g_building_level_names.clear();
  if (chain) {
    g_edb_cond_masks.erase(chain);
    g_chain_avail64.erase(chain);
  }
  const uint8_t ok = g_orig_building_db_load(bdb, lexer, chain);
  if (ok && chain && !g_edb_cond_masks.contains(chain)) {
    g_edb_cond_masks[chain] = ChainInitMask64(chain);
  }
  g_building_level_names.clear();
  return ok;
}

uint64_t MaskForEdbCond(void* cond);

uint64_t EvalEdbCondAvailMask64(const void* cond, int depth = 0) {
  if (!cond || depth > 32) return 0ULL;
  void* const* vt = *reinterpret_cast<void* const* const*>(cond);
  if (!vt || !vt[4]) return 0ULL;
  const uint64_t fn_va =
      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(vt[4]) - MainSlide());
  const auto* c = static_cast<const uint8_t*>(cond);
  if (fn_va == addr::kFnCondGetMaskFaction) {
    return MaskForEdbCond(const_cast<void*>(cond));
  }
  if (fn_va == addr::kFnCondGetMaskUnary) {
    const void* child = *reinterpret_cast<const void* const*>(c + 0x08u);
    if (!child) return 0ULL;
    return (~EvalEdbCondAvailMask64(child, depth + 1)) & AllFactionsMask64();
  }
  if (fn_va == addr::kFnCondGetMaskBinary) {
    const void* lhs = *reinterpret_cast<const void* const*>(c + 0x08u);
    const void* rhs = *reinterpret_cast<const void* const*>(c + 0x18u);
    const uint32_t op = *reinterpret_cast<const uint32_t*>(c + 0x10u);
    if (!lhs && !rhs) return 0ULL;
    if (!lhs) return EvalEdbCondAvailMask64(rhs, depth + 1);
    if (!rhs) return EvalEdbCondAvailMask64(lhs, depth + 1);
    const uint64_t l = EvalEdbCondAvailMask64(lhs, depth + 1);
    const uint64_t r = EvalEdbCondAvailMask64(rhs, depth + 1);
    return (op != 0u) ? (l | r) : (l & r);
  }
  if (fn_va == addr::kFnCondGetMaskBldgPresent) {
    return c[0x28u] == 0u ? AllFactionsMask64() : 0ULL;
  }
  if (fn_va == addr::kFnCondGetMaskBldgMinLvl) {
    return c[0x40u] == 0u ? AllFactionsMask64() : 0ULL;
  }
  if (fn_va == addr::kFnCondGetMaskAll) {
    return AllFactionsMask64();
  }
  uint32_t tmp = 0u;
  reinterpret_cast<void* (*)(uint32_t*, const void*)>(vt[4])(&tmp, cond);
  return static_cast<uint64_t>(tmp);
}

uint64_t ChainInitMask64(void* chain) {
  if (!chain) return 0ULL;
  if (const auto it = g_edb_cond_masks.find(chain); it != g_edb_cond_masks.end()) {
    return it->second;
  }
  const uint32_t low32 =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0x08u);
  const uint64_t full64 = AllFactionsMask64();
  if (low32 == static_cast<uint32_t>(full64 & 0xFFFFFFFFULL)) {
    return full64;
  }
  return static_cast<uint64_t>(low32);
}

void* LookupTextDb(void* text_db, const char* key) {
  if (!text_db || !key || !key[0]) return nullptr;
  void** vt = *reinterpret_cast<void***>(text_db);
  if (!vt || !vt[4]) return nullptr;
  alignas(8) uint8_t sbuf[24]{};
  GameFn<void (*)(void*, const char*)>(addr::kFnFeralStdStringCtorCstr)(sbuf, key);
  void* res = reinterpret_cast<void* (*)(void*, const void*)>(vt[4])(text_db, sbuf);
  GameFn<void (*)(void*)>(addr::kFnFeralStdStringDtor)(sbuf);
  return res;
}

const char* LookupGenericUiIcon(const char* key) {
  if (!key || !key[0]) return nullptr;
  alignas(8) uint8_t sbuf[24]{};
  GameFn<void (*)(void*, const char*)>(addr::kFnFeralStdStringCtorCstr)(sbuf, key);
  const char* res = GameFn<const char* (*)(const void*, uint32_t)>(
      addr::kFnUiGenericIconLookup)(sbuf, 1u);
  std::string saved = (res && res[0]) ? std::string(res) : std::string();
  GameFn<void (*)(void*)>(addr::kFnFeralStdStringDtor)(sbuf);
  if (saved.empty()) return nullptr;
  g_extra_bldg_pic_strings.push_back(std::move(saved));
  return g_extra_bldg_pic_strings.back().c_str();
}

std::vector<const char*> CollectBuildingFallbacks(void* bdb, const char* primary) {
  std::vector<const char*> out;
  if (!primary || !primary[0]) return out;
  out.push_back(primary);
  if (!bdb) return out;
  const uint8_t* node = GameFn<const uint8_t* (*)(void*, const char*)>(
      addr::kFnBuildingDbLookupFallback)(static_cast<char*>(bdb) + 0x450u, primary);
  size_t chunks = 0;
  while (node && chunks < 64u) {
    const uint32_t count = *reinterpret_cast<const uint32_t*>(node + 0x1cu);
    const uint32_t cap = *reinterpret_cast<const uint32_t*>(node + 0x18u);
    const uint32_t n = (cap > 0u) ? std::min(count, cap) : count;
    const auto* items = *reinterpret_cast<const HashedString16* const*>(node);
    if (items) {
      const uint32_t safe_n = std::min(n, 256u);
      for (uint32_t i = 0; i < safe_n; ++i) {
        if (items[i].str && items[i].str[0]) {
          out.push_back(items[i].str);
        }
      }
    }
    const uint8_t* next = *reinterpret_cast<const uint8_t* const*>(node + 0x08u);
    if (!next || *reinterpret_cast<const uint32_t*>(next + 0x1cu) == 0u) break;
    node = next;
    ++chunks;
  }
  return out;
}

const char* FindBuildingPicPath(const std::vector<const char*>& cul_names,
                                const std::vector<const char*>& lvl_names,
                                const char* fmt) {
  auto resolve_fn = GameFn<const char* (*)(const char*)>(addr::kFnVfsResolvePath);
  auto exists_fn = GameFn<uint8_t (*)(const char*)>(addr::kFnVfsFileExists);
  char rel[512];
  char resolved_copy[512];
  for (const char* cn : cul_names) {
    if (!cn || !cn[0]) continue;
    for (const char* ln : lvl_names) {
      if (!ln || !ln[0]) continue;
      const int n = std::snprintf(rel, sizeof(rel), fmt, cn, cn, ln);
      if (n <= 0 || static_cast<size_t>(n) >= sizeof(rel)) continue;
      const char* resolved = resolve_fn(rel);
      if (!resolved || !resolved[0]) continue;
      std::snprintf(resolved_copy, sizeof(resolved_copy), "%s", resolved);
      if (exists_fn(resolved_copy) != 0u) {
        g_extra_bldg_pic_strings.emplace_back(resolved_copy);
        return g_extra_bldg_pic_strings.back().c_str();
      }
    }
  }
  return nullptr;
}

uint8_t HookedLoadBuildingLevelPicsNames(void* bdb, void* lvl_idx, const char* lvl_name,
                                          void* lvl_plus_10, void* avail_mask, uint8_t flag) {
  auto* cul_cnt = GamePtr<uint32_t>(addr::kCultureDb + 0x0Cu);
  auto* fac_cnt = GamePtr<uint32_t>(addr::kFactionDb + 0x0Cu);
  const uint32_t saved_cul = *cul_cnt;
  const uint32_t saved_fac = *fac_cnt;
  if (saved_cul > 7u) *cul_cnt = 7u;
  if (saved_fac > 31u) *fac_cnt = 31u;
  const uint8_t ok = g_orig_load_bldg_pics(bdb, lvl_idx, lvl_name, lvl_plus_10, avail_mask, flag);
  *cul_cnt = saved_cul;
  *fac_cnt = saved_fac;
  if (ok == 0u || !bdb || !lvl_name || !lvl_plus_10) return ok;

  const auto* lvl = static_cast<const char*>(lvl_plus_10) - 0x10u;

  if (saved_cul > 7u) {
    const std::vector<const char*> lvl_fb = CollectBuildingFallbacks(bdb, lvl_name);
    const char* generic0 = *reinterpret_cast<const char* const*>(lvl + 0x368u);
    const char* generic1 = *reinterpret_cast<const char* const*>(lvl + 0x3E8u);
    const char* generic2 = *reinterpret_cast<const char* const*>(lvl + 0x468u);
    if (!generic0 || !generic0[0]) generic0 = LookupGenericUiIcon("ui_generic_building");
    if (!generic1 || !generic1[0]) generic1 = LookupGenericUiIcon("ui_generic_constructed_building");
    if (!generic2 || !generic2[0]) {
      generic2 = LookupGenericUiIcon("ui_generic_preconstructed_building");
    }

    const std::array<size_t, 3> slot_bases{{0x2F8u, 0x378u, 0x3F8u}};
    const std::array<const char*, 3> generics{{generic0, generic1, generic2}};
    std::array<const char*, 3> stock_non_generic{{nullptr, nullptr, nullptr}};
    const uint32_t stock_cul = std::min(saved_cul, 7u);
    for (size_t s = 0; s < 3u; ++s) {
      for (uint32_t c = 0; c < stock_cul; ++c) {
        const char* p =
            *reinterpret_cast<const char* const*>(lvl + slot_bases[s] + static_cast<size_t>(c) * 16u);
        if (p && p[0] && (!generics[s] || std::strcmp(p, generics[s]) != 0)) {
          stock_non_generic[s] = p;
          break;
        }
      }
    }

    static constexpr std::array<const char*, 3> kFmts{{
        "ui/%s/buildings/#%s_%s.tga",
        "ui/%s/buildings/#%s_%s_constructed.tga",
        "ui/%s/buildings/construction/#%s_%s.tga",
    }};
    auto get_cul_name = GameFn<const char* (*)(uint32_t)>(addr::kFnGetCultureName);
    auto& entry = g_extra_bldg_pics[lvl];
    const uint32_t max_cul = std::min(saved_cul, 32u);
    const uint32_t ext_n = max_cul - 7u;
    std::vector<std::array<const char*, 3>> own_all(ext_n, {{nullptr, nullptr, nullptr}});
    std::array<const char*, 3> ext_non_generic{{nullptr, nullptr, nullptr}};
    for (uint32_t cid = 7u; cid < max_cul; ++cid) {
      const char* cname = get_cul_name(cid);
      const std::vector<const char*> cul_fb = CollectBuildingFallbacks(bdb, cname);
      auto& own = own_all[cid - 7u];
      for (size_t s = 0; s < 3u; ++s) {
        own[s] = FindBuildingPicPath(cul_fb, lvl_fb, kFmts[s]);
        if (own[s] && !ext_non_generic[s] &&
            (!generics[s] || std::strcmp(own[s], generics[s]) != 0)) {
          ext_non_generic[s] = own[s];
        }
      }
    }
    for (uint32_t cid = 7u; cid < max_cul; ++cid) {
      const auto& own = own_all[cid - 7u];
      for (size_t s = 0; s < 3u; ++s) {
        if (own[s]) {
          entry.by_cul[cid - 7u][s] = own[s];
          ++g_extra_pics_direct;
          continue;
        }
        if (stock_non_generic[s]) {
          entry.by_cul[cid - 7u][s] = stock_non_generic[s];
          ++g_extra_pics_stock_fb;
          continue;
        }
        if (ext_non_generic[s]) {
          entry.by_cul[cid - 7u][s] = ext_non_generic[s];
          ++g_extra_pics_stock_fb;
          continue;
        }
        // Cross-slot: a level that only ships e.g. "#southern_european_info_seaofghosts_
        // constructed.tga" (TESTWUP region-info buildings) would otherwise show the open-book
        // placeholder; any real picture of the same level beats the generic one.
        const char* cross = nullptr;
        for (size_t o = 0; o < 3u && !cross; ++o) {
          if (o != s) cross = own[o];
        }
        for (size_t o = 0; o < 3u && !cross; ++o) {
          if (o != s) cross = stock_non_generic[o];
        }
        for (size_t o = 0; o < 3u && !cross; ++o) {
          if (o != s) cross = ext_non_generic[o];
        }
        if (cross) {
          entry.by_cul[cid - 7u][s] = cross;
          ++g_extra_pics_stock_fb;
        } else {
          entry.by_cul[cid - 7u][s] = generics[s] ? generics[s] : generic0;
          ++g_extra_pics_generic_fb;
        }
      }
    }
    if ((g_extra_pics_direct + g_extra_pics_stock_fb + g_extra_pics_generic_fb) <=
        (max_cul - 7u) * 3u) {
      mfmtw::qol::DiagLog(
          "limits",
          "BuildingDB extended culture pics active (cultures=%u level=%s direct=%u stock_fb=%u generic=%u)",
          saved_cul, lvl_name, g_extra_pics_direct, g_extra_pics_stock_fb,
          g_extra_pics_generic_fb);
    }
  }

  if (saved_fac > 31u) {
    void* text_db = *reinterpret_cast<void* const*>(static_cast<const char*>(bdb) + 0x470u);
    char key_buf[256];
    std::array<void*, 3> defaults{{
        *reinterpret_cast<void* const*>(lvl + 0x10u),
        *reinterpret_cast<void* const*>(lvl + 0x108u),
        *reinterpret_cast<void* const*>(lvl + 0x200u),
    }};
    if (text_db) {
      if (void* p = LookupTextDb(text_db, lvl_name)) defaults[0] = p;
      if (std::snprintf(key_buf, sizeof(key_buf), "%s_desc", lvl_name) > 0) {
        if (void* p = LookupTextDb(text_db, key_buf)) defaults[1] = p;
      }
      if (std::snprintf(key_buf, sizeof(key_buf), "%s_desc_short", lvl_name) > 0) {
        if (void* p = LookupTextDb(text_db, key_buf)) defaults[2] = p;
      }
    }
    static constexpr std::array<const char*, 3> kNameFmts{{
        "%s_%s",
        "%s_%s_desc",
        "%s_%s_desc_short",
    }};
    auto get_fac_name = GameFn<const char* (*)(uint32_t)>(addr::kFnGetFactionName);
    auto get_fac_cul = GameFn<uint32_t (*)(uint32_t)>(addr::kFnGetFactionCulture);
    auto get_cul_name = GameFn<const char* (*)(uint32_t)>(addr::kFnGetCultureName);
    auto& names_entry = g_extra_bldg_names[lvl];
    const uint32_t max_fac = std::min(saved_fac, 64u);
    for (uint32_t fid = 31u; fid < max_fac; ++fid) {
      const char* fname = get_fac_name(fid);
      const uint32_t cid = get_fac_cul(fid);
      const char* cname = get_cul_name(cid);
      const std::vector<const char*> cul_fb = CollectBuildingFallbacks(bdb, cname);
      for (size_t s = 0; s < 3u; ++s) {
        void* val = nullptr;
        if (text_db && fname && fname[0]) {
          const int n = std::snprintf(key_buf, sizeof(key_buf), kNameFmts[s], lvl_name, fname);
          if (n > 0 && static_cast<size_t>(n) < sizeof(key_buf)) {
            val = LookupTextDb(text_db, key_buf);
          }
        }
        if (!val && text_db) {
          for (const char* cn : cul_fb) {
            if (!cn || !cn[0]) continue;
            const int n = std::snprintf(key_buf, sizeof(key_buf), kNameFmts[s], lvl_name, cn);
            if (n > 0 && static_cast<size_t>(n) < sizeof(key_buf)) {
              val = LookupTextDb(text_db, key_buf);
              if (val) break;
            }
          }
        }
        names_entry.by_fac[fid - 31u][s] = val ? val : defaults[s];
      }
    }
  }
  return ok;
}

void* GetBuildingLevelPicSlot(const void* lvl, uint32_t fid, size_t slot) {
  if (!lvl || slot >= 3u) return nullptr;
  static constexpr std::array<size_t, 3> kBaseOff{{0x2F8u, 0x378u, 0x3F8u}};
  static constexpr std::array<size_t, 3> kFbOff{{0x368u, 0x3E8u, 0x468u}};
  const uint32_t cid = GameFn<uint32_t (*)(uint32_t)>(addr::kFnGetFactionCulture)(fid);
  const auto* base = static_cast<const char*>(lvl);
  if (cid < 7u) {
    if (void* p = *reinterpret_cast<void* const*>(base + kBaseOff[slot] +
                                                  static_cast<size_t>(cid) * 16u)) {
      return p;
    }
  } else if (cid < 32u) {
    if (const auto it = g_extra_bldg_pics.find(lvl); it != g_extra_bldg_pics.end()) {
      if (const char* p = it->second.by_cul[cid - 7u][slot]) {
        return const_cast<char*>(p);
      }
    }
  }
  if (void* fb = *reinterpret_cast<void* const*>(base + kFbOff[slot])) {
    return fb;
  }
  for (uint32_t c = 0; c < 7u; ++c) {
    if (void* p = *reinterpret_cast<void* const*>(base + kBaseOff[slot] +
                                                  static_cast<size_t>(c) * 16u)) {
      return p;
    }
  }
  return *reinterpret_cast<void* const*>(base + 0x368u);
}

void* GetBuildingLevelNameSlot(const void* lvl, uint32_t fid, size_t slot) {
  if (!lvl || slot >= 3u) return nullptr;
  static constexpr std::array<size_t, 3> kOff{{0x10u, 0x108u, 0x200u}};
  const auto* base = static_cast<const char*>(lvl);
  if (fid < 31u) {
    return *reinterpret_cast<void* const*>(base + kOff[slot] + static_cast<size_t>(fid) * 8u);
  }
  if (fid < 64u) {
    if (const auto it = g_extra_bldg_names.find(lvl); it != g_extra_bldg_names.end()) {
      if (void* p = it->second.by_fac[fid - 31u][slot]) {
        return p;
      }
    }
  }
  if (void* p = *reinterpret_cast<void* const*>(base + kOff[slot])) return p;
  // Never hand the UI a NULL text (Whiterun crash 2026-12-18 19:01: tooltip 0x10022c2ab ->
  // 0x100c01090 -> chain name NULL -> c_str 0x101a06ae0 SIGSEGV). Use any faction's text for
  // this level, then any extended faction's.
  for (uint32_t f = 0; f < 31u; ++f) {
    if (void* p = *reinterpret_cast<void* const*>(base + kOff[slot] + static_cast<size_t>(f) * 8u)) {
      return p;
    }
  }
  if (const auto it = g_extra_bldg_names.find(lvl); it != g_extra_bldg_names.end()) {
    for (const auto& fac : it->second.by_fac) {
      if (fac[slot]) return fac[slot];
    }
  }
  return nullptr;
}

void* HookedBuildingLevelGetPicByFac(void* lvl, uint32_t fid) {
  return GetBuildingLevelPicSlot(lvl, fid, 0u);
}

void* HookedBuildingLevelGetDescByFac(void* lvl, uint32_t fid) {
  return GetBuildingLevelPicSlot(lvl, fid, 1u);
}

void* HookedBuildingLevelGetNameByFac(void* lvl, uint32_t fid) {
  return GetBuildingLevelNameSlot(lvl, fid, 0u);
}

void* HookedBuildingLevelGetName2ByFac(void* lvl, uint32_t fid) {
  return GetBuildingLevelNameSlot(lvl, fid, 1u);
}

void* ChainLevelAt(void* chain, uint32_t lvl_idx) {
  // Level index is not bounds-checked by the engine callers (crash 2026-12-18 20:46: a queued
  // item's level 1 on a 1-level chain). Clamp to the chain's real level count (+0xF8).
  if (!chain) return nullptr;
  const auto* levels = *reinterpret_cast<const char* const*>(static_cast<const char*>(chain) + 0xE8u);
  const uint32_t count = *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u);
  if (!levels || count == 0u) return nullptr;
  if (lvl_idx >= count) lvl_idx = count - 1u;
  return const_cast<char*>(levels) + static_cast<size_t>(lvl_idx) * 0x4C8u;
}

void* HookedChainGetPic1(void* chain, uint32_t lvl_idx, uint32_t fid) {
  return GetBuildingLevelPicSlot(ChainLevelAt(chain, lvl_idx), fid, 0u);
}

void* HookedChainGetPic2(void* chain, uint32_t lvl_idx, uint32_t fid) {
  return GetBuildingLevelPicSlot(ChainLevelAt(chain, lvl_idx), fid, 1u);
}

void* HookedChainGetPic3(void* chain, uint32_t lvl_idx, uint32_t fid) {
  return GetBuildingLevelPicSlot(ChainLevelAt(chain, lvl_idx), fid, 2u);
}

void* HookedChainGetName1(void* chain, uint32_t lvl_idx, uint32_t fid) {
  return GetBuildingLevelNameSlot(ChainLevelAt(chain, lvl_idx), fid, 0u);
}

void* HookedChainGetName2(void* chain, uint32_t lvl_idx, uint32_t fid) {
  return GetBuildingLevelNameSlot(ChainLevelAt(chain, lvl_idx), fid, 1u);
}

void* HookedChainGetName3(void* chain, uint32_t lvl_idx, uint32_t fid) {
  return GetBuildingLevelNameSlot(ChainLevelAt(chain, lvl_idx), fid, 2u);
}

uint8_t HookedEdbParseRequiresFactions(void* self, void* lexer, void* cond) {
  g_in_edb_req = true;
  g_edb_req_mask64 = 0ULL;
  const uint8_t ok = g_orig_edb_parse_req(self, lexer, cond);
  if (ok && cond && !g_edb_cond_masks.contains(cond) && g_edb_req_mask64 != 0ULL) {
    g_edb_cond_masks[cond] = g_edb_req_mask64;
    *reinterpret_cast<uint32_t*>(static_cast<char*>(cond) + 0x08u) =
        static_cast<uint32_t>(g_edb_req_mask64 & 0xFFFFFFFFULL);
    *reinterpret_cast<uint32_t*>(static_cast<char*>(cond) + 0x0Cu) =
        static_cast<uint32_t>(g_edb_req_mask64 >> 32);
  }
  g_in_edb_req = false;
  g_edb_req_mask64 = 0ULL;
  return ok;
}

void HookedEdbFactionReqSetMasks(void* cond, uint32_t* fac_mask, uint32_t* cul_mask,
                                 uint8_t negate) {
  uint64_t final64 = g_in_edb_req ? g_edb_req_mask64 : 0ULL;
  if (!g_in_edb_req) {
    if (fac_mask) final64 |= *fac_mask;
    if (cul_mask) {
      uint32_t cm = *cul_mask;
      for (uint32_t cid = 0; cid < 32u && cm != 0u; ++cid) {
        if ((cm & (1u << cid)) != 0u) {
          final64 |= CultureFactionMask64(cid);
          cm &= ~(1u << cid);
        }
      }
    }
  }
  if (negate != 0u) {
    final64 = (~final64) & AllFactionsMask64();
  }

  uint32_t safe_cul = cul_mask ? (*cul_mask & 0x7Fu) : 0u;
  g_orig_edb_set_masks(cond, fac_mask, &safe_cul, negate);

  if (cond) {
    g_edb_cond_masks[cond] = final64;
    *reinterpret_cast<uint32_t*>(static_cast<char*>(cond) + 0x08u) =
        static_cast<uint32_t>(final64 & 0xFFFFFFFFULL);
    // Backup copy of factions 32..63 in the object's unused padding (+0x0C; the ctors zero it
    // with a 64-bit store at +0x08 and nothing else touches it) so a map miss can't drop them.
    *reinterpret_cast<uint32_t*>(static_cast<char*>(cond) + 0x0Cu) =
        static_cast<uint32_t>(final64 >> 32);
  }
}

bool g_last_edb_mask_from_map = false;

uint64_t MaskForEdbCond(void* cond) {
  g_last_edb_mask_from_map = false;
  if (!cond) return 0ULL;
  if (const auto it = g_edb_cond_masks.find(cond); it != g_edb_cond_masks.end()) {
    g_last_edb_mask_from_map = true;
    return it->second;
  }
  const uint32_t low32 =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(cond) + 0x08u);
  const uint32_t hi32 =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(cond) + 0x0Cu);
  const uint64_t full64 = AllFactionsMask64();
  if (low32 != 0u && low32 == static_cast<uint32_t>(full64 & 0xFFFFFFFFULL)) {
    return full64;
  }
  return (static_cast<uint64_t>(hi32) << 32) | static_cast<uint64_t>(low32);
}

// Recruitment diagnostics for factions >= 32 (gated by diagnostic_log, rate-limited).
void LogHighFactionDecision(const char* what, uint32_t fid, const void* obj, uint64_t mask,
                            bool from_map, uint8_t result) {
  if (!mfmtw::qol::GetConfig().diagnostic_log || fid < 32u || fid >= 64u) return;
  static std::mutex mu;
  static std::set<std::tuple<const void*, uint32_t, const char*>> seen;
  {
    std::lock_guard<std::mutex> lock(mu);
    if (seen.size() >= 120u || !seen.emplace(obj, fid, what).second) return;
  }
  std::fprintf(stderr,
               "[ironcrown-feral][limits] recruit-diag %s faction %u obj %p mask %016llx %s -> %s\n",
               what, fid, obj, static_cast<unsigned long long>(mask),
               from_map ? "map" : "fallback", result ? "yes" : "NO");
}

uint8_t HookedEdbFactionReqEval1(void* cond, uint32_t fid) {
  if (fid >= 64u) return 0u;
  const uint64_t m = MaskForEdbCond(cond);
  const uint8_t r = ((m >> fid) & 1ULL) != 0ULL ? 1u : 0u;
  LogHighFactionDecision("req-eval1", fid, cond, m, g_last_edb_mask_from_map, r);
  return r;
}

uint8_t HookedEdbFactionReqEval2(void* cond, const uint8_t* ctx) {
  if (!ctx) return 0u;
  const uint32_t fid = ctx[0x10];
  if (fid >= 64u) return 0u;
  const uint64_t m = MaskForEdbCond(cond);
  const uint8_t r = ((m >> fid) & 1ULL) != 0ULL ? 1u : 0u;
  LogHighFactionDecision("req-eval2", fid, cond, m, g_last_edb_mask_from_map, r);
  return r;
}

uint8_t HookedEdbFactionReqEval3(void* cond, const uint8_t* ctx) {
  if (!ctx) return 0u;
  const uint32_t fid = ctx[0x14];
  if (fid >= 64u) return 0u;
  const uint64_t m = MaskForEdbCond(cond);
  const uint8_t r = ((m >> fid) & 1ULL) != 0ULL ? 1u : 0u;
  LogHighFactionDecision("req-eval3", fid, cond, m, g_last_edb_mask_from_map, r);
  return r;
}

uint8_t HookedEdbFactionReqEval4(void* cond, void* sett) {
  if (!sett) return 0u;
  const uint32_t fid = GameFn<uint32_t (*)(void*)>(addr::kFnGetSettlementFactionId)(sett);
  if (fid >= 64u) return 0u;
  const uint64_t m = MaskForEdbCond(cond);
  const uint8_t r = ((m >> fid) & 1ULL) != 0ULL ? 1u : 0u;
  LogHighFactionDecision("req-eval4", fid, cond, m, g_last_edb_mask_from_map, r);
  return r;
}

uint8_t HookedBuildingDbLoadLevel(void* bdb, void* lexer, void* chain, uint32_t lvl_idx) {
  if (chain) {
    const uint32_t num_levels =
        *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u);
    if (num_levels > 0u && num_levels <= 256u) {
      auto it = g_chain_avail64.find(chain);
      if (it == g_chain_avail64.end()) {
        auto& vec = g_chain_avail64[chain];
        vec.assign(num_levels, 0ULL);
        vec[0] = ChainInitMask64(chain);
      } else if (it->second.size() < num_levels) {
        it->second.resize(num_levels, 0ULL);
      }
    }
  }

  const uint8_t ok = g_orig_building_db_load_level(bdb, lexer, chain, lvl_idx);
  if (!ok || !chain) return ok;

  auto it = g_chain_avail64.find(chain);
  if (it == g_chain_avail64.end()) return ok;
  auto& vec = it->second;

  struct UpgradeEdge {
    uint8_t target_lvl;
    uint8_t pad[7];
    const void* cond;
    const UpgradeEdge* next;
  };
  static_assert(sizeof(UpgradeEdge) == 0x18);

  const uint32_t num_levels =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u);
  if (lvl_idx >= num_levels) return ok;

  const uint64_t init64 = ChainInitMask64(chain);
  const auto* lvl = static_cast<const char*>(ChainLevelAt(chain, lvl_idx));
  const auto* edge = *reinterpret_cast<const UpgradeEdge* const*>(lvl + 0x4C0u);
  while (edge) {
    if (edge->target_lvl < vec.size()) {
      const uint64_t edge_mask =
          edge->cond ? EvalEdbCondAvailMask64(edge->cond) : AllFactionsMask64();
      vec[edge->target_lvl] |= (init64 & edge_mask);
    }
    edge = edge->next;
  }

  if (lvl_idx < vec.size()) {
    const void* lvl_req = *reinterpret_cast<const void* const*>(lvl + 0x478u);
    if (lvl_req) {
      vec[lvl_idx] &= EvalEdbCondAvailMask64(lvl_req);
    }
  }
  return ok;
}

thread_local std::vector<std::vector<void*>> g_tls_build_opt_chains;
thread_local std::vector<std::vector<void*>> g_tls_browser_chains;

struct ScopedChainBuf {
  std::vector<std::vector<void*>>& stack;
  ScopedChainBuf(std::vector<std::vector<void*>>& s, size_t init_sz, size_t reserve_sz)
      : stack(s) {
    stack.emplace_back(init_sz, nullptr);
    if (reserve_sz > init_sz) stack.back().reserve(reserve_sz);
  }
  ~ScopedChainBuf() { stack.pop_back(); }
};

void HookedPopulateBuildOptions(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3,
                                uintptr_t a4, uintptr_t a5, uintptr_t a6) {
  ScopedChainBuf guard(g_tls_build_opt_chains, 0u, 256u);
  g_orig_populate_build_options(a0, a1, a2, a3, a4, a5, a6);
}

void HookedBuildingBrowserCollect(uintptr_t a0, uintptr_t a1) {
  ScopedChainBuf guard(g_tls_browser_chains, 4096u, 4096u);
  g_orig_building_browser_collect(a0, a1);
}

bool IsChainLevelAvail64(void* chain, uint32_t fid, uint32_t lvl_idx) {
  if (!chain || fid >= 64u) return false;
  if (const auto it = g_chain_avail64.find(chain); it != g_chain_avail64.end()) {
    if (lvl_idx < it->second.size()) {
      return ((it->second[lvl_idx] >> fid) & 1ULL) != 0ULL;
    }
    return false;
  }
  if (fid >= 32u) return false;
  const auto* masks =
      *reinterpret_cast<const uint32_t* const*>(static_cast<const char*>(chain) + 0xF0u);
  return masks && ((masks[lvl_idx] >> fid) & 1u) != 0u;
}

bool LevelMatchesSettlementType(const char* lvl, uint8_t is_castle) {
  const int8_t kind = *reinterpret_cast<const int8_t*>(lvl + 0x488u);
  return (is_castle != 0u) ? (kind <= 0) : (kind >= 0);
}

uint8_t HookedChainIsLevelAvailAtMaxTier(void* chain, uint32_t fid, int32_t max_tier,
                                         uint32_t lvl_idx, uint8_t is_castle) {
  if (!chain || fid >= 64u) return 0u;
  const uint32_t num_levels =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u);
  if (lvl_idx >= num_levels) return 0u;
  if (!IsChainLevelAvail64(chain, fid, lvl_idx)) return 0u;
  const auto* lvl = static_cast<const char*>(ChainLevelAt(chain, lvl_idx));
  if (!LevelMatchesSettlementType(lvl, is_castle)) return 0u;
  const int32_t min_tier = *reinterpret_cast<const int32_t*>(lvl + 0x484u);
  return (min_tier <= max_tier) ? 1u : 0u;
}

uint8_t HookedChainIsLevelAvailForFac(void* chain, uint32_t fid, uint32_t lvl_idx,
                                      uint8_t is_castle) {
  if (!chain || fid >= 64u) return 0u;
  const uint32_t num_levels =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u);
  if (lvl_idx >= num_levels) return 0u;
  if (!IsChainLevelAvail64(chain, fid, lvl_idx)) return 0u;
  const auto* lvl = static_cast<const char*>(ChainLevelAt(chain, lvl_idx));
  return LevelMatchesSettlementType(lvl, is_castle) ? 1u : 0u;
}

uint8_t HookedChainHasAnyLevelUpTo(void* chain, uint32_t fid, int32_t max_tier,
                                   uint8_t is_castle) {
  if (!chain || fid >= 64u) return 0u;
  const uint32_t num_levels =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u);
  for (uint32_t i = 0; i < num_levels; ++i) {
    if (!IsChainLevelAvail64(chain, fid, i)) continue;
    const auto* lvl = static_cast<const char*>(ChainLevelAt(chain, i));
    if (!LevelMatchesSettlementType(lvl, is_castle)) continue;
    if (*reinterpret_cast<const int32_t*>(lvl + 0x484u) <= max_tier) return 1u;
  }
  return 0u;
}

uint8_t HookedChainHasAnyLevel(void* chain, uint32_t fid, uint8_t is_castle) {
  if (!chain || fid >= 64u) return 0u;
  const uint32_t num_levels =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u);
  for (uint32_t i = 0; i < num_levels; ++i) {
    if (!IsChainLevelAvail64(chain, fid, i)) continue;
    const auto* lvl = static_cast<const char*>(ChainLevelAt(chain, i));
    if (LevelMatchesSettlementType(lvl, is_castle)) return 1u;
  }
  return 0u;
}

// ============================================================================
// 4b. ATLAS_NODE Vector Reallocation UAF Fix (0x100631c70)
// ============================================================================

struct AtlasNode {
  void* vtable;
  AtlasNode* parent;
  uint32_t w;
  uint32_t h;
  uint32_t x;
  uint32_t y;
  uint32_t state;
  uint32_t tex_id;
  AtlasNode* child[3];
};
static_assert(sizeof(AtlasNode) == 0x40u);

struct AtlasNodeVec {
  AtlasNode* data;
  uint32_t cap;
  uint32_t count;
};
static_assert(sizeof(AtlasNodeVec) == 0x10u);

struct UiIconAtlasPage {
  char* filename;
  uint32_t w;
  uint32_t h;
  uint8_t flag;
  uint8_t pad0[7];
  void* obj;
  uint32_t root_w;
  uint32_t root_h;
  uint32_t leaf_x;
  uint32_t leaf_y;
  uint32_t alloc_w;
  uint32_t alloc_h;
  uint8_t border_flag;
  uint8_t pad1[7];
  AtlasNode* leaf_node;
  uint32_t* tex_id_ptr;
};
static_assert(sizeof(UiIconAtlasPage) == 0x50u);

struct UiIconAtlasSet {
  UiIconAtlasPage* pages;
  void* entries;
  uint32_t page_count;
  uint32_t entry_count;
  int32_t set_kind;
  uint32_t pad;
};
static_assert(sizeof(UiIconAtlasSet) == 0x20u);

void HookedAtlasNodeVecPushBack(void* vec_ptr, const void* elem) {
  if (!vec_ptr || !elem) return;
  auto* vec = static_cast<AtlasNodeVec*>(vec_ptr);
  void* vtable = GamePtr<void>(addr::kAtlasNodeVtable);
  // UiIconAtlas::AllocRect (0x100632d80) hands out raw interior pointers into
  // vec->data (&root->tex_id and root AtlasNode*) to pages and external UI callers.
  // Pre-size to 1024 slots before the first element is pushed so reallocation never
  // invalidates those callers, and still relocate kUiIconAtlasGlobal pages if a mod
  // ever grows past 1024 atlas textures.
  if ((vec->count == 0u && vec->cap < 1024u) || vec->count >= vec->cap) {
    const uint32_t new_cap = (vec->cap < 512u) ? 1024u : (vec->cap * 2u);
    auto op_new_arr = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNewArray);
    auto op_del_arr = GameFn<void (*)(void*)>(addr::kFnGameOperatorDeleteArray);
    auto* new_arr =
        static_cast<AtlasNode*>(op_new_arr(static_cast<size_t>(new_cap) * sizeof(AtlasNode)));
    if (!new_arr) return;
    AtlasNode* old_arr = vec->data;
    const uint32_t n = vec->count;
    const uintptr_t old_begin = reinterpret_cast<uintptr_t>(old_arr);
    const uintptr_t old_end = old_begin + static_cast<uintptr_t>(n) * sizeof(AtlasNode);
    const uintptr_t new_begin = reinterpret_cast<uintptr_t>(new_arr);
    for (uint32_t i = 0; i < n; ++i) {
      std::memcpy(&new_arr[i], &old_arr[i], sizeof(AtlasNode));
      new_arr[i].vtable = vtable;
      const uintptr_t parent_addr = reinterpret_cast<uintptr_t>(new_arr[i].parent);
      if (old_arr && parent_addr >= old_begin && parent_addr < old_end) {
        new_arr[i].parent =
            reinterpret_cast<AtlasNode*>(new_begin + (parent_addr - old_begin));
      }
      for (int k = 0; k < 3; ++k) {
        if (new_arr[i].child[k] && new_arr[i].child[k]->parent == &old_arr[i]) {
          new_arr[i].child[k]->parent = &new_arr[i];
        }
      }
    }
    if (old_arr && n > 0u) {
      auto* const atlas_base = GamePtr<uint8_t>(addr::kUiIconAtlasGlobal);
      if (vec_ptr == atlas_base + 0x68u) {
        auto* sets = reinterpret_cast<UiIconAtlasSet*>(atlas_base);
        for (int s = 0; s < 3; ++s) {
          if (!sets[s].pages || sets[s].page_count == 0u) continue;
          for (uint32_t p = 0; p < sets[s].page_count; ++p) {
            auto& page = sets[s].pages[p];
            const uintptr_t leaf_addr = reinterpret_cast<uintptr_t>(page.leaf_node);
            if (leaf_addr >= old_begin && leaf_addr < old_end) {
              page.leaf_node =
                  reinterpret_cast<AtlasNode*>(new_begin + (leaf_addr - old_begin));
            }
            const uintptr_t tex_addr = reinterpret_cast<uintptr_t>(page.tex_id_ptr);
            if (tex_addr >= old_begin && tex_addr < old_end) {
              page.tex_id_ptr =
                  reinterpret_cast<uint32_t*>(new_begin + (tex_addr - old_begin));
            }
          }
        }
      }
    }
    if (old_arr) op_del_arr(old_arr);
    vec->data = new_arr;
    vec->cap = new_cap;
  }
  AtlasNode* dst = &vec->data[vec->count];
  std::memcpy(dst, elem, sizeof(AtlasNode));
  dst->vtable = vtable;
  for (int k = 0; k < 3; ++k) {
    if (dst->child[k] && dst->child[k]->parent == elem) {
      dst->child[k]->parent = dst;
    }
  }
  vec->count += 1u;
}

// ============================================================================
// 5. descr_character Culture Overflow Guard
// ============================================================================

void* RemapCultureCharSlot(void* slot) {
  const uintptr_t s = reinterpret_cast<uintptr_t>(slot);
  const uintptr_t base = GameAddr(addr::kCultureCharTable);
  const uintptr_t end = GameAddr(addr::kCultureCharTableEnd);
  if (s >= end && s < base + 32u * 0x298u) {
    const size_t idx = static_cast<size_t>((s - base) / 0x298u);
    if (idx >= 7u && idx < 32u) {
      return &g_extra_culture_chars[idx - 7u][0];
    }
  }
  return slot;
}

uint8_t HookedInitCultureCharSlot(void* slot, void* culture_entry) {
  return g_orig_init_culture_char_slot(RemapCultureCharSlot(slot), culture_entry);
}

uint8_t HookedReadCultureCharSlot(void* slot, void* ch, int32_t action) {
  return g_orig_read_culture_char_slot(RemapCultureCharSlot(slot), ch, action);
}

void HookedResetCultureCharCounters() {
  if (g_orig_reset_culture_char_counters) {
    g_orig_reset_culture_char_counters();
  }
  if (CultureCount() <= 7u) return;
  const size_t extra_n = std::min<size_t>(CultureCount() - 7u, 25u);
  for (size_t i = 0; i < extra_n; ++i) {
    uint8_t* slot = &g_extra_culture_chars[i][0];
    for (size_t off = 0x20u; off <= 0x290u; off += 0x18u) {
      *reinterpret_cast<uint32_t*>(slot + off) = 0u;
    }
  }
}

void HookedSaveCultureCharTable(void* stream) {
  if (g_orig_save_culture_char_table) {
    g_orig_save_culture_char_table(stream);
  }
  const uint32_t cul_n = CultureCount();
  if (cul_n <= 7u) return;
  auto save_slot = GameFn<void (*)(void*, void*)>(addr::kFnSaveCultureCharSlot);
  const size_t extra_n = std::min<size_t>(cul_n - 7u, 25u);
  for (size_t i = 0; i < extra_n; ++i) {
    save_slot(&g_extra_culture_chars[i][0], stream);
  }
}

void HookedLoadCultureCharTable(void* stream) {
  if (g_orig_load_culture_char_table) {
    g_orig_load_culture_char_table(stream);
  }
  const uint32_t cul_n = CultureCount();
  if (cul_n <= 7u) return;
  auto load_slot = GameFn<void (*)(void*, void*)>(addr::kFnLoadCultureCharSlot);
  const size_t extra_n = std::min<size_t>(cul_n - 7u, 25u);
  for (size_t i = 0; i < extra_n; ++i) {
    load_slot(&g_extra_culture_chars[i][0], stream);
  }
}

// ============================================================================
// 5a-extra. CHAR_TYPE Runtime Readers & Maintenance Loops (0..63 entries/fids)
// ============================================================================

void EnsureCharEntryConstructed(uint8_t* dst, bool& inited) {
  auto op_new_arr = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNewArray);
  if (!inited) {
    inited = true;
    std::memset(dst, 0, 0x68u);
    *reinterpret_cast<uint32_t*>(dst + 0x00u) = 0xCu;
    void* buf = op_new_arr(0xC0u);
    if (buf) std::memset(buf, 0, 0xC0u);
    *reinterpret_cast<void**>(dst + 0x08u) = buf;
    *reinterpret_cast<uint64_t*>(dst + 0x10u) = 8ULL;
    return;
  }
  // Already constructed in an earlier DB load: keep action array buffer & cap, reset count & tail.
  if (*reinterpret_cast<void**>(dst + 0x08u) == nullptr) {
    void* buf = op_new_arr(0xC0u);
    if (buf) std::memset(buf, 0, 0xC0u);
    *reinterpret_cast<void**>(dst + 0x08u) = buf;
    *reinterpret_cast<uint64_t*>(dst + 0x10u) = 8ULL;
  }
  *reinterpret_cast<uint32_t*>(dst + 0x00u) = 0xCu;
  *reinterpret_cast<uint32_t*>(dst + 0x14u) = 0u;
  std::memset(dst + 0x18u, 0, 0x50u);
}

void ClearSingleExtraCharEntry(uint8_t* dst, bool& inited) {
  if (!inited) return;
  auto hs_clear = GameFn<void (*)(void*)>(0x10023f1c0ULL);
  auto hs_dtor = GameFn<void (*)(void*)>(addr::kFnHashedStrDtor);
  auto op_del = GameFn<void (*)(void*)>(0x101a4c4c7ULL);
  auto* act_cnt = reinterpret_cast<uint32_t*>(dst + 0x14u);
  auto* act_vec = *reinterpret_cast<uint8_t**>(dst + 0x08u);
  if (act_vec && *act_cnt > 0u) {
    while (*act_cnt > 0u) {
      --(*act_cnt);
      void* rec = act_vec + static_cast<size_t>(*act_cnt) * 0x18u;
      hs_clear(rec);
      hs_dtor(rec);
    }
  }
  hs_clear(dst + 0x18u);
  hs_clear(dst + 0x28u);
  void* text_id = *reinterpret_cast<void**>(dst + 0x58u);
  if (text_id) {
    hs_dtor(text_id);
    op_del(text_id);
    *reinterpret_cast<void**>(dst + 0x58u) = nullptr;
  }
}

void HookedClearCharTypes() {
  uint32_t saved_cnt[12]{};
  auto* base = GamePtr<uint8_t>(addr::kCharTypes);
  for (size_t t = 0; t < 12u; ++t) {
    auto* cnt = reinterpret_cast<uint32_t*>(base + t * 0xDE0u + 0xDA8u);
    saved_cnt[t] = *cnt;
    if (*cnt > 31u) *cnt = 31u;
  }
  if (g_orig_clear_char_types) {
    g_orig_clear_char_types();
  }
  for (size_t t = 0; t < 12u; ++t) {
    if (saved_cnt[t] > 31u) {
      const size_t extra = std::min<size_t>(saved_cnt[t] - 31u, 33u);
      for (size_t i = 0; i < extra; ++i) {
        ClearSingleExtraCharEntry(&g_extra_char_entries[t][i][0],
                                  g_extra_char_entries_inited[t][i]);
      }
    }
    *reinterpret_cast<uint32_t*>(base + t * 0xDE0u + 0xDA8u) = 0u;
  }
  std::memset(g_extra_char_faction_ptrs, 0, sizeof(g_extra_char_faction_ptrs));
}

uint8_t HookedValidateCharActions() {
  uint32_t saved_cnt[12]{};
  auto* base = GamePtr<uint8_t>(addr::kCharTypes);
  for (size_t t = 0; t < 12u; ++t) {
    auto* cnt = reinterpret_cast<uint32_t*>(base + t * 0xDE0u + 0xDA8u);
    saved_cnt[t] = *cnt;
    if (*cnt > 31u) *cnt = 31u;
  }
  const uint8_t ok = g_orig_validate_char_actions ? g_orig_validate_char_actions() : 1u;
  auto lookup_act = GameFn<void* (*)(void*)>(addr::kFnCharValidActionCheck);
  for (size_t t = 0; t < 12u; ++t) {
    if (saved_cnt[t] > 31u) {
      const size_t extra = std::min<size_t>(saved_cnt[t] - 31u, 33u);
      for (size_t i = 0; i < extra; ++i) {
        if (!g_extra_char_entries_inited[t][i]) continue;
        uint8_t* dst = &g_extra_char_entries[t][i][0];
        uint8_t* vec = *reinterpret_cast<uint8_t**>(dst + 0x08u);
        const uint32_t acnt = *reinterpret_cast<uint32_t*>(dst + 0x14u);
        if (acnt == 0u || !vec) continue;
        for (uint32_t k = 0; k < acnt; ++k) {
          void* rec = vec + static_cast<size_t>(k) * 0x18u;
          void* mdl = lookup_act(rec);
          *reinterpret_cast<void**>(static_cast<char*>(rec) + 0x10u) = mdl;
          if (!mdl) {
            const char* name = *reinterpret_cast<const char* const*>(rec);
            std::fprintf(stderr,
                         "[ironcrown-feral][limits] ValidateCharActions: unresolved model '%s' "
                         "(type=%zu extra_idx=%zu slot=%u)\n",
                         name ? name : "<null>", t, i, k);
          }
        }
      }
    }
    *reinterpret_cast<uint32_t*>(base + t * 0xDE0u + 0xDA8u) = saved_cnt[t];
  }
  return ok;
}

uint8_t HookedResolveCharEntryLocs() {
  uint32_t saved_cnt[12]{};
  auto* base = GamePtr<uint8_t>(addr::kCharTypes);
  for (size_t t = 0; t < 12u; ++t) {
    auto* cnt = reinterpret_cast<uint32_t*>(base + t * 0xDE0u + 0xDA8u);
    saved_cnt[t] = *cnt;
    if (*cnt > 31u) *cnt = 31u;
  }
  const uint8_t ok = g_orig_resolve_char_locs ? g_orig_resolve_char_locs() : 1u;
  auto resolve_idx = GameFn<int32_t (*)(void*)>(addr::kFnResolveLocStrIdx);
  auto resolve_ptr = GameFn<void* (*)(int32_t)>(addr::kFnResolveLocStrPtr);
  for (size_t t = 0; t < 12u; ++t) {
    if (saved_cnt[t] > 31u) {
      const size_t extra = std::min<size_t>(saved_cnt[t] - 31u, 33u);
      for (size_t i = 0; i < extra; ++i) {
        if (!g_extra_char_entries_inited[t][i]) continue;
        uint8_t* dst = &g_extra_char_entries[t][i][0];
        void* text_id = *reinterpret_cast<void**>(dst + 0x58u);
        if (!text_id) continue;
        const int32_t lidx = resolve_idx(text_id);
        if (lidx >= 0) {
          *reinterpret_cast<void**>(static_cast<char*>(text_id) + 0x18u) = resolve_ptr(lidx);
          *reinterpret_cast<int32_t*>(static_cast<char*>(text_id) + 0x10u) = lidx;
        }
      }
    }
    *reinterpret_cast<uint32_t*>(base + t * 0xDE0u + 0xDA8u) = saved_cnt[t];
  }
  return ok;
}

void HookedResetCharEntryCounters() {
  uint32_t saved_cnt[12]{};
  auto* base = GamePtr<uint8_t>(addr::kCharTypes);
  for (size_t t = 0; t < 12u; ++t) {
    auto* cnt = reinterpret_cast<uint32_t*>(base + t * 0xDE0u + 0xDA8u);
    saved_cnt[t] = *cnt;
    if (*cnt > 31u) *cnt = 31u;
  }
  if (g_orig_reset_char_counters) {
    g_orig_reset_char_counters();
  }
  for (size_t t = 0; t < 12u; ++t) {
    if (saved_cnt[t] > 31u) {
      const size_t extra = std::min<size_t>(saved_cnt[t] - 31u, 33u);
      for (size_t i = 0; i < extra; ++i) {
        if (!g_extra_char_entries_inited[t][i]) continue;
        uint8_t* dst = &g_extra_char_entries[t][i][0];
        uint8_t* vec = *reinterpret_cast<uint8_t**>(dst + 0x08u);
        const uint32_t acnt = *reinterpret_cast<uint32_t*>(dst + 0x14u);
        for (uint32_t k = 0; k < acnt && vec; ++k) {
          *reinterpret_cast<uint64_t*>(vec + static_cast<size_t>(k) * 0x18u + 0x10u) = 0ULL;
        }
      }
    }
    *reinterpret_cast<uint32_t*>(base + t * 0xDE0u + 0xDA8u) = saved_cnt[t];
  }
}

// ============================================================================
// 5b. descr_names 64-Faction Readers & Load Reshuffle
// ============================================================================

NameVec* GetNameVec(uint32_t cat, uint32_t fid) {
  if (cat >= 3u) return nullptr;
  if (fid < 31u) {
    return reinterpret_cast<NameVec*>(GamePtr<uint8_t>(addr::kDescrNamesTable) +
                                      static_cast<size_t>(cat) * 0x3E0u +
                                      static_cast<size_t>(fid) * 0x20u);
  }
  if (fid < 64u) {
    EnsureExtraNamesInit();
    return &g_extra_names[cat][fid - 31u];
  }
  return nullptr;
}

void HookedDescrNamesLoad() {
  g_orig_descr_names_load();
  auto reshuffle = GameFn<void (*)(void*)>(addr::kFnDescrNamesReshuffle);
  for (size_t c = 0; c < 3u; ++c) {
    for (size_t f = 0; f < 33u; ++f) {
      if (g_extra_names[c][f].count > 0u) {
        reshuffle(&g_extra_names[c][f]);
      }
    }
  }
}

void HookedDescrNamesInitCampaignPools() {
  if (g_orig_descr_names_init_pools) {
    g_orig_descr_names_init_pools();
  }
  EnsureExtraNamesInit();
  auto reshuffle = GameFn<void (*)(void*)>(addr::kFnDescrNamesReshuffle);
  for (size_t c = 0; c < 3u; ++c) {
    for (size_t f = 0; f < 33u; ++f) {
      if (g_extra_names[c][f].count > 0u) {
        reshuffle(&g_extra_names[c][f]);
      }
    }
  }
}

void HookedDescrNamesGetRandomName(void* /*unused*/, uint32_t fid, uint8_t is_male,
                                   int32_t* out_first, int32_t* out_surname) {
  const uint32_t cat = static_cast<uint32_t>(is_male ^ 1u);
  auto reshuffle = GameFn<void (*)(void*)>(addr::kFnDescrNamesReshuffle);
  int32_t first_idx = -1;
  NameVec* v1 = GetNameVec(cat, fid);
  if (v1 && v1->count > 0u) {
    if (static_cast<int32_t>(v1->shuffle_cnt) <= 0 || !v1->shuffle) {
      reshuffle(v1);
    }
    if (v1->shuffle && static_cast<int32_t>(v1->shuffle_cnt) > 0) {
      v1->shuffle_cnt -= 1u;
      first_idx = static_cast<int32_t>(v1->shuffle[v1->shuffle_cnt]);
    }
  }
  if (out_first) *out_first = first_idx;

  int32_t sur_idx = -1;
  NameVec* v2 = GetNameVec(2u, fid);
  if (v2 && v2->count > 0u) {
    if (static_cast<int32_t>(v2->shuffle_cnt) <= 0 || !v2->shuffle) {
      reshuffle(v2);
    }
    if (v2->shuffle && static_cast<int32_t>(v2->shuffle_cnt) > 0) {
      v2->shuffle_cnt -= 1u;
      sur_idx = static_cast<int32_t>(v2->shuffle[v2->shuffle_cnt]);
    }
  }
  if (out_surname) *out_surname = sur_idx;
}

void HookedDescrNamesLoadSaveState(void* stream) {
  if (g_orig_descr_names_load_save) {
    g_orig_descr_names_load_save(stream);
  }
  if (!mfmtw::qol::GetConfig().extended_factions && FactionCount() <= 31u) return;
  if (!stream) return;
  EnsureExtraNamesInit();
  void* io = *reinterpret_cast<void* const*>(static_cast<const char*>(stream) + 0x08u);
  void** vt = io ? *reinterpret_cast<void***>(io) : nullptr;
  auto read_u32 = [&](uint32_t* out) {
    if (!io || !vt || !vt[0x38 / 8]) return;
    reinterpret_cast<void (*)(void*, void*, size_t)>(vt[0x38 / 8])(io, out, 4u);
  };
  auto op_new_arr = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNewArray);
  auto op_del_arr = GameFn<void (*)(void*)>(0x101a4c4c1ULL);
  auto reshuffle = GameFn<void (*)(void*)>(addr::kFnDescrNamesReshuffle);
  for (size_t c = 0; c < 3u; ++c) {
    for (size_t f = 0; f < 33u; ++f) {
      NameVec& v = g_extra_names[c][f];
      uint32_t saved_cnt = 0u;
      read_u32(&saved_cnt);
      if (saved_cnt == v.count) {
        if (v.shuffle) {
          op_del_arr(v.shuffle);
          v.shuffle = nullptr;
        }
        if (saved_cnt > 0u) {
          v.shuffle = static_cast<uint32_t*>(op_new_arr(static_cast<size_t>(saved_cnt) * 4u));
          uint32_t sh_cnt = 0u;
          read_u32(&sh_cnt);
          v.shuffle_cnt = sh_cnt;
          for (uint32_t i = 0; i < saved_cnt; ++i) {
            uint32_t val = 0u;
            read_u32(&val);
            if (v.shuffle) v.shuffle[i] = val;
          }
        } else {
          uint32_t dummy = 0u;
          read_u32(&dummy);
          v.shuffle_cnt = dummy;
        }
      } else {
        uint32_t dummy = 0u;
        read_u32(&dummy);
        for (uint32_t i = 0; i < saved_cnt; ++i) {
          read_u32(&dummy);
        }
        if (v.count > 0u) reshuffle(&v);
      }
    }
  }
}

void HookedDescrNamesSaveSaveState(void* stream) {
  if (g_orig_descr_names_save_save) {
    g_orig_descr_names_save_save(stream);
  }
  if (!mfmtw::qol::GetConfig().extended_factions && FactionCount() <= 31u) return;
  if (!stream) return;
  EnsureExtraNamesInit();
  auto write_u32 = [&](uint32_t val) {
    GameFn<void (*)(void*, const void*, size_t)>(addr::kFnStreamWriteBytes)(stream, &val, 4u);
  };
  for (size_t c = 0; c < 3u; ++c) {
    for (size_t f = 0; f < 33u; ++f) {
      const NameVec& v = g_extra_names[c][f];
      write_u32(v.count);
      write_u32(v.shuffle_cnt);
      if (v.count > 0u && v.shuffle) {
        for (uint32_t i = 0; i < v.count; ++i) {
          write_u32(v.shuffle[i]);
        }
      }
    }
  }
}

void* HookedDescrNamesLookupByStr(uint32_t cat, uint32_t fid, const char* cstr) {
  if (fid < 31u) {
    return g_orig_descr_names_lookup_by_str(cat, fid, cstr);
  }
  if (!cstr || cstr[0] == '\0') return nullptr;
  NameVec* v = GetNameVec(cat, fid);
  if (!v || v->count == 0u) return nullptr;
  std::string norm(cstr);
  for (char& ch : norm) {
    if (ch == ' ') ch = '_';
  }
  HashedString16 hs{};
  GameFn<void (*)(void*, const char*)>(addr::kFnHashedStrAssignCstr)(&hs, norm.c_str());
  void* res = GameFn<void* (*)(void*, const void*)>(addr::kFnDescrNamesVecFind)(v, &hs);
  GameFn<void (*)(void*)>(addr::kFnHashedStrDtor)(&hs);
  return res;
}

void* HookedDescrNamesGetAndConsume(uint32_t cat, uint32_t fid, int32_t name_idx) {
  NameVec* v = GetNameVec(cat, fid);
  if (!v || name_idx < 0 || static_cast<uint32_t>(name_idx) >= v->count || !v->data) {
    return nullptr;
  }
  if (!v->shuffle) {
    GameFn<void (*)(void*)>(addr::kFnDescrNamesReshuffle)(v);
  }
  if (v->shuffle) {
    const uint32_t count = v->count;
    const uint32_t target = static_cast<uint32_t>(name_idx);
    uint32_t found = count;
    for (uint32_t i = 0; i < count; ++i) {
      if (v->shuffle[i] == target) {
        found = i;
        break;
      }
    }
    if (found < count) {
      for (uint32_t j = found; j + 1u < count; ++j) {
        v->shuffle[j] = v->shuffle[j + 1u];
      }
      v->shuffle[count - 1u] = target;
      const int32_t old_cnt = static_cast<int32_t>(v->shuffle_cnt);
      if (old_cnt >= static_cast<int32_t>(found)) {
        v->shuffle_cnt = static_cast<uint32_t>(old_cnt - 1);
        if (old_cnt <= 0) {
          GameFn<void (*)(void*)>(addr::kFnDescrNamesReshuffle)(v);
        }
      }
    }
  }
  return v->data[name_idx] ? reinterpret_cast<void* const*>(v->data[name_idx])[2] : nullptr;
}

void* HookedDescrNamesGetLocStr(uint32_t cat, uint32_t fid, int32_t name_idx) {
  NameVec* v = GetNameVec(cat, fid);
  if (!v || name_idx < 0 || static_cast<uint32_t>(name_idx) >= v->count || !v->data ||
      !v->data[name_idx]) {
    return nullptr;
  }
  return *reinterpret_cast<void* const*>(v->data[name_idx]);
}

int32_t HookedDescrNamesLookupByWide(uint32_t cat, uint32_t fid, const void* wide_str) {
  if (fid < 31u) {
    return g_orig_descr_names_lookup_by_wide(cat, fid, wide_str);
  }
  if (!wide_str) return -1;
  NameVec* v = GetNameVec(cat, fid);
  if (!v || v->count == 0u || !v->data) return -1;
  auto wide_eq = GameFn<uint8_t (*)(const void*, const void*)>(addr::kFnUiWideStrEq);
  for (uint32_t i = 0; i < v->count; ++i) {
    const void* w =
        v->data[i] ? reinterpret_cast<const void* const*>(v->data[i])[2] : nullptr;
    if (w && wide_eq(w, wide_str) != 0u) {
      return static_cast<int32_t>(i);
    }
  }
  return -1;
}

int32_t HookedDescrNamesLookupByHashed(uint32_t cat, uint32_t fid, const HashedString16* hs) {
  NameVec* v = GetNameVec(cat, fid);
  if (!v || v->count == 0u || !v->data || !hs || !hs->str || hs->str[0] == '\0') {
    return -1;
  }
  for (uint32_t i = 0; i < v->count; ++i) {
    const auto* e = reinterpret_cast<const HashedString16*>(v->data[i]);
    if (e && e->str && e->str[0] != '\0' && e->hash == hs->hash &&
        std::strcmp(e->str, hs->str) == 0) {
      return static_cast<int32_t>(i);
    }
  }
  return -1;
}

uint32_t HookedDescrNamesGetCount(uint32_t cat, uint32_t fid) {
  NameVec* v = GetNameVec(cat, fid);
  return v ? v->count : 0u;
}

// ============================================================================
// 6. descr_sm_resources ("livestock" + extras 29..31)
// ============================================================================

// The stock lookup (0x100836650) receives a pointer straight into the lexer buffer, e.g.
// "gold\r\ntrade_value ..." - the token is NOT NUL-terminated. Feral's comparator (0x1002410d0)
// matches the literal and then accepts any delimiter. Mirror that: a token ends at NUL, tab, CR,
// LF, space, ',' or ';'. (Using a NUL-terminated compare made "gold"/"silver" unknown, they were
// registered as extras 30/31 and "fish" then failed -> "dont recognise this resource type".)
bool IsResTokenDelim(char c) {
  return c == '\0' || c == '\t' || c == '\n' || c == '\r' || c == ' ' || c == ',' || c == ';';
}

bool ResTokenEqCI(const char* token, const char* literal) {
  if (!token || !literal) return false;
  size_t i = 0;
  for (; literal[i]; ++i) {
    if (IsResTokenDelim(token[i]) ||
        std::tolower(static_cast<unsigned char>(token[i])) !=
            std::tolower(static_cast<unsigned char>(literal[i]))) {
      return false;
    }
  }
  return IsResTokenDelim(token[i]);
}

std::string ResTokenToString(const char* token) {
  std::string out;
  if (!token) return out;
  for (size_t i = 0; i < 64 && !IsResTokenDelim(token[i]); ++i) out.push_back(token[i]);
  return out;
}

// ---------------------------------------------------------------------------------------------
// Resource ids >= 28 are ALSO strat-map object kinds: every tile object reports a kind through
// vfunc +0x28, and a resource object reports its resource id (base 0x100074760 returns +0x48).
// The tile walkers branch on kind 0x1c/0x1d/0x1e/... (character, army, fort, ...) and then call
// the matching as_X() vfunc, which the resource base class answers with NULL - so a "livestock"
// resource object (id 29 = 0x1d) crashed campaign setup in 0x10051e2d9 (TESTWUP imperial and
// custom campaigns). ~20 sites per kind dispatch like this, so instead keep every resource that
// is actually PLACED on a map below 28: each extended resource borrows the id of a stock resource
// that no descr_strat.txt of the mod places (e.g. "generic"), and that stock name moves to the
// extended slots 29..31 instead (it is never instantiated on the map, so its kind is harmless).
// The swap is total - descr_sm_resources data, descr_strat placements and EDB "resource X"
// requirements all resolve through this one lookup - so livestock keeps its own model, value
// and building requirements. Falls back to the old ids (29..31) only if no stock id is free.
// ---------------------------------------------------------------------------------------------
struct ResAlias {
  std::string name;  // extended resource name (lower case)
  uint32_t id;       // borrowed stock id
};
struct ResAliasPlan {
  bool built = false;
  std::vector<ResAlias> aliases;      // extended name -> stock id
  std::vector<std::string> demoted;   // stock names that now live in the extended slots
  bool livestock_aliased = false;
};
ResAliasPlan g_res_plan;

constexpr const char* kStockResNames[28] = {
    "gold",   "silver",   "fish",  "furs",      "grain",   "timber", "iron",   "ivory",
    "wine",   "slaves",   "chocolate", "marble", "textiles", "dyes",  "tobacco", "silk",
    "sugar",  "sulfur",   "tin",   "spices",    "cotton",  "amber",  "coal",   "wool",
    "elephants", "camels", "dogs", "generic"};

std::string LowerAscii(std::string v) {
  for (auto& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return v;
}

int StockResId(const std::string& lname) {
  if (lname == "fine_timber") return 5;
  for (int i = 0; i < 28; ++i) {
    if (lname == kStockResNames[i]) return i;
  }
  return -1;
}

std::optional<std::filesystem::path> FindChildCI(const std::filesystem::path& dir,
                                                 const std::string& lname) {
  std::error_code ec;
  for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
    if (LowerAscii(e.path().filename().string()) == lname) return e.path();
  }
  return std::nullopt;
}

void ScanPlacedResources(const std::filesystem::path& file, std::set<std::string>& placed) {
  std::ifstream in(file, std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    size_t i = line.find_first_not_of(" \t");
    if (i == std::string::npos || line.compare(i, 8, "resource") != 0) continue;
    i += 8;
    if (i >= line.size() || (line[i] != ' ' && line[i] != '\t')) continue;
    i = line.find_first_not_of(" \t", i);
    if (i == std::string::npos) continue;
    size_t j = i;
    while (j < line.size() && (std::isalnum(static_cast<unsigned char>(line[j])) || line[j] == '_')) ++j;
    if (j > i) placed.insert(LowerAscii(line.substr(i, j - i)));
  }
}

void EnsureResAliasPlan() {
  if (g_res_plan.built) return;
  g_res_plan.built = true;
  const char* mod = std::getenv("MFMTW_MOD_DIR");
  if (!mod || !*mod) return;
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path data = fs::path(mod) / "data";
  auto res_file = FindChildCI(data, "descr_sm_resources.txt");
  if (!res_file) return;

  std::vector<std::string> extras;
  std::set<std::string> defined;
  {
    std::ifstream in(*res_file, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
      size_t i = line.find_first_not_of(" \t");
      if (i == std::string::npos || line.compare(i, 4, "type") != 0) continue;
      i += 4;
      if (i >= line.size() || (line[i] != ' ' && line[i] != '\t')) continue;
      i = line.find_first_not_of(" \t", i);
      if (i == std::string::npos) continue;
      size_t j = i;
      while (j < line.size() && (std::isalnum(static_cast<unsigned char>(line[j])) || line[j] == '_')) ++j;
      const std::string n = LowerAscii(line.substr(i, j - i));
      if (n.empty() || !defined.insert(n).second) continue;
      if (StockResId(n) < 0) extras.push_back(n);
    }
  }
  if (extras.empty()) return;

  std::set<std::string> placed;
  if (auto world = FindChildCI(data, "world")) {
    for (fs::recursive_directory_iterator it(*world, fs::directory_options::follow_directory_symlink |
                                                         fs::directory_options::skip_permission_denied,
                                             ec),
         end;
         it != end; it.increment(ec)) {
      if (ec) break;
      if (LowerAscii(it->path().filename().string()) == "descr_strat.txt") {
        ScanPlacedResources(it->path(), placed);
      }
    }
  }

  // Donor stock ids: never placed on any campaign map. Prefer "generic" (27), then the highest ids.
  std::vector<int> donors;
  for (int id = 27; id >= 0; --id) {
    bool used = placed.count(kStockResNames[id]) != 0;
    if (id == 5) used = used || placed.count("fine_timber") != 0;
    if (!used) donors.push_back(id);
  }
  size_t k = 0;
  for (const auto& e : extras) {
    if (k >= donors.size() || g_res_plan.demoted.size() >= 3u) break;
    const int d = donors[k++];
    g_res_plan.aliases.push_back({e, static_cast<uint32_t>(d)});
    g_res_plan.demoted.emplace_back(kStockResNames[d]);
    if (d == 5) g_res_plan.demoted.emplace_back("fine_timber");
    if (e == "livestock") g_res_plan.livestock_aliased = true;
    std::fprintf(stderr,
                 "[ironcrown-feral][limits] resource '%s' uses unplaced stock id %d ('%s'); "
                 "'%s' moves to the extended slots\n",
                 e.c_str(), d, kStockResNames[d], kStockResNames[d]);
  }
}

uint32_t HookedLookupResourceTypeIdx(const char* name) {
  if (!name) return 28u;
  EnsureResAliasPlan();
  for (const auto& a : g_res_plan.aliases) {
    if (ResTokenEqCI(name, a.name.c_str())) return a.id;
  }
  bool demoted = false;
  for (const auto& d : g_res_plan.demoted) {
    if (ResTokenEqCI(name, d.c_str())) {
      demoted = true;
      break;
    }
  }
  if (!demoted) {
    struct ResNameId {
      const char* name;
      uint32_t id;
    };
    static constexpr ResNameId kStock[] = {
        {"gold", 0u},        {"silver", 1u},      {"fish", 2u},      {"furs", 3u},
        {"grain", 4u},       {"fine_timber", 5u}, {"timber", 5u},    {"iron", 6u},
        {"ivory", 7u},       {"wine", 8u},        {"slaves", 9u},    {"chocolate", 10u},
        {"marble", 11u},     {"textiles", 12u},   {"dyes", 13u},     {"tobacco", 14u},
        {"silk", 15u},       {"sugar", 16u},      {"sulfur", 17u},   {"tin", 18u},
        {"spices", 19u},     {"cotton", 20u},     {"amber", 21u},    {"coal", 22u},
        {"wool", 23u},       {"elephants", 24u},  {"camels", 25u},   {"dogs", 26u},
        {"generic", 27u},
    };
    for (const auto& r : kStock) {
      if (ResTokenEqCI(name, r.name)) return r.id;
    }
    if (!g_res_plan.livestock_aliased && ResTokenEqCI(name, "livestock")) return 29u;
  }
  // Extended slots: 30..31 (29 is livestock's) or 29..31 when livestock borrowed a stock id.
  const uint32_t base = g_res_plan.livestock_aliased ? 29u : 30u;
  for (size_t i = 0; i < g_extra_res_names.size(); ++i) {
    if (ResTokenEqCI(name, g_extra_res_names[i].c_str())) {
      return static_cast<uint32_t>(base + i);
    }
  }
  const uint64_t ret_va =
      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide());
  if (ret_va >= 0x100232cc0ULL && ret_va <= 0x100233300ULL &&
      base + g_extra_res_names.size() < 32u) {
    std::string token = ResTokenToString(name);
    if (token.empty()) return 28u;
    g_extra_res_names.emplace_back(std::move(token));
    return static_cast<uint32_t>(base + g_extra_res_names.size() - 1u);
  }
  return 28u;
}

void* HookedResCreateByName(const char* const* hs_ptr, uint32_t param2) {
  if (!hs_ptr || !*hs_ptr) return nullptr;
  const char* name = *hs_ptr;
  const uint32_t hash = *reinterpret_cast<const uint32_t*>(reinterpret_cast<const char*>(hs_ptr) + 8u);
  auto create_obj = [&](uint8_t* slot, uint32_t idx) -> void* {
    const char* sname = *reinterpret_cast<const char* const*>(slot);
    const uint32_t real_id = HookedLookupResourceTypeIdx(sname);
    void* obj = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNew)(0x50u);
    if (!obj) return nullptr;
    GameFn<void (*)(void*, uint32_t, uint32_t)>(addr::kFnResourceObjCtor)(obj, real_id, param2);
    *reinterpret_cast<void**>(static_cast<char*>(obj) + 0x30u) = slot + 0x18u;
    *reinterpret_cast<uint32_t*>(slot + 0x30u) = idx;
    return obj;
  };
  for (uint32_t idx = 0; idx < 32u; ++idx) {
    if (idx == 28u) continue;
    uint8_t* slot = GetResourceSlot(idx);
    const char* sname = *reinterpret_cast<const char* const*>(slot);
    const uint32_t shash = *reinterpret_cast<const uint32_t*>(slot + 8u);
    if (!sname || sname[0] == '\0' || shash != hash) continue;
    if (std::strcmp(sname, name) == 0) {
      return create_obj(slot, idx);
    }
  }
  return nullptr;
}

void* HookedResCreateByIdx(uint32_t idx, uint32_t param2) {
  uint8_t* slot = GetResourceSlot(idx);
  const char* sname = *reinterpret_cast<const char* const*>(slot);
  const uint32_t real_id = HookedLookupResourceTypeIdx(sname);
  void* obj = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNew)(0x50u);
  if (!obj) return nullptr;
  GameFn<void (*)(void*, uint32_t, uint32_t)>(addr::kFnResourceObjCtor)(obj, real_id, param2);
  *reinterpret_cast<void**>(static_cast<char*>(obj) + 0x30u) = slot + 0x18u;
  *reinterpret_cast<uint32_t*>(slot + 0x30u) = idx;
  return obj;
}

void* HookedResGetIcon(uint32_t idx) {
  return GetResourceSlot(idx) + 0x38u;
}

uint8_t HookedResHasEntry(uint32_t idx) {
  return *reinterpret_cast<void* const*>(GetResourceSlot(idx)) != nullptr ? 1u : 0u;
}

uint8_t HookedLoadResourceModels() {
  const uint8_t ok = g_orig_load_resource_models ? g_orig_load_resource_models() : 1u;
  auto load_cas = GameFn<void* (*)(const char*, uint32_t, int32_t, int32_t, int32_t, int32_t)>(
      addr::kFnLoadCasResourceModel);
  for (uint32_t idx = 29u; idx < 32u; ++idx) {
    uint8_t* slot = GetResourceSlot(idx);
    const char* model_path = *reinterpret_cast<const char* const*>(slot + 0x20u);
    if (model_path && model_path[0] != '\0') {
      void* model = load_cas(model_path, 0x91Cu, 2, 1, 1, 1);
      *reinterpret_cast<void**>(slot + 0x18u) = model;
    }
  }
  return ok;
}

uint8_t HookedParseStratMask(void* lexer, void* ctx, void* name, uint32_t* mask_out,
                             uint8_t required) {
  const uint64_t saved_acc = g_strat_mask_accum64;
  g_strat_mask_accum64 = 0ULL;
  const uint8_t ok =
      g_orig_parse_strat_mask ? g_orig_parse_strat_mask(lexer, ctx, name, mask_out, required) : 0u;
  uint64_t combined = g_strat_mask_accum64;
  if (mask_out) {
    combined |= static_cast<uint64_t>(*mask_out);
    SetFactionMask64(mask_out, combined);
    if (ok && IsExtendedFactionsActive()) {
      const auto caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide();
      RecordCampaignHeaderMask(caller, combined);
    }
  }
  g_strat_mask_accum64 = saved_acc;
  return ok;
}

// ============================================================================
// 7. C Helpers & Naked Assembly Stubs for Mid-Function Patches
// ============================================================================

extern "C" {

__attribute__((used)) void MfmtwEdbAddHiddenResource(void* bdb, void* lexer) {
  const char* tok = GameFn<const char* (*)(void*)>(addr::kFnLexerGetToken)(lexer);
  auto assign_cstr = GameFn<void (*)(void*, const char*)>(addr::kFnHashedStrAssignCstr);
  auto* count_ptr = reinterpret_cast<uint32_t*>(static_cast<char*>(bdb) + 0x400u);
  if (*count_ptr < 64u) {
    const uint32_t idx = (*count_ptr)++;
    assign_cstr(static_cast<char*>(bdb) + static_cast<size_t>(idx) * 16u, tok);
  } else if (g_extra_hidden_res.size() < 192u) {
    g_extra_hidden_res.emplace_back();
    assign_cstr(&g_extra_hidden_res.back(), tok);
  }
  GameFn<void (*)(void*)>(addr::kFnLexerAdvance)(lexer);
}

__attribute__((used)) void MfmtwRegionSetHiddenRes(void* region_desc, int32_t idx) {
  if (!region_desc || idx < 0) return;
  const uintptr_t desc_addr = reinterpret_cast<uintptr_t>(region_desc);
  const uintptr_t bitfield_base = desc_addr + 0x68u;
  const uint32_t uidx = static_cast<uint32_t>(idx);
  // descr_regions is parsed region by region in ascending order, once per campaign start or
  // load. A lower region id than the last one seen means a new parse: drop the previous
  // campaign's extended bits (a region's tags can differ between campaigns), otherwise they
  // leaked into the next campaign of the same session (HookedBuildingDbClear runs only at exit).
  static uint32_t s_last_region_id = 0;
  const uintptr_t arr_base = GetLiveRegionsDbBase();
  uint32_t region_id = 0xffffffffu;
  if (arr_base != 0 && desc_addr >= arr_base) {
    region_id = static_cast<uint32_t>((desc_addr - arr_base) / 0x88u);
    if (region_id < s_last_region_id && !g_region_extra_hidden_res.empty()) {
      g_region_extra_hidden_res.clear();
      std::fprintf(stderr, "[ironcrown-feral][limits] new descr_regions parse: cleared "
                           "extended hidden resources of the previous campaign\n");
    }
    s_last_region_id = region_id;
  }
  if (uidx < 64u) {
    auto* words = reinterpret_cast<uint32_t*>(bitfield_base);
    words[uidx >> 5] |= (1u << (uidx & 31u));
  } else if (uidx < 256u) {
    const char* name = *reinterpret_cast<const char* const*>(region_desc);
    if (!name || !*name) return;
    const uint32_t extra = uidx - 64u;
    auto& arr = g_region_extra_hidden_res[name];
    arr[extra >> 5] |= (1u << (extra & 31u));
  }
}

__attribute__((used)) void MfmtwEdbReadLevelsLoop(void* lexer, void* chain) {
  g_building_level_names.clear();
  auto has_more = GameFn<int32_t (*)(void*)>(addr::kFnLexerHasMoreOnLine);
  auto get_tok = GameFn<const char* (*)(void*)>(addr::kFnLexerGetToken);
  auto advance = GameFn<void (*)(void*)>(addr::kFnLexerAdvance);
  while (has_more(lexer) > 0 && g_building_level_names.size() < 256u) {
    const char* tok = get_tok(lexer);
    g_building_level_names.emplace_back(tok ? tok : "");
    advance(lexer);
  }
  *reinterpret_cast<uint32_t*>(static_cast<char*>(chain) + 0xF8u) =
      static_cast<uint32_t>(g_building_level_names.size());
}

__attribute__((used)) uint32_t MfmtwEdbCopyLevelsLoop(void* chain) {
  auto* levels = *reinterpret_cast<char* const*>(static_cast<const char*>(chain) + 0xE8u);
  const uint32_t n = *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u);
  const uint32_t count = std::min<uint32_t>(n, static_cast<uint32_t>(g_building_level_names.size()));
  auto assign_cstr = GameFn<void (*)(void*, const char*)>(addr::kFnHashedStrAssignCstr);
  for (uint32_t i = 0; i < count && levels; ++i) {
    assign_cstr(levels + static_cast<size_t>(i) * 0x4C8u, g_building_level_names[i].c_str());
  }
  return n;
}

__attribute__((used)) int64_t MfmtwCharEntryOffset(const uint32_t* entry_count_ptr,
                                                   const uint8_t* entries_base) {
  const uint32_t idx = entry_count_ptr ? *entry_count_ptr : 0u;
  if (idx < 31u) {
    return static_cast<int64_t>(idx) * 0x68LL;
  }
  const uintptr_t count_addr = reinterpret_cast<uintptr_t>(entry_count_ptr);
  const uintptr_t types_base = GameAddr(addr::kCharTypes);
  const size_t type_idx =
      (count_addr >= types_base + 0xDA8u) ? ((count_addr - types_base - 0xDA8u) / 0xDE0u) : 12u;
  if (type_idx < 12u && idx < 64u) {
    uint8_t* dst = &g_extra_char_entries[type_idx][idx - 31u][0];
    EnsureCharEntryConstructed(dst, g_extra_char_entries_inited[type_idx][idx - 31u]);
    return static_cast<int64_t>(reinterpret_cast<intptr_t>(dst) -
                                reinterpret_cast<intptr_t>(entries_base));
  }
  EnsureCharEntryConstructed(&g_extra_char_entry_scratch[0], g_extra_char_scratch_inited);
  return static_cast<int64_t>(reinterpret_cast<intptr_t>(&g_extra_char_entry_scratch[0]) -
                              reinterpret_cast<intptr_t>(entries_base));
}

__attribute__((used)) void* MfmtwCharGetFactionPtr(const uint8_t* char_type_base, uint32_t fid) {
  if (!char_type_base) return nullptr;
  if (fid < 31u) {
    return *reinterpret_cast<void* const*>(char_type_base + 0x18u +
                                           static_cast<size_t>(fid) * 8u);
  }
  const uintptr_t base = reinterpret_cast<uintptr_t>(char_type_base);
  const uintptr_t types_base = GameAddr(addr::kCharTypes);
  if (fid < 64u && base >= types_base) {
    const size_t type_idx = (base - types_base) / 0xDE0u;
    if (type_idx < 12u) {
      return g_extra_char_faction_ptrs[type_idx][fid - 31u];
    }
  }
  return nullptr;
}

__attribute__((used)) int64_t MfmtwCharEntryR15Offset(const uint8_t* type_base,
                                                        uint32_t entry_idx) {
  if (entry_idx < 31u) {
    return static_cast<int64_t>(entry_idx) * 0x68LL;
  }
  const uintptr_t base = reinterpret_cast<uintptr_t>(type_base);
  const uintptr_t types_base = GameAddr(addr::kCharTypes);
  const size_t type_idx = (base >= types_base) ? ((base - types_base) / 0xDE0u) : 12u;
  const uint8_t* entry = (type_idx < 12u && entry_idx < 64u)
                             ? &g_extra_char_entries[type_idx][entry_idx - 31u][0]
                             : &g_extra_char_entry_scratch[0];
  return static_cast<int64_t>(reinterpret_cast<intptr_t>(entry) -
                              static_cast<intptr_t>(base) - 0x110LL);
}

__attribute__((used)) void MfmtwCharStoreFactionPtr(const uint8_t* entry_count_ptr,
                                                    void* entry_ptr, uint32_t fid) {
  if (fid < 31u) {
    auto* type_base = const_cast<uint8_t*>(entry_count_ptr) - 0xDA8u;
    *reinterpret_cast<void**>(type_base + 0x18u + static_cast<size_t>(fid) * 8u) = entry_ptr;
    return;
  }
  const uintptr_t count_addr = reinterpret_cast<uintptr_t>(entry_count_ptr);
  const uintptr_t types_base = GameAddr(addr::kCharTypes);
  const size_t type_idx =
      (count_addr >= types_base + 0xDA8u) ? ((count_addr - types_base - 0xDA8u) / 0xDE0u) : 12u;
  if (type_idx < 12u && fid < 64u) {
    g_extra_char_faction_ptrs[type_idx][fid - 31u] = entry_ptr;
  }
}

__attribute__((used)) void MfmtwBuildOptStore(uint32_t idx, void* chain) {
  if (g_tls_build_opt_chains.empty()) return;
  auto& vec = g_tls_build_opt_chains.back();
  if (idx >= vec.size()) {
    vec.resize(static_cast<size_t>(idx) + 1u, nullptr);
  }
  vec[idx] = chain;
}

__attribute__((used)) void* MfmtwBuildOptLoad(uint32_t idx) {
  if (g_tls_build_opt_chains.empty()) return nullptr;
  const auto& vec = g_tls_build_opt_chains.back();
  return (idx < vec.size()) ? vec[idx] : nullptr;
}

__attribute__((used)) void* MfmtwBrowserChainsPtr() {
  if (g_tls_browser_chains.empty()) return nullptr;
  return g_tls_browser_chains.back().data();
}

__attribute__((used)) void* MfmtwBrowserChainsLoad(uint32_t idx) {
  if (g_tls_browser_chains.empty()) return nullptr;
  const auto& vec = g_tls_browser_chains.back();
  return (idx < vec.size()) ? vec[idx] : nullptr;
}

__attribute__((used)) void* MfmtwResolveDescrNamesSlot(uint32_t cat, uint64_t fid1,
                                                       void** out_cat_base) {
  EnsureExtraNamesInit();
  const uint32_t safe_cat = std::min(cat, 2u);
  auto* cat_base = GamePtr<uint8_t>(addr::kDescrNamesTable) + static_cast<size_t>(safe_cat) * 0x3E0u;
  *out_cat_base = cat_base;
  if (cat < 3u && fid1 < 31u) {
    return cat_base + static_cast<size_t>(fid1) * 0x20u;
  }
  if (cat < 3u && fid1 >= 31u && fid1 < 64u) {
    return &g_extra_names[cat][fid1 - 31u];
  }
  return &g_extra_names_scratch;
}

__attribute__((used)) uint8_t MfmtwCheckRebelUnitOwned(uint64_t unit_idx, void** out_edu_db) {
  void* edu_db = GetLiveEduDbPtr();
  if (out_edu_db) *out_edu_db = edu_db;
  const uint32_t cap = g_edu_relocated ? kNewEduCap : 500u;
  if (!edu_db || unit_idx >= cap) return 0u;
  auto* entry =
      static_cast<char*>(edu_db) + 0x08u + static_cast<size_t>(unit_idx) * kEduEntryStride;
  const uint32_t slave_idx = *GamePtr<const uint8_t>(addr::kSlaveFactionIdx);
  return HookedEduIsOwnedByFaction(entry, slave_idx, 3u);
}

__attribute__((used)) int64_t MfmtwResourceOffsetForIdx(uint32_t idx) {
  if (idx < 28u) {
    return static_cast<int64_t>(idx) * 0x50LL;
  }
  uint8_t* slot = GetResourceSlot(idx);
  return static_cast<int64_t>(reinterpret_cast<intptr_t>(slot) -
                              static_cast<intptr_t>(GameAddr(addr::kResourceDb)));
}

__attribute__((naked)) void StubEdbAddHiddenResource() {
  __asm__ volatile(
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r13\n"
      "pushq %r14\n"
      "pushq %r15\n"
      "movq %rcx, %rdi\n"
      "movq %rbx, %rsi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwEdbAddHiddenResource\n"
      "movq %rbx, %rsp\n"
      "popq %r15\n"
      "popq %r14\n"
      "popq %r13\n"
      "popq %r12\n"
      "popq %rbx\n"
      "jmpq *_g_mfmtw_ret_hidden_res_loop(%rip)\n");
}

__attribute__((naked)) void StubRegionSetHiddenRes() {
  __asm__ volatile(
      "testl %eax, %eax\n"
      "js 1f\n"
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r13\n"
      "pushq %r14\n"
      "pushq %r15\n"
      "movq -0xb0(%rbp), %rdi\n"
      "movl %eax, %esi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwRegionSetHiddenRes\n"
      "movq %rbx, %rsp\n"
      "popq %r15\n"
      "popq %r14\n"
      "popq %r13\n"
      "popq %r12\n"
      "popq %rbx\n"
      "jmpq *_g_mfmtw_ret_region_ok(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_region_err(%rip)\n");
}

__attribute__((naked)) void StubEdbLevelsRead() {
  __asm__ volatile(
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r13\n"
      "pushq %r14\n"
      "pushq %r15\n"
      "movq %rbx, %rdi\n"
      "movq %r14, %rsi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwEdbReadLevelsLoop\n"
      "movq %rbx, %rsp\n"
      "popq %r15\n"
      "popq %r14\n"
      "popq %r13\n"
      "popq %r12\n"
      "popq %rbx\n"
      "jmpq *_g_mfmtw_ret_edb_levels_read(%rip)\n");
}

__attribute__((naked)) void StubEdbLevelsCopy() {
  __asm__ volatile(
      "cmpl $0, 0xf8(%r14)\n"
      "je 1f\n"
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r13\n"
      "pushq %r14\n"
      "pushq %r15\n"
      "movq %r14, %rdi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwEdbCopyLevelsLoop\n"
      "movq %rbx, %rsp\n"
      "popq %r15\n"
      "popq %r14\n"
      "popq %r13\n"
      "popq %r12\n"
      "popq %rbx\n"
      "jmpq *_g_mfmtw_ret_edb_levels_copy(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_edb_levels_zero(%rip)\n");
}

__attribute__((naked)) void StubCharEntryAlloc() {
  __asm__ volatile(
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r13\n"
      "pushq %r15\n"
      "movq %rbx, %rdi\n"
      "movq -0x80(%rbp), %rsi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwCharEntryOffset\n"
      "movq %rbx, %rsp\n"
      "popq %r15\n"
      "popq %r13\n"
      "popq %r12\n"
      "popq %rbx\n"
      "movq %rax, %rdx\n"
      "movq -0x80(%rbp), %rcx\n"
      "leaq (%rcx,%rdx), %r14\n"
      "jmpq *_g_mfmtw_ret_char_entry_alloc(%rip)\n");
}

__attribute__((naked)) void StubCharStoreFactionPtr() {
  __asm__ volatile(
      "cmpl $64, %eax\n"
      "jae 1f\n"
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r13\n"
      "pushq %r14\n"
      "pushq %r15\n"
      "movq -0xd0(%rbp), %rdi\n"
      "movq %r14, %rsi\n"
      "movl %eax, %edx\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwCharStoreFactionPtr\n"
      "movq %rbx, %rsp\n"
      "popq %r15\n"
      "popq %r14\n"
      "popq %r13\n"
      "popq %r12\n"
      "popq %rbx\n"
      "jmpq *_g_mfmtw_ret_char_fac_next(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_char_fac_err(%rip)\n");
}

__attribute__((naked)) void StubDescrNamesLookup() {
  __asm__ volatile(
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r15\n"
      "subq $8, %rsp\n"
      "movl -0x30(%rbp), %edi\n"
      "movq -0x90(%rbp), %rsi\n"
      "movq %rsp, %rdx\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwResolveDescrNamesSlot\n"
      "movq %rbx, %rsp\n"
      "movq (%rsp), %r14\n"
      "addq $8, %rsp\n"
      "movq %rax, %r13\n"
      "popq %r15\n"
      "popq %r12\n"
      "popq %rbx\n"
      "jmpq *_g_mfmtw_ret_descr_names(%rip)\n");
}

__attribute__((naked)) void StubResourceLoadLookup() {
  __asm__ volatile(
      "pushq %rax\n"
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r14\n"
      "pushq %r15\n"
      "movl %r14d, %edi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwResourceOffsetForIdx\n"
      "movq %rbx, %rsp\n"
      "movq %rax, %r13\n"
      "popq %r15\n"
      "popq %r14\n"
      "popq %r12\n"
      "popq %rbx\n"
      "popq %rax\n"
      "movq _g_mfmtw_res_db_base(%rip), %rcx\n"
      "leaq (%rcx,%r13), %rdi\n"
      "jmpq *_g_mfmtw_ret_res_load(%rip)\n");
}

__attribute__((naked)) void StubRebelEduCheck() {
  __asm__ volatile(
      "imulq $0x520, %rax, %r12\n"
      "pushq %rbx\n"
      "pushq %r13\n"
      "pushq %r14\n"
      "pushq %r15\n"
      "subq $8, %rsp\n"
      "movq %rax, %rdi\n"
      "movq %rsp, %rsi\n"
      "movq %rsp, %rbx\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwCheckRebelUnitOwned\n"
      "movq %rbx, %rsp\n"
      "movq (%rsp), %rcx\n"
      "addq $8, %rsp\n"
      "popq %r15\n"
      "popq %r14\n"
      "popq %r13\n"
      "popq %rbx\n"
      "testb %al, %al\n"
      "jz 1f\n"
      "movq %rcx, %rax\n"
      "jmpq *_g_mfmtw_ret_rebel_ok(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_rebel_fail(%rip)\n");
}

// ---------------------------------------------------------------------------------------------
// SETTLEMENT building container (SETTLEMENT+0x790): by_chain[128] at +0x000, list[128] at +0x400,
// count at +0x800. by_chain is indexed by BUILDING_CHAIN+0x18 (the chain's EDB index). TESTWUP has
// 198 chains, so chains 128..197 wrote into list[idx-128] (and reads returned list entries): a
// building of chain 129 (temple_undead_barrow) overwrote list[1] = the core castle of Druadach ->
// "has not been given a core building" + duplicate list entry -> double destroy SIGSEGV
// (2026-12-19 10:40, 0x100a4d8e0 <- 0x10069cd97), and missed HasChain/HasChainAtLevel (0x1001cbef0,
// 0x1001cbf10) read list[idx-128] == NULL for chains 192..197 so PopulateBuildOptions re-offered
// already-built buildings as unclickable transparent cards (and falsely hid unbuilt chains 128+).
// Fix: by_chain is only used for idx < 128; for idx >= 128 writes are dropped and reads scan the
// settlement's own list (stateless, never stale). All 14 by_chain accesses are patched (5 writes,
// 5 inline reads, 2 getters, HasChain, HasChainAtLevel), installed cross-mod for every mod.
// ---------------------------------------------------------------------------------------------
// In: rdi = container, esi = chain idx. Out: rax = building or 0. Preserves all other regs.
__attribute__((naked, used)) void MfmtwBldFindByChain() {
  __asm__ volatile(
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %r8\n"
      "movl 0x800(%rdi), %ecx\n"
      "cmpl $0x80, %ecx\n"
      "jbe 1f\n"
      "movl $0x80, %ecx\n"
      "1:\n"
      "xorl %edx, %edx\n"
      "2:\n"
      "cmpl %ecx, %edx\n"
      "jae 4f\n"
      "movq 0x400(%rdi,%rdx,8), %rax\n"
      "testq %rax, %rax\n"
      "je 3f\n"
      "movq 0x48(%rax), %r8\n"
      "testq %r8, %r8\n"
      "je 3f\n"
      "cmpl %esi, 0x18(%r8)\n"
      "je 5f\n"
      "3:\n"
      "incl %edx\n"
      "jmp 2b\n"
      "4:\n"
      "xorl %eax, %eax\n"
      "5:\n"
      "popq %r8\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "retq\n");
}

// 0x1001c9ec2 / 0x1001cb2c2: movq %rsi,(%rdi,%rax,8); movq 0x48(%rsi),%rax
__attribute__((naked)) void StubBldTblStoreRsi() {
  __asm__ volatile(
      "cmpq $0x80, %rax\n"
      "jae 1f\n"
      "movq %rsi, (%rdi,%rax,8)\n"
      "1:\n"
      "movq 0x48(%rsi), %rax\n"
      "retq\n");
}

// 0x1001cbffb: movq %rax,(%r14,%rcx,8); movq 0x48(%rax),%rcx
__attribute__((naked)) void StubBldTblStoreRaxR14() {
  __asm__ volatile(
      "cmpq $0x80, %rcx\n"
      "jae 1f\n"
      "movq %rax, (%r14,%rcx,8)\n"
      "1:\n"
      "movq 0x48(%rax), %rcx\n"
      "retq\n");
}

// 0x1001cb371 / 0x1001cb446: movq $0,(%rbx,%rcx,8)
__attribute__((naked)) void StubBldTblClearRbx() {
  __asm__ volatile(
      "cmpq $0x80, %rcx\n"
      "jae 1f\n"
      "movq $0x0, (%rbx,%rcx,8)\n"
      "1:\n"
      "retq\n");
}

// 0x1001cc883: movq 0x790(%rcx,%rax,8),%r12
__attribute__((naked)) void StubBldTblLoadR12() {
  __asm__ volatile(
      "cmpq $0x80, %rax\n"
      "jae 1f\n"
      "movq 0x790(%rcx,%rax,8), %r12\n"
      "retq\n"
      "1:\n"
      "pushq %rdi\n"
      "pushq %rsi\n"
      "pushq %rax\n"
      "leaq 0x790(%rcx), %rdi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwBldFindByChain\n"
      "movq %rax, %r12\n"
      "popq %rax\n"
      "popq %rsi\n"
      "popq %rdi\n"
      "retq\n");
}

// 0x1001cc8d9: cmpq $0,0x790(%rcx,%rdx,8)  (flags consumed by the following jne)
__attribute__((naked)) void StubBldTblTestRcxRdx() {
  __asm__ volatile(
      "cmpq $0x80, %rdx\n"
      "jae 1f\n"
      "cmpq $0x0, 0x790(%rcx,%rdx,8)\n"
      "retq\n"
      "1:\n"
      "pushq %rdi\n"
      "pushq %rsi\n"
      "pushq %rax\n"
      "leaq 0x790(%rcx), %rdi\n"
      "movl %edx, %esi\n"
      "callq _MfmtwBldFindByChain\n"
      "cmpq $0x0, %rax\n"
      "popq %rax\n"
      "popq %rsi\n"
      "popq %rdi\n"
      "retq\n");
}

// 0x1001ce71c / 0x1001ce74c: cmpq $0,0x790(%r12,%rax,8)  (flags consumed by the following je)
__attribute__((naked)) void StubBldTblTestR12Rax() {
  __asm__ volatile(
      "cmpq $0x80, %rax\n"
      "jae 1f\n"
      "cmpq $0x0, 0x790(%r12,%rax,8)\n"
      "retq\n"
      "1:\n"
      "pushq %rdi\n"
      "pushq %rsi\n"
      "pushq %rax\n"
      "leaq 0x790(%r12), %rdi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwBldFindByChain\n"
      "cmpq $0x0, %rax\n"
      "popq %rax\n"
      "popq %rsi\n"
      "popq %rdi\n"
      "retq\n");
}

// 0x1001ce8ce: movq 0x790(%r14,%rax,8),%r14
__attribute__((naked)) void StubBldTblLoadR14() {
  __asm__ volatile(
      "cmpq $0x80, %rax\n"
      "jae 1f\n"
      "movq 0x790(%r14,%rax,8), %r14\n"
      "retq\n"
      "1:\n"
      "pushq %rdi\n"
      "pushq %rsi\n"
      "pushq %rax\n"
      "leaq 0x790(%r14), %rdi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwBldFindByChain\n"
      "movq %rax, %r14\n"
      "popq %rax\n"
      "popq %rsi\n"
      "popq %rdi\n"
      "retq\n");
}

// Getters 0x1001c9e60 / 0x1001c9e70: patch "movq (%rdi,%rax,8),%rax; popq %rbp" (5 bytes) at +6.
// The stub returns the building in rax, restores the caller's rbp and drops its stack slot
// (= the replaced popq), then execution continues at the getter's own retq.
__attribute__((naked)) void StubBldGetByChain() {
  __asm__ volatile(
      "cmpq $0x80, %rax\n"
      "jae 1f\n"
      "movq (%rdi,%rax,8), %rax\n"
      "jmp 2f\n"
      "1:\n"
      "pushq %rsi\n"
      "movl %eax, %esi\n"
      "callq _MfmtwBldFindByChain\n"
      "popq %rsi\n"
      "2:\n"
      "movq 0x8(%rsp), %rbp\n"
      "retq $0x8\n");
}

__attribute__((naked)) void StubBuildOptStore() {
  // Replaces 0x100a4dbd7: movq %r13, -0x460(%rbp,%rax,8)
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushfq\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movl %eax, %edi\n"
      "movq %r13, %rsi\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwBuildOptStore\n"
      "leaq -80(%rbp), %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "popfq\n"
      "popq %rbp\n"
      "retq\n");
}

__attribute__((naked)) void StubBuildOptLoad() {
  // Replaces 0x100a4dc7c: movq -0x460(%rbp,%r13,8), %r15
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushfq\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movl %r13d, %edi\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwBuildOptLoad\n"
      "movq %rax, %r15\n"
      "leaq -80(%rbp), %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "popfq\n"
      "popq %rbp\n"
      "retq\n");
}

__attribute__((naked)) void StubBrowserChainsPtr() {
  // Replaces 0x1001cae2b: leaq -0x470(%rbp), %rdx
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushfq\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwBrowserChainsPtr\n"
      "movq %rax, -32(%rbp)\n"
      "leaq -80(%rbp), %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "popfq\n"
      "popq %rbp\n"
      "retq\n");
}

__attribute__((naked)) void StubBrowserChainsLoadRax() {
  // Replaces 0x1001cae70: movq -0x470(%rbp,%r13,8), %rax
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushfq\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movl %r13d, %edi\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwBrowserChainsLoad\n"
      "movq %rax, -16(%rbp)\n"
      "leaq -80(%rbp), %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "popfq\n"
      "popq %rbp\n"
      "retq\n");
}

__attribute__((naked)) void StubBrowserChainsLoadRdi() {
  // Replaces 0x1001cae96: movq -0x470(%rbp,%r13,8), %rdi
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushfq\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movl %r13d, %edi\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwBrowserChainsLoad\n"
      "movq %rax, -48(%rbp)\n"
      "leaq -80(%rbp), %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "popfq\n"
      "popq %rbp\n"
      "retq\n");
}

__attribute__((naked)) void StubBrowserChainsLoadRdx() {
  // Replaces 0x1001caf3a: movq -0x470(%rbp,%r13,8), %rdx
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushfq\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "movl %r13d, %edi\n"
      "andq $-16, %rsp\n"
      "callq _MfmtwBrowserChainsLoad\n"
      "movq %rax, -32(%rbp)\n"
      "leaq -80(%rbp), %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rax\n"
      "popfq\n"
      "popq %rbp\n"
      "retq\n");
}

__attribute__((used)) uint8_t MfmtwEduOwnsFid64(void* edu, uint32_t fid) {
  return (edu && fid != 0x1Fu && fid < 64u && IsEduOwnedByFaction64(edu, fid)) ? 1u : 0u;
}

__attribute__((used)) uint8_t MfmtwSettOwnsEdu64(void* edu, void* sett) {
  void* fac = sett ? *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270u)
                   : nullptr;
  const uint32_t fid =
      fac ? *reinterpret_cast<const uint32_t*>(static_cast<const char*>(fac) + 0x168u) : 0x1Fu;
  return MfmtwEduOwnsFid64(edu, fid);
}

__attribute__((used)) uint8_t MfmtwEduDbIdxOwnedByFac64(void* edu_db, uint64_t idx, void* fac) {
  if (!edu_db || !fac) return 0u;
  void* edu = static_cast<char*>(edu_db) + idx * kEduEntryStride + 8u;
  const uint32_t fid =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(fac) + 0x168u);
  return MfmtwEduOwnsFid64(edu, fid);
}

__attribute__((used)) uint8_t MfmtwEduOwnsMask64(void* edu, uint64_t mask64) {
  if (!edu || mask64 == 0ULL) return 0u;
  uint64_t own64 = static_cast<uint64_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(edu) + 0x4A8u));
  if (const auto it = g_edu_masks.find(edu); it != g_edu_masks.end()) {
    own64 = it->second.own;
  }
  return ((own64 & mask64) != 0ULL) ? 1u : 0u;
}

__attribute__((used)) uint8_t MfmtwHistoricEventAllowsFaction(const uint32_t* mask_ptr,
                                                              uint32_t fid) {
  const uint64_t mask = mask_ptr ? GetFactionMask64(mask_ptr) : 0ULL;
  if (mask == 0ULL) return 1u;
  return (fid < 64u && fid != 0x1Fu && ((mask >> fid) & 1ULL) != 0ULL) ? 1u : 0u;
}

__attribute__((used)) uint32_t MfmtwChainCultureMask32(const uint32_t* const* pp_mask) {
  const uint32_t* mask_ptr = pp_mask ? *pp_mask : nullptr;
  const uint64_t fmask = mask_ptr ? GetFactionMask64(mask_ptr) : 0ULL;
  uint32_t cmask = 0u;
  auto get_cul = GameFn<uint32_t (*)(uint32_t)>(addr::kFnGetFactionCulture);
  for (uint32_t fid = 0u; fid < 64u; ++fid) {
    if (fid == 0x1Fu || ((fmask >> fid) & 1ULL) == 0ULL) continue;
    const uint32_t cid = get_cul(fid);
    if (cid < 32u) {
      cmask |= (1u << cid);
    }
  }
  return cmask;
}

__attribute__((naked)) void StubSettCollectUnitsEduOwn64() {
  __asm__ volatile(
      "pushq %rdx\n"
      "subq $8, %rsp\n"
      "movq %r13, %rdi\n"
      "movq %r15, %rsi\n"
      "callq _MfmtwSettOwnsEdu64\n"
      "addq $8, %rsp\n"
      "popq %rdx\n"
      "testb %al, %al\n"
      "je 1f\n"
      "jmpq *_g_mfmtw_ret_collect_units_ok(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_collect_units_skip(%rip)\n");
}

__attribute__((naked)) void StubOwnedUnitListEduOwn64() {
  __asm__ volatile(
      "pushq %rdi\n"
      "pushq %r9\n"
      "pushq %rax\n"
      "subq $8, %rsp\n"
      "movq %rdi, %rdx\n"
      "movq %r9, %rdi\n"
      "movq %r12, %rsi\n"
      "callq _MfmtwEduDbIdxOwnedByFac64\n"
      "movzbl %al, %ecx\n"
      "addq $8, %rsp\n"
      "popq %rax\n"
      "popq %r9\n"
      "popq %rdi\n"
      "testl %ecx, %ecx\n"
      "je 1f\n"
      "jmpq *_g_mfmtw_ret_owned_list_ok(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_owned_list_skip(%rip)\n");
}

__attribute__((naked)) void StubArmyDisbandNonOwned64() {
  __asm__ volatile(
      "movq (%rdx,%rsi,8), %rsi\n"
      "pushq %rax\n"
      "pushq %rsi\n"
      "movq 0x480(%rsi), %rdi\n"
      "movl 0x168(%r14), %esi\n"
      "callq _MfmtwEduOwnsFid64\n"
      "movzbl %al, %ecx\n"
      "popq %rsi\n"
      "popq %rax\n"
      "testl %ecx, %ecx\n"
      "jne 1f\n"
      "jmpq *_g_mfmtw_ret_army_disband_chk(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_army_disband_keep(%rip)\n");
}

__attribute__((naked)) void StubAiUnitScoreEduOwn64() {
  __asm__ volatile(
      "mulss -0x20(%rbp), %xmm0\n"
      "subq $16, %rsp\n"
      "movss %xmm0, (%rsp)\n"
      "movq 0x480(%rbx), %rdi\n"
      "movl %r14d, %esi\n"
      "callq _MfmtwEduOwnsFid64\n"
      "movss (%rsp), %xmm0\n"
      "addq $16, %rsp\n"
      "testb %al, %al\n"
      "je 1f\n"
      "jmpq *_g_mfmtw_ret_ai_score_bonus(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_ai_score_nobonus(%rip)\n");
}

__attribute__((naked)) void StubUnitOwnCheck64() {
  __asm__ volatile(
      "movq 0x8(%r13), %rax\n"
      "movzbl 0x8(%rax), %esi\n"
      "movq 0x10(%rbx), %rdi\n"
      "callq _MfmtwEduOwnsFid64\n"
      "testb %al, %al\n"
      "je 1f\n"
      "jmpq *_g_mfmtw_ret_unit_own_ok(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_unit_own_fail(%rip)\n");
}

__attribute__((naked)) void StubArmyCountOwned64() {
  __asm__ volatile(
      "movq 0x480(%rax), %rdi\n"
      "movq %r15, %rsi\n"
      "callq _MfmtwEduOwnsMask64\n"
      "xorl %ecx, %ecx\n"
      "xorl %edx, %edx\n"
      "testb %al, %al\n"
      "jmpq *_g_mfmtw_ret_army_count_owned(%rip)\n");
}

__attribute__((naked)) void StubLoop64EduOwn() {
  __asm__ volatile(
      "movq %r14, %rdi\n"
      "movl %r13d, %esi\n"
      "callq _MfmtwEduOwnsFid64\n"
      "testb %al, %al\n"
      "je 1f\n"
      "jmpq *_g_mfmtw_ret_loop64_edu_ok(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_loop64_edu_skip(%rip)\n");
}

__attribute__((naked)) void StubHistoricEventMask64() {
  __asm__ volatile(
      "pushq %rax\n"
      "subq $8, %rsp\n"
      "movq -0x98(%rbp), %rdi\n"
      "movl 0x168(%rbx), %esi\n"
      "callq _MfmtwHistoricEventAllowsFaction\n"
      "movzbl %al, %edx\n"
      "addq $8, %rsp\n"
      "popq %rax\n"
      "testl %edx, %edx\n"
      "je 1f\n"
      "jmpq *_g_mfmtw_ret_hist_ev_show(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_hist_ev_skip(%rip)\n");
}

__attribute__((used)) const char* MfmtwResolveHistoricEventPicFallback(const char* raw_pic,
                                                                    uint32_t cid) {
  thread_local char buf[512];
  const char* cul = GameFn<const char* (*)(uint32_t)>(addr::kFnGetCultureName)(cid);
  const char* cul0 = GameFn<const char* (*)(uint32_t)>(addr::kFnGetCultureName)(0u);
  if (raw_pic && raw_pic[0]) {
    std::snprintf(buf, sizeof(buf), "ui/generic/eventpics/%s.tga", raw_pic);
    if (const char* hit = TryNativeEventPicRel(buf)) {
      std::snprintf(buf, sizeof(buf), "%s", hit);
      return buf;
    }
  }
  if (cul && cul[0]) {
    std::snprintf(buf, sizeof(buf), "ui/%s/eventpics/messenger.tga", cul);
    if (const char* hit = TryNativeEventPicRel(buf)) {
      std::snprintf(buf, sizeof(buf), "%s", hit);
      return buf;
    }
  }
  if (cul0 && cul0[0]) {
    std::snprintf(buf, sizeof(buf), "ui/%s/eventpics/messenger.tga", cul0);
    if (const char* hit = TryNativeEventPicRel(buf)) {
      std::snprintf(buf, sizeof(buf), "%s", hit);
      return buf;
    }
    std::snprintf(buf, sizeof(buf), "ui/%s/eventpics/historic_event.tga", cul0);
    if (const char* hit = TryNativeEventPicRel(buf)) {
      std::snprintf(buf, sizeof(buf), "%s", hit);
      return buf;
    }
  }
  if (const char* hit = TryNativeEventPicRel("ui/generic/eventpics/historic_event.tga")) {
    std::snprintf(buf, sizeof(buf), "%s", hit);
    return buf;
  }
  if (const char* hit = TryNativeEventPicRel("ui/generic/eventpics/messenger.tga")) {
    std::snprintf(buf, sizeof(buf), "%s", hit);
    return buf;
  }
  return (raw_pic && raw_pic[0]) ? raw_pic : "";
}

// Replaces 0x1004f2eed..0x1004f2f00 (third event-picture try + its exists-check). The patch
// must END at 0x1004f2f00: that address is the "picture found" join point that the first and
// second tries (0x1004f2e83 / 0x1004f2ec0) jump to. The old 16-byte patch at 0x1004f2ef8 covered
// it, so a found picture jumped into the middle of the 14-byte absolute jmp -> SIGSEGV
// (2026-12-19 Crisis campaign start, fault addr 0x7952).
__attribute__((naked)) void StubHistoricEventPicFallback() {
  __asm__ volatile(
      "movq %rax, %r13\n"
      "movq %rax, %rdi\n"
      "callq *_g_mfmtw_fn_hist_ev_exists(%rip)\n"
      "testb %al, %al\n"
      "jnz 1f\n"
      "movq -0x40(%rbp), %rdi\n"
      "movl 0x16c(%rbx), %esi\n"
      "callq _MfmtwResolveHistoricEventPicFallback\n"
      "movq %rax, %r13\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_hist_ev_pic(%rip)\n");
}

__attribute__((naked)) void StubChainCultureMask32() {
  __asm__ volatile(
      "movq -0x168(%rbp), %rdi\n"
      "callq _MfmtwChainCultureMask32\n"
      "movl %eax, %r15d\n"
      "jmpq *_g_mfmtw_ret_chain_cul_mask(%rip)\n");
}

}  // extern "C"

}  // namespace

void OnGameMainEnter() {
  const auto& cfg = mfmtw::qol::GetConfig();
  static bool m2ex_cfg_done = false;
  if (cfg.m2ex_mode && !m2ex_cfg_done) {
    m2ex_cfg_done = true;
    mfmtw::qol::LoadM2exConfig(ReadGameDataText);
  }
  static bool edu_done = false;
  if (cfg.m2ex_mode && cfg.extended_compat && cfg.extended_limits && !edu_done) {
    edu_done = true;
    HookStats edu_stats{};
    const bool ok = RelocateEduDb(&edu_stats);
    std::fprintf(stderr,
                 "[ironcrown-feral][limits] RelocateEduDb at GameMain: ok=%d installed=%d failed=%d\n",
                 ok ? 1 : 0, edu_stats.installed, edu_stats.failed);
  }
  static bool regions_done = false;
  if (cfg.m2ex_mode && cfg.extended_compat && cfg.extended_regions && !regions_done) {
    regions_done = true;
    OnGameMainEnterRegions();
  }
  static bool factions_done = false;
  if (cfg.m2ex_mode && cfg.extended_compat && cfg.extended_limits && cfg.extended_factions && !factions_done) {
    factions_done = true;
    OnGameMainEnterFactions();
  }
}

void OnParseEduEntryBegin(void* edu) {
  g_edu_active_entry = edu;
  g_edu_pending_own = 0ULL;
  g_edu_pending_era = {0ULL, 0ULL, 0ULL};
  g_edu_last_token_was_faction = false;
}

void OnParseEduEntryEnd(void* edu, uint8_t ok) {
  if (ok && edu) {
    EduMaskInfo info;
    info.own = g_edu_pending_own;
    info.era = g_edu_pending_era;
    g_edu_masks[edu] = info;

    *reinterpret_cast<uint32_t*>(static_cast<char*>(edu) + 0x4A8u) =
        static_cast<uint32_t>(info.own & 0xFFFFFFFFULL);
    auto* begin = *reinterpret_cast<uint32_t**>(static_cast<char*>(edu) + 0x4B0u);
    auto* end = *reinterpret_cast<uint32_t**>(static_cast<char*>(edu) + 0x4B8u);
    if (begin && end > begin) {
      const size_t n = std::min<size_t>(static_cast<size_t>(end - begin), 3u);
      for (size_t i = 0; i < n; ++i) {
        begin[i] = static_cast<uint32_t>(info.era[i] & 0xFFFFFFFFULL);
      }
    }
  }
  g_edu_active_entry = nullptr;
  g_edu_last_token_was_faction = false;
}

void* GetLiveEduDbPtr() {
  if (void* p = *GamePtr<void*>(addr::kEduDbGot)) {
    return p;
  }
  return reinterpret_cast<void*>(GameAddr(addr::kEduDb));
}

uint32_t GetLiveEduCount() {
  const auto* db = static_cast<const char*>(GetLiveEduDbPtr());
  if (!db) return 0u;
  const size_t off = (mfmtw::qol::GetConfig().extended_limits && g_edu_relocated)
                         ? (kEduTrailingOffsetOld + kEduTrailingShift)
                         : kEduTrailingOffsetOld;
  return *reinterpret_cast<const uint32_t*>(db + off);
}

bool IsEduOwnedByFaction64(void* edu_entry, uint32_t faction_index) {
  if (!edu_entry || faction_index >= 64u) return false;
  if (mfmtw::qol::GetConfig().extended_limits) {
    if (const auto it = g_edu_masks.find(edu_entry); it != g_edu_masks.end()) {
      return ((it->second.own >> faction_index) & 1ULL) != 0ULL ||
             ((it->second.era[0] >> faction_index) & 1ULL) != 0ULL;
    }
  }
  if (faction_index >= 32u) return false;
  const uint32_t* mask_ptr =
      *reinterpret_cast<const uint32_t* const*>(static_cast<const char*>(edu_entry) + 0x4B0u);
  if (!mask_ptr) return false;
  return ((*mask_ptr >> faction_index) & 1u) != 0u;
}

int EduFactionPopcount64(void* edu_entry) {
  if (!edu_entry) return 0;
  if (mfmtw::qol::GetConfig().extended_limits) {
    if (const auto it = g_edu_masks.find(edu_entry); it != g_edu_masks.end()) {
      return __builtin_popcountll(it->second.own);
    }
  }
  const uint32_t* mask_ptr =
      *reinterpret_cast<const uint32_t* const*>(static_cast<const char*>(edu_entry) + 0x4B0u);
  return mask_ptr ? __builtin_popcount(*mask_ptr) : 0;
}

HookStats InstallLimitExtenderHooks() {
  HookStats stats{};
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode || !cfg.extended_compat || !cfg.extended_limits) {
    return stats;
  }

  auto record_at = [&](bool ok, int line) {
    if (ok) {
      ++stats.installed;
    } else {
      ++stats.failed;
      std::fprintf(stderr, "[ironcrown-feral][limits] Phase 5A install failed at hooks_limits.cpp:%d\n",
                   line);
    }
  };
#define record(ok_expr) record_at((ok_expr), __LINE__)

  // Initialize naked stub resume targets.
  g_mfmtw_ret_hidden_res_loop = static_cast<uint64_t>(GameAddr(0x100a45501ULL));
  g_mfmtw_ret_region_ok = static_cast<uint64_t>(GameAddr(0x100890d10ULL));
  g_mfmtw_ret_region_err = static_cast<uint64_t>(GameAddr(0x100890c4eULL));
  g_mfmtw_ret_edb_levels_read = static_cast<uint64_t>(GameAddr(0x100a473ccULL));
  g_mfmtw_ret_edb_levels_copy = static_cast<uint64_t>(GameAddr(0x100a4747fULL));
  g_mfmtw_ret_edb_levels_zero = static_cast<uint64_t>(GameAddr(0x100a474b6ULL));
  g_mfmtw_ret_char_entry_alloc = static_cast<uint64_t>(GameAddr(0x10089efc7ULL));
  g_mfmtw_ret_char_fac_next = static_cast<uint64_t>(GameAddr(0x10089efe0ULL));
  g_mfmtw_ret_char_fac_err = static_cast<uint64_t>(GameAddr(0x10089f46dULL));
  g_mfmtw_ret_descr_names = static_cast<uint64_t>(GameAddr(0x100a683a8ULL));
  g_mfmtw_ret_res_load = static_cast<uint64_t>(GameAddr(0x100232e0aULL));
  g_mfmtw_res_db_base = static_cast<uint64_t>(GameAddr(addr::kResourceDb));
  g_mfmtw_ret_rebel_ok = static_cast<uint64_t>(GameAddr(0x10019fae0ULL));
  g_mfmtw_ret_rebel_fail = static_cast<uint64_t>(GameAddr(0x10019fe78ULL));
  g_mfmtw_ret_collect_units_ok = static_cast<uint64_t>(GameAddr(0x1006a1790ULL));
  g_mfmtw_ret_collect_units_skip = static_cast<uint64_t>(GameAddr(0x1006a15e1ULL));
  g_mfmtw_ret_owned_list_ok = static_cast<uint64_t>(GameAddr(0x10020f0f6ULL));
  g_mfmtw_ret_owned_list_skip = static_cast<uint64_t>(GameAddr(0x10020f0c7ULL));
  g_mfmtw_ret_army_disband_chk = static_cast<uint64_t>(GameAddr(0x100202b42ULL));
  g_mfmtw_ret_army_disband_keep = static_cast<uint64_t>(GameAddr(0x100202b10ULL));
  g_mfmtw_ret_ai_score_bonus = static_cast<uint64_t>(GameAddr(0x1002d88f9ULL));
  g_mfmtw_ret_ai_score_nobonus = static_cast<uint64_t>(GameAddr(0x1002d88fdULL));
  g_mfmtw_ret_unit_own_ok = static_cast<uint64_t>(GameAddr(0x10030ad80ULL));
  g_mfmtw_ret_unit_own_fail = static_cast<uint64_t>(GameAddr(0x10030ae83ULL));
  g_mfmtw_ret_army_count_owned = static_cast<uint64_t>(GameAddr(0x10048417dULL));
  g_mfmtw_ret_loop64_edu_ok = static_cast<uint64_t>(GameAddr(0x1003f60d2ULL));
  g_mfmtw_ret_loop64_edu_skip = static_cast<uint64_t>(GameAddr(0x1003f60b5ULL));
  g_mfmtw_ret_hist_ev_show = static_cast<uint64_t>(GameAddr(0x1004f2e40ULL));
  g_mfmtw_ret_hist_ev_skip = static_cast<uint64_t>(GameAddr(0x1004f2e00ULL));
  g_mfmtw_ret_hist_ev_pic = static_cast<uint64_t>(GameAddr(0x1004f2f00ULL));
  g_mfmtw_fn_hist_ev_exists = static_cast<uint64_t>(GameAddr(0x100242f80ULL));
  g_mfmtw_ret_chain_cul_mask = static_cast<uint64_t>(GameAddr(0x100a479acULL));

  // 1. Religion (10 -> 64), Culture (7 -> 32), Faction (31 -> 64), Standing (31x31 -> 64x64)
  {
    static constexpr uint8_t kOldRel[3] = {0x83, 0xf8, 0x0a};
    static constexpr uint8_t kNewRel[3] = {0x83, 0xf8, 0x40};
    record(PatchBytes(addr::kPatchReligionCap, kOldRel, kNewRel, 3, "ReligionDbCap"));

    static constexpr uint8_t kOldCul[7] = {0x83, 0x3d, 0xdb, 0xb1, 0x4a, 0x03, 0x06};
    static constexpr uint8_t kNewCul[7] = {0x83, 0x3d, 0xdb, 0xb1, 0x4a, 0x03, 0x1f};
    record(PatchBytes(addr::kPatchCultureCap, kOldCul, kNewCul, 7, "CultureDbCap"));

    static constexpr uint8_t kOldFac[7] = {0x83, 0x3d, 0x2e, 0xb6, 0x35, 0x03, 0x1e};
    static constexpr uint8_t kNewFac[7] = {0x83, 0x3d, 0x2e, 0xb6, 0x35, 0x03, 0x3f};
    record(PatchBytes(addr::kPatchFactionCap, kOldFac, kNewFac, 7, "FactionDbCap"));

    static constexpr uint8_t kOldSt1[4] = {0x48, 0x83, 0xf9, 0x1f};
    static constexpr uint8_t kNewSt1[4] = {0x48, 0x83, 0xf9, 0x40};
    record(PatchBytes(addr::kPatchStandingOuterCap, kOldSt1, kNewSt1, 4, "StandingOuterCap"));

    static constexpr uint8_t kOldSt2[4] = {0x41, 0x83, 0xff, 0x1f};
    static constexpr uint8_t kNewSt2[4] = {0x41, 0x83, 0xff, 0x40};
    record(PatchBytes(addr::kPatchStandingInnerCap, kOldSt2, kNewSt2, 4, "StandingInnerCap"));

    static constexpr uint8_t kOldChk[3] = {0x83, 0xf8, 0x1f};
    static constexpr uint8_t kNewChk[3] = {0x83, 0xf8, 0x40};
    record(PatchBytes(addr::kPatchEdbFacCheck1, kOldChk, kNewChk, 3, "EdbFacCheck1"));
    record(PatchBytes(addr::kPatchEdbFacCheck2, kOldChk, kNewChk, 3, "EdbFacCheck2"));
    record(PatchBytes(addr::kPatchStratFacCheck1, kOldChk, kNewChk, 3, "StratFacCheck1"));
    record(PatchBytes(addr::kPatchStratFacCheck2, kOldChk, kNewChk, 3, "StratFacCheck2"));
    record(PatchBytes(addr::kPatchRegionFacCheck, kOldChk, kNewChk, 3, "RegionFacCheck"));
    record(PatchBytes(addr::kPatchAdviceFacCheck, kOldChk, kNewChk, 3, "AdviceFacCheck"));
    record(PatchBytes(addr::kPatchCultureDbFacCheck, kOldChk, kNewChk, 3, "CultureDbFacCheck"));
    record(PatchBytes(addr::kPatchStratMaskFacCheck, kOldChk, kNewChk, 3, "StratMaskFacCheck"));

    static constexpr uint8_t kMidRebelEdu[46] = {
        0x48, 0x8d, 0x0d, 0x9b, 0x47, 0xe1, 0x01, 0x0f, 0xb6, 0x09, 0xba, 0x01,
        0x00, 0x00, 0x00, 0x48, 0xd3, 0xe2, 0x4c, 0x69, 0xe0, 0x20, 0x05, 0x00,
        0x00, 0x48, 0x8b, 0x05, 0x0e, 0x05, 0xc3, 0x01, 0x42, 0x85, 0x94, 0x20,
        0xb0, 0x04, 0x00, 0x00, 0x0f, 0x84, 0x98, 0x03, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidRebelEduCheck, sizeof(kMidRebelEdu), kMidRebelEdu,
                                  reinterpret_cast<void*>(&StubRebelEduCheck),
                                  "MidRebelEduCheck"));

    static constexpr uint8_t kOldCulChk[3] = {0x83, 0xf8, 0x07};
    static constexpr uint8_t kNewCulChk[3] = {0x83, 0xf8, 0x20};
    record(PatchBytes(addr::kPatchRegionCulCheck, kOldCulChk, kNewCulChk, 3, "RegionCulCheck"));
    record(PatchBytes(addr::kPatchAdviceCulCheck, kOldCulChk, kNewCulChk, 3, "AdviceCulCheck"));

    // Raise remaining 15 LookupCultureIdx callers from sentinel 7 (collides with culture 7,
    // e.g. TESTWUP nordic_culture) to sentinel 32 so cultures 7..31 work cleanly.
    static constexpr uint64_t kCultureCmp7Sites[] = {
        0x1000835afULL, 0x10010d2ddULL, 0x100192bd8ULL, 0x10027945dULL, 0x1003602c3ULL,
        0x1006e5a6dULL, 0x10071976dULL, 0x10085947fULL, 0x10085983fULL, 0x1008d8271ULL,
        0x100912bb2ULL, 0x1009c5f3dULL, 0x100ab3f4fULL, 0x100ab408fULL, 0x100ab4d23ULL,
        0x100be67f2ULL};
    for (size_t i = 0; i < sizeof(kCultureCmp7Sites) / sizeof(kCultureCmp7Sites[0]); ++i) {
      record(PatchBytes(kCultureCmp7Sites[i], kOldCulChk, kNewCulChk, 3u, "LookupCultureCmp32"));
    }

    // descr_engines.txt `culture all` set the engine's culture mask to 0x7f (stock cultures 0..6),
    // so cultures 7+ (TESTWUP nordic/breton/heretic) matched no engine at all: SIEGE_ENGINE_DB::Find
    // (0x100366fd0, tests 1 << culture) returned NULL for every engine. `all` now means every culture.
    static constexpr uint8_t kOldEngAll[5] = {0xb9, 0x7f, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewEngAll[5] = {0xb9, 0xff, 0xff, 0xff, 0xff};
    record(PatchBytes(0x1003602aaULL, kOldEngAll, kNewEngAll, 5u, "EngineCultureAll32"));

    static constexpr uint8_t kOldR15Mov7[6] = {0x41, 0xbf, 0x07, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewR15Mov32[6] = {0x41, 0xbf, 0x20, 0x00, 0x00, 0x00};
    record(PatchBytes(0x1006577c4ULL, kOldR15Mov7, kNewR15Mov32, 6u, "CultureInvalid7_6577c4"));

    static constexpr uint8_t kOldR12Cmp7[4] = {0x41, 0x83, 0xfc, 0x07};
    static constexpr uint8_t kNewR12Cmp32[4] = {0x41, 0x83, 0xfc, 0x20};
    record(PatchBytes(0x1006577ffULL, kOldR12Cmp7, kNewR12Cmp32, 4u, "CultureInvalid7_6577ff"));

    static constexpr uint8_t kOldR15Cmp7[4] = {0x41, 0x83, 0xff, 0x07};
    static constexpr uint8_t kNewR15Cmp32[4] = {0x41, 0x83, 0xff, 0x20};
    record(PatchBytes(0x10065788cULL, kOldR15Cmp7, kNewR15Cmp32, 4u, "CultureInvalid7_65788c"));

    // CAMPAIGN_AI_DB per-faction personality vector: 31 -> 64 slots + safe getter (see 0c).
    static constexpr uint8_t kOldAiDbCnt[4] = {0x41, 0x83, 0xfe, 0x1f};
    static constexpr uint8_t kNewAiDbCnt[4] = {0x41, 0x83, 0xfe, 0x40};
    record(PatchBytes(0x1000ae022ULL, kOldAiDbCnt, kNewAiDbCnt, 4u, "CampAiDbFactionSlots64"));
    static constexpr uint8_t kPreAiDbGet[14] = {0x55, 0x48, 0x89, 0xe5, 0x89, 0xf0, 0x48,
                                                0x8b, 0x4f, 0x20, 0x48, 0x8b, 0x04, 0xc1};
    record(InstallDetour(0x1000b03d0ULL, 14, kPreAiDbGet, sizeof(kPreAiDbGet),
                         reinterpret_cast<void*>(&HookedCampAiDbGetFactionAi), nullptr,
                         "CampAiDbGetFactionAi"));

    // Treasury sanity guard (see 0d).
    static constexpr uint8_t kPreTreasTurn[20] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
                                                  0x56, 0x53, 0x50, 0x48, 0x8b, 0x07, 0x83,
                                                  0xb8, 0xac, 0x02, 0x00, 0x00, 0x00};
    record(InstallDetour(0x1007d4470ULL, 20, kPreTreasTurn, sizeof(kPreTreasTurn),
                         reinterpret_cast<void*>(&HookedTreasuryTurnStart),
                         &g_orig_treasury_turn_start, "TreasuryGuardTurnStart"));
    static constexpr uint8_t kPreTreasAdd[14] = {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48,
                                                 0x89, 0xfb, 0x8b, 0x47, 0x08, 0x85, 0xf6};
    record(InstallDetour(0x1007d4550ULL, 14, kPreTreasAdd, sizeof(kPreTreasAdd),
                         reinterpret_cast<void*>(&HookedTreasuryAdd), &g_orig_treasury_add,
                         "TreasuryGuardAdd"));
    static constexpr uint8_t kPreTreasSpend[17] = {0x55, 0x48, 0x89, 0xe5, 0x8b, 0x47,
                                                   0x08, 0x85, 0xf6, 0x79, 0x14, 0x8d,
                                                   0x8e, 0xff, 0xff, 0xff, 0x7f};
    record(InstallDetour(0x1007d45d0ULL, 17, kPreTreasSpend, sizeof(kPreTreasSpend),
                         reinterpret_cast<void*>(&HookedTreasurySpend), nullptr,
                         "TreasuryGuardSpend"));
    static constexpr uint8_t kPreTreasRefund[19] = {0x55, 0x48, 0x89, 0xe5, 0x8b, 0x47, 0x08,
                                                    0x85, 0xf6, 0x7e, 0x16, 0x89, 0xf1, 0x81,
                                                    0xf1, 0xff, 0xff, 0xff, 0x7f};
    record(InstallDetour(0x1007d4640ULL, 19, kPreTreasRefund, sizeof(kPreTreasRefund),
                         reinterpret_cast<void*>(&HookedTreasuryRefund), nullptr,
                         "TreasuryGuardRefund"));

    static constexpr uint8_t kPreEvPic[16] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
                                              0x53, 0x48, 0x83, 0xec, 0x18, 0x41, 0x89, 0xf6};
    record(InstallDetour(0x100bb6290ULL, 16, kPreEvPic, sizeof(kPreEvPic),
                         reinterpret_cast<void*>(&HookedEventPicResolve),
                         &g_orig_event_pic_resolve, "EventPicResolveDiag"));

    static constexpr uint8_t kPrePortraitPath[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x58, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnResolvePortraitPath, 20, kPrePortraitPath,
                         sizeof(kPrePortraitPath),
                         reinterpret_cast<void*>(&HookedResolvePortraitPath),
                         reinterpret_cast<void**>(&g_orig_resolve_portrait_path),
                         "ResolvePortraitPath"));

    // movq %rax,%r13; movq %rax,%rdi; callq 0x100242f80; testb %al,%al; jne +4; movq -0x40(%rbp),%r13
    static constexpr uint8_t kMidHistEvPic[19] = {
        0x49, 0x89, 0xc5, 0x48, 0x89, 0xc7, 0xe8, 0x88, 0x00, 0xd5, 0xff,
        0x84, 0xc0, 0x75, 0x04, 0x4c, 0x8b, 0x6d, 0xc0};
    record(InstallMidFunctionJump(addr::kMidHistEvPicFallback, sizeof(kMidHistEvPic),
                                  kMidHistEvPic,
                                  reinterpret_cast<void*>(&StubHistoricEventPicFallback),
                                  "HistoricEventPicFallback"));

    // Expand OFFMAP_MODELS_DB (descr_offmap_models.txt) from 31 factions / 7 cultures (0x10e0)
    // to 64 factions / 32 cultures (0x3648) so extended factions & cultures never corrupt heap.
    static constexpr uint8_t kOldOffAlloc[4] = {0xe0, 0x10, 0x00, 0x00};
    static constexpr uint8_t kNewOffAlloc[4] = {0x48, 0x36, 0x00, 0x00};
    static constexpr uint8_t kOldOffZero[4] = {0xb0, 0x10, 0x00, 0x00};
    static constexpr uint8_t kNewOffZero[4] = {0x18, 0x36, 0x00, 0x00};
    static constexpr uint8_t kOldOffSett8[4] = {0x08, 0x09, 0x00, 0x00};
    static constexpr uint8_t kNewOffSett8[4] = {0x50, 0x12, 0x00, 0x00};
    static constexpr uint8_t kOldOffSett0[4] = {0x00, 0x09, 0x00, 0x00};
    static constexpr uint8_t kNewOffSett0[4] = {0x48, 0x12, 0x00, 0x00};
    static constexpr uint8_t kOldOffPort8[4] = {0xf8, 0x0c, 0x00, 0x00};
    static constexpr uint8_t kNewOffPort8[4] = {0x50, 0x24, 0x00, 0x00};
    static constexpr uint8_t kOldOffPort0[4] = {0xf0, 0x0c, 0x00, 0x00};
    static constexpr uint8_t kNewOffPort0[4] = {0x48, 0x24, 0x00, 0x00};
    record(PatchBytes(0x10026945bULL, kOldOffAlloc, kNewOffAlloc, 4u, "OffmapAlloc0x3648"));
    record(PatchBytes(0x100269495ULL, kOldOffZero, kNewOffZero, 4u, "OffmapZero0x3618"));
    record(PatchBytes(0x1007650cbULL, kOldOffSett8, kNewOffSett8, 4u, "OffmapSettParseVec8"));
    record(PatchBytes(0x1007650d9ULL, kOldOffSett0, kNewOffSett0, 4u, "OffmapSettParseVec0"));
    record(PatchBytes(0x100765549ULL, kOldOffPort8, kNewOffPort8, 4u, "OffmapPortParseVec8"));
    record(PatchBytes(0x100765557ULL, kOldOffPort0, kNewOffPort0, 4u, "OffmapPortParseVec0"));
    record(PatchBytes(0x100763f04ULL, kOldOffSett0, kNewOffSett0, 4u, "OffmapSettReadVec0"));
    record(PatchBytes(0x1007643f7ULL, kOldOffPort0, kNewOffPort0, 4u, "OffmapPortReadVec0"));
    record(PatchBytes(0x100765c1cULL, kOldOffPort0, kNewOffPort0, 4u, "OffmapDtorPortBeg"));
    record(PatchBytes(0x100765c23ULL, kOldOffAlloc, kNewOffAlloc, 4u, "OffmapDtorPortEnd"));
    record(PatchBytes(0x100765cfeULL, kOldOffSett0, kNewOffSett0, 4u, "OffmapDtorSettBeg"));

    static constexpr uint8_t kPreCharWage[14] = {0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x87,
                                                 0xc8, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x08};
    record(InstallDetour(0x1008b0ae0ULL, 14, kPreCharWage, sizeof(kPreCharWage),
                         reinterpret_cast<void*>(&HookedCharacterWage), nullptr,
                         "CharacterWageSane"));

    // descr_strat: "duplicated character name in this faction" (0x100be858b je -> error 6) aborts
    // the whole campaign load in Feral; M2EX accepts duplicates (TESTWUP Stormcloak slave
    // 'Harrald'). Treat a name match as "no duplicate" so the character is simply created.
    static constexpr uint8_t kOldDupJe[2] = {0x74, 0x5e};
    static constexpr uint8_t kNewDupNop[2] = {0x90, 0x90};
    record(PatchBytes(0x100be858bULL, kOldDupJe, kNewDupNop, 2u, "StratDupCharNameNonFatal"));

    // Region route cache (see 0g): 512-entry route vectors + no slot for source regions >= 200.
    static constexpr uint8_t kOldRouteResize[5] = {0xbe, 0xc8, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewRouteResize[5] = {0xbe, 0x00, 0x02, 0x00, 0x00};
    record(PatchBytes(0x1004e2eacULL, kOldRouteResize, kNewRouteResize, 5u, "RouteCacheVec512"));
    static constexpr uint8_t kPreRouteGet[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
                                                 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x68};
    record(InstallDetour(0x1004e2dc0ULL, 17, kPreRouteGet, sizeof(kPreRouteGet),
                         reinterpret_cast<void*>(&HookedRouteCacheGet), &g_orig_route_cache_get,
                         "RouteCacheRegionCap"));

    static constexpr uint8_t kPreAgentCard[16] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
                                                  0x53, 0x48, 0x81, 0xec, 0x28, 0x01, 0x00, 0x00};
    record(InstallDetour(0x1004123b0ULL, 16, kPreAgentCard, sizeof(kPreAgentCard),
                         reinterpret_cast<void*>(&HookedAgentCardPath), &g_orig_agent_card_path,
                         "UnitCardFallback"));

    static constexpr uint8_t kPreAgentInfoCard[19] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48,
        0x81, 0xec, 0x28, 0x01, 0x00, 0x00, 0x48, 0x89, 0xd3};
    record(InstallDetour(addr::kFnAgentInfoCardPath, 19, kPreAgentInfoCard,
                         sizeof(kPreAgentInfoCard),
                         reinterpret_cast<void*>(&HookedAgentInfoCardPath),
                         &g_orig_agent_info_card_path, "UnitInfoCardFallback"));

    // 64-bit EDU ownership & extended-faction recruitment fixes
    static constexpr uint8_t kMidSettUnits[33] = {
        0x49, 0x8b, 0x87, 0x70, 0x02, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74,
        0x08, 0x8b, 0x88, 0x68, 0x01, 0x00, 0x00, 0xeb, 0x05, 0xb9, 0x1f,
        0x00, 0x00, 0x00, 0xb8, 0x01, 0x00, 0x00, 0x00, 0x48, 0xd3, 0xe0};
    record(InstallMidFunctionJump(addr::kMidSettCollectUnitsEduOwn, sizeof(kMidSettUnits),
                                  kMidSettUnits,
                                  reinterpret_cast<void*>(&StubSettCollectUnitsEduOwn64),
                                  "SettCollectUnitsEduOwn64"));

    static constexpr uint8_t kMidOwnedList[32] = {
        0x0f, 0xb6, 0x8f, 0x68, 0x01, 0x00, 0x00, 0xba, 0x01, 0x00, 0x00,
        0x00, 0x48, 0xd3, 0xe2, 0x49, 0x69, 0xcc, 0x20, 0x05, 0x00, 0x00,
        0x41, 0x85, 0x94, 0x09, 0xb0, 0x04, 0x00, 0x00, 0x74, 0xd1};
    record(InstallMidFunctionJump(addr::kMidOwnedUnitListEduOwn, sizeof(kMidOwnedList),
                                  kMidOwnedList,
                                  reinterpret_cast<void*>(&StubOwnedUnitListEduOwn64),
                                  "OwnedUnitListEduOwn64"));

    static constexpr uint8_t kMidArmyDisband[35] = {
        0x41, 0x0f, 0xb6, 0x8e, 0x68, 0x01, 0x00, 0x00, 0xbf, 0x01, 0x00, 0x00,
        0x00, 0x48, 0xd3, 0xe7, 0x48, 0x8b, 0x34, 0xf2, 0x48, 0x8b, 0x8e, 0x80,
        0x04, 0x00, 0x00, 0x85, 0xb9, 0xa8, 0x04, 0x00, 0x00, 0x75, 0xce};
    record(InstallMidFunctionJump(addr::kMidArmyDisbandNonOwned, sizeof(kMidArmyDisband),
                                  kMidArmyDisband,
                                  reinterpret_cast<void*>(&StubArmyDisbandNonOwned64),
                                  "ArmyDisbandNonOwned64"));

    static constexpr uint8_t kMidAiScore[31] = {
        0xb8, 0x01, 0x00, 0x00, 0x00, 0x44, 0x89, 0xf1, 0x48, 0xd3, 0xe0,
        0xf3, 0x0f, 0x59, 0x45, 0xe0, 0x48, 0x8b, 0x8b, 0x80, 0x04, 0x00,
        0x00, 0x85, 0x81, 0xa8, 0x04, 0x00, 0x00, 0x74, 0x04};
    record(InstallMidFunctionJump(addr::kMidAiUnitScoreEduOwn, sizeof(kMidAiScore), kMidAiScore,
                                  reinterpret_cast<void*>(&StubAiUnitScoreEduOwn64),
                                  "AiUnitScoreEduOwn64"));

    static constexpr uint8_t kMidUnitOwn[32] = {
        0x49, 0x8b, 0x45, 0x08, 0x0f, 0xb6, 0x48, 0x08, 0xb8, 0x01, 0x00,
        0x00, 0x00, 0x48, 0xd3, 0xe0, 0x48, 0x8b, 0x4b, 0x10, 0x85, 0x81,
        0xa8, 0x04, 0x00, 0x00, 0x0f, 0x84, 0x03, 0x01, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidUnitOwnCheck, sizeof(kMidUnitOwn), kMidUnitOwn,
                                  reinterpret_cast<void*>(&StubUnitOwnCheck64), "UnitOwnCheck64"));

    static constexpr uint8_t kMidArmyCntOwn[18] = {
        0x48, 0x8b, 0x80, 0x80, 0x04, 0x00, 0x00, 0x31, 0xc9,
        0x31, 0xd2, 0x44, 0x85, 0xb8, 0xa8, 0x04, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidArmyCountOwned, sizeof(kMidArmyCntOwn), kMidArmyCntOwn,
                                  reinterpret_cast<void*>(&StubArmyCountOwned64),
                                  "ArmyCountOwned64"));

    static constexpr uint8_t kOldLoop31Cap[4] = {0x49, 0x83, 0xfd, 0x1f};
    static constexpr uint8_t kNewLoop64Cap[4] = {0x49, 0x83, 0xfd, 0x40};
    record(PatchBytes(addr::kPatchLoop64EduOwnCap, kOldLoop31Cap, kNewLoop64Cap,
                      sizeof(kOldLoop31Cap), "Loop64EduOwnCap"));

    static constexpr uint8_t kMidLoop64Own[20] = {
        0xb8, 0x01, 0x00, 0x00, 0x00, 0x44, 0x89, 0xe9, 0x48, 0xd3,
        0xe0, 0x41, 0x85, 0x86, 0xa8, 0x04, 0x00, 0x00, 0x74, 0xe3};
    record(InstallMidFunctionJump(addr::kMidLoop64EduOwn, sizeof(kMidLoop64Own), kMidLoop64Own,
                                  reinterpret_cast<void*>(&StubLoop64EduOwn), "Loop64EduOwn"));

    static constexpr uint8_t kOldAgentRebel[6] = {0x83, 0xf8, 0x1f, 0x0f, 0x4c, 0xc8};
    static constexpr uint8_t kNewAgentRebel[6] = {0x83, 0xf8, 0x1f, 0x0f, 0x45, 0xc8};
    record(PatchBytes(addr::kPatchCollectAgentsRebelCreator, kOldAgentRebel, kNewAgentRebel,
                      sizeof(kOldAgentRebel), "CollectAgentsRebelCreator"));

    static constexpr uint8_t kMidHistEvMask[33] = {
        0x48, 0x8b, 0x8d, 0x68, 0xff, 0xff, 0xff, 0x8b, 0x11, 0x48, 0x85,
        0xd2, 0x74, 0x13, 0x0f, 0xb6, 0x8b, 0x68, 0x01, 0x00, 0x00, 0xbe,
        0x01, 0x00, 0x00, 0x00, 0x48, 0xd3, 0xe6, 0x85, 0xd6, 0x74, 0xc0};
    record(InstallMidFunctionJump(addr::kMidHistoricEventMask64, sizeof(kMidHistEvMask),
                                  kMidHistEvMask,
                                  reinterpret_cast<void*>(&StubHistoricEventMask64),
                                  "HistoricEventMask64"));

    static constexpr uint8_t kMidChainCulMask[90] = {
        0x48, 0x8b, 0x85, 0x98, 0xfe, 0xff, 0xff, 0x48, 0x8b, 0x00, 0x8b, 0x00, 0x89, 0x85, 0xa0,
        0xfe, 0xff, 0xff, 0x45, 0x31, 0xff, 0x85, 0xc0, 0x74, 0x41, 0x4c, 0x8d, 0xa5, 0xa0, 0xfe,
        0xff, 0xff, 0x4c, 0x89, 0xe7, 0xe8, 0x36, 0xbc, 0x7f, 0xff, 0xba, 0x01, 0x00, 0x00, 0x00,
        0x89, 0xc1, 0x48, 0xd3, 0xe2, 0xf7, 0xd2, 0x21, 0x95, 0xa0, 0xfe, 0xff, 0xff, 0x89, 0xc7,
        0xe8, 0x5d, 0x1e, 0xcf, 0xff, 0xba, 0x01, 0x00, 0x00, 0x00, 0x89, 0xc1, 0x48, 0xd3, 0xe2,
        0x41, 0x09, 0xd7, 0x83, 0xbd, 0xa0, 0xfe, 0xff, 0xff, 0x00, 0x75, 0xc9, 0x45, 0x89, 0xff};
    record(InstallMidFunctionJump(addr::kMidEdbChainCultureMask64, sizeof(kMidChainCulMask),
                                  kMidChainCulMask,
                                  reinterpret_cast<void*>(&StubChainCultureMask32),
                                  "EdbChainCultureMask64"));
  }

  // 2. LookupFactionIdx, LookupCultureIdx, SetAllFactionsMask
  {
    static constexpr uint8_t kPreLookupFac[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x54, 0x53, 0x4c, 0x8d, 0x25, 0xee, 0xdb, 0x25, 0x03};
    record(InstallDetour(addr::kFnLookupFactionIdx, 18, kPreLookupFac, sizeof(kPreLookupFac),
                         reinterpret_cast<void*>(&HookedLookupFactionIdx), nullptr,
                         "LookupFactionIdx"));

    static constexpr uint8_t kPreLookupCul[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
        0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50};
    record(InstallDetour(addr::kFnLookupCultureIdx, 14, kPreLookupCul, sizeof(kPreLookupCul),
                         reinterpret_cast<void*>(&HookedLookupCultureIdx), nullptr,
                         "LookupCultureIdx"));

    static constexpr uint8_t kPreAllFac[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x8d, 0x05, 0xa5,
        0x02, 0x85, 0x03, 0x0f, 0xb6, 0x48, 0x0c};
    record(InstallDetour(addr::kFnSetAllFactionsMask, 15, kPreAllFac, sizeof(kPreAllFac),
                         reinterpret_cast<void*>(&HookedSetAllFactionsMask), nullptr,
                         "SetAllFactionsMask"));

    static constexpr uint8_t kPreLookupFacHash[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x8b, 0x0d, 0x02, 0x9f,
        0x35, 0x03, 0xb8, 0x1f, 0x00, 0x00, 0x00};
    static constexpr RipRelFixup kLookupFacHashFixup{6, 10};
    record(InstallDetourRelocated(addr::kFnLookupFactionByHashedStr, 15, kPreLookupFacHash,
                                  sizeof(kPreLookupFacHash), &kLookupFacHashFixup, 1,
                                  reinterpret_cast<void*>(&HookedLookupFactionByHashedStr),
                                  nullptr, "LookupFactionByHashedStr"));
  }

  // 3. EDU_DB relocation (deferred to OnGameMainEnter after __mod_init_func constructs old_edu) + 64-bit ownership / era
  {
    static constexpr uint8_t kPreIsOwned[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x83, 0xfa, 0x03, 0x75,
        0x09, 0x48, 0x81, 0xc7, 0xa8, 0x04, 0x00, 0x00};
    record(InstallDetour(addr::kFnEduIsOwnedByFaction, 16, kPreIsOwned, sizeof(kPreIsOwned),
                         reinterpret_cast<void*>(&HookedEduIsOwnedByFaction), nullptr,
                         "EDU::IsOwnedByFaction"));

    static constexpr uint8_t kPreGetEra[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x4c, 0x8b, 0x87, 0xb0, 0x04,
        0x00, 0x00, 0x4c, 0x8b, 0x8f, 0xb8, 0x04, 0x00, 0x00};
    record(InstallDetour(addr::kFnEduGetUnitEra, 18, kPreGetEra, sizeof(kPreGetEra),
                         reinterpret_cast<void*>(&HookedEduGetUnitEra),
                         reinterpret_cast<void**>(&g_orig_edu_get_unit_era),
                         "EDU::GetUnitEra"));
  }

  // 4. EVENT_IMAGE_DB bounds protection + 32-culture / 64-faction side table
  {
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
    static constexpr uint8_t kExpEvCulPic[15] = {
        0x48, 0x8b, 0x85, 0xc0, 0xfe, 0xff, 0xff,
        0x4c, 0x89, 0xb4, 0xd8, 0x20, 0x01, 0x00, 0x00};
    const auto kStubEvCulPic = make_jump_stub(reinterpret_cast<void*>(&StubEventDescSetCulPic));
    record(InstallCallPatch(0x100bb53a3ULL, sizeof(kExpEvCulPic), kExpEvCulPic,
                            kStubEvCulPic.data(), kStubEvCulPic.size(), "EventDesc_SetCulPic"));

    static constexpr uint8_t kExpEvFacPic[19] = {
        0x41, 0x8d, 0x46, 0x07,
        0x48, 0x8b, 0x8d, 0xc0, 0xfe, 0xff, 0xff,
        0x48, 0x89, 0x9c, 0xc1, 0x20, 0x01, 0x00, 0x00};
    const auto kStubEvFacPic = make_jump_stub(reinterpret_cast<void*>(&StubEventDescSetFacPic));
    record(InstallCallPatch(0x100bb5442ULL, sizeof(kExpEvFacPic), kExpEvFacPic,
                            kStubEvFacPic.data(), kStubEvFacPic.size(), "EventDesc_SetFacPic"));

    static constexpr uint8_t kExpEvFacTitle[12] = {
        0x48, 0x8b, 0x85, 0xc0, 0xfe, 0xff, 0xff,
        0x4a, 0x89, 0x5c, 0xf0, 0x28};
    const auto kStubEvFacTitle =
        make_jump_stub(reinterpret_cast<void*>(&StubEventDescSetFacTitle));
    record(InstallCallPatch(0x100bb54c2ULL, sizeof(kExpEvFacTitle), kExpEvFacTitle,
                            kStubEvFacTitle.data(), kStubEvFacTitle.size(), "EventDesc_SetFacTitle"));

    static constexpr uint8_t kPreEvRead[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x68, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnEventImageEntryRead, 20, kPreEvRead, sizeof(kPreEvRead),
                         reinterpret_cast<void*>(&HookedEventImageRead),
                         reinterpret_cast<void**>(&g_orig_event_image_read),
                         "EVENT_IMAGE_ENTRY::read"));

    static constexpr uint8_t kPreEvFmt[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x54, 0x53, 0x81, 0xfe, 0xde, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnEventImageGetFormat, 17, kPreEvFmt, sizeof(kPreEvFmt),
                         reinterpret_cast<void*>(&HookedEventImageGetFormat),
                         reinterpret_cast<void**>(&g_orig_event_image_get_format),
                         "EVENT_IMAGE_DB::get_event_format"));
  }

  // 5. BUILDING_DB (hidden_resources 64->256, levels 9->256, pics/names, requires factions)
  {
    static constexpr uint8_t kPreClear[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnBuildingDbClear, 17, kPreClear, sizeof(kPreClear),
                         reinterpret_cast<void*>(&HookedBuildingDbClear),
                         reinterpret_cast<void**>(&g_orig_building_db_clear),
                         "BUILDING_DB::clear"));

    static constexpr uint8_t kPreLookupHr[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x8b, 0x8f, 0x00, 0x04,
        0x00, 0x00, 0xb8, 0xff, 0xff, 0xff, 0xff};
    record(InstallDetour(addr::kFnLookupHiddenResByName, 15, kPreLookupHr, sizeof(kPreLookupHr),
                         reinterpret_cast<void*>(&HookedLookupHiddenResByName),
                         reinterpret_cast<void**>(&g_orig_lookup_hidden_res),
                         "LookupHiddenResByName"));

    static constexpr uint8_t kPreGetHr[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x39,
        0xb7, 0x00, 0x04, 0x00, 0x00, 0x76, 0x0e};
    record(InstallDetour(addr::kFnGetHiddenResByIdx, 14, kPreGetHr, sizeof(kPreGetHr),
                         reinterpret_cast<void*>(&HookedGetHiddenResByIdx), nullptr,
                         "GetHiddenResByIdx"));

    static constexpr uint8_t kPreHrEval1[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x89,
        0xfb, 0x4c, 0x8d, 0x35, 0xff, 0xe5, 0xfe, 0x02};
    record(InstallDetour(addr::kFnEdbHiddenResEval1, 17, kPreHrEval1, sizeof(kPreHrEval1),
                         reinterpret_cast<void*>(&HookedEdbHiddenResEval1), nullptr,
                         "EdbHiddenResEval1"));

    static constexpr uint8_t kPreHrEval2[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x89,
        0xfb, 0x4c, 0x8d, 0x35, 0x7f, 0xe0, 0xfe, 0x02};
    record(InstallDetour(addr::kFnEdbHiddenResEval2, 17, kPreHrEval2, sizeof(kPreHrEval2),
                         reinterpret_cast<void*>(&HookedEdbHiddenResEval2), nullptr,
                         "EdbHiddenResEval2"));

    static constexpr uint8_t kMidHrAdd[17] = {
        0x44, 0x8b, 0xb1, 0x00, 0x04, 0x00, 0x00, 0x49, 0x83,
        0xfe, 0x40, 0x0f, 0x84, 0x75, 0x04, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidEdbHiddenResAdd, sizeof(kMidHrAdd), kMidHrAdd,
                                  reinterpret_cast<void*>(&StubEdbAddHiddenResource),
                                  "MidEdbHiddenResAdd"));

    static constexpr uint8_t kMidRegSet[29] = {
        0x85, 0xc0, 0x78, 0x45, 0x89, 0xc2, 0xbe, 0x01, 0x00, 0x00,
        0x00, 0x89, 0xc1, 0xd3, 0xe6, 0xc1, 0xea, 0x05, 0x48, 0x8b,
        0x85, 0x50, 0xff, 0xff, 0xff, 0x09, 0x74, 0x90, 0x68};
    record(InstallMidFunctionJump(addr::kMidRegionHiddenResSet, sizeof(kMidRegSet), kMidRegSet,
                                  reinterpret_cast<void*>(&StubRegionSetHiddenRes),
                                  "MidRegionHiddenResSet"));

    static constexpr uint8_t kPreLoadBldg[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x02, 0x00, 0x00};
    record(InstallDetour(addr::kFnBuildingDbLoadBuilding, 20, kPreLoadBldg, sizeof(kPreLoadBldg),
                         reinterpret_cast<void*>(&HookedBuildingDbLoadBuilding),
                         reinterpret_cast<void**>(&g_orig_building_db_load),
                         "BUILDING_DB::load_building"));

    static constexpr uint8_t kPreLoadLvl[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x58};
    record(InstallDetour(addr::kFnBuildingDbLoadLevel, 17, kPreLoadLvl, sizeof(kPreLoadLvl),
                         reinterpret_cast<void*>(&HookedBuildingDbLoadLevel),
                         reinterpret_cast<void**>(&g_orig_building_db_load_level),
                         "BUILDING_DB::load_building_level"));

    static constexpr uint8_t kOldEdbIconLoop[17] = {
        0x48, 0x8d, 0x05, 0x3e, 0x78, 0x04, 0x03, 0x8b, 0x40,
        0x0c, 0x49, 0x83, 0xc6, 0x10, 0x49, 0x39, 0xc5};
    static constexpr uint8_t kNewEdbIconLoop[17] = {
        0x49, 0x83, 0xc6, 0x10, 0x49, 0x83, 0xfd, 0x07, 0x73,
        0x07, 0x44, 0x3b, 0x2d, 0x40, 0x78, 0x04, 0x03};
    record(PatchBytes(addr::kPatchEdbCultureIconLoop, kOldEdbIconLoop, kNewEdbIconLoop,
                      sizeof(kOldEdbIconLoop), "EdbCultureIconLoop"));

    static constexpr uint8_t kOldEdbAvailErr[4] = {0x41, 0x83, 0xfd, 0x1f};
    static constexpr uint8_t kNewEdbAvailErr[4] = {0x41, 0x83, 0xfd, 0x40};
    record(PatchBytes(addr::kPatchEdbAvailLoopErr, kOldEdbAvailErr, kNewEdbAvailErr,
                      sizeof(kOldEdbAvailErr), "EdbAvailLoopErr"));

    static constexpr uint8_t kMidLvlsRead[16] = {
        0x48, 0x89, 0xdf, 0xe8, 0x78, 0x8d, 0x7f, 0xff,
        0x85, 0xc0, 0x0f, 0x8e, 0x8c, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidEdbLevelsRead, sizeof(kMidLvlsRead), kMidLvlsRead,
                                  reinterpret_cast<void*>(&StubEdbLevelsRead),
                                  "MidEdbLevelsRead"));

    static constexpr uint8_t kMidLvlsCopy[17] = {
        0x41, 0x83, 0xbe, 0xf8, 0x00, 0x00, 0x00, 0x00, 0x74,
        0x79, 0x4c, 0x8d, 0xa5, 0xf8, 0xfd, 0xff, 0xff};
    record(InstallMidFunctionJump(addr::kMidEdbLevelsCopy, sizeof(kMidLvlsCopy), kMidLvlsCopy,
                                  reinterpret_cast<void*>(&StubEdbLevelsCopy),
                                  "MidEdbLevelsCopy"));

    static constexpr uint8_t kPreLoadPics[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xb8, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnLoadBuildingLevelPicsNames, 20, kPreLoadPics,
                         sizeof(kPreLoadPics),
                         reinterpret_cast<void*>(&HookedLoadBuildingLevelPicsNames),
                         reinterpret_cast<void**>(&g_orig_load_bldg_pics),
                         "LoadBuildingLevelPicsNames"));

    static constexpr uint8_t kPreLvlPic[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89,
        0xfb, 0x89, 0xf7, 0xe8, 0x70, 0xb2, 0xe3, 0xff};
    record(InstallDetour(addr::kFnBuildingLevelGetPicByFac, 16, kPreLvlPic, sizeof(kPreLvlPic),
                         reinterpret_cast<void*>(&HookedBuildingLevelGetPicByFac), nullptr,
                         "BUILDING_LEVEL::GetPicByFac"));

    static constexpr uint8_t kPreLvlDesc[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89,
        0xfb, 0x89, 0xf7, 0xe8, 0x30, 0xb2, 0xe3, 0xff};
    record(InstallDetour(addr::kFnBuildingLevelGetDescByFac, 16, kPreLvlDesc, sizeof(kPreLvlDesc),
                         reinterpret_cast<void*>(&HookedBuildingLevelGetDescByFac), nullptr,
                         "BUILDING_LEVEL::GetDescByFac"));

    static constexpr uint8_t kPreLvlName1[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf0, 0x48, 0x8b,
        0x44, 0xc7, 0x10, 0x5d, 0xc3, 0x0f, 0x1f, 0x00};
    record(InstallDetour(addr::kFnBuildingLevelGetNameByFac, 16, kPreLvlName1, sizeof(kPreLvlName1),
                         reinterpret_cast<void*>(&HookedBuildingLevelGetNameByFac), nullptr,
                         "BUILDING_LEVEL::GetNameByFac"));

    static constexpr uint8_t kPreLvlName2[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf0, 0x48, 0x8b,
        0x84, 0xc7, 0x08, 0x01, 0x00, 0x00, 0x5d, 0xc3};
    record(InstallDetour(addr::kFnBuildingLevelGetName2ByFac, 16, kPreLvlName2,
                         sizeof(kPreLvlName2),
                         reinterpret_cast<void*>(&HookedBuildingLevelGetName2ByFac), nullptr,
                         "BUILDING_LEVEL::GetName2ByFac"));

    static constexpr uint8_t kPreChainPic[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
        0x48, 0x8b, 0x9f, 0xe8, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnBuildingChainGetPic1, 14, kPreChainPic, sizeof(kPreChainPic),
                         reinterpret_cast<void*>(&HookedChainGetPic1), nullptr, "ChainGetPic1"));
    record(InstallDetour(addr::kFnBuildingChainGetPic2, 14, kPreChainPic, sizeof(kPreChainPic),
                         reinterpret_cast<void*>(&HookedChainGetPic2), nullptr, "ChainGetPic2"));
    record(InstallDetour(addr::kFnBuildingChainGetPic3, 14, kPreChainPic, sizeof(kPreChainPic),
                         reinterpret_cast<void*>(&HookedChainGetPic3), nullptr, "ChainGetPic3"));

    static constexpr uint8_t kPreChainName[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf0, 0x48, 0x69, 0xc0, 0xc8,
        0x04, 0x00, 0x00, 0x48, 0x03, 0x87, 0xe8, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnBuildingChainGetName1, 20, kPreChainName, sizeof(kPreChainName),
                         reinterpret_cast<void*>(&HookedChainGetName1), nullptr, "ChainGetName1"));
    record(InstallDetour(addr::kFnBuildingChainGetName2, 20, kPreChainName, sizeof(kPreChainName),
                         reinterpret_cast<void*>(&HookedChainGetName2), nullptr, "ChainGetName2"));
    record(InstallDetour(addr::kFnBuildingChainGetName3, 20, kPreChainName, sizeof(kPreChainName),
                         reinterpret_cast<void*>(&HookedChainGetName3), nullptr, "ChainGetName3"));

    static constexpr uint8_t kPreParseReqFac[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18, 0x49, 0x89, 0xd6};
    record(InstallDetour(addr::kFnEdbParseRequiresFactions, 20, kPreParseReqFac,
                         sizeof(kPreParseReqFac),
                         reinterpret_cast<void*>(&HookedEdbParseRequiresFactions),
                         reinterpret_cast<void**>(&g_orig_edb_parse_req),
                         "ParseRequiresFactions"));

    static constexpr uint8_t kPreSetMasks[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x10};
    record(InstallDetour(addr::kFnEdbFactionReqSetMasks, 15, kPreSetMasks, sizeof(kPreSetMasks),
                         reinterpret_cast<void*>(&HookedEdbFactionReqSetMasks),
                         reinterpret_cast<void**>(&g_orig_edb_set_masks),
                         "FactionReqBase::set_masks"));

    static constexpr uint8_t kPreEval1[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf1, 0xb8, 0x01, 0x00,
        0x00, 0x00, 0x48, 0xd3, 0xe0, 0x85, 0x47, 0x08};
    record(InstallDetour(addr::kFnEdbFactionReqEval1, 17, kPreEval1, sizeof(kPreEval1),
                         reinterpret_cast<void*>(&HookedEdbFactionReqEval1), nullptr,
                         "EdbFactionReqEval1"));

    static constexpr uint8_t kPreEval2[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x0f, 0xb6, 0x4e,
        0x10, 0xb8, 0x01, 0x00, 0x00, 0x00, 0x48};
    record(InstallDetour(addr::kFnEdbFactionReqEval2, 16, kPreEval2, sizeof(kPreEval2),
                         reinterpret_cast<void*>(&HookedEdbFactionReqEval2), nullptr,
                         "EdbFactionReqEval2"));

    static constexpr uint8_t kPreEval3[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x0f, 0xb6, 0x4e,
        0x14, 0xb8, 0x01, 0x00, 0x00, 0x00, 0x48};
    record(InstallDetour(addr::kFnEdbFactionReqEval3, 16, kPreEval3, sizeof(kPreEval3),
                         reinterpret_cast<void*>(&HookedEdbFactionReqEval3), nullptr,
                         "EdbFactionReqEval3"));

    static constexpr uint8_t kPreEval4[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48,
        0x89, 0xfb, 0x48, 0x89, 0xf7, 0xe8, 0xff};
    record(InstallDetour(addr::kFnEdbFactionReqEval4, 17, kPreEval4, sizeof(kPreEval4),
                         reinterpret_cast<void*>(&HookedEdbFactionReqEval4), nullptr,
                         "EdbFactionReqEval4"));

    static constexpr uint8_t kPreChainMaxTier[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x39, 0x8f, 0xf8,
        0x00, 0x00, 0x00, 0x76, 0x56, 0x89, 0xc8};
    record(InstallDetour(addr::kFnChainIsLevelAvailAtMaxTier, 14, kPreChainMaxTier,
                         sizeof(kPreChainMaxTier),
                         reinterpret_cast<void*>(&HookedChainIsLevelAvailAtMaxTier), nullptr,
                         "ChainIsLevelAvailAtMaxTier"));

    static constexpr uint8_t kPreChainFac[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x39, 0x97, 0xf8, 0x00,
        0x00, 0x00, 0x76, 0x46, 0x41, 0x89, 0xc8};
    record(InstallDetour(addr::kFnChainIsLevelAvailForFac, 15, kPreChainFac, sizeof(kPreChainFac),
                         reinterpret_cast<void*>(&HookedChainIsLevelAvailForFac), nullptr,
                         "ChainIsLevelAvailForFac"));

    static constexpr uint8_t kPreChainAnyUpTo[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x54, 0x53, 0x44, 0x8b, 0x8f, 0xf8, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnChainHasAnyLevelUpTo, 18, kPreChainAnyUpTo,
                         sizeof(kPreChainAnyUpTo),
                         reinterpret_cast<void*>(&HookedChainHasAnyLevelUpTo), nullptr,
                         "ChainHasAnyLevelUpTo"));

    static constexpr uint8_t kPreChainAny[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x44, 0x8b, 0x87, 0xf8, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnChainHasAnyLevel, 16, kPreChainAny, sizeof(kPreChainAny),
                         reinterpret_cast<void*>(&HookedChainHasAnyLevel), nullptr,
                         "ChainHasAnyLevel"));

    // Dynamic chain buffers for 128-entry stack arrays in PopulateBuildOptions & BuildingBrowserCollect
    auto make_abs_jump_stub = [](void* target) {
      std::array<uint8_t, 14> stub{0xff, 0x25, 0x00, 0x00, 0x00, 0x00};
      const uint64_t addr = reinterpret_cast<uint64_t>(target);
      std::memcpy(stub.data() + 6u, &addr, sizeof(addr));
      return stub;
    };

    static constexpr uint8_t kPrePopBuildOpt[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x0c, 0x00, 0x00};
    record(InstallDetour(0x100a4db50ULL, 20, kPrePopBuildOpt, sizeof(kPrePopBuildOpt),
                         reinterpret_cast<void*>(&HookedPopulateBuildOptions),
                         reinterpret_cast<void**>(&g_orig_populate_build_options),
                         "PopulateBuildOptions"));

    static constexpr uint8_t kExpBuildOptStore[8] = {0x4c, 0x89, 0xac, 0xc5, 0xa0, 0xfb, 0xff, 0xff};
    const auto kStubBuildOptStore = make_abs_jump_stub(reinterpret_cast<void*>(&StubBuildOptStore));
    record(InstallCallPatch(0x100a4dbd7ULL, sizeof(kExpBuildOptStore), kExpBuildOptStore,
                            kStubBuildOptStore.data(), kStubBuildOptStore.size(),
                            "BuildOptChainsStore"));

    static constexpr uint8_t kExpBuildOptLoad[8] = {0x4e, 0x8b, 0xbc, 0xed, 0xa0, 0xfb, 0xff, 0xff};
    const auto kStubBuildOptLoad = make_abs_jump_stub(reinterpret_cast<void*>(&StubBuildOptLoad));
    record(InstallCallPatch(0x100a4dc7cULL, sizeof(kExpBuildOptLoad), kExpBuildOptLoad,
                            kStubBuildOptLoad.data(), kStubBuildOptLoad.size(),
                            "BuildOptChainsLoad"));

    static constexpr uint8_t kPreBrowserCollect[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x48, 0x04, 0x00, 0x00};
    record(InstallDetour(0x1001cade0ULL, 20, kPreBrowserCollect, sizeof(kPreBrowserCollect),
                         reinterpret_cast<void*>(&HookedBuildingBrowserCollect),
                         reinterpret_cast<void**>(&g_orig_building_browser_collect),
                         "BuildingBrowserCollect"));

    static constexpr uint8_t kExpBrowserPtr[7] = {0x48, 0x8d, 0x95, 0x90, 0xfb, 0xff, 0xff};
    const auto kStubBrowserPtr = make_abs_jump_stub(reinterpret_cast<void*>(&StubBrowserChainsPtr));
    record(InstallCallPatch(0x1001cae2bULL, sizeof(kExpBrowserPtr), kExpBrowserPtr,
                            kStubBrowserPtr.data(), kStubBrowserPtr.size(), "BrowserChainsPtr"));

    static constexpr uint8_t kExpBrowserLoadRax[8] = {0x4a, 0x8b, 0x84, 0xed, 0x90, 0xfb, 0xff, 0xff};
    const auto kStubBrowserLoadRax =
        make_abs_jump_stub(reinterpret_cast<void*>(&StubBrowserChainsLoadRax));
    record(InstallCallPatch(0x1001cae70ULL, sizeof(kExpBrowserLoadRax), kExpBrowserLoadRax,
                            kStubBrowserLoadRax.data(), kStubBrowserLoadRax.size(),
                            "BrowserChainsLoadRax"));

    static constexpr uint8_t kExpBrowserLoadRdi[8] = {0x4a, 0x8b, 0xbc, 0xed, 0x90, 0xfb, 0xff, 0xff};
    const auto kStubBrowserLoadRdi =
        make_abs_jump_stub(reinterpret_cast<void*>(&StubBrowserChainsLoadRdi));
    record(InstallCallPatch(0x1001cae96ULL, sizeof(kExpBrowserLoadRdi), kExpBrowserLoadRdi,
                            kStubBrowserLoadRdi.data(), kStubBrowserLoadRdi.size(),
                            "BrowserChainsLoadRdi"));

    static constexpr uint8_t kExpBrowserLoadRdx[8] = {0x4a, 0x8b, 0x94, 0xed, 0x90, 0xfb, 0xff, 0xff};
    const auto kStubBrowserLoadRdx =
        make_abs_jump_stub(reinterpret_cast<void*>(&StubBrowserChainsLoadRdx));
    record(InstallCallPatch(0x1001caf3aULL, sizeof(kExpBrowserLoadRdx), kExpBrowserLoadRdx,
                            kStubBrowserLoadRdx.data(), kStubBrowserLoadRdx.size(),
                            "BrowserChainsLoadRdx"));

  // SETTLEMENT building container by_chain[128] guards (14 sites) are installed cross-mod in
  // InstallCrossModLimitGuards() so every mod with >128 building chains is protected.
  }

  // 6. descr_character.txt (31 -> 64 factions, 7 -> 32 cultures)
  {
    static constexpr uint8_t kPreCulChar[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xf8, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnInitCultureCharSlot, 20, kPreCulChar, sizeof(kPreCulChar),
                         reinterpret_cast<void*>(&HookedInitCultureCharSlot),
                         reinterpret_cast<void**>(&g_orig_init_culture_char_slot),
                         "InitCultureCharSlot"));

    static constexpr uint8_t kPreReadCulChar[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x18, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnReadCultureCharSlot, 20, kPreReadCulChar,
                         sizeof(kPreReadCulChar),
                         reinterpret_cast<void*>(&HookedReadCultureCharSlot),
                         reinterpret_cast<void**>(&g_orig_read_culture_char_slot),
                         "ReadCultureCharSlot"));

    static constexpr uint8_t kMidCharAlloc[14] = {
        0x8b, 0x03, 0x48, 0x6b, 0xd0, 0x68, 0x48,
        0x8b, 0x4d, 0x80, 0x4c, 0x8d, 0x34, 0x11};
    record(InstallMidFunctionJump(addr::kMidCharEntryAlloc, sizeof(kMidCharAlloc), kMidCharAlloc,
                                  reinterpret_cast<void*>(&StubCharEntryAlloc),
                                  "MidCharEntryAlloc"));

    static constexpr uint8_t kMidCharFacPtr[26] = {
        0x83, 0xf8, 0x1f, 0x0f, 0x84, 0x68, 0x04, 0x00, 0x00, 0x89, 0xc0, 0x48, 0x8b,
        0x8d, 0x30, 0xff, 0xff, 0xff, 0x4c, 0x89, 0xb4, 0xc1, 0x70, 0xf2, 0xff, 0xff};
    record(InstallMidFunctionJump(addr::kMidCharFactionPtrStore, sizeof(kMidCharFacPtr),
                                  kMidCharFacPtr,
                                  reinterpret_cast<void*>(&StubCharStoreFactionPtr),
                                  "MidCharFactionPtrStore"));
  }

  // 7. descr_names.txt (31 -> 64 factions)
  {
    static constexpr uint8_t kMidNames[20] = {
        0x8b, 0x45, 0xd0, 0x4c, 0x69, 0xf0, 0xe0, 0x03, 0x00, 0x00,
        0x48, 0x8d, 0x05, 0x21, 0x17, 0x4c, 0x03, 0x49, 0x01, 0xc6};
    record(InstallMidFunctionJump(addr::kMidDescrNamesLookup, sizeof(kMidNames), kMidNames,
                                  reinterpret_cast<void*>(&StubDescrNamesLookup),
                                  "MidDescrNamesLookup"));

    static constexpr uint8_t kPreNamesLoad[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x78};
    record(InstallDetour(addr::kFnDescrNamesLoad, 17, kPreNamesLoad, sizeof(kPreNamesLoad),
                         reinterpret_cast<void*>(&HookedDescrNamesLoad),
                         reinterpret_cast<void**>(&g_orig_descr_names_load),
                         "DescrNames::Load"));

    static constexpr uint8_t kPreNamesByStr[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x48, 0x81, 0xec, 0x18, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnDescrNamesLookupByStr, 16, kPreNamesByStr,
                         sizeof(kPreNamesByStr),
                         reinterpret_cast<void*>(&HookedDescrNamesLookupByStr),
                         reinterpret_cast<void**>(&g_orig_descr_names_lookup_by_str),
                         "DescrNames::LookupByStr"));

    static constexpr uint8_t kPreNamesGetConsume[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
        0x85, 0xd2, 0x78, 0x44, 0x89, 0xd3, 0x89};
    record(InstallDetour(addr::kFnDescrNamesGetAndConsume, 15, kPreNamesGetConsume,
                         sizeof(kPreNamesGetConsume),
                         reinterpret_cast<void*>(&HookedDescrNamesGetAndConsume), nullptr,
                         "DescrNames::GetAndConsume"));

    static constexpr uint8_t kPreNamesGetLoc[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x85, 0xd2, 0x78,
        0x30, 0x89, 0xf8, 0x48, 0x69, 0xc8, 0xe0};
    record(InstallDetour(addr::kFnDescrNamesGetLocStr, 17, kPreNamesGetLoc,
                         sizeof(kPreNamesGetLoc),
                         reinterpret_cast<void*>(&HookedDescrNamesGetLocStr), nullptr,
                         "DescrNames::GetLocStr"));

    static constexpr uint8_t kPreNamesByWide[19] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54,
        0x53, 0xbb, 0xff, 0xff, 0xff, 0xff, 0x48, 0x85, 0xd2};
    record(InstallDetour(addr::kFnDescrNamesLookupByWide, 19, kPreNamesByWide,
                         sizeof(kPreNamesByWide),
                         reinterpret_cast<void*>(&HookedDescrNamesLookupByWide),
                         reinterpret_cast<void**>(&g_orig_descr_names_lookup_by_wide),
                         "DescrNames::LookupByWide"));

    static constexpr uint8_t kPreNamesByHashed[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf8, 0x48,
        0x69, 0xc0, 0xe0, 0x03, 0x00, 0x00, 0x48};
    record(InstallDetour(addr::kFnDescrNamesLookupByHashed, 20, kPreNamesByHashed,
                         sizeof(kPreNamesByHashed),
                         reinterpret_cast<void*>(&HookedDescrNamesLookupByHashed), nullptr,
                         "DescrNames::LookupByHashed"));

    static constexpr uint8_t kPreNamesGetCount[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf8, 0x48, 0x69,
        0xc0, 0xe0, 0x03, 0x00, 0x00, 0x48, 0x8d};
    record(InstallDetour(addr::kFnDescrNamesGetCount, 20, kPreNamesGetCount,
                         sizeof(kPreNamesGetCount),
                         reinterpret_cast<void*>(&HookedDescrNamesGetCount), nullptr,
                         "DescrNames::GetCount"));
  }

  // 8. descr_sm_resources.txt ("livestock" + extras 29..31)
  {
    static constexpr uint8_t kPreLookupRes[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x89,
        0xfb, 0x48, 0x8d, 0x3d, 0x91, 0x66, 0x48, 0x01};
    record(InstallDetour(addr::kFnLookupResourceTypeIdx, 17, kPreLookupRes, sizeof(kPreLookupRes),
                         reinterpret_cast<void*>(&HookedLookupResourceTypeIdx), nullptr,
                         "LookupResourceTypeIdx"));

    static constexpr uint8_t kMidResLoad[22] = {
        0x44, 0x89, 0xf1, 0x4c, 0x8d, 0x2c, 0x89, 0x49, 0xc1, 0xe5, 0x04,
        0x48, 0x8d, 0x0d, 0x4a, 0xd1, 0x7e, 0x03, 0x4a, 0x8d, 0x3c, 0x29};
    record(InstallMidFunctionJump(addr::kMidResourceLoadLookup, sizeof(kMidResLoad), kMidResLoad,
                                  reinterpret_cast<void*>(&StubResourceLoadLookup),
                                  "MidResourceLoadLookup"));

    static constexpr uint8_t kPreResCreate[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
        0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50};
    record(InstallDetour(addr::kFnResourceCreateByName, 14, kPreResCreate, sizeof(kPreResCreate),
                         reinterpret_cast<void*>(&HookedResCreateByName), nullptr,
                         "Resource::CreateByName"));
    record(InstallDetour(addr::kFnResourceCreateByIdx, 14, kPreResCreate, sizeof(kPreResCreate),
                         reinterpret_cast<void*>(&HookedResCreateByIdx), nullptr,
                         "Resource::CreateByIdx"));

    static constexpr uint8_t kPreResSlot[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x89, 0xf8, 0x48,
        0x8d, 0x04, 0x80, 0x48, 0xc1, 0xe0, 0x04};
    record(InstallDetour(addr::kFnResourceGetIcon, 14, kPreResSlot, sizeof(kPreResSlot),
                         reinterpret_cast<void*>(&HookedResGetIcon), nullptr,
                         "Resource::GetIcon"));
    record(InstallDetour(addr::kFnResourceHasEntry, 14, kPreResSlot, sizeof(kPreResSlot),
                         reinterpret_cast<void*>(&HookedResHasEntry), nullptr,
                         "Resource::HasEntry"));

    // Fix 5 FACTION + 0xbd8 resource price vectors (28 -> 32 floats) + LoadResourceModels (idx 29..31).
    static constexpr uint8_t kOldRes28[5] = {0xbe, 0x1c, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewRes32[5] = {0xbe, 0x20, 0x00, 0x00, 0x00};
    for (size_t i = 0; i < 5u; ++i) {
      record(PatchBytes(addr::kPatchFactionResVecSites[i], kOldRes28, kNewRes32, 5,
                        "FactionResourceVecCap32"));
    }
    static constexpr uint8_t kPreLoadResModels[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x8b, 0x3d,
        0x43, 0xd4, 0x7e, 0x03, 0xbe, 0x1c, 0x09, 0x00, 0x00};
    static constexpr RipRelFixup kLoadResModelsFixup{9, 13};
    record(InstallDetourRelocated(addr::kFnLoadResourceModels, 18, kPreLoadResModels,
                                  sizeof(kPreLoadResModels), &kLoadResModelsFixup, 1,
                                  reinterpret_cast<void*>(&HookedLoadResourceModels),
                                  reinterpret_cast<void**>(&g_orig_load_resource_models),
                                  "LoadResourceModels"));
  }

  // 9. Phase 5A Bug-Fix Sweep: CHAR_TYPE readers, CultureChar reset/save/load,
  //    DescrNames runtime/campaign/save/load, ParseStratMask 64-bit recording.
  {
    enum class CReg : uint8_t {
      RAX = 0, RCX = 1, RDX = 2, RBX = 3, RSP = 4, RBP = 5, RSI = 6, RDI = 7,
      R8 = 8, R9 = 9, R10 = 10, R11 = 11, R12 = 12, R13 = 13, R14 = 14, R15 = 15,
    };
    auto caller_slot = [](CReg r) -> int {
      switch (r) {
        case CReg::RAX: return 0;
        case CReg::RCX: return 1;
        case CReg::RDX: return 2;
        case CReg::RSI: return 3;
        case CReg::RDI: return 4;
        case CReg::R8:  return 5;
        case CReg::R9:  return 6;
        case CReg::R10: return 7;
        case CReg::R11: return 8;
        default: return -1;
      }
    };
    auto emit_push_caller = [](std::vector<uint8_t>& out) {
      // Push in reverse order so [rsp + slot*8] gives RAX=0, RCX=1, RDX=2, RSI=3, RDI=4, R8=5..
      out.insert(out.end(), {
          0x41, 0x53,  // push %r11
          0x41, 0x52,  // push %r10
          0x41, 0x51,  // push %r9
          0x41, 0x50,  // push %r8
          0x57,        // push %rdi
          0x56,        // push %rsi
          0x52,        // push %rdx
          0x51,        // push %rcx
          0x50,        // push %rax
      });
    };
    auto emit_pop_caller = [](std::vector<uint8_t>& out) {
      out.insert(out.end(), {
          0x58,        // pop %rax
          0x59,        // pop %rcx
          0x5a,        // pop %rdx
          0x5e,        // pop %rsi
          0x5f,        // pop %rdi
          0x41, 0x58,  // pop %r8
          0x41, 0x59,  // pop %r9
          0x41, 0x5a,  // pop %r10
          0x41, 0x5b,  // pop %r11
      });
    };
    auto install_char_fac_patch = [&](uint64_t va, size_t len, const uint8_t* exp,
                                      CReg base_reg, CReg idx_reg, uint32_t type_delta,
                                      bool is_cmp, CReg dst_reg, const char* label) {
      std::vector<uint8_t> code;
      if (!is_cmp) code.push_back(0x9Cu);  // pushfq (save caller flags for movq)
      emit_push_caller(code);
      // Load rdi = base_reg (+ type_delta)
      const int bslot = caller_slot(base_reg);
      if (bslot >= 0) {
        code.insert(code.end(), {0x48u, 0x8Bu, 0x7Cu, 0x24u, static_cast<uint8_t>(bslot * 8)});
      } else {
        const uint8_t b = static_cast<uint8_t>(base_reg);
        code.push_back(static_cast<uint8_t>(b >= 8u ? 0x4Cu : 0x48u));
        code.push_back(0x89u);
        code.push_back(static_cast<uint8_t>(0xC0u | ((b & 7u) << 3) | 7u));
      }
      if (type_delta != 0u) {
        code.insert(code.end(), {0x48u, 0x81u, 0xC7u});
        for (int i = 0; i < 4; ++i) {
          code.push_back(static_cast<uint8_t>((type_delta >> (i * 8)) & 0xFFu));
        }
      }
      // Load esi = idx32
      const int islot = caller_slot(idx_reg);
      if (islot >= 0) {
        code.insert(code.end(), {0x8Bu, 0x74u, 0x24u, static_cast<uint8_t>(islot * 8)});
      } else {
        const uint8_t x = static_cast<uint8_t>(idx_reg);
        if (x >= 8u) code.push_back(0x44u);
        code.push_back(0x89u);
        code.push_back(static_cast<uint8_t>(0xC0u | ((x & 7u) << 3) | 6u));
      }
      // Align stack using callee-saved rbx (saved/restored around C call)
      code.insert(code.end(), {
          0x53u,                    // push %rbx
          0x48u, 0x89u, 0xE3u,      // movq %rsp, %rbx
          0x48u, 0x83u, 0xE4u, 0xF0u, // andq $-16, %rsp
          0x48u, 0xB8u,             // movabsq $fn, %rax
      });
      const uint64_t fn_ptr = reinterpret_cast<uint64_t>(&MfmtwCharGetFactionPtr);
      for (int i = 0; i < 8; ++i) {
        code.push_back(static_cast<uint8_t>((fn_ptr >> (i * 8)) & 0xFFu));
      }
      code.insert(code.end(), {
          0xFFu, 0xD0u,             // callq *%rax
          0x48u, 0x89u, 0xDCu,      // movq %rbx, %rsp
          0x5Bu,                    // popq %rbx
      });
      if (is_cmp) {
        code.insert(code.end(), {0x48u, 0x85u, 0xC0u});  // testq %rax, %rax (sets ZF)
        emit_pop_caller(code);  // pop never alters flags
        code.push_back(0xC3u);  // retq
      } else {
        const int dslot = caller_slot(dst_reg);
        if (dslot >= 0) {
          code.insert(code.end(), {0x48u, 0x89u, 0x44u, 0x24u, static_cast<uint8_t>(dslot * 8)});
        } else {
          const uint8_t d = static_cast<uint8_t>(dst_reg);
          code.push_back(static_cast<uint8_t>(d >= 8u ? 0x49u : 0x48u));
          code.push_back(0x89u);
          code.push_back(static_cast<uint8_t>(0xC0u | (d & 7u)));
        }
        emit_pop_caller(code);
        code.push_back(0x9Du);  // popfq
        code.push_back(0xC3u);  // retq
      }
      record(InstallCallPatch(va, len, exp, code.data(), code.size(), label));
    };

    // All 17 faction_ptrs[fid] reads across 10 kCharTypes lookup readers
    static constexpr uint8_t kCf0d2e[6] = {0x48, 0x83, 0x7c, 0xc1, 0x18, 0x00};
    static constexpr uint8_t kCf0d4c[5] = {0x4c, 0x8b, 0x64, 0xc1, 0x18};
    static constexpr uint8_t kCf100e[6] = {0x4a, 0x83, 0x7c, 0xf1, 0x18, 0x00};
    static constexpr uint8_t kCf102c[5] = {0x48, 0x8b, 0x5c, 0xc1, 0x18};
    static constexpr uint8_t kCf1559[5] = {0x48, 0x8b, 0x44, 0xc1, 0x18};
    static constexpr uint8_t kCf168f[8] = {0x48, 0x8b, 0x94, 0xc1, 0x58, 0x53, 0x00, 0x00};
    static constexpr uint8_t kCf17bb[6] = {0x4a, 0x83, 0x7c, 0xe9, 0x18, 0x00};
    static constexpr uint8_t kCf19d9[6] = {0x4a, 0x83, 0x7c, 0xe1, 0x18, 0x00};
    static constexpr uint8_t kCf1aa3[5] = {0x49, 0x8b, 0x44, 0xc5, 0x18};
    static constexpr uint8_t kCf1c37[5] = {0x4c, 0x8b, 0x7c, 0xc1, 0x18};
    static constexpr uint8_t kCf1d86[9] = {0x4a, 0x83, 0xbc, 0xf8, 0x38, 0x61, 0x00, 0x00, 0x00};
    static constexpr uint8_t kCf1d9d[8] = {0x4c, 0x8b, 0xbc, 0xc1, 0x38, 0x61, 0x00, 0x00};
    static constexpr uint8_t kCf1ef2[8] = {0x48, 0x8b, 0x84, 0xc1, 0x38, 0x61, 0x00, 0x00};

    install_char_fac_patch(0x1008a0d2eULL, 6, kCf0d2e, CReg::RCX, CReg::RAX, 0u, true, CReg::RAX, "CharFacPtr_0d2e");
    install_char_fac_patch(0x1008a0d4cULL, 5, kCf0d4c, CReg::RCX, CReg::RAX, 0u, false, CReg::R12, "CharFacPtr_0d4c");
    install_char_fac_patch(0x1008a100eULL, 6, kCf100e, CReg::RCX, CReg::R14, 0u, true, CReg::RAX, "CharFacPtr_100e");
    install_char_fac_patch(0x1008a102cULL, 5, kCf102c, CReg::RCX, CReg::RAX, 0u, false, CReg::RBX, "CharFacPtr_102c");
    install_char_fac_patch(0x1008a1559ULL, 5, kCf1559, CReg::RCX, CReg::RAX, 0u, false, CReg::RAX, "CharFacPtr_1559");
    install_char_fac_patch(0x1008a168fULL, 8, kCf168f, CReg::RCX, CReg::RAX, 0x5340u, false, CReg::RDX, "CharFacPtr_168f");
    install_char_fac_patch(0x1008a17bbULL, 6, kCf17bb, CReg::RCX, CReg::R13, 0u, true, CReg::RAX, "CharFacPtr_17bb");
    install_char_fac_patch(0x1008a17d9ULL, 5, kCf1559, CReg::RCX, CReg::RAX, 0u, false, CReg::RAX, "CharFacPtr_17d9");
    install_char_fac_patch(0x1008a19d9ULL, 6, kCf19d9, CReg::RCX, CReg::R12, 0u, true, CReg::RAX, "CharFacPtr_19d9");
    install_char_fac_patch(0x1008a19f7ULL, 5, kCf1559, CReg::RCX, CReg::RAX, 0u, false, CReg::RAX, "CharFacPtr_19f7");
    install_char_fac_patch(0x1008a1aa3ULL, 5, kCf1aa3, CReg::R13, CReg::RAX, 0u, false, CReg::RAX, "CharFacPtr_1aa3");
    install_char_fac_patch(0x1008a1c19ULL, 6, kCf19d9, CReg::RCX, CReg::R12, 0u, true, CReg::RAX, "CharFacPtr_1c19");
    install_char_fac_patch(0x1008a1c37ULL, 5, kCf1c37, CReg::RCX, CReg::RAX, 0u, false, CReg::R15, "CharFacPtr_1c37");
    install_char_fac_patch(0x1008a1d86ULL, 9, kCf1d86, CReg::RAX, CReg::R15, 0x6120u, true, CReg::RAX, "CharFacPtr_1d86");
    install_char_fac_patch(0x1008a1d9dULL, 8, kCf1d9d, CReg::RCX, CReg::RAX, 0x6120u, false, CReg::R15, "CharFacPtr_1d9d");
    install_char_fac_patch(0x1008a1edbULL, 9, kCf1d86, CReg::RAX, CReg::R15, 0x6120u, true, CReg::RAX, "CharFacPtr_1edb");
    install_char_fac_patch(0x1008a1ef2ULL, 8, kCf1ef2, CReg::RCX, CReg::RAX, 0x6120u, false, CReg::RAX, "CharFacPtr_1ef2");

    // 2 entries[idx] reads inside 0x1008a1220: r14=type_base, eax=idx -> r15=off, rsi=r14+r15
    {
      static constexpr uint8_t kCfEntries[8] = {0x4c, 0x6b, 0xf8, 0x68, 0x4b, 0x8d, 0x34, 0x37};
      std::vector<uint8_t> code;
      code.push_back(0x9Cu);  // pushfq
      emit_push_caller(code);
      code.insert(code.end(), {0x4Cu, 0x89u, 0xF7u});  // movq %r14, %rdi
      code.insert(code.end(), {0x8Bu, 0x34u, 0x24u});  // movl (%rsp), %esi (saved eax)
      code.insert(code.end(), {
          0x53u, 0x48u, 0x89u, 0xE3u, 0x48u, 0x83u, 0xE4u, 0xF0u, 0x48u, 0xB8u});
      const uint64_t fn_ptr = reinterpret_cast<uint64_t>(&MfmtwCharEntryR15Offset);
      for (int i = 0; i < 8; ++i) {
        code.push_back(static_cast<uint8_t>((fn_ptr >> (i * 8)) & 0xFFu));
      }
      code.insert(code.end(), {
          0xFFu, 0xD0u,              // call *%rax
          0x48u, 0x89u, 0xDCu,       // mov %rbx, %rsp
          0x5Bu,                     // pop %rbx
          0x49u, 0x89u, 0xC7u,       // movq %rax, %r15
      });
      emit_pop_caller(code);
      code.insert(code.end(), {0x4Bu, 0x8Du, 0x34u, 0x37u});  // leaq (%r15,%r14), %rsi
      code.push_back(0x9Du);  // popfq
      code.push_back(0xC3u);  // retq
      record(InstallCallPatch(0x1008a13d0ULL, 8, kCfEntries, code.data(), code.size(), "CharEntries_13d0"));
      record(InstallCallPatch(0x1008a147cULL, 8, kCfEntries, code.data(), code.size(), "CharEntries_147c"));
    }

    // 4 whole-table CHAR_TYPE functions (clamp count<=31 around orig, then process g_extra_char_entries)
    static constexpr uint8_t kPreClearChar[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
    record(InstallDetour(addr::kFnClearCharTypes, 17, kPreClearChar, sizeof(kPreClearChar),
                         reinterpret_cast<void*>(&HookedClearCharTypes),
                         reinterpret_cast<void**>(&g_orig_clear_char_types), "ClearCharTypes"));

    static constexpr uint8_t kPreValChar[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x58};
    record(InstallDetour(0x10089ffd0ULL, 17, kPreValChar, sizeof(kPreValChar),
                         reinterpret_cast<void*>(&HookedValidateCharActions),
                         reinterpret_cast<void**>(&g_orig_validate_char_actions),
                         "ValidateCharActions"));

    static constexpr uint8_t kPreLocChar[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50};
    record(InstallDetour(addr::kFnResolveCharEntryLocs, 14, kPreLocChar, sizeof(kPreLocChar),
                         reinterpret_cast<void*>(&HookedResolveCharEntryLocs),
                         reinterpret_cast<void**>(&g_orig_resolve_char_locs),
                         "ResolveCharEntryLocs"));

    static constexpr uint8_t kPreRstChar[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x8b,
        0x05, 0xc3, 0x90, 0x62, 0x03, 0x48, 0x85, 0xc0};
    static constexpr RipRelFixup kRstCharFixup{9, 13};
    record(InstallDetourRelocated(addr::kFnResetCharEntryCounters, 16, kPreRstChar, sizeof(kPreRstChar),
                                  &kRstCharFixup, 1,
                                  reinterpret_cast<void*>(&HookedResetCharEntryCounters),
                                  reinterpret_cast<void**>(&g_orig_reset_char_counters),
                                  "ResetCharEntryCounters"));

    // kCultureCharTable reset / save / load
    static constexpr uint8_t kPreResetCulChar[16] = {
        0x55, 0x48, 0x89, 0xe5, 0xb8, 0x90, 0x02, 0x00,
        0x00, 0x48, 0x8d, 0x0d, 0xb8, 0x8f, 0x62, 0x03};
    static constexpr uint8_t kPreSaveCulChar[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89,
        0xfb, 0x48, 0x8d, 0x3d, 0xb8, 0x75, 0x62, 0x03};
    static constexpr uint8_t kPreLoadCulChar[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89,
        0xfb, 0x48, 0x8d, 0x3d, 0x38, 0x75, 0x62, 0x03};
    static constexpr RipRelFixup kCulCharFixup{12, 16};
    record(InstallDetourRelocated(addr::kFnResetCultureCharCounters, 16, kPreResetCulChar,
                                  sizeof(kPreResetCulChar), &kCulCharFixup, 1,
                                  reinterpret_cast<void*>(&HookedResetCultureCharCounters),
                                  reinterpret_cast<void**>(&g_orig_reset_culture_char_counters),
                                  "ResetCultureCharCounters"));
    record(InstallDetourRelocated(addr::kFnSaveCultureCharTable, 16, kPreSaveCulChar,
                                  sizeof(kPreSaveCulChar), &kCulCharFixup, 1,
                                  reinterpret_cast<void*>(&HookedSaveCultureCharTable),
                                  reinterpret_cast<void**>(&g_orig_save_culture_char_table),
                                  "SaveCultureCharTable"));
    record(InstallDetourRelocated(addr::kFnLoadCultureCharTable, 16, kPreLoadCulChar,
                                  sizeof(kPreLoadCulChar), &kCulCharFixup, 1,
                                  reinterpret_cast<void*>(&HookedLoadCultureCharTable),
                                  reinterpret_cast<void**>(&g_orig_load_culture_char_table),
                                  "LoadCultureCharTable"));

    // DescrNames InitCampaignPools / GetRandomName / LoadSaveState / SaveSaveState
    static constexpr uint8_t kPreNames17[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
    static constexpr uint8_t kPreNamesSave17[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnDescrNamesInitCampaignPools, 17, kPreNames17, sizeof(kPreNames17),
                         reinterpret_cast<void*>(&HookedDescrNamesInitCampaignPools),
                         reinterpret_cast<void**>(&g_orig_descr_names_init_pools),
                         "DescrNames::InitCampaignPools"));
    record(InstallDetour(addr::kFnDescrNamesGetRandomName, 17, kPreNames17, sizeof(kPreNames17),
                         reinterpret_cast<void*>(&HookedDescrNamesGetRandomName), nullptr,
                         "DescrNames::GetRandomName"));
    record(InstallDetour(addr::kFnDescrNamesLoadSaveState, 17, kPreNames17, sizeof(kPreNames17),
                         reinterpret_cast<void*>(&HookedDescrNamesLoadSaveState),
                         reinterpret_cast<void**>(&g_orig_descr_names_load_save),
                         "DescrNames::LoadSaveState"));
    record(InstallDetour(addr::kFnDescrNamesSaveSaveState, 17, kPreNamesSave17,
                         sizeof(kPreNamesSave17),
                         reinterpret_cast<void*>(&HookedDescrNamesSaveSaveState),
                         reinterpret_cast<void**>(&g_orig_descr_names_save_save),
                         "DescrNames::SaveSaveState"));

    // ParseStratMask 64-bit mask recording
    static constexpr uint8_t kPreParseMask[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x58};
    record(InstallDetour(addr::kFnParseStratMask, 17, kPreParseMask, sizeof(kPreParseMask),
                         reinterpret_cast<void*>(&HookedParseStratMask),
                         reinterpret_cast<void**>(&g_orig_parse_strat_mask),
                         "ParseStratMask"));
  }

  std::fprintf(stderr,
               "[ironcrown-feral][limits] Phase 5A active: installed=%d failed=%d "
               "(religions<=64, cultures<=32, factions<=64, standing=64x64, EDU=deferred->2048, "
               "EDB hidden_res<=256 & levels<=256, descr_character<=64, descr_names<=64, "
               "resources+livestock)\n",
               stats.installed, stats.failed);
  #undef record
  return stats;
}

// ---------------------------------------------------------------------------------------------
// Construction queue (SETTLEMENT+0x480). It notes which chains are already queued in u16[128] at
// +0x000, indexed by BUILDING_CHAIN+0x18; a combined word sits at +0x100, the conversion count at
// +0x102, the six 0x50-byte items at +0x108, head +0x2E8, count +0x2F0. A chain numbered 128 or
// higher wrote its flag bit into the fields after the table: 128 the combined word, 129 the
// conversion count (nothing else could be queued), 132 and up the queued items themselves. A set
// bit turned level 0 of a one-level chain into level 1 (a level that does not exist: unbuildable,
// wrong picture) and turns done past the total (65535 turns left).
// Fix: the per-chain words are never written, and the three places that read them look at the
// queued items instead (nothing to keep in step, also after a load).
// ---------------------------------------------------------------------------------------------
namespace {

constexpr size_t kCqItems = 0x108u, kCqItemSize = 0x50u, kCqHead = 0x2E8u, kCqCount = 0x2F0u;
constexpr size_t kCqConvertCount = 0x102u, kCqSettlement = 0x300u;
constexpr uint32_t kCqSlots = 6u;
std::atomic<uint32_t> g_cq_removed{0};

template <typename T>
T& Field(void* base, size_t off) {
  return *reinterpret_cast<T*>(static_cast<char*>(base) + off);
}

// Item: +0x0 kind (0 upgrade, 1 new, 2 repair, 4 conversion), +0x8 chain, +0x10 building,
// +0x20 level, +0x30 turns, +0x34 turns done, +0x38 percent, +0x48 paid.
char* CqItem(void* queue, uint32_t i) {
  const uint32_t slot = (Field<uint32_t>(queue, kCqHead) + i) % kCqSlots;
  return static_cast<char*>(queue) + kCqItems + slot * kCqItemSize;
}

uint32_t CqCount(void* queue) { return std::min(Field<uint32_t>(queue, kCqCount), kCqSlots); }

// The game's flag bits: 1 = construction of some sort queued, 2 = repair queued.
uint16_t CqKindBit(uint32_t kind) { return kind == 2u ? 2u : (kind <= 1u || kind == 4u) ? 1u : 0u; }

bool CqChainQueued(void* queue, void* chain, uint16_t want) {
  if (!queue || !chain) return false;
  const bool shared = Field<uint8_t>(chain, 0xABu) != 0u;  // these chains share one flag
  for (uint32_t i = 0; i < CqCount(queue); ++i) {
    char* item = CqItem(queue, i);
    if ((CqKindBit(Field<uint32_t>(item, 0x0u)) & want) == 0u) continue;
    if (Field<uint32_t>(item, 0x38u) == 100u) continue;  // finishing: the game has let go of it
    void* other = Field<void*>(item, 0x8u);
    if (!other) continue;
    if (shared ? Field<uint8_t>(other, 0xABu) != 0u
               : Field<uint32_t>(other, 0x18u) == Field<uint32_t>(chain, 0x18u)) {
      return true;
    }
  }
  return false;
}

// Points at a building level that does not exist.
bool CqItemBroken(void* item) {
  const uint32_t kind = Field<uint32_t>(item, 0x0u);
  if (kind > 4u) return true;
  if (kind == 3u) return false;
  void* chain = Field<void*>(item, 0x8u);
  return !chain || Field<uint32_t>(item, 0x20u) >= Field<uint32_t>(chain, 0xF8u);
}

// 0x1001cc730: should this option be left out of the construction list?
uint8_t HookedCqHides(void* queue, void* item) {
  if (Field<uint16_t>(queue, kCqConvertCount) != 0u) return 1u;
  const uint16_t bit = CqKindBit(Field<uint32_t>(item, 0x0u));
  const uint32_t kind = Field<uint32_t>(item, 0x0u);
  return CqChainQueued(queue, Field<void*>(item, 0x8u), kind == 3u ? 2u : bit) ? 1u : 0u;
}

// 0x1001cc5d0: is a repair of this chain queued?
uint8_t HookedCqRepairQueued(void* queue, void* chain) {
  return CqChainQueued(queue, chain, 2u) ? 1u : 0u;
}

// 0x1001cc7a0: may this item be added? 0 yes, 2 already queued, 5 cannot be built, 6 out of date.
using CqCanAddFn = int32_t (*)(void*, void*);
CqCanAddFn g_orig_cq_can_add = nullptr;

int32_t HookedCqCanAdd(void* queue, void* item) {
  const int32_t result = g_orig_cq_can_add(queue, item);
  if (result == 1 || result == 2) return result;
  const uint32_t kind = Field<uint32_t>(item, 0x0u);
  if (kind <= 4u && kind != 3u &&
      CqChainQueued(queue, Field<void*>(item, 0x8u), CqKindBit(kind))) {
    return 2;
  }
  if (CqItemBroken(item)) return 5;
  // An upgrade to the level the building already has: the list on screen is older than the building.
  void* building = Field<void*>(item, 0x10u);
  if (kind == 0u && building && Field<uint8_t>(building, 0x50u) == Field<uint32_t>(item, 0x20u)) {
    return 6;
  }
  return result;
}

// Takes out what can never be built (queued by an older version and saved) and pays it back the way
// the game's own cancel (0x1006ab690) does; puts damaged turn counts right.
void CqRepair(void* queue) {
  char* sett = Field<char*>(queue, kCqSettlement);
  for (uint32_t i = CqCount(queue); i-- > 0u;) {
    char* item = CqItem(queue, i);
    const uint32_t total = Field<uint32_t>(item, 0x30u);
    if (CqItemBroken(item)) {
      std::fprintf(stderr, "[ironcrown-feral][buildings] removed a queued building that cannot be "
                           "built (kind %u, level %u, %u turns)\n",
                   Field<uint32_t>(item, 0x0u), Field<uint32_t>(item, 0x20u), total);
      if (sett && Field<uint8_t>(item, 0x48u) != 0u) {
        Field<uint8_t>(item, 0x48u) = 0u;
        const int32_t amount = GameFn<int32_t (*)(void*)>(0x100c00520ULL)(item);
        GameFn<void (*)(void*, int32_t, int32_t)>(0x1004731e0ULL)(sett + 0x2130, amount, 1);
        Field<int32_t>(sett, 0x2C4u) -= amount;
      }
      GameFn<void (*)(void*, uint32_t)>(0x1001ccf70ULL)(queue, i);
      ++g_cq_removed;
      continue;
    }
    if (total == 0u) continue;  // repairs: the game always queues them with 0 turns (0x10021fb5a)
    if (Field<uint32_t>(item, 0x34u) >= total || Field<uint32_t>(item, 0x38u) >= 100u) {
      Field<uint32_t>(item, 0x34u) = total - 1u;
      Field<uint32_t>(item, 0x38u) = (total - 1u) * 100u / total;
    }
  }
}

// 0x1001cd770: a construction queue advances (turn start and process_cq).
using CqAdvanceFn = void (*)(void*, void*, void*, void*);
CqAdvanceFn g_orig_cq_advance = nullptr;

void HookedCqAdvance(void* queue, void* sett, void* ctx, void* governor) {
  CqRepair(queue);
  g_orig_cq_advance(queue, sett, ctx, governor);
}

std::array<uint8_t, 14> MakeAbsJumpStub(void* target) {
  std::array<uint8_t, 14> stub{0xff, 0x25, 0x00, 0x00, 0x00, 0x00};
  const uint64_t addr = reinterpret_cast<uint64_t>(target);
  std::memcpy(stub.data() + 6u, &addr, sizeof(addr));
  return stub;
}

void* FindBldInContainer(const void* container, uint32_t chain_idx) {
  if (!container) return nullptr;
  if (chain_idx < 128u) {
    return reinterpret_cast<void* const*>(container)[chain_idx];
  }
  const auto* base = static_cast<const char*>(container);
  const uint32_t count = std::min(*reinterpret_cast<const uint32_t*>(base + 0x800u), 128u);
  const auto* list = reinterpret_cast<void* const*>(base + 0x400u);
  for (uint32_t i = 0; i < count; ++i) {
    void* bld = list[i];
    if (!bld) continue;
    const void* ch = *reinterpret_cast<void* const*>(static_cast<const char*>(bld) + 0x48u);
    if (ch && *reinterpret_cast<const uint32_t*>(static_cast<const char*>(ch) + 0x18u) == chain_idx) {
      return bld;
    }
  }
  return nullptr;
}

// 0x1001cbef0: SettlementBuildingContainer::HasChain(container, chain)
uint8_t HookedBldContainerHasChain(const void* container, const void* chain) {
  if (!container || !chain) return 0u;
  const uint32_t idx =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0x18u);
  return FindBldInContainer(container, idx) != nullptr ? 1u : 0u;
}

// 0x1001cbf10: SettlementBuildingContainer::HasChainAtLevel(container, chain, min_level)
uint8_t HookedBldContainerHasChainAtLevel(const void* container, const void* chain,
                                          uint32_t min_level) {
  if (!container || !chain) return 0u;
  const uint32_t idx =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0x18u);
  void* bld = FindBldInContainer(container, idx);
  if (!bld) return 0u;
  const uint32_t level =
      *reinterpret_cast<const uint8_t*>(static_cast<const char*>(bld) + 0x50u);
  return level >= min_level ? 1u : 0u;
}

extern "C" {

// Called from StubCqModFlags (0x1001cbb5f, 0x1001cbb7d, 0x1001cbcbf, 0x1001cbcdd).
__attribute__((visibility("hidden"), used)) uint32_t MfmtwCqChainFlags(void* sett, void* building) {
  if (!sett || !building) return 0u;
  void* queue = static_cast<char*>(sett) + 0x480u;
  void* chain = Field<void*>(building, 0x48u);
  uint32_t flags = 0u;
  if (CqChainQueued(queue, chain, 1u)) flags |= 1u;
  if (CqChainQueued(queue, chain, 2u)) flags |= 2u;
  return flags;
}

// Called from StubCqCoreQueued (0x1001ce518).
__attribute__((visibility("hidden"), used)) uint32_t MfmtwCqCoreQueued(void* sett,
                                                                       uint64_t flag_off) {
  if (!sett) return 0u;
  void* queue = static_cast<char*>(sett) + 0x480u;
  const bool shared = (flag_off == 0x100u);
  const uint32_t want_idx = static_cast<uint32_t>(flag_off >> 1);
  for (uint32_t i = 0; i < CqCount(queue); ++i) {
    char* item = CqItem(queue, i);
    if ((CqKindBit(Field<uint32_t>(item, 0x0u)) & 1u) == 0u) continue;
    if (Field<uint32_t>(item, 0x38u) == 100u) continue;
    void* other = Field<void*>(item, 0x8u);
    if (!other) continue;
    const bool is_shared = Field<uint8_t>(other, 0xABu) != 0u;
    if (shared ? (is_shared || Field<uint32_t>(other, 0x18u) == want_idx)
               : (!is_shared && Field<uint32_t>(other, 0x18u) == want_idx)) {
      return 1u;
    }
  }
  return 0u;
}

// 0x1001cbb5f / 0x1001cbb7d / 0x1001cbcbf / 0x1001cbcdd: movzwl 0x480(%rcx,%rax), %eax
// In: rcx = settlement, r12 = building. Out: eax = queue flags (bit 0 build, bit 1 repair).
__attribute__((naked)) void StubCqModFlags() {
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushq %rcx\n"
      "pushq %rdx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "andq $-16, %rsp\n"
      "movq %rcx, %rdi\n"
      "movq %r12, %rsi\n"
      "callq _MfmtwCqChainFlags\n"
      "leaq -64(%rbp), %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rdx\n"
      "popq %rcx\n"
      "popq %rbp\n"
      "retq\n");
}

// 0x1001ce518: testb $0x1, 0x480(%rbx,%rdx). Followed by cmovel %ecx, %eax (%rdx is dead after).
__attribute__((naked)) void StubCqCoreQueued() {
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushq %rax\n"
      "pushq %rcx\n"
      "pushq %rsi\n"
      "pushq %rdi\n"
      "pushq %r8\n"
      "pushq %r9\n"
      "pushq %r10\n"
      "pushq %r11\n"
      "andq $-16, %rsp\n"
      "movq %rbx, %rdi\n"
      "movq %rdx, %rsi\n"
      "callq _MfmtwCqCoreQueued\n"
      "movl %eax, %edx\n"
      "leaq -64(%rbp), %rsp\n"
      "popq %r11\n"
      "popq %r10\n"
      "popq %r9\n"
      "popq %r8\n"
      "popq %rdi\n"
      "popq %rsi\n"
      "popq %rcx\n"
      "popq %rax\n"
      "popq %rbp\n"
      "testb $0x1, %dl\n"
      "retq\n");
}

}  // extern "C"

HookStats InstallBuildingTableGuards() {
  HookStats stats{};
  int bld_ok = 0;
  auto record = [&](bool ok) {
    if (ok) {
      ++stats.installed;
      ++bld_ok;
    } else {
      ++stats.failed;
    }
  };
  static constexpr uint8_t kBldAdd1[8] = {0x48, 0x89, 0x34, 0xc7, 0x48, 0x8b, 0x46, 0x48};
  const auto kBldAdd1Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblStoreRsi));
  record(InstallCallPatch(0x1001c9ec2ULL, sizeof(kBldAdd1), kBldAdd1, kBldAdd1Stub.data(),
                          kBldAdd1Stub.size(), "BldTblStoreAdd1"));
  static constexpr uint8_t kBldAdd2[8] = {0x48, 0x89, 0x34, 0xc7, 0x48, 0x8b, 0x46, 0x48};
  const auto kBldAdd2Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblStoreRsi));
  record(InstallCallPatch(0x1001cb2c2ULL, sizeof(kBldAdd2), kBldAdd2, kBldAdd2Stub.data(),
                          kBldAdd2Stub.size(), "BldTblStoreAdd2"));
  static constexpr uint8_t kBldAdd3[8] = {0x49, 0x89, 0x04, 0xce, 0x48, 0x8b, 0x48, 0x48};
  const auto kBldAdd3Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblStoreRaxR14));
  record(InstallCallPatch(0x1001cbffbULL, sizeof(kBldAdd3), kBldAdd3, kBldAdd3Stub.data(),
                          kBldAdd3Stub.size(), "BldTblStoreAdd3"));
  static constexpr uint8_t kBldRem1[8] = {0x48, 0xc7, 0x04, 0xcb, 0x00, 0x00, 0x00, 0x00};
  const auto kBldRem1Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblClearRbx));
  record(InstallCallPatch(0x1001cb371ULL, sizeof(kBldRem1), kBldRem1, kBldRem1Stub.data(),
                          kBldRem1Stub.size(), "BldTblClearRemove1"));
  static constexpr uint8_t kBldRem2[8] = {0x48, 0xc7, 0x04, 0xcb, 0x00, 0x00, 0x00, 0x00};
  const auto kBldRem2Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblClearRbx));
  record(InstallCallPatch(0x1001cb446ULL, sizeof(kBldRem2), kBldRem2, kBldRem2Stub.data(),
                          kBldRem2Stub.size(), "BldTblClearRemove2"));
  static constexpr uint8_t kBldLoadR12[8] = {0x4c, 0x8b, 0xa4, 0xc1, 0x90, 0x07, 0x00, 0x00};
  const auto kBldLoadR12Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblLoadR12));
  record(InstallCallPatch(0x1001cc883ULL, sizeof(kBldLoadR12), kBldLoadR12, kBldLoadR12Stub.data(),
                          kBldLoadR12Stub.size(), "BldTblLoadR12"));
  static constexpr uint8_t kBldTestRcx[9] = {0x48, 0x83, 0xbc, 0xd1, 0x90, 0x07, 0x00, 0x00, 0x00};
  const auto kBldTestRcxStub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblTestRcxRdx));
  record(InstallCallPatch(0x1001cc8d9ULL, sizeof(kBldTestRcx), kBldTestRcx, kBldTestRcxStub.data(),
                          kBldTestRcxStub.size(), "BldTblTestRcxRdx"));
  static constexpr uint8_t kBldTestR12a[9] = {0x49, 0x83, 0xbc, 0xc4, 0x90, 0x07, 0x00, 0x00, 0x00};
  const auto kBldTestR12aStub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblTestR12Rax));
  record(InstallCallPatch(0x1001ce71cULL, sizeof(kBldTestR12a), kBldTestR12a,
                          kBldTestR12aStub.data(), kBldTestR12aStub.size(), "BldTblTestR12Rax1"));
  static constexpr uint8_t kBldTestR12b[9] = {0x49, 0x83, 0xbc, 0xc4, 0x90, 0x07, 0x00, 0x00, 0x00};
  const auto kBldTestR12bStub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblTestR12Rax));
  record(InstallCallPatch(0x1001ce74cULL, sizeof(kBldTestR12b), kBldTestR12b,
                          kBldTestR12bStub.data(), kBldTestR12bStub.size(), "BldTblTestR12Rax2"));
  static constexpr uint8_t kBldLoadR14[8] = {0x4d, 0x8b, 0xb4, 0xc6, 0x90, 0x07, 0x00, 0x00};
  const auto kBldLoadR14Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldTblLoadR14));
  record(InstallCallPatch(0x1001ce8ceULL, sizeof(kBldLoadR14), kBldLoadR14, kBldLoadR14Stub.data(),
                          kBldLoadR14Stub.size(), "BldTblLoadR14"));
  static constexpr uint8_t kBldGet1[5] = {0x48, 0x8b, 0x04, 0xc7, 0x5d};
  const auto kBldGet1Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldGetByChain));
  record(InstallCallPatch(0x1001c9e66ULL, sizeof(kBldGet1), kBldGet1, kBldGet1Stub.data(),
                          kBldGet1Stub.size(), "BldTblGetByChain1"));
  static constexpr uint8_t kBldGet2[5] = {0x48, 0x8b, 0x04, 0xc7, 0x5d};
  const auto kBldGet2Stub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubBldGetByChain));
  record(InstallCallPatch(0x1001c9e76ULL, sizeof(kBldGet2), kBldGet2, kBldGet2Stub.data(),
                          kBldGet2Stub.size(), "BldTblGetByChain2"));
  static constexpr uint8_t kPreBldHasChain[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x8b, 0x46, 0x18, 0x48, 0x83,
      0x3c, 0xc7, 0x00, 0x0f, 0x95, 0xc0, 0x5d, 0xc3};
  record(InstallDetour(0x1001cbef0ULL, 17, kPreBldHasChain, sizeof(kPreBldHasChain),
                       reinterpret_cast<void*>(&HookedBldContainerHasChain), nullptr,
                       "BldTblHasChain"));
  static constexpr uint8_t kPreBldHasChainAtLevel[14] = {
      0x55, 0x48, 0x89, 0xe5, 0x8b, 0x46, 0x18, 0x48, 0x8b, 0x04, 0xc7, 0x48, 0x85, 0xc0};
  record(InstallDetour(0x1001cbf10ULL, 14, kPreBldHasChainAtLevel, sizeof(kPreBldHasChainAtLevel),
                       reinterpret_cast<void*>(&HookedBldContainerHasChainAtLevel), nullptr,
                       "BldTblHasChainAtLevel"));
  std::fprintf(stderr,
               "[ironcrown-feral][limits] settlement building table >128 chains: %d/14 sites\n",
               bld_ok);
  return stats;
}

HookStats InstallConstructionQueueGuards() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };
  // The per-chain writes (set on add, cleared on removal).
  static constexpr uint8_t kSetBuild[5] = {0x66, 0x83, 0x0c, 0x43, 0x01};
  static constexpr uint8_t kSetRepair[5] = {0x66, 0x83, 0x0c, 0x43, 0x02};
  static constexpr uint8_t kClearBuild[5] = {0x66, 0x83, 0x24, 0x43, 0xfe};
  static constexpr uint8_t kClearRepair[5] = {0x66, 0x83, 0x24, 0x43, 0xfd};
  static constexpr uint8_t kNop5[5] = {0x0f, 0x1f, 0x44, 0x00, 0x00};
  record(PatchBytes(0x1001cc626ULL, kSetBuild, kNop5, 5, "CqChainFlagSetBuild"));
  record(PatchBytes(0x1001cc660ULL, kSetRepair, kNop5, 5, "CqChainFlagSetRepair"));
  record(PatchBytes(0x1001cc6b6ULL, kClearBuild, kNop5, 5, "CqChainFlagClearBuild"));
  record(PatchBytes(0x1001cc6feULL, kClearRepair, kNop5, 5, "CqChainFlagClearRepair"));
  // The read inside can-add: movzwl (%rbx,%rax),%eax -> xor %eax,%eax; nop; nop.
  static constexpr uint8_t kReadFlag[4] = {0x0f, 0xb7, 0x04, 0x03};
  static constexpr uint8_t kNoFlag[4] = {0x31, 0xc0, 0x90, 0x90};
  record(PatchBytes(0x1001cc81eULL, kReadFlag, kNoFlag, 4, "CqChainFlagRead"));
  // Queue flag reads inside CalculateModifiersWithQueue (0x1001cbad0) and
  // CalculateProjectedStateWithQueue (0x1001ce4a0).
  static constexpr uint8_t kModFlagsRead[8] = {0x0f, 0xb7, 0x84, 0x01, 0x80, 0x04, 0x00, 0x00};
  const auto kModFlagsStub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubCqModFlags));
  record(InstallCallPatch(0x1001cbb5fULL, sizeof(kModFlagsRead), kModFlagsRead, kModFlagsStub.data(),
                          kModFlagsStub.size(), "CqModFlagsPass1Shared"));
  record(InstallCallPatch(0x1001cbb7dULL, sizeof(kModFlagsRead), kModFlagsRead, kModFlagsStub.data(),
                          kModFlagsStub.size(), "CqModFlagsPass1Chain"));
  record(InstallCallPatch(0x1001cbcbfULL, sizeof(kModFlagsRead), kModFlagsRead, kModFlagsStub.data(),
                          kModFlagsStub.size(), "CqModFlagsPass2Shared"));
  record(InstallCallPatch(0x1001cbcddULL, sizeof(kModFlagsRead), kModFlagsRead, kModFlagsStub.data(),
                          kModFlagsStub.size(), "CqModFlagsPass2Chain"));
  static constexpr uint8_t kCoreQueuedRead[8] = {0xf6, 0x84, 0x13, 0x80, 0x04, 0x00, 0x00, 0x01};
  const auto kCoreQueuedStub = MakeAbsJumpStub(reinterpret_cast<void*>(&StubCqCoreQueued));
  record(InstallCallPatch(0x1001ce518ULL, sizeof(kCoreQueuedRead), kCoreQueuedRead,
                          kCoreQueuedStub.data(), kCoreQueuedStub.size(), "CqProjectedCoreQueued"));
  static constexpr uint8_t kPreCanAdd[20] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
                                             0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50,
                                             0x49, 0x89, 0xf7, 0x48, 0x89, 0xfb};
  record(InstallDetour(0x1001cc7a0ULL, 20, kPreCanAdd, sizeof(kPreCanAdd),
                       reinterpret_cast<void*>(&HookedCqCanAdd),
                       reinterpret_cast<void**>(&g_orig_cq_can_add), "CqCanAdd"));
  static constexpr uint8_t kPreHides[20] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
                                            0x56, 0x53, 0x50, 0xb0, 0x01, 0x66, 0x83,
                                            0xbf, 0x02, 0x01, 0x00, 0x00, 0x00};
  record(InstallDetour(0x1001cc730ULL, 20, kPreHides, sizeof(kPreHides),
                       reinterpret_cast<void*>(&HookedCqHides), nullptr, "CqHidesQueuedChain"));
  static constexpr uint8_t kPreRepair[17] = {0x55, 0x48, 0x89, 0xe5, 0x8b, 0x46, 0x18, 0x48, 0x01,
                                             0xc0, 0x80, 0xbe, 0xab, 0x00, 0x00, 0x00, 0x00};
  record(InstallDetour(0x1001cc5d0ULL, 17, kPreRepair, sizeof(kPreRepair),
                       reinterpret_cast<void*>(&HookedCqRepairQueued), nullptr, "CqRepairQueued"));
  static constexpr uint8_t kPreAdvance[14] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
                                              0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50};
  record(InstallDetour(0x1001cd770ULL, 14, kPreAdvance, sizeof(kPreAdvance),
                       reinterpret_cast<void*>(&HookedCqAdvance),
                       reinterpret_cast<void**>(&g_orig_cq_advance), "CqAdvanceRepair"));
  return stats;
}

}  // namespace

uint32_t RemovedQueueItemCount() { return g_cq_removed.load(); }

// Crash guards that need no raised cap, so they are installed for every mod.
HookStats InstallCrossModLimitGuards() {
  HookStats stats = InstallConstructionQueueGuards();
  const HookStats bld_stats = InstallBuildingTableGuards();
  stats.installed += bld_stats.installed;
  stats.failed += bld_stats.failed;
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  // The stock push_back reads its source element after freeing the old buffer,
  // and UiIconAtlas::AllocRect (0x100632d80) hands out raw interior pointers into
  // AtlasNodeVec::data (&root->tex_id). Raise the constructor's initial capacity
  // from 8 -> 1024 slots so it does not reallocate, and relocate page pointers in
  // HookedAtlasNodeVecPushBack if it ever grows past 1024.
  {
    static constexpr uint8_t kOldAtlasCap[8] = {0x48, 0xc7, 0x47, 0x70, 0x08, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewAtlasCap[8] = {0x48, 0xc7, 0x47, 0x70, 0x00, 0x04, 0x00, 0x00};
    record(PatchBytes(0x100630cc2ULL, kOldAtlasCap, kNewAtlasCap, sizeof(kOldAtlasCap),
                      "UiIconAtlas_ctor_cap"));
    static constexpr uint8_t kOldAtlasAlloc[5] = {0xbf, 0x00, 0x02, 0x00, 0x00};
    static constexpr uint8_t kNewAtlasAlloc[5] = {0xbf, 0x00, 0x00, 0x01, 0x00};
    record(PatchBytes(0x100630ccaULL, kOldAtlasAlloc, kNewAtlasAlloc, sizeof(kOldAtlasAlloc),
                      "UiIconAtlas_ctor_alloc"));
  }
  static constexpr uint8_t kPreAtlasPush[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
      0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xf3};
  record(InstallDetour(addr::kFnAtlasNodeVecPushBack, 17, kPreAtlasPush, sizeof(kPreAtlasPush),
                       reinterpret_cast<void*>(&HookedAtlasNodeVecPushBack), nullptr,
                       "AtlasNodeVec::push_back"));

  // Map figures of a character (the strat_model lines of descr_character.txt, picked by the trait
  // effect `Level`). The list itself has no limit, but the game reads any Level above 10 as 10, so
  // a 12th figure could never be shown. Now up to 127. Every one of these places then also limits
  // the number to the last line of that faction's list, so lists of up to 11 behave as before.
  // The two Title sites use the number for an optional title text and fall back without one.
  {
    static constexpr uint8_t kOldFigureCap[8] = {0x83, 0xf8, 0x0a, 0xba, 0x0a, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewFigureCap[8] = {0x83, 0xf8, 0x7f, 0xba, 0x7f, 0x00, 0x00, 0x00};
    record(PatchBytes(0x1008a0ee0ULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCap1"));
    record(PatchBytes(0x1008a1c8bULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCap2"));
    record(PatchBytes(0x1008a1dddULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCap3"));
    record(PatchBytes(0x1008a1f31ULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCap4"));
    record(PatchBytes(0x1008ae004ULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCap5"));
    record(PatchBytes(0x1008afb98ULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCap6"));
    record(PatchBytes(0x1008afd96ULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCap7"));
    record(PatchBytes(0x1008b56a4ULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCapTitle1"));
    record(PatchBytes(0x100970065ULL, kOldFigureCap, kNewFigureCap, sizeof(kOldFigureCap),
                      "MapFigureCapTitle2"));
  }

  // Siege engine lookup fallback for extended cultures + NULL guard in CreateSiegeEngine.
  {
    static constexpr uint8_t kPreLookupSiegeEngine[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x89, 0xc8, 0x89,
        0xd1, 0xba, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe2};
    record(InstallDetour(0x100366fd0ULL, 16, kPreLookupSiegeEngine,
                         sizeof(kPreLookupSiegeEngine),
                         reinterpret_cast<void*>(&HookedLookupSiegeEngine),
                         reinterpret_cast<void**>(&g_orig_lookup_siege_engine),
                         "SIEGE_ENGINE_DB::Find"));

    static constexpr uint8_t kPreCreateSiegeEngine[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x10};
    record(InstallDetour(0x1001f2350ULL, 15, kPreCreateSiegeEngine,
                         sizeof(kPreCreateSiegeEngine),
                         reinterpret_cast<void*>(&HookedCreateSiegeEngine),
                         reinterpret_cast<void**>(&g_orig_create_siege_engine),
                         "CreateSiegeEngine"));
  }
  return stats;
}

uint32_t FactionCountLive() { return FactionCount(); }
uint64_t AllFactionsMask64Live() { return AllFactionsMask64(); }

int32_t LookupFactionIdxExact(const char* name) {
  if (!name || name[0] == '\0') return -1;
  const auto* facs = *GamePtr<const char* const>(addr::kFactionDb);
  const uint32_t n = FactionCount();
  if (!facs || n == 0u) return -1;
  auto eq_ci = GameFn<uint8_t (*)(const char*, const char*)>(addr::kFnStrEqCaseInsensitive);
  for (uint32_t i = 0; i < n; ++i) {
    if (IsExtendedFactionsActive() && i == 31u) continue;
    const char* fname = *reinterpret_cast<const char* const*>(
        facs + static_cast<size_t>(i) * 0x170u + 0x08u);
    if (fname && eq_ci(fname, name)) return static_cast<int32_t>(i);
  }
  return -1;
}

void SetLiveRegionsDbBase(uintptr_t base_addr) { g_live_regions_db_base = base_addr; }

uintptr_t GetLiveRegionsDbBase() {
  return g_live_regions_db_base ? g_live_regions_db_base : GameAddr(addr::kRegionDescArray);
}

void SetFactionMask64(const uint32_t* ptr, uint64_t mask64) {
  if (!ptr) return;
  const bool on_stack = IsOnCurrentThreadStack(ptr);
  std::lock_guard<std::mutex> lock(g_faction_masks_mu);
  g_faction_masks64[ptr] = TrackedFactionMask64{mask64, static_cast<uint32_t>(mask64), on_stack};
}

uint64_t GetFactionMask64(const uint32_t* ptr) {
  if (!ptr) return 0ULL;
  std::lock_guard<std::mutex> lock(g_faction_masks_mu);
  const auto it = g_faction_masks64.find(ptr);
  if (it != g_faction_masks64.end()) {
    const uint32_t cur = *ptr;
    if (it->second.on_stack) {
      if (cur != it->second.low32) {
        g_faction_masks64.erase(it);
        return static_cast<uint64_t>(cur);
      }
      return it->second.mask64;
    }
    return (it->second.mask64 & ~0xFFFFFFFFULL) | static_cast<uint64_t>(cur);
  }
  return static_cast<uint64_t>(*ptr);
}

bool HasTrackedFactionMask64(const uint32_t* ptr) {
  if (!ptr) return false;
  std::lock_guard<std::mutex> lock(g_faction_masks_mu);
  const auto it = g_faction_masks64.find(ptr);
  if (it == g_faction_masks64.end()) return false;
  if (it->second.on_stack && *ptr != it->second.low32) {
    g_faction_masks64.erase(it);
    return false;
  }
  return true;
}

void ClearStackFactionMask64(const uint32_t* ptr) {
  if (!ptr) return;
  std::lock_guard<std::mutex> lock(g_faction_masks_mu);
  const auto it = g_faction_masks64.find(ptr);
  if (it != g_faction_masks64.end() && it->second.on_stack) {
    g_faction_masks64.erase(it);
  }
}

uint64_t ConsumeBattleAllianceMask64() {
  const uint64_t mask = g_battle_alliance_mask_accum64;
  g_battle_alliance_mask_accum64 = 0ULL;
  return mask;
}

}  // namespace mfmtw::feral
