#include "feral_addresses.h"
#include "hook_engine.h"
#include "hooks_modules.h"
#include "feralex_config.h"
#include "qol_features.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace mfmtw::feral {

namespace {

// Verified Feral static VAs (docs/m2ex-work/RE-01.md & feral_addresses.h).
constexpr uint64_t kVaParseDecisionBound = 0x1000afbf0ULL;
constexpr uint64_t kVaParseDecisionMinRet = 0x1000aeb9eULL;
constexpr uint64_t kVaParseDecisionMaxRet = 0x1000aec80ULL;
constexpr uint64_t kVaBuildDecisionState = 0x100926b20ULL;
constexpr uint64_t kVaEvaluateDecisionList1 = 0x1000ad9c0ULL;
constexpr uint64_t kVaXmlFindChildTag = 0x101839020ULL;
constexpr uint64_t kVaXmlReadTagUint32 = 0x1018398a0ULL;
constexpr uint64_t kVaAiFactionStats = 0x103a09cd8ULL;
constexpr uint64_t kVaSlaveFactionIdx = 0x101fb4254ULL;
constexpr uint64_t kVaFactionDb = 0x103a93810ULL;

constexpr uint32_t kAiFactionStatsStride = 0x40u;
constexpr uint32_t kAiFactionStatsNumEnemiesOff = 0x34u;
constexpr uint32_t kDecisionEntryStride = 0x114u;
constexpr uint32_t kUnsetBound = 0xffffffffu;
constexpr int32_t kStanceAtWar = 600;

struct alignas(8) DecisionState104 {
  uint8_t b[0x68];
};
static_assert(sizeof(DecisionState104) == 0x68,
              "DecisionState104 must match Feral's 0x68-byte decision struct");

struct BusyBoundKey {
  const void* list = nullptr;
  uint8_t list_id = 0;
  size_t entry_idx = 0;

  bool operator==(const BusyBoundKey& o) const {
    return list == o.list && list_id == o.list_id && entry_idx == o.entry_idx;
  }
};

struct BusyBoundKeyHash {
  size_t operator()(const BusyBoundKey& k) const {
    size_t h = std::hash<const void*>{}(k.list);
    h ^= static_cast<size_t>(k.list_id) + 0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= std::hash<size_t>{}(k.entry_idx) + 0x9e3779b9u + (h << 6) + (h >> 2);
    return h;
  }
};

struct BusyBoundRange {
  uint32_t min_busy = 0;
  uint32_t max_busy = kUnsetBound;
};

// Exact Feral prologue bytes verified via objdump/python against Mach-O binary.
constexpr uint8_t kExpParseDecisionBound[16] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
    0x53, 0x48, 0x83, 0xec, 0x38, 0x48, 0x89, 0xf3,
};

constexpr uint8_t kExpBuildDecisionState[20] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
    0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x81, 0xec,
    0x38, 0x01, 0x00, 0x00,
};

constexpr uint8_t kExpEvaluateDecisionList1[20] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
    0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x81, 0xec,
    0x58, 0x01, 0x00, 0x00,
};

constexpr uint8_t kExpEvaluateDecisionList2[20] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
    0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x81, 0xec,
    0x58, 0x01, 0x00, 0x00,
};

constexpr uint8_t kExpDecisionListPushHook[15] = {
    0x0f, 0x11, 0x91, 0x88, 0x00, 0x00, 0x00,
    0x0f, 0x11, 0x49, 0x78,
    0x0f, 0x11, 0x41, 0x68,
};

using ParseDecisionBoundFn = void (*)(void* xml_tag, uint8_t* bound_struct);
// System V AMD64 ABI hidden sret: out_state is passed in %rdi and returned in %rax.
using BuildDecisionStateFn = void* (*)(void* out_state, void* self, int32_t source_fid,
                                       int32_t target_fid, uint8_t flag);
using DecisionEntryLeqFn = uint8_t (*)(const void* lhs, DecisionState104 rhs);
using DecisionActionApplyFn = uint8_t (*)(const void* action, void* out_attitude);
using XmlFindChildTagFn = void (*)(void* out_tag, void* parent_tag, const char* name);
using XmlReadTagUint32Fn = void (*)(void* tag, uint32_t* out_val);

void* g_orig_parse_decision_bound = nullptr;
void* g_orig_build_decision_state = nullptr;
void* g_orig_evaluate_decision_list1 = nullptr;
void* g_orig_evaluate_decision_list2 = nullptr;

// Out-of-band side table for optional `num_busy_enemies` bounds keyed by
// (decision list ptr, list_id [0=primary +0x10, 1=secondary +0x28], entry_idx).
std::mutex g_busy_bounds_mutex;
std::unordered_map<BusyBoundKey, BusyBoundRange, BusyBoundKeyHash> g_busy_bounds_map;
std::atomic<uint64_t> g_parsed_busy_attr_count{0};

// Thread-local staging written by DetourParseDecisionBound and committed when the
// entry is pushed into its decision list vector at kPatchDecisionListPushHook.
thread_local bool tl_pending_has_busy = false;
thread_local uint32_t tl_pending_min_busy = 0;
thread_local uint32_t tl_pending_max_busy = kUnsetBound;

// Current source faction busy-enemy evaluation state for the active thread.
thread_local int32_t g_current_source_fid = -1;
thread_local int32_t g_current_busy_enemies = 0;
thread_local int32_t g_current_num_enemies_ref = 0;

bool IsReasonablePtr(const void* p) {
  const uintptr_t v = reinterpret_cast<uintptr_t>(p);
  return v >= 0x10000ULL && v < 0x0000800000000000ULL && (v & 0x7ULL) == 0ULL;
}

bool IsReasonableScalarPtr(const void* p) {
  const uintptr_t v = reinterpret_cast<uintptr_t>(p);
  return v >= 0x10000ULL && v < 0x0000800000000000ULL && (v & 0x3ULL) == 0ULL;
}

// Computes distinct living, at-war enemy factions with non-zero army strength inside
// `source_fid`'s owned regions using Feral offsets verified from the AI faction stats
// loop (0x1001753d0..0x100175c24):
//   STRAT_MAP (0x103a1fd00) + 0xB0  = regions array, stride 0x318
//   FACTION + 0x260 / +0x26C        = owned region ids (stride 8, uint32_t at +0) / count
//   REGION + 0x50 / +0x5C           = field armies (ARMY**) / count
//   REGION + 0x60 / +0x6C           = residence/besieging entries (void**) / count; ARMY* at +0x68
//   ARMY vtable[0x10/8](army)      = owner FACTION* (+0x168 = fid)
//   ARMY::GetStrength (0x100bc03f0) = uint32_t strength
int32_t ComputeBusyEnemies(int32_t source_fid) {
  if (source_fid < 0 || source_fid >= 64 || source_fid == 31) return 0;
  auto* faction_db_count = GamePtr<uint32_t>(kVaFactionDb + 0x0c);
  if (!IsReasonableScalarPtr(faction_db_count)) return 0;
  const uint32_t faction_count = *faction_db_count;
  if (faction_count == 0 || static_cast<uint32_t>(source_fid) >= faction_count) return 0;

  auto* slave_idx_ptr = GamePtr<int32_t>(kVaSlaveFactionIdx);
  const int32_t slave_fid = IsReasonableScalarPtr(slave_idx_ptr) ? *slave_idx_ptr : -1;
  if (source_fid == slave_fid) return 0;

  auto* campaign_pp = GamePtr<void*>(addr::kCampaignPtr);
  auto* strat_map_pp = GamePtr<uint8_t*>(addr::kStratMapPtr);
  if (!IsReasonablePtr(campaign_pp) || !*campaign_pp) return 0;
  if (!IsReasonablePtr(strat_map_pp) || !*strat_map_pp) return 0;

  void* camp = *campaign_pp;
  void* source_fac = GameFn<void* (*)(void*, uint32_t)>(addr::kFnGetFactionByIdx)(
      camp, static_cast<uint32_t>(source_fid));
  if (!IsReasonablePtr(source_fac)) return 0;

  auto is_alive = GameFn<uint8_t (*)(void*, uint32_t)>(addr::kFnFactionIsAlive);
  auto get_stance = GameFn<int32_t (*)(void*, uint32_t)>(addr::kFnFactionGetStance);

  const auto* fac = static_cast<const uint8_t*>(source_fac);
  const uint32_t region_count = *reinterpret_cast<const uint32_t*>(fac + 0x26C);
  const auto* region_ids = *reinterpret_cast<const uint8_t* const*>(fac + 0x260);
  if (region_count == 0 || region_count > 512u || !IsReasonablePtr(region_ids)) return 0;

  const uint8_t* regions_base = *strat_map_pp + 0xB0;
  const uint32_t max_regions = mfmtw::qol::GetConfig().extended_regions ? 512u : 256u;
  auto army_strength = GameFn<uint32_t (*)(void*)>(addr::kFnArmyGetStrength);

  std::unordered_set<int32_t> busy_enemy_fids;
  auto inspect_army = [&](void* army) {
    if (!IsReasonablePtr(army)) return;
    void** vt = *reinterpret_cast<void***>(army);
    if (!IsReasonablePtr(vt) || !vt[0x10 / 8]) return;
    void* owner = reinterpret_cast<void* (*)(void*)>(vt[0x10 / 8])(army);
    if (!IsReasonablePtr(owner)) return;
    const int32_t owner_fid =
        *reinterpret_cast<const int32_t*>(static_cast<const uint8_t*>(owner) + 0x168);
    if (owner_fid < 0 || owner_fid >= 64 || owner_fid == 31 ||
        owner_fid == source_fid || owner_fid == slave_fid ||
        static_cast<uint32_t>(owner_fid) >= faction_count) {
      return;
    }
    if (camp && is_alive && !is_alive(camp, static_cast<uint32_t>(owner_fid))) {
      return;
    }
    if (source_fac && get_stance &&
        get_stance(source_fac, static_cast<uint32_t>(owner_fid)) != kStanceAtWar) {
      return;
    }
    if (army_strength(army) > 0) {
      busy_enemy_fids.insert(owner_fid);
    }
  };

  for (uint32_t r = 0; r < region_count; ++r) {
    const uint32_t rid = *reinterpret_cast<const uint32_t*>(region_ids + r * 8u);
    if (rid >= max_regions) continue;
    const uint8_t* reg = regions_base + static_cast<uint64_t>(rid) * 0x318ULL;

    const uint32_t field_count = *reinterpret_cast<const uint32_t*>(reg + 0x5C);
    auto* const* field_armies = *reinterpret_cast<void* const* const*>(reg + 0x50);
    if (field_count > 0 && field_count <= 256u && IsReasonablePtr(field_armies)) {
      for (uint32_t i = 0; i < field_count; ++i) {
        inspect_army(field_armies[i]);
      }
    }

    const uint32_t res_count = *reinterpret_cast<const uint32_t*>(reg + 0x6C);
    auto* const* res_entries = *reinterpret_cast<void* const* const*>(reg + 0x60);
    if (res_count > 0 && res_count <= 256u && IsReasonablePtr(res_entries)) {
      for (uint32_t i = 0; i < res_count; ++i) {
        void* entry = res_entries[i];
        if (!IsReasonablePtr(entry)) continue;
        inspect_army(*reinterpret_cast<void* const*>(static_cast<const uint8_t*>(entry) + 0x68));
      }
    }
  }
  return static_cast<int32_t>(busy_enemy_fids.size());
}

int32_t ReadVerifiedNumEnemiesRef(int32_t source_fid) {
  if (source_fid < 0 || source_fid >= 64) return 0;
  auto* faction_db_count = GamePtr<uint32_t>(kVaFactionDb + 0x0c);
  if (!IsReasonableScalarPtr(faction_db_count)) return 0;
  const uint32_t faction_count = *faction_db_count;
  if (faction_count == 0 || static_cast<uint32_t>(source_fid) >= faction_count) return 0;

  auto* slave_idx_ptr = GamePtr<int32_t>(kVaSlaveFactionIdx);
  if (IsReasonableScalarPtr(slave_idx_ptr) && source_fid == *slave_idx_ptr) return 0;

  auto* campaign_pp = GamePtr<void*>(addr::kCampaignPtr);
  if (!IsReasonablePtr(campaign_pp) || !*campaign_pp) return 0;

  const uint64_t stat_va =
      kVaAiFactionStats + static_cast<uint64_t>(source_fid) * kAiFactionStatsStride +
      kAiFactionStatsNumEnemiesOff;
  auto* num_enemies_ptr = GamePtr<uint32_t>(stat_va);
  if (!IsReasonableScalarPtr(num_enemies_ptr)) return 0;
  return static_cast<int32_t>(*num_enemies_ptr);
}

bool CheckBusyEnemiesBound(const void* self, uint8_t list_id, size_t entry_idx,
                           int32_t current_busy) {
  BusyBoundRange range{};
  {
    std::lock_guard<std::mutex> lock(g_busy_bounds_mutex);
    auto it = g_busy_bounds_map.find(BusyBoundKey{self, list_id, entry_idx});
    if (it == g_busy_bounds_map.end()) return true;
    range = it->second;
  }
  const uint32_t busy = current_busy < 0 ? 0u : static_cast<uint32_t>(current_busy);
  return busy >= range.min_busy && busy <= range.max_busy;
}

uint8_t EvaluateDecisionListImpl(void* self, void* out_attitude, DecisionState104 state,
                                 size_t vec_off, uint8_t list_id) {
  if (!IsReasonablePtr(self)) return 0;
  auto leq = GameFn<DecisionEntryLeqFn>(addr::kFnDecisionEntryLeq);
  auto apply = GameFn<DecisionActionApplyFn>(addr::kFnDecisionActionApply);
  if (!leq || !apply) return 0;

  const auto* self_bytes = static_cast<const uint8_t*>(self);
  auto load_vec = [&](const uint8_t** out_begin, const uint8_t** out_end) {
    *out_begin = *reinterpret_cast<const uint8_t* const*>(self_bytes + vec_off);
    *out_end = *reinterpret_cast<const uint8_t* const*>(self_bytes + vec_off + 8u);
  };

  const uint8_t* vec_begin = nullptr;
  const uint8_t* vec_end = nullptr;
  load_vec(&vec_begin, &vec_end);

  for (size_t i = 0; ; ++i) {
    if (!vec_begin || vec_end <= vec_begin) break;
    const size_t count = static_cast<size_t>(vec_end - vec_begin) / kDecisionEntryStride;
    if (i >= count) break;

    const uint8_t* entry = vec_begin + i * kDecisionEntryStride;
    if (!leq(entry, state)) continue;

    DecisionState104 max_bound{};
    std::memcpy(&max_bound, entry + 0x68u, sizeof(max_bound));
    if (!leq(&state, max_bound)) continue;

    if (!CheckBusyEnemiesBound(self, list_id, i, g_current_busy_enemies)) continue;

    if (apply(entry + 0xd0u, out_attitude) != 0) return 1;
    load_vec(&vec_begin, &vec_end);
  }
  return 0;
}

void DetourParseDecisionBound(void* xml_tag, uint8_t* bound_struct) {
  if (g_orig_parse_decision_bound) {
    reinterpret_cast<ParseDecisionBoundFn>(g_orig_parse_decision_bound)(xml_tag, bound_struct);
  }
  if (!xml_tag || !bound_struct) return;

  auto find_child = GameFn<XmlFindChildTagFn>(kVaXmlFindChildTag);
  auto read_u32 = GameFn<XmlReadTagUint32Fn>(kVaXmlReadTagUint32);
  if (!find_child || !read_u32) return;

  // Core::Tag handle buffer (matches 0x30-byte stack temp in 0x1000afbf0).
  alignas(16) uint8_t tmp_tag[0x30] = {};
  find_child(tmp_tag, xml_tag, "num_busy_enemies");
  uint32_t busy_val = kUnsetBound;
  read_u32(tmp_tag, &busy_val);
  if (busy_val != kUnsetBound) {
    const uintptr_t ret = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    if (ret == GameAddr(kVaParseDecisionMinRet)) {
      tl_pending_min_busy = busy_val;
      tl_pending_has_busy = true;
    } else if (ret == GameAddr(kVaParseDecisionMaxRet)) {
      tl_pending_max_busy = busy_val;
      tl_pending_has_busy = true;
    }
    const uint64_t n = g_parsed_busy_attr_count.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 4) {
      std::fprintf(stderr,
                   "[ironcrown-feral][m2ex] parsed num_busy_enemies=%u (ret=%p, total=%llu)\n",
                   busy_val, reinterpret_cast<void*>(ret), static_cast<unsigned long long>(n));
    }
  }
}

void* DetourBuildDecisionState(void* out_state, void* self, int32_t source_fid,
                               int32_t target_fid, uint8_t flag) {
  g_current_source_fid = source_fid;
  g_current_num_enemies_ref = ReadVerifiedNumEnemiesRef(source_fid);
  g_current_busy_enemies = ComputeBusyEnemies(source_fid);

  if (g_orig_build_decision_state) {
    return reinterpret_cast<BuildDecisionStateFn>(g_orig_build_decision_state)(
        out_state, self, source_fid, target_fid, flag);
  }
  return out_state;
}

uint8_t DetourEvaluateDecisionList1(void* self, void* out_attitude, DecisionState104 state) {
  return EvaluateDecisionListImpl(self, out_attitude, state, 0x10u, 0u);
}

uint8_t DetourEvaluateDecisionList2(void* self, void* out_attitude, DecisionState104 state) {
  return EvaluateDecisionListImpl(self, out_attitude, state, 0x28u, 1u);
}

}  // namespace

extern "C" void MfmtwRecordPendingBusyBounds(void* self, uint8_t is_primary) {
  const bool has_busy = tl_pending_has_busy;
  const uint32_t min_busy = tl_pending_min_busy;
  const uint32_t max_busy = tl_pending_max_busy;
  tl_pending_has_busy = false;
  tl_pending_min_busy = 0;
  tl_pending_max_busy = kUnsetBound;

  if (!has_busy || !IsReasonablePtr(self)) return;

  const size_t vec_off = is_primary ? 0x10u : 0x28u;
  const uint8_t list_id = is_primary ? 0u : 1u;
  const auto* self_bytes = static_cast<const uint8_t*>(self);
  const auto* vec_begin = *reinterpret_cast<const uint8_t* const*>(self_bytes + vec_off);
  const auto* vec_end = *reinterpret_cast<const uint8_t* const*>(self_bytes + vec_off + 8u);
  if (!vec_begin || vec_end < vec_begin) return;

  const size_t entry_idx = static_cast<size_t>(vec_end - vec_begin) / kDecisionEntryStride;
  std::lock_guard<std::mutex> lock(g_busy_bounds_mutex);
  g_busy_bounds_map[BusyBoundKey{self, list_id, entry_idx}] = BusyBoundRange{min_busy, max_busy};
}

HookStats InstallM2exEngineHooks() {
  HookStats stats;
  if (!mfmtw::qol::GetConfig().m2ex_mode) {
    return stats;
  }

  // Literal InstallDetour/InstallCallPatch calls with unique constexpr byte arrays.
  if (InstallDetour(kVaParseDecisionBound, 16,
                    kExpParseDecisionBound, 16,
                    reinterpret_cast<void*>(&DetourParseDecisionBound),
                    &g_orig_parse_decision_bound,
                    "m2ex.campaign_ai.parse_decision_bound")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }

  if (InstallDetour(kVaBuildDecisionState, 20,
                    kExpBuildDecisionState, 20,
                    reinterpret_cast<void*>(&DetourBuildDecisionState),
                    &g_orig_build_decision_state,
                    "m2ex.campaign_ai.build_decision_state")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }

  if (InstallDetour(kVaEvaluateDecisionList1, 20,
                    kExpEvaluateDecisionList1, 20,
                    reinterpret_cast<void*>(&DetourEvaluateDecisionList1),
                    &g_orig_evaluate_decision_list1,
                    "m2ex.campaign_ai.evaluate_decision_list1")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }

  if (InstallDetour(addr::kFnEvaluateDecisionList2, 20,
                    kExpEvaluateDecisionList2, 20,
                    reinterpret_cast<void*>(&DetourEvaluateDecisionList2),
                    &g_orig_evaluate_decision_list2,
                    "m2ex.campaign_ai.evaluate_decision_list2")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }

  {
    const uintptr_t record_fn = reinterpret_cast<uintptr_t>(&MfmtwRecordPendingBusyBounds);
    uint8_t stub[] = {
        // Original 15 bytes from 0x1000af2e1:
        0x0f, 0x11, 0x91, 0x88, 0x00, 0x00, 0x00,  // movups %xmm2, 0x88(%rcx)
        0x0f, 0x11, 0x49, 0x78,                    // movups %xmm1, 0x78(%rcx)
        0x0f, 0x11, 0x41, 0x68,                    // movups %xmm0, 0x68(%rcx)
        // Call MfmtwRecordPendingBusyBounds(self, is_primary):
        0x48, 0x8b, 0x7d, 0xb8,                    // movq -0x48(%rbp), %rdi
        0x0f, 0xb6, 0x75, 0xa0,                    // movzbl -0x60(%rbp), %esi
        0x83, 0xe6, 0x01,                          // andl $1, %esi
        // Align %rsp (8 mod 16 on entry -> 0 mod 16 before callq):
        0x48, 0x83, 0xec, 0x08,                    // subq $8, %rsp
        0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0,        // movabs $MfmtwRecordPendingBusyBounds, %rax
        0xff, 0xd0,                                // callq *%rax
        0x48, 0x83, 0xc4, 0x08,                    // addq $8, %rsp
        0xc3,                                      // retq
    };
    std::memcpy(stub + 32, &record_fn, sizeof(record_fn));
    if (InstallCallPatch(addr::kPatchDecisionListPushHook, sizeof(kExpDecisionListPushHook),
                         kExpDecisionListPushHook, stub, sizeof(stub),
                         "m2ex.campaign_ai.decision_list_push_hook")) {
      ++stats.installed;
    } else {
      ++stats.failed;
    }
  }

  std::fprintf(stderr,
               "[ironcrown-feral][m2ex] engine hooks active: installed=%d failed=%d "
               "(num_busy_enemies parse/state/push/eval1/eval2 enforcement active)\n",
               stats.installed, stats.failed);
  return stats;
}

void OnM2exCampaignTurnStart(void* faction) {
  if (!mfmtw::qol::GetConfig().m2ex_mode) return;
  const auto& m2cfg = mfmtw::qol::GetM2exConfig();
  if (!m2cfg.siege_surrender) return;

  static std::atomic<bool> s_logged_once{false};
  if (!s_logged_once.exchange(true, std::memory_order_relaxed)) {
    std::fprintf(stderr,
                 "[ironcrown-feral][m2ex] siege_surrender active (diagnostic-only; "
                 "no settlement mutation until Feral siege offsets are verified): "
                 "odds=%.2f odds_certain=%.2f max_chance=%.2f relief_radius=%d wall_bonus=%.2f "
                 "faction=%p\n",
                 static_cast<double>(m2cfg.siege_surrender_odds),
                 static_cast<double>(m2cfg.siege_surrender_odds_certain),
                 static_cast<double>(m2cfg.siege_surrender_max_chance),
                 m2cfg.siege_surrender_relief_radius,
                 static_cast<double>(m2cfg.siege_surrender_wall_bonus),
                 faction);
  }
}

}  // namespace mfmtw::feral
