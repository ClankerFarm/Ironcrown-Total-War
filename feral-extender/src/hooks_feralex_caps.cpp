// M2EX-CAPS (CAPS-02): engine consumers for descr_caps_ex / descr_ex / descr_difficulty
// fields that were parsed by feralex_config but had no effect.
//
//   * descr_difficulty fatigue_modifier -> battle fatigue difficulty table (0x101b83b80)
//   * battle_time_multiplier            -> BATTLE_STATE clock tick (0x100137d51)
//   * population_on_recruit             -> SETTLEMENT recruitment queue add/cancel
//                                          (0x1006aa900 / 0x1006a35f0)
//
// Everything is installed only in M2EX Mode (the caller gates the installer on
// cfg.m2ex_mode) and every runtime path re-checks GetConfig().m2ex_mode plus the data
// field, so a value of 1.0 / false / absent file behaves exactly like stock.
#include "hooks_modules.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <unordered_map>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "feralex_config.h"
#include "qol_features.h"

extern "C" {
uintptr_t g_mfmtw_m2ex_clock_resume = 0;
void MfmtwM2exBattleClockAdvance(uint8_t* state);
int32_t MfmtwM2exBattleMoraleBonus(int32_t diff);

// Replaces 0x100137d51..0x100137d6e of the BATTLE_STATE tick (rbx = state). The frame is
// 16-byte aligned here (push rbp/rbx/rax), only rbx is live, so a plain call is safe.
__attribute__((naked)) void MfmtwM2exBattleClockStub() {
  __asm__ volatile(
      "movq %%rbx, %%rdi\n\t"
      "callq _MfmtwM2exBattleClockAdvance\n\t"
      "jmpq *_g_mfmtw_m2ex_clock_resume(%%rip)\n\t" ::: "memory");
}
}

namespace mfmtw::feral {

namespace {

// ============================================================================
// 1. descr_difficulty fatigue_modifier
// ============================================================================

float* g_fatigue_table = nullptr;  // near slab; leaq at 0x10064dfeb points here

void RefreshFatigueTable() {
  if (!g_fatigue_table) return;
  const bool active = mfmtw::qol::GetConfig().m2ex_mode &&
                      !mfmtw::qol::GetDifficultyModifiers().empty();
  for (int i = 0; i < 4; ++i) {
    g_fatigue_table[i] = active ? mfmtw::qol::EffectiveBattleFatigue(i)
                                : mfmtw::qol::VanillaBattleFatigue(i);
  }
  std::fprintf(stderr,
               "[ironcrown-feral][m2ex-caps] battle fatigue table %s: %.2f/%.2f/%.2f/%.2f\n",
               active ? "from descr_difficulty" : "vanilla",
               static_cast<double>(g_fatigue_table[0]), static_cast<double>(g_fatigue_table[1]),
               static_cast<double>(g_fatigue_table[2]), static_cast<double>(g_fatigue_table[3]));
}

void OnM2exConfigLoaded() { RefreshFatigueTable(); }

// ============================================================================
// 2. battle_time_multiplier
// ============================================================================

const void* g_clock_last_state = nullptr;
uint32_t g_clock_last_ms = 0;
double g_clock_frac = 0.0;

// ============================================================================
// 3. population_on_recruit
// ============================================================================

using QueueRecruitFn = uint8_t (*)(void* sett, void* item);
using RemoveQueueItemFn = uint64_t (*)(void* sett, uint32_t idx, uint8_t flag, uint8_t refund);

QueueRecruitFn g_orig_queue_recruit = nullptr;
RemoveQueueItemFn g_orig_remove_queue_item = nullptr;

struct PopCharge {
  const void* key = nullptr;  // EDU* (new recruit) or UNIT* (retrain)
  uint8_t type = 0;
  int32_t charged = 0;
};

std::mutex g_pop_mu;
std::unordered_map<const void*, std::deque<PopCharge>> g_pop_charges;  // by SETTLEMENT*
constexpr size_t kMaxChargesPerSettlement = 32;

bool PopulationOnRecruitActive() {
  return mfmtw::qol::GetConfig().m2ex_mode && mfmtw::qol::GetM2exConfig().population_on_recruit;
}

int32_t ReadPopulation(const void* sett) {
  return *reinterpret_cast<const int32_t*>(static_cast<const char*>(sett) + 0x22B4);
}

// SETTLEMENT_STATS (sett+0x2130)::SetPopulation clamps to the level's minimum and stores
// at +0x184 (= sett+0x22B4).
void WritePopulation(void* sett, int64_t value) {
  value = std::clamp<int64_t>(value, 0, 2000000000LL);
  GameFn<void (*)(void*, int32_t)>(addr::kFnSetPopulation)(static_cast<char*>(sett) + 0x2130,
                                                          static_cast<int32_t>(value));
}

int BaseSoldiers(const void* edu, int full) {
  const int base = *reinterpret_cast<const uint16_t*>(static_cast<const char*>(edu) + 0x198);
  return base > 0 ? base : full;
}

// Men a queue item recruits: a new unit's full strength, or the men a retrain restores.
// population_normalise uses the EDU base size instead of the unit-size-scaled one.
bool QueueItemMen(const void* item, const void** key_out, uint8_t* type_out, int* men_out) {
  if (!item) return false;
  const auto* it = static_cast<const char*>(item);
  const uint8_t type = *reinterpret_cast<const uint8_t*>(it + 0x11);
  const void* ptr = *reinterpret_cast<const void* const*>(it);
  if (!ptr) return false;
  auto full_soldiers = GameFn<int32_t (*)(const void*)>(addr::kFnEduGetFullSoldiers);
  const bool normalise = mfmtw::qol::GetM2exConfig().population_normalise;
  int men = 0;
  if (type == 0) {
    const int full = full_soldiers(ptr);
    men = normalise ? BaseSoldiers(ptr, full) : full;
  } else if (type == 3 || type == 4) {
    const void* edu = *reinterpret_cast<const void* const*>(static_cast<const char*>(ptr) + 0x480);
    if (!edu) return false;
    const int full = full_soldiers(edu);
    const int cur = *reinterpret_cast<const int32_t*>(static_cast<const char*>(ptr) + 0x724);
    men = std::max(0, full - cur);
    if (normalise && full > 0) {
      men = static_cast<int>(std::lround(static_cast<double>(men) * BaseSoldiers(edu, full) / full));
    }
  } else {
    return false;  // agents / other queue entries cost no population
  }
  if (men <= 0 || men > 100000) return false;
  *key_out = ptr;
  *type_out = type;
  *men_out = men;
  return true;
}

void RefreshSettlementPanel(void* sett) {
  void* strat_ui = *GamePtr<void*>(addr::kStratUiPtr);
  if (!strat_ui || !sett) return;
  GameFn<void (*)(void*, void*, int32_t)>(addr::kFnRefreshSettlementUiRq)(strat_ui, sett, 0);
}

uint8_t HookedQueueRecruit(void* sett, void* item) {
  const void* key = nullptr;
  uint8_t type = 0;
  int men = 0;
  const bool charge = PopulationOnRecruitActive() && sett && QueueItemMen(item, &key, &type, &men);
  const uint8_t ok = g_orig_queue_recruit(sett, item);
  if (!ok || !charge) return ok;

  const int32_t before = ReadPopulation(sett);
  WritePopulation(sett, static_cast<int64_t>(before) - men);
  const int32_t charged = std::max(0, before - ReadPopulation(sett));
  {
    std::lock_guard<std::mutex> lock(g_pop_mu);
    auto& q = g_pop_charges[sett];
    q.push_back(PopCharge{key, type, charged});
    while (q.size() > kMaxChargesPerSettlement) q.pop_front();
  }
  RefreshSettlementPanel(sett);
  mfmtw::qol::DiagLog("pop_recruit", "sett=%p type=%u men=%d charged=%d pop %d->%d", sett,
                      static_cast<unsigned>(type), men, charged, before, ReadPopulation(sett));
  return ok;
}

uint64_t HookedRemoveQueueItem(void* sett, uint32_t idx, uint8_t flag, uint8_t refund) {
  const void* key = nullptr;
  uint8_t type = 0;
  int men = 0;
  bool have_item = false;
  if (sett && PopulationOnRecruitActive() &&
      idx < *reinterpret_cast<const uint32_t*>(static_cast<const char*>(sett) + 0x460)) {
    void* item = GameFn<void* (*)(void*, uint32_t)>(addr::kFnRecruitQueueAt)(
        static_cast<char*>(sett) + 0x2D0, idx);
    have_item = QueueItemMen(item, &key, &type, &men);
  }
  const uint64_t ret = g_orig_remove_queue_item(sett, idx, flag, refund);
  if (!have_item) return ret;

  if (!refund) {
    // Completed recruit: drop the oldest matching charge entry so stale entries do not accumulate.
    std::lock_guard<std::mutex> lock(g_pop_mu);
    auto found = g_pop_charges.find(sett);
    if (found != g_pop_charges.end()) {
      auto& q = found->second;
      for (auto it = q.begin(); it != q.end(); ++it) {
        if (it->key == key && it->type == type) {
          q.erase(it);
          break;
        }
      }
    }
    return ret;
  }

  int amount = men;  // no record (e.g. queued before a reload): M2EX returns the men
  {
    std::lock_guard<std::mutex> lock(g_pop_mu);
    auto found = g_pop_charges.find(sett);
    if (found != g_pop_charges.end()) {
      auto& q = found->second;
      for (auto it = q.rbegin(); it != q.rend(); ++it) {
        if (it->key == key && it->type == type) {
          amount = it->charged;
          q.erase(std::next(it).base());
          break;
        }
      }
    }
  }
  if (amount > 0) {
    const int32_t before = ReadPopulation(sett);
    WritePopulation(sett, static_cast<int64_t>(before) + amount);
    RefreshSettlementPanel(sett);
    mfmtw::qol::DiagLog("pop_recruit", "cancel sett=%p type=%u refund=%d pop %d->%d", sett,
                        static_cast<unsigned>(type), amount, before, ReadPopulation(sett));
  }
  return ret;
}

}  // namespace

HookStats InstallM2exCapsHooks() {
  HookStats stats{};
  auto record = [&](bool ok) { ok ? ++stats.installed : ++stats.failed; };
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode) return stats;

  // 1. Fatigue difficulty table -> our own float[4] (vanilla values until data loads).
  g_fatigue_table = static_cast<float*>(AllocNearDataSlab(4 * sizeof(float)));
  if (g_fatigue_table) {
    for (int i = 0; i < 4; ++i) g_fatigue_table[i] = mfmtw::qol::VanillaBattleFatigue(i);
    // leaq 0x1535b8e(%rip), %rcx  (48 8d 0d disp32) -> 0x101b83b80
    static constexpr uint8_t kPfxLeaRcx[3] = {0x48, 0x8d, 0x0d};
    record(PatchRipDisp32ToAddr(0x10064dfebULL, 3, 7, kPfxLeaRcx, 3, 0x101b83b80ULL,
                                reinterpret_cast<uintptr_t>(g_fatigue_table),
                                "M2exBattleFatigueTable"));
    mfmtw::qol::SetM2exConfigLoadedHook(&OnM2exConfigLoaded);
    RefreshFatigueTable();  // in case the config was already loaded
  } else {
    record(false);
  }

  // 2. Battle clock: movl 0x5c(%rbx),%eax; addl $0x64,%eax; cvtsi2ss %rax,%xmm0;
  //    movl %eax,0x5c(%rbx); mulss 0x1a2bfd5(%rip),%xmm0; movss %xmm0,0x60(%rbx); jmp +0xd
  g_mfmtw_m2ex_clock_resume = GameAddr(addr::kMidBattleClockResume);
  static constexpr uint8_t kBattleClockTick[29] = {
      0x8b, 0x43, 0x5c, 0x83, 0xc0, 0x64, 0xf3, 0x48, 0x0f, 0x2a, 0xc0, 0x89, 0x43, 0x5c, 0xf3,
      0x0f, 0x59, 0x05, 0xd5, 0xbf, 0xa2, 0x01, 0xf3, 0x0f, 0x11, 0x43, 0x60, 0xeb, 0x0d};
  record(InstallMidFunctionJump(addr::kMidBattleClockAdvance, 29, kBattleClockTick,
                                reinterpret_cast<void*>(&MfmtwM2exBattleClockStub),
                                "M2exBattleClockMultiplier"));

  // 3. population_on_recruit: queue add / cancel.
  // push rbp; mov rsp,rbp; push r15; push r14; push r13; push r12; push rbx; push rax; mov rsi,r13
  static constexpr uint8_t kPreQueueRecruit[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57,
                                                   0x41, 0x56, 0x41, 0x55, 0x41, 0x54,
                                                   0x53, 0x50, 0x49, 0x89, 0xf5};
  record(InstallDetour(addr::kFnSettlementQueueRecruit, 17, kPreQueueRecruit,
                       sizeof(kPreQueueRecruit), reinterpret_cast<void*>(&HookedQueueRecruit),
                       reinterpret_cast<void**>(&g_orig_queue_recruit),
                       "SETTLEMENT::QueueRecruit"));
  // push rbp; mov rsp,rbp; push r15; push r14; push r13; push r12; push rbx; push rax
  static constexpr uint8_t kPreRemoveQueueItem[14] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
                                                      0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x50};
  record(InstallDetour(addr::kFnSettlementRemoveQueueItem, 14, kPreRemoveQueueItem,
                       sizeof(kPreRemoveQueueItem),
                       reinterpret_cast<void*>(&HookedRemoveQueueItem),
                       reinterpret_cast<void**>(&g_orig_remove_queue_item),
                       "SETTLEMENT::RemoveRecruitQueueItem"));

  // 4. Battle difficulty morale bonus (UNIT_MORALE::Update, 0x100b735aa..0x100b735c2, 24B).
  static constexpr uint8_t kUnitMoraleDiffBonus[24] = {
      0x41, 0x83, 0xff, 0x02, 0x77, 0x12, 0x41, 0xc1, 0xe7, 0x02, 0xb8, 0x0a,
      0x00, 0x00, 0x00, 0x44, 0x29, 0xf8, 0x89, 0x83, 0xd0, 0x01, 0x00, 0x00};
  {
    const uintptr_t morale_fn = reinterpret_cast<uintptr_t>(&MfmtwM2exBattleMoraleBonus);
    uint8_t morale_stub[] = {
        0x44, 0x89, 0xff,                          // movl %r15d, %edi
        0x48, 0x83, 0xec, 0x08,                    // subq $8, %rsp (align before callq)
        0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0,        // movabs $MfmtwM2exBattleMoraleBonus, %rax
        0xff, 0xd0,                                // callq *%rax
        0x48, 0x83, 0xc4, 0x08,                    // addq $8, %rsp
        0x89, 0x83, 0xd0, 0x01, 0x00, 0x00,        // movl %eax, 0x1d0(%rbx)
        0xc3,                                      // retq
    };
    std::memcpy(morale_stub + 9, &morale_fn, sizeof(morale_fn));
    record(InstallCallPatch(addr::kPatchUnitMoraleDiffBonus, sizeof(kUnitMoraleDiffBonus),
                            kUnitMoraleDiffBonus, morale_stub, sizeof(morale_stub),
                            "M2exBattleMoraleDiffBonus"));
  }

  std::fprintf(stderr, "[ironcrown-feral][m2ex-caps] installed=%d failed=%d\n", stats.installed,
               stats.failed);
  return stats;
}

}  // namespace mfmtw::feral

extern "C" int32_t MfmtwM2exBattleMoraleBonus(int32_t diff) {
  return mfmtw::qol::EffectiveBattleMorale(diff);
}

extern "C" void MfmtwM2exBattleClockAdvance(uint8_t* state) {
  using namespace mfmtw::feral;
  if (!state) return;
  auto* ms_ptr = reinterpret_cast<uint32_t*>(state + 0x5C);
  const uint32_t ms = *ms_ptr;
  float mult = 1.0f;
  if (mfmtw::qol::GetConfig().m2ex_mode) {
    mult = mfmtw::qol::EffectiveBattleTimeMultiplier();
    if (!std::isfinite(mult) || mult < 0.0f) mult = 1.0f;
  }
  if (state != g_clock_last_state || ms < g_clock_last_ms) g_clock_frac = 0.0;  // new battle
  uint32_t next;
  if (mult == 1.0f) {
    next = ms + 100u;  // stock: addl $0x64
    g_clock_frac = 0.0;
  } else {
    next = mfmtw::qol::AdvanceBattleClockMs(ms, mult, &g_clock_frac);
  }
  *ms_ptr = next;
  g_clock_last_state = state;
  g_clock_last_ms = next;
  // cvtsi2ss %rax (zero-extended 32-bit), mulss 0.001f -> +0x60 seconds.
  const float scale = *GamePtr<const float>(addr::kBattleClockMsToSec);
  *reinterpret_cast<float*>(state + 0x60) =
      static_cast<float>(static_cast<int64_t>(static_cast<uint64_t>(next))) * scale;
}
