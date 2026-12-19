#include "hooks_modules.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <unordered_map>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "qol_features.h"

namespace mfmtw::feral {

namespace {

using CanUseWeaponFn = uint8_t (*)(void* soldier, uint8_t primary);
using MeleeOnAttackedFn = uint8_t (*)(void* act, uint32_t msg_type, void* attacker_soldier,
                                      int32_t impact_frame, uint32_t flags);
using UpdateCombatInitFn = void (*)(void* soldier);
using FbrReadyEnterFn = void (*)(void* task);
using FbrFireUpdateFn = void (*)(void* task);
using VolleyFireUpdateFn = void (*)(void* task);
using FsmCheckTransitionFn = uint8_t (*)();

CanUseWeaponFn g_orig_can_use_weapon = nullptr;
MeleeOnAttackedFn g_orig_melee_on_attacked = nullptr;
UpdateCombatInitFn g_orig_update_combat_init = nullptr;
FbrReadyEnterFn g_orig_fbr_ready_enter = nullptr;
FbrFireUpdateFn g_orig_fbr_fire_update = nullptr;
VolleyFireUpdateFn g_orig_volley_fire_update = nullptr;
FsmCheckTransitionFn g_orig_ready_check_trans = nullptr;
FsmCheckTransitionFn g_orig_fire_check_trans = nullptr;
FsmCheckTransitionFn g_orig_reshuffle_check_trans = nullptr;

// Helpers for Two-Handed melee detection.
bool IsTwoHandedMelee(const void* soldier) {
  if (!soldier) return false;
  const auto* s = static_cast<const char*>(soldier);
  const uint32_t wf = *reinterpret_cast<const uint32_t*>(s + 0x448);
  // Skip missile weapons (bit 1 = 0x2) and short/long pikes (bits 11..12 = 0x1800).
  if ((wf & 0x2u) != 0u || (wf & 0x1800u) != 0u) return false;
  if ((wf & 0x20u) != 0u) return true;  // armour-piercing melee
  if (*reinterpret_cast<const int32_t*>(s + 0x478) >= 400) return true;
  void* unit = *reinterpret_cast<void* const*>(s + 0x698);
  if (unit) {
    void* edu = *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x480);
    if (edu && *reinterpret_cast<const float*>(static_cast<const char*>(edu) + 0x514) > 0.0f) {
      return true;
    }
  }
  return false;
}

uint8_t HookedCanUseWeapon(void* soldier, uint8_t primary) {
  if (mfmtw::qol::GetConfig().fix_pikemen && primary == 0u && soldier != nullptr) {
    void* pike_obj = *reinterpret_cast<void* const*>(static_cast<const char*>(soldier) + 0x688);
    if (pike_obj != nullptr &&
        GameFn<uint8_t (*)(void*)>(addr::kFnSoldierIsOnWall)(soldier) == 0u) {
      // Returning 0 makes SOLDIER::SelectWeapon(0) keep the primary pike equipped.
      return 0u;
    }
  }
  return g_orig_can_use_weapon(soldier, primary);
}

uint8_t HookedMeleeOnAttacked(void* act, uint32_t msg_type, void* attacker_soldier,
                                int32_t impact_frame, uint32_t flags) {
  if (mfmtw::qol::GetConfig().fix_two_handers && act != nullptr && msg_type == 9u) {
    const auto* a = static_cast<const char*>(act);
    const uint8_t stage = (*reinterpret_cast<const uint8_t*>(a + 0x08) >> 2) & 0x0Fu;
    void* self_soldier = *reinterpret_cast<void* const*>(a + 0x10);
    if (stage == 3u && IsTwoHandedMelee(self_soldier)) {
      return 0u;
    }
  }
  return g_orig_melee_on_attacked(act, msg_type, attacker_soldier, impact_frame, flags);
}

void HookedUpdateCombatInitiative(void* soldier) {
  if (mfmtw::qol::GetConfig().fix_two_handers && IsTwoHandedMelee(soldier)) {
    auto* delay_ptr = reinterpret_cast<int32_t*>(static_cast<char*>(soldier) + 0x478);
    const int32_t orig_delay = *delay_ptr;
    if (orig_delay > 350) {
      *delay_ptr = 350;
      g_orig_update_combat_init(soldier);
      *delay_ptr = orig_delay;
      return;
    }
  }
  g_orig_update_combat_init(soldier);
}

// Helpers for Gunpowder / Fire-by-Rank deadlock mitigation.
inline bool SoldierAlive(const char* s) {
  return s && (*reinterpret_cast<const uint32_t*>(s + 0x6ac) & 0x1f800u) != 0u;
}

inline uint32_t GetInlineActType(char* soldier) {
  void* act = soldier + 0x780;
  void** vt = *reinterpret_cast<void***>(act);
  if (!vt) return 0u;
  return reinterpret_cast<uint32_t (*)(void*)>(vt[0x40 / 8])(act);
}

inline bool GetInlineActFinished(char* soldier) {
  void* act = soldier + 0x780;
  void** vt = *reinterpret_cast<void***>(act);
  if (!vt) return true;
  return reinterpret_cast<uint8_t (*)(void*)>(vt[0x38 / 8])(act) == 0u;
}

inline uint8_t GetInlineActStage(const char* soldier) {
  return (*reinterpret_cast<const uint8_t*>(soldier + 0x788) >> 2) & 0x0Fu;
}

void HookedFbrReadyEnter(void* task) {
  if (mfmtw::qol::GetConfig().fix_gunpowder && task != nullptr) {
    auto* t = static_cast<char*>(task);
    if (*reinterpret_cast<const uint8_t*>(t + 0xb0) != 0u) {
      void* unit = *reinterpret_cast<void* const*>(t + 0x10);
      auto* cached_ptr = reinterpret_cast<uint32_t*>(t + 0x4c);
      const uint32_t cached = *cached_ptr;
      const uint32_t cur =
          unit ? *reinterpret_cast<const uint32_t*>(static_cast<const char*>(unit) + 0x72c) : 0u;
      if (cur > 0u && cached > cur && (cached - cur) < std::max<uint32_t>(4u, cached / 5u)) {
        *cached_ptr = cur;
      }
    }
  }
  g_orig_fbr_ready_enter(task);
}

std::unordered_map<void*, uint32_t> g_fbr_aim_ticks;
std::unordered_map<void*, uint32_t> g_volley_aim_ticks;
std::unordered_map<void*, uint32_t> g_fsm_wait_ticks[3];

void ClearBoundedMap(std::unordered_map<void*, uint32_t>& m) {
  if (m.size() > 512u) m.clear();
}

void HookedFbrFireUpdate(void* task) {
  g_orig_fbr_fire_update(task);
  if (!mfmtw::qol::GetConfig().fix_gunpowder || !task) return;

  const auto* t = static_cast<const char*>(task);
  const auto* begin = *reinterpret_cast<const char* const*>(t + 0x50);
  const auto* end = *reinterpret_cast<const char* const*>(t + 0x58);
  if (!begin || begin >= end) {
    g_fbr_aim_ticks.erase(task);
    return;
  }

  uint32_t alive_front = 0u;
  uint32_t aimed = 0u;
  for (const char* e = begin; e < end; e += 0x40) {
    if ((*reinterpret_cast<const uint8_t*>(e + 0x38) & 0x7Fu) != 0u) continue;
    auto* s = *reinterpret_cast<char* const*>(e + 0x00);
    if (!SoldierAlive(s)) continue;
    ++alive_front;
    if (GetInlineActType(s) == 0x0Au && GetInlineActStage(s) == 4u) {
      ++aimed;
    }
  }

  if (aimed == 0u || alive_front == 0u) {
    g_fbr_aim_ticks.erase(task);
    return;
  }

  ClearBoundedMap(g_fbr_aim_ticks);
  uint32_t& ticks = g_fbr_aim_ticks[task];
  ++ticks;
  if (aimed * 4u >= alive_front * 3u || ticks >= 20u) {
    auto set_fire = GameFn<void (*)(void*, uint32_t)>(addr::kFnActMissileSetFireCmd);
    for (const char* e = begin; e < end; e += 0x40) {
      if ((*reinterpret_cast<const uint8_t*>(e + 0x38) & 0x7Fu) != 0u) continue;
      auto* s = *reinterpret_cast<char* const*>(e + 0x00);
      if (!SoldierAlive(s)) continue;
      if (GetInlineActType(s) == 0x0Au && GetInlineActStage(s) == 4u) {
        set_fire(s + 0x780, 0u);
      }
    }
    ticks = 0u;
  }
}

void HookedVolleyFireUpdate(void* task) {
  g_orig_volley_fire_update(task);
  if (!mfmtw::qol::GetConfig().fix_gunpowder || !task) return;

  auto* t = static_cast<char*>(task);
  if (*reinterpret_cast<const uint8_t*>(t + 0x3a) == 0u) {
    g_volley_aim_ticks.erase(task);
    return;
  }

  void* unit = *reinterpret_cast<void* const*>(t + 0x10);
  if (!unit) {
    g_volley_aim_ticks.erase(task);
    return;
  }
  const auto* u = static_cast<const char*>(unit);
  const uint32_t num_soldiers = std::min<uint32_t>(*reinterpret_cast<const uint32_t*>(u + 0x72c), 1024u);
  auto* const* soldiers = *reinterpret_cast<char* const* const*>(u + 0x868);
  if (!soldiers || num_soldiers == 0u) {
    g_volley_aim_ticks.erase(task);
    return;
  }

  uint32_t in_missile = 0u;
  uint32_t aimed = 0u;
  for (uint32_t i = 0u; i < num_soldiers; ++i) {
    char* s = soldiers[i];
    if (!SoldierAlive(s)) continue;
    if (GetInlineActType(s) == 0x0Au) {
      const uint8_t st = GetInlineActStage(s);
      if (st <= 4u) {
        ++in_missile;
        if (st == 4u) ++aimed;
      }
    }
  }

  if (aimed == 0u || in_missile == 0u) {
    g_volley_aim_ticks.erase(task);
    return;
  }

  ClearBoundedMap(g_volley_aim_ticks);
  uint32_t& ticks = g_volley_aim_ticks[task];
  ++ticks;
  if (aimed * 4u >= in_missile * 3u || ticks >= 20u) {
    *reinterpret_cast<uint8_t*>(t + 0x3a) = 0u;
    auto set_fire = GameFn<void (*)(void*, uint32_t)>(addr::kFnActMissileSetFireCmd);
    for (uint32_t i = 0u; i < num_soldiers; ++i) {
      char* s = soldiers[i];
      if (!SoldierAlive(s)) continue;
      if (GetInlineActType(s) == 0x0Au && GetInlineActStage(s) == 4u) {
        set_fire(s + 0x780, 0u);
      }
    }
    ticks = 0u;
  }
}

void* CurrentFbrTask() {
  auto* raw_ptr = *GamePtr<void*>(addr::kFsmActiveTaskStatePtr);
  return raw_ptr ? static_cast<char*>(raw_ptr) - 0x18 : nullptr;
}

uint8_t InvokeTaskTransitionSlot(void* task, size_t vtable_byte_off) {
  void** vt = *reinterpret_cast<void***>(task);
  if (!vt) return 0u;
  return reinterpret_cast<uint8_t (*)(void*)>(vt[vtable_byte_off / 8u])(task);
}

uint8_t HookedFbrReadyCheckTrans() {
  const uint8_t res = g_orig_ready_check_trans();
  void* task = CurrentFbrTask();
  if (res != 0u || !mfmtw::qol::GetConfig().fix_gunpowder || !task) {
    if (task) g_fsm_wait_ticks[0].erase(task);
    return res;
  }

  const auto* t = static_cast<const char*>(task);
  if (*reinterpret_cast<const uint8_t*>(t + 0xb0) == 0u ||
      *reinterpret_cast<const uint8_t*>(t + 0xb2) == 0u) {
    g_fsm_wait_ticks[0].erase(task);
    return 0u;
  }

  const auto* begin = *reinterpret_cast<const char* const*>(t + 0x50);
  const auto* end = *reinterpret_cast<const char* const*>(t + 0x58);
  if (!begin || begin >= end) return 0u;

  uint32_t alive_front = 0u;
  uint32_t at_pos = 0u;
  for (const char* e = begin; e < end; e += 0x40) {
    const uint8_t flags38 = *reinterpret_cast<const uint8_t*>(e + 0x38);
    if ((flags38 & 0x7Fu) != 0u) continue;
    const auto* s = *reinterpret_cast<const char* const*>(e + 0x00);
    if (!SoldierAlive(s)) continue;
    ++alive_front;
    if ((flags38 & 0x80u) != 0u) ++at_pos;
  }
  if (alive_front > 0u && at_pos * 5u >= alive_front * 4u) {
    ClearBoundedMap(g_fsm_wait_ticks[0]);
    uint32_t& ticks = g_fsm_wait_ticks[0][task];
    if (++ticks >= 40u) {
      ticks = 0u;
      return InvokeTaskTransitionSlot(task, 0xC0u);
    }
  } else {
    g_fsm_wait_ticks[0].erase(task);
  }
  return 0u;
}

uint8_t HookedFbrFireCheckTrans() {
  const uint8_t res = g_orig_fire_check_trans();
  void* task = CurrentFbrTask();
  if (res != 0u || !mfmtw::qol::GetConfig().fix_gunpowder || !task) {
    if (task) g_fsm_wait_ticks[1].erase(task);
    return res;
  }

  const auto* t = static_cast<const char*>(task);
  const auto* begin = *reinterpret_cast<const char* const*>(t + 0x50);
  const auto* end = *reinterpret_cast<const char* const*>(t + 0x58);
  if (!begin || begin >= end) return 0u;

  uint32_t alive_front = 0u;
  uint32_t done = 0u;
  for (const char* e = begin; e < end; e += 0x40) {
    if ((*reinterpret_cast<const uint8_t*>(e + 0x38) & 0x7Fu) != 0u) continue;
    auto* s = *reinterpret_cast<char* const*>(e + 0x00);
    if (!SoldierAlive(s)) continue;
    ++alive_front;
    if (GetInlineActFinished(s) || GetInlineActType(s) == 0x40u) {
      ++done;
    }
  }
  if (alive_front > 0u && done * 5u >= alive_front * 4u) {
    ClearBoundedMap(g_fsm_wait_ticks[1]);
    uint32_t& ticks = g_fsm_wait_ticks[1][task];
    if (++ticks >= 40u) {
      ticks = 0u;
      return InvokeTaskTransitionSlot(task, 0xC8u);
    }
  } else {
    g_fsm_wait_ticks[1].erase(task);
  }
  return 0u;
}

uint8_t HookedFbrReshuffleCheckTrans() {
  const uint8_t res = g_orig_reshuffle_check_trans();
  void* task = CurrentFbrTask();
  if (res != 0u || !mfmtw::qol::GetConfig().fix_gunpowder || !task) {
    if (task) g_fsm_wait_ticks[2].erase(task);
    return res;
  }

  const auto* t = static_cast<const char*>(task);
  const uint32_t num_ranks = *reinterpret_cast<const uint32_t*>(t + 0x40);
  if (num_ranks != 1u && *reinterpret_cast<const uint32_t*>(t + 0x44) < num_ranks) {
    return 0u;
  }
  const auto* begin = *reinterpret_cast<const char* const*>(t + 0x50);
  const auto* end = *reinterpret_cast<const char* const*>(t + 0x58);
  if (!begin || begin >= end) return 0u;

  const uint32_t volleys = *reinterpret_cast<const uint32_t*>(t + 0xb4);
  const void* unit = *reinterpret_cast<const void* const*>(t + 0x10);
  const uint32_t unit_ranks =
      unit ? *reinterpret_cast<const uint16_t*>(static_cast<const char*>(unit) + 0x3926) : 0u;

  uint32_t relevant = 0u;
  uint32_t positioned = 0u;
  for (const char* e = begin; e < end; e += 0x40) {
    const auto* s = *reinterpret_cast<const char* const*>(e + 0x00);
    if (!SoldierAlive(s)) continue;
    const uint32_t rank_tier = *reinterpret_cast<const uint32_t*>(e + 0x28);
    if (volleys + 1u < num_ranks && rank_tier >= unit_ranks) continue;
    ++relevant;
    if ((*reinterpret_cast<const uint8_t*>(e + 0x38) & 0x80u) != 0u) ++positioned;
  }
  if (relevant > 0u && positioned * 5u >= relevant * 4u) {
    ClearBoundedMap(g_fsm_wait_ticks[2]);
    uint32_t& ticks = g_fsm_wait_ticks[2][task];
    if (++ticks >= 40u) {
      ticks = 0u;
      return InvokeTaskTransitionSlot(task, 0xB8u);
    }
  } else {
    g_fsm_wait_ticks[2].erase(task);
  }
  return 0u;
}

}  // namespace
}  // namespace mfmtw::feral

extern "C" {

uint8_t MfmtwShouldBypassAnimBlock(void* act_melee) {
  if (!mfmtw::qol::GetConfig().fix_two_handers || !act_melee) return 0u;
  void* attacker = *reinterpret_cast<void* const*>(static_cast<const char*>(act_melee) + 0x10);
  return mfmtw::feral::IsTwoHandedMelee(attacker) ? 1u : 0u;
}

uintptr_t g_mfmtw_should_bypass_fn = 0;
uintptr_t g_mfmtw_soldier_combat_state_fn = 0;
uintptr_t g_mfmtw_melee_resume_va = 0;
uintptr_t g_mfmtw_melee_bypass_va = 0;

__attribute__((naked)) void MfmtwMeleeBlockBypassStub() {
  __asm__ volatile(
      "movq %%rbx, %%rdi\n\t"
      "callq *_g_mfmtw_should_bypass_fn(%%rip)\n\t"
      "testb %%al, %%al\n\t"
      "jnz 1f\n\t"
      "movq %%r15, %%rdi\n\t"
      "xorl %%esi, %%esi\n\t"
      "callq *_g_mfmtw_soldier_combat_state_fn(%%rip)\n\t"
      "movl %%eax, %%r13d\n\t"
      "leal -2(%%r13), %%eax\n\t"
      "jmpq *_g_mfmtw_melee_resume_va(%%rip)\n\t"
      "1:\n\t"
      "jmpq *_g_mfmtw_melee_bypass_va(%%rip)\n\t"
      :
      :
      : "memory");
}

}  // extern "C"

namespace mfmtw::feral {

HookStats InstallCombatFixHooks() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  const auto& cfg = mfmtw::qol::GetConfig();

  // 1. Pikemen Bug Fix
  if (cfg.fix_pikemen) {
    static constexpr uint8_t kPreCanUseWeapon[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x49, 0x89, 0xfe,
        0x48, 0x8b, 0xbf, 0x98, 0x06, 0x00, 0x00, 0x48, 0x85, 0xff};
    record(InstallDetour(addr::kFnSoldierCanUseWeapon, 20, kPreCanUseWeapon,
                         sizeof(kPreCanUseWeapon),
                         reinterpret_cast<void*>(&HookedCanUseWeapon),
                         reinterpret_cast<void**>(&g_orig_can_use_weapon),
                         "SOLDIER::CanUseWeapon"));

    static constexpr uint8_t kOldLower[3] = {0x83, 0xf8, 0x03};
    static constexpr uint8_t kNewLower[3] = {0x83, 0xf8, 0x04};
    record(PatchBytes(addr::kPatchPikeLowerRanks, kOldLower, kNewLower, 3,
                      "LONG_PIKE::LowerRanks_4"));

    static constexpr uint8_t kOldThrust[4] = {0x83, 0x7d, 0xbc, 0x01};
    static constexpr uint8_t kNewThrust[4] = {0x83, 0x7d, 0xbc, 0x02};
    record(PatchBytes(addr::kPatchPikeThrustRanks, kOldThrust, kNewThrust, 4,
                      "LONG_PIKE::ThrustRanks_3"));
  }

  // 2. Two-Handed Weapons Fix
  if (cfg.fix_two_handers) {
    g_mfmtw_should_bypass_fn = reinterpret_cast<uintptr_t>(&MfmtwShouldBypassAnimBlock);
    g_mfmtw_soldier_combat_state_fn = GameAddr(addr::kFnSoldierGetCombatState);
    g_mfmtw_melee_resume_va = GameAddr(addr::kInsnMeleeBlockCheckResume);
    g_mfmtw_melee_bypass_va = GameAddr(addr::kInsnMeleeBlockBypassTarget);

    static constexpr uint8_t kMidMeleeBypass[17] = {
        0x4c, 0x89, 0xff, 0x31, 0xf6, 0xe8, 0x35, 0xb0, 0xa7,
        0xff, 0x41, 0x89, 0xc5, 0x41, 0x8d, 0x45, 0xfe};
    record(InstallMidFunctionJump(addr::kInsnMeleeBlockBypass, 17, kMidMeleeBypass,
                                  reinterpret_cast<void*>(&MfmtwMeleeBlockBypassStub),
                                  "ACT_ATTACK_MELEE::Bypass2HAnimBlock"));

    static constexpr uint8_t kPreMeleeOnAttacked[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
    record(InstallDetour(addr::kFnMeleeOnAttacked, 17, kPreMeleeOnAttacked,
                         sizeof(kPreMeleeOnAttacked),
                         reinterpret_cast<void*>(&HookedMeleeOnAttacked),
                         reinterpret_cast<void**>(&g_orig_melee_on_attacked),
                         "ACT_ATTACK_MELEE::OnAttacked"));

    static constexpr uint8_t kPreUpdateInit[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x50,
        0x48, 0x89, 0xfb, 0x48, 0x8b, 0xbf, 0x98, 0x06, 0x00, 0x00};
    record(InstallDetour(addr::kFnSoldierUpdateCombatInit, 20, kPreUpdateInit,
                         sizeof(kPreUpdateInit),
                         reinterpret_cast<void*>(&HookedUpdateCombatInitiative),
                         reinterpret_cast<void**>(&g_orig_update_combat_init),
                         "SOLDIER::UpdateCombatInitiative"));
  }

  // 3. Gunpowder & Fire-by-Rank Fix
  if (cfg.fix_gunpowder) {
    static constexpr uint8_t kTurnPfx[5] = {0xf3, 0x44, 0x0f, 0x2d, 0x35};
    record(PatchRipDisp32(addr::kInsnVolleyTurnCheck2Deg, 5, 9, kTurnPfx, 5,
                          addr::kConst2Deg, addr::kConst15Deg, "Volley::Turn15Deg"));
    record(PatchRipDisp32(addr::kInsnFbrTurnCheck2Deg, 5, 9, kTurnPfx, 5,
                          addr::kConst2Deg, addr::kConst15Deg, "FBR::Turn15Deg"));

    static constexpr uint8_t kMovss0Pfx[4] = {0xf3, 0x0f, 0x10, 0x05};
    static constexpr uint8_t kMovss1Pfx[4] = {0xf3, 0x0f, 0x10, 0x0d};
    record(PatchRipDisp32(addr::kInsnFbrSlotTol0, 4, 8, kMovss0Pfx, 4,
                          addr::kConst0_16f, addr::kConst1_0f, "FBR::SlotTol0_1_0m"));
    record(PatchRipDisp32(addr::kInsnFbrSlotTol1, 4, 8, kMovss0Pfx, 4,
                          addr::kConst0_16f, addr::kConst1_0f, "FBR::SlotTol1_1_0m"));
    record(PatchRipDisp32(addr::kInsnFbrSlotTol2, 4, 8, kMovss0Pfx, 4,
                          addr::kConst0_16f, addr::kConst1_0f, "FBR::SlotTol2_1_0m"));
    record(PatchRipDisp32(addr::kInsnFbrSlotTol3, 4, 8, kMovss1Pfx, 4,
                          addr::kConst0_16f, addr::kConst1_0f, "FBR::SlotTol3_1_0m"));

    static constexpr uint8_t kPreFbrReadyEnter[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x98, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnFbrReadyEnter, 20, kPreFbrReadyEnter,
                         sizeof(kPreFbrReadyEnter),
                         reinterpret_cast<void*>(&HookedFbrReadyEnter),
                         reinterpret_cast<void**>(&g_orig_fbr_ready_enter),
                         "FBR::READY_Enter"));

    static constexpr uint8_t kPreFbrFireUpdate[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x10};
    record(InstallDetour(addr::kFnFbrFireUpdate, 15, kPreFbrFireUpdate,
                         sizeof(kPreFbrFireUpdate),
                         reinterpret_cast<void*>(&HookedFbrFireUpdate),
                         reinterpret_cast<void**>(&g_orig_fbr_fire_update),
                         "FBR::FIRE_Update"));

    static constexpr uint8_t kPreVolleyFireUpdate[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnVolleyFireUpdate, 17, kPreVolleyFireUpdate,
                         sizeof(kPreVolleyFireUpdate),
                         reinterpret_cast<void*>(&HookedVolleyFireUpdate),
                         reinterpret_cast<void**>(&g_orig_volley_fire_update),
                         "Volley::FIRE_Update"));

    record(PatchVtableSlot(addr::kVtFbrReadyCheckTransSlot,
                           addr::kFnFbrReadyCheckTransExpected,
                           reinterpret_cast<void*>(&HookedFbrReadyCheckTrans),
                           reinterpret_cast<void**>(&g_orig_ready_check_trans),
                           "FBR::READY_CheckTransition"));
    record(PatchVtableSlot(addr::kVtFbrFireCheckTransSlot,
                           addr::kFnFbrFireCheckTransExpected,
                           reinterpret_cast<void*>(&HookedFbrFireCheckTrans),
                           reinterpret_cast<void**>(&g_orig_fire_check_trans),
                           "FBR::FIRE_CheckTransition"));
    record(PatchVtableSlot(addr::kVtFbrReshuffleCheckTransSlot,
                           addr::kFnFbrReshuffleCheckTransExpected,
                           reinterpret_cast<void*>(&HookedFbrReshuffleCheckTrans),
                           reinterpret_cast<void**>(&g_orig_reshuffle_check_trans),
                           "FBR::RESHUFFLE_CheckTransition"));
  }

  return stats;
}

}  // namespace mfmtw::feral
