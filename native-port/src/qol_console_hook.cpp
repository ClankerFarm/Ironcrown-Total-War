#include "qol_features.h"
#include "garrison_runtime.h"
#include "mesh_weld.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <execinfo.h>
#include <unistd.h>

#include "runtime/hle/hle.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/runtime.h"
#include "runtime/x87.h"

namespace recomp::gen {

void f_00D42360_lifted(::recomp::Ctx& c);
void f_00D491B0_lifted(::recomp::Ctx& c);
void f_00D4A700_lifted(::recomp::Ctx& c);
void f_005664A0_lifted(::recomp::Ctx& c);
void f_00D279B0_lifted(::recomp::Ctx& c);
void f_008969B0_lifted(::recomp::Ctx& c);
void f_00B56E70_lifted(::recomp::Ctx& c);
void f_00C3CE50_lifted(::recomp::Ctx& c);
void f_00C3A850_lifted(::recomp::Ctx& c);
void f_00C3AC70_lifted(::recomp::Ctx& c);
void f_00C3D290_lifted(::recomp::Ctx& c);
void f_00C35210_lifted(::recomp::Ctx& c);
void f_00C1DD20_lifted(::recomp::Ctx& c);
void f_005E46C0_lifted(::recomp::Ctx& c);
void f_00599530_lifted(::recomp::Ctx& c);
void f_00467C10_lifted(::recomp::Ctx& c);
void f_004CCA50_lifted(::recomp::Ctx& c);
void f_00595490_lifted(::recomp::Ctx& c);
void f_004679C0_lifted(::recomp::Ctx& c);
void f_004CB6F0_lifted(::recomp::Ctx& c);
void f_004CB730_lifted(::recomp::Ctx& c);
void f_0098DBA0_lifted(::recomp::Ctx& c);
void f_0098C800_lifted(::recomp::Ctx& c);
void f_00C357C0_lifted(::recomp::Ctx& c);
void f_00614840_lifted(::recomp::Ctx& c);
void f_00718380_lifted(::recomp::Ctx& c);
void f_00717E00_lifted(::recomp::Ctx& c);
void f_00717F70_lifted(::recomp::Ctx& c);
void f_004BFF50_lifted(::recomp::Ctx& c);
void f_00B6BA50_lifted(::recomp::Ctx& c);
void f_00B77D70_lifted(::recomp::Ctx& c);
void f_00B77A40_lifted(::recomp::Ctx& c);
void f_0097E890_lifted(::recomp::Ctx& c);
void f_0097FA90_lifted(::recomp::Ctx& c);
void f_0098E0B0_lifted(::recomp::Ctx& c);
void f_008EFD50_lifted(::recomp::Ctx& c);
void f_00ABF760_lifted(::recomp::Ctx& c);
void f_008E2ED0_lifted(::recomp::Ctx& c);
void f_008BC120_lifted(::recomp::Ctx& c);
void f_008D2CB0_lifted(::recomp::Ctx& c);
void f_008D04F0_lifted(::recomp::Ctx& c);
void f_008CFC40_lifted(::recomp::Ctx& c);
void f_00D60B80_lifted(::recomp::Ctx& c);
void f_00D60BF0_lifted(::recomp::Ctx& c);
void f_00D48090_lifted(::recomp::Ctx& c);
void f_008EEED0_lifted(::recomp::Ctx& c);
void f_008EEF20_lifted(::recomp::Ctx& c);
void f_00408130_lifted(::recomp::Ctx& c);
void f_008EC9E0_lifted(::recomp::Ctx& c);
void f_008F32E0_lifted(::recomp::Ctx& c);
void f_008ECEA0_lifted(::recomp::Ctx& c);
void f_008ECF80_lifted(::recomp::Ctx& c);
void f_008ED0D0_lifted(::recomp::Ctx& c);
void f_008ED140_lifted(::recomp::Ctx& c);
void f_008EEF80_lifted(::recomp::Ctx& c);
void f_008EF050_lifted(::recomp::Ctx& c);
void f_008A4570_lifted(::recomp::Ctx& c);
void f_008A45E0_lifted(::recomp::Ctx& c);
void f_008AB900_lifted(::recomp::Ctx& c);
void f_008A6630_lifted(::recomp::Ctx& c);
void f_00B65AF0_lifted(::recomp::Ctx& c);
void f_008D36C0_lifted(::recomp::Ctx& c);
void f_00AC3DE0_lifted(::recomp::Ctx& c);
void f_004AF190_lifted(::recomp::Ctx& c);
void f_00CA4510_lifted(::recomp::Ctx& c);
void f_00AC1F50_lifted(::recomp::Ctx& c);
void f_008ABDB0_lifted(::recomp::Ctx& c);
void f_00D45D40_lifted(::recomp::Ctx& c);
void f_008A54B0_lifted(::recomp::Ctx& c);
void f_00609B50_lifted(::recomp::Ctx& c);
void f_00609BE0_lifted(::recomp::Ctx& c);
void f_00609C00_lifted(::recomp::Ctx& c);
void f_006112B0_lifted(::recomp::Ctx& c);
void f_00611400_lifted(::recomp::Ctx& c);
void f_00620EB0_lifted(::recomp::Ctx& c);
void f_008AAE00_lifted(::recomp::Ctx& c);
void f_008D21A0_lifted(::recomp::Ctx& c);
void f_00F018B0_lifted(::recomp::Ctx& c);
void f_009E1A50_lifted(::recomp::Ctx& c);
void f_009DFC80_lifted(::recomp::Ctx& c);
void f_009E0270_lifted(::recomp::Ctx& c);
void f_009E1CF0_lifted(::recomp::Ctx& c);
void f_00D49160_lifted(::recomp::Ctx& c);
void f_00D45D90_lifted(::recomp::Ctx& c);
void f_00D562F0_lifted(::recomp::Ctx& c);
void f_008E4410_lifted(::recomp::Ctx& c);
void f_008E4430_lifted(::recomp::Ctx& c);
void f_008E4370_lifted(::recomp::Ctx& c);
void f_008E4450_lifted(::recomp::Ctx& c);
void f_008C2EE0_lifted(::recomp::Ctx& c);
void f_00D5F6A0_lifted(::recomp::Ctx& c);
void f_008C30F0_lifted(::recomp::Ctx& c);
void f_008DCB80_lifted(::recomp::Ctx& c);
void f_00C98A70_lifted(::recomp::Ctx& c);
void f_008DCA50_lifted(::recomp::Ctx& c);
void f_008DCA90_lifted(::recomp::Ctx& c);
void f_008DCAC0_lifted(::recomp::Ctx& c);
void f_008DCE30_lifted(::recomp::Ctx& c);
void f_008DD340_lifted(::recomp::Ctx& c);
void f_008DD390_lifted(::recomp::Ctx& c);
void f_008DCF50_lifted(::recomp::Ctx& c);
void f_008DD420_lifted(::recomp::Ctx& c);
void f_00D480D0_lifted(::recomp::Ctx& c);
void f_004301E0_lifted(::recomp::Ctx& c);
void f_00D493C0_lifted(::recomp::Ctx& c);
void f_00B50FD0_lifted(::recomp::Ctx& c);
void f_00B512C0_lifted(::recomp::Ctx& c);
void f_00AAAFF0_lifted(::recomp::Ctx& c);
void f_00B879F0_lifted(::recomp::Ctx& c);
void f_006136E0_lifted(::recomp::Ctx& c);
void f_009DF4F0_lifted(::recomp::Ctx& c);
void f_00F07DA0_lifted(::recomp::Ctx& c);
void f_008B5450_lifted(::recomp::Ctx& c);
void f_00D49080_lifted(::recomp::Ctx& c);
void f_008B3D60_lifted(::recomp::Ctx& c);
void f_008B3EE0_lifted(::recomp::Ctx& c);
void f_008B3F70_lifted(::recomp::Ctx& c);
void f_008B5370_lifted(::recomp::Ctx& c);
void f_008B4100_lifted(::recomp::Ctx& c);
void f_008B4200_lifted(::recomp::Ctx& c);
void f_008B4E90_lifted(::recomp::Ctx& c);
void f_008B4AD0_lifted(::recomp::Ctx& c);
void f_008D3C80_lifted(::recomp::Ctx& c);
void f_004758F0_lifted(::recomp::Ctx& c);
void f_00478660_lifted(::recomp::Ctx& c);
void f_004783A0_lifted(::recomp::Ctx& c);
void f_00474450_lifted(::recomp::Ctx& c);
void f_0046C510_lifted(::recomp::Ctx& c);
void f_0046C530_lifted(::recomp::Ctx& c);
void f_00504E20_lifted(::recomp::Ctx& c);
void f_00504500_lifted(::recomp::Ctx& c);
void f_005DF210_lifted(::recomp::Ctx& c);
void f_00F0E520_lifted(::recomp::Ctx& c);
void f_00609B30_lifted(::recomp::Ctx& c);
void f_006D5C30_lifted(::recomp::Ctx& c);
void f_0073CAF0_lifted(::recomp::Ctx& c);
void f_0073CBB0_lifted(::recomp::Ctx& c);
void f_00741AA0_lifted(::recomp::Ctx& c);
void f_007422F0_lifted(::recomp::Ctx& c);
void f_008FDDC0_lifted(::recomp::Ctx& c);
void f_00BD8640_lifted(::recomp::Ctx& c);
void f_00BE06E0_lifted(::recomp::Ctx& c);
void f_00D94AC0_lifted(::recomp::Ctx& c);
void f_00CA2720_lifted(::recomp::Ctx& c);
void f_008D8FB0_lifted(::recomp::Ctx& c);
void f_00430300_lifted(::recomp::Ctx& c);
void f_0047FB90_lifted(::recomp::Ctx& c);
void f_009E37F0_lifted(::recomp::Ctx& c);
void f_00518560_lifted(::recomp::Ctx& c);
void f_0046A5F0_lifted(::recomp::Ctx& c);
void f_00B668F0_lifted(::recomp::Ctx& c);
void f_00F013A0_lifted(::recomp::Ctx& c);
void f_0070EAA0_lifted(::recomp::Ctx& c);
void f_00614940_lifted(::recomp::Ctx& c);
void f_005097C0_lifted(::recomp::Ctx& c);
void f_00B4B5F0_lifted(::recomp::Ctx& c);
void f_00B2F9B0_lifted(::recomp::Ctx& c);
void f_00B29390_lifted(::recomp::Ctx& c);
void f_00A05030_lifted(::recomp::Ctx& c);
void f_00435460_lifted(::recomp::Ctx& c);
void f_0064BCA0_lifted(::recomp::Ctx& c);

namespace {

constexpr uint32_t kHotseatActiveVa = 0x02C6D828u;
constexpr uint32_t kHotseatRestrictVa = 0x01639F38u;
constexpr uint32_t kPlayerFactionMgrVa = 0x02C2BF34u;
constexpr uint32_t kFactionTableMgrVa = 0x02C2BF1Cu;
constexpr uint32_t kUiMgrVa = 0x02C2BF48u;
constexpr uint32_t kRelocBattlePtrVa = 0x28200F30u;
constexpr uint32_t kRelocBattleAllianceVa = 0x28214000u;  // 64 * 4 = 0x100
thread_local bool g_last_faction_lookup_found = false;
thread_local bool g_last_culture_lookup_found = false;
uint64_t g_battle_team_masks[8] = {};
uint64_t g_battle_setup_masks[2] = {};
uint64_t g_battle_hist_mask = 0ULL;
uint64_t g_battle_single_mask = 0ULL;

constexpr uint32_t kFnGetPlayerFactionIdx = 0x00AC1E20u;
constexpr uint32_t kFnLookupFactionIdx = 0x00D60B80u;
constexpr uint32_t kFnGetFactionByIdx = 0x0046C500u;
constexpr uint32_t kFnAddTreasuryDelta = 0x00506340u;
constexpr uint32_t kFnTrimName = 0x00D27130u;
constexpr uint32_t kFnLookupSettlement = 0x00D27650u;
constexpr uint32_t kFnSetPopulation = 0x005F12D0u;
constexpr uint32_t kFnProcessCq = 0x005DF120u;
constexpr uint32_t kFnProcessRq = 0x005DF170u;
constexpr uint32_t kFnRefreshSettlementUi = 0x00BAF3B0u;
constexpr uint32_t kFnGetCharMaxMp = 0x00593160u;
constexpr uint32_t kFnSetCharMp = 0x00599510u;

// Armies and units (from the game's own replenish_units, 00A83050 -> 00749720,
// and the InEnemyLands / EndedInSettlement / I_NumberUnitsInSettlement conditions).
constexpr uint32_t kStratMapVa = 0x02C2BF0Cu;     // [+0x2C] width, [+0x48] tiles (0x34 each)
constexpr uint32_t kCharArmy = 0x100u;            // character -> army
constexpr uint32_t kCharResidence = 0xF0u;        // character -> residence (vtbl +0x20: settlement)
constexpr uint32_t kCharMp = 0xC8u;               // float, movement points left
constexpr uint32_t kCharMaxMp = 0x1E8u;           // float
constexpr uint32_t kCharPosVfn = 0x68u;           // vtbl slot: -> {int x, int y}
constexpr uint32_t kFactionIndex = 0xB4u;
constexpr uint32_t kSettlementArmy = 0x44u;       // the garrison
constexpr uint32_t kSettlementOwner = 0x170u;
constexpr uint32_t kArmyUnits = 0x54u, kArmyUnitCount = 0x5Cu;
constexpr uint32_t kArmyFaction = 0x4Cu, kArmyResidence = 0x100u;
constexpr uint32_t kArmyCommander = 0xD4u;
constexpr uint32_t kUnitType = 0x294u, kUnitSoldiers = 0x50Cu, kUnitExp = 0x500u;
constexpr uint32_t kUnitExpBonus = 0x504u;        // -> [+0x80] -> [+0x1D4]
constexpr uint32_t kFnUnitFullSoldiers = 0x008EBF50u;  // thiscall(unit type) -> int
constexpr uint32_t kFnUnitAddSoldiers = 0x007495A0u;   // thiscall(unit)(count, exp)
constexpr uint32_t kMaxArmyUnits = 20u;
uint32_t g_unlimited_movement_faction = 0;

class GuestStr {
 public:
  explicit GuestStr(const std::string& s) {
    addr_ = static_cast<uint32_t>(recomp::HeapAllocProcess(uint64_t(s.size() + 1), true));
    if (addr_) recomp::PutStr(addr_, s);
  }
  ~GuestStr() {
    if (addr_) recomp::HeapFreeProcess(addr_);
  }
  uint32_t addr() const { return addr_; }

 private:
  uint32_t addr_ = 0;
};

uint32_t ResolveFaction(::recomp::Ctx& c, const std::string& target, uint32_t out_va) {
  const uint32_t player_mgr = recomp::Rd32(kPlayerFactionMgrVa);
  const uint32_t faction_mgr = recomp::Rd32(kFactionTableMgrVa);
  if (!player_mgr || !faction_mgr) {
    recomp::PutStr(out_va, "err: campaign not active");
    return 0;
  }

  int32_t faction_idx = -1;
  if (target.empty()) {
    c.ecx = player_mgr;
    faction_idx = static_cast<int32_t>(recomp::CallGuest(c, kFnGetPlayerFactionIdx, {}));
  } else {
    GuestStr name(target);
    if (!name.addr()) {
      recomp::PutStr(out_va, "err: out of guest memory");
      return 0;
    }
    faction_idx = static_cast<int32_t>(recomp::CallGuest(c, kFnLookupFactionIdx, {name.addr()}));
    if (faction_idx == 0x1F) {
      recomp::PutStr(out_va, "err: faction not found");
      return 0;
    }
  }

  c.ecx = faction_mgr;
  const uint32_t faction = static_cast<uint32_t>(
      recomp::CallGuest(c, kFnGetFactionByIdx, {static_cast<uint32_t>(faction_idx)}));
  if (!faction) {
    recomp::PutStr(out_va, "err: faction not found");
    return 0;
  }
  return faction;
}

void RefreshSettlementUi(::recomp::Ctx& c, uint32_t settlement) {
  const uint32_t ui = recomp::Rd32(kUiMgrVa);
  if (!ui) return;
  c.ecx = ui;
  recomp::CallGuest(c, kFnRefreshSettlementUi, {settlement, 0u});
}

void ApplyTreasuryDelta(::recomp::Ctx& c, uint32_t faction, int64_t delta) {
  constexpr int64_t kStep = 2000000000LL;
  while (delta != 0) {
    const int64_t chunk = std::clamp(delta, -kStep, kStep);
    c.ecx = faction + 0xAE8u;
    recomp::CallGuest(c, kFnAddTreasuryDelta,
                      {static_cast<uint32_t>(static_cast<int32_t>(chunk)), 9u});
    delta -= chunk;
  }
}

bool HandleMoneyCommand(::recomp::Ctx& c, const mfmtw::qol::ParsedExtraCommand& cmd,
                        uint32_t out_va) {
  const uint32_t faction = ResolveFaction(c, cmd.target, out_va);
  if (!faction) return false;

  // FactionTreasury::AddMoney (00506340) adds signed delta to [ecx+4] (faction+0xAEC).
  const int32_t current = static_cast<int32_t>(recomp::Rd32(faction + 0xAE8u + 4u));
  if (cmd.kind == mfmtw::qol::ParsedExtraCommand::Kind::SetMoney) {
    const int64_t target = std::clamp<int64_t>(cmd.amount, -2000000000LL, 2000000000LL);
    ApplyTreasuryDelta(c, faction, target - static_cast<int64_t>(current));
  } else {
    const int64_t delta = std::clamp<int64_t>(cmd.amount, -2000000000LL, 2000000000LL);
    ApplyTreasuryDelta(c, faction, delta);
  }

  const int32_t updated = static_cast<int32_t>(recomp::Rd32(faction + 0xAE8u + 4u));
  char msg[96];
  std::snprintf(msg, sizeof msg, "Treasury updated: %d", updated);
  recomp::PutStr(out_va, msg);
  return true;
}

bool HandlePopulationCommand(::recomp::Ctx& c, const mfmtw::qol::ParsedExtraCommand& cmd,
                             uint32_t out_va) {
  if (!recomp::Rd32(kFactionTableMgrVa)) {
    recomp::PutStr(out_va, "err: campaign not active");
    return false;
  }
  GuestStr name(cmd.target);
  if (!name.addr()) {
    recomp::PutStr(out_va, "err: out of guest memory");
    return false;
  }
  const uint32_t trimmed =
      static_cast<uint32_t>(recomp::CallGuest(c, kFnTrimName, {name.addr()}));
  const uint32_t settlement =
      static_cast<uint32_t>(recomp::CallGuest(c, kFnLookupSettlement, {trimmed}));
  if (!settlement) {
    recomp::PutStr(out_va, "err: settlement not found");
    return false;
  }

  const uint32_t vtbl = recomp::Rd32(settlement);
  const uint32_t get_pop_va = recomp::Rd32(vtbl + 0x88u);
  c.ecx = settlement;
  const int32_t current = static_cast<int32_t>(recomp::CallGuest(c, get_pop_va, {}));
  const int32_t new_pop = static_cast<int32_t>(
      std::clamp<int64_t>(static_cast<int64_t>(current) + cmd.amount, 400LL, 2000000000LL));

  c.ecx = settlement + 0x16F0u;
  recomp::CallGuest(c, kFnSetPopulation, {static_cast<uint32_t>(new_pop)});
  char msg[96];
  std::snprintf(msg, sizeof msg, "Population updated: %d", new_pop);
  recomp::PutStr(out_va, msg);
  return true;
}

bool HandleRemoveUnitCaps(::recomp::Ctx& c, const mfmtw::qol::ParsedExtraCommand& cmd,
                          uint32_t out_va) {
  const uint32_t faction = ResolveFaction(c, cmd.target, out_va);
  if (!faction) return false;

  const uint32_t arr = recomp::Rd32(faction + 0x128u);
  const uint32_t cnt = std::min<uint32_t>(recomp::Rd32(faction + 0x130u), 2048u);
  uint32_t touched_settlements = 0;
  uint32_t touched_entries = 0;
  constexpr uint32_t kPoolCount99FloatBits = 0x42C60000u;  // 99.0f

  for (uint32_t i = 0; i < cnt && arr; ++i) {
    const uint32_t settlement = recomp::Rd32(arr + i * 4u);
    if (!settlement) continue;
    const uint32_t pool = settlement + 0x1684u;
    const uint32_t entries = recomp::Rd32(pool + 0x04u);
    const uint32_t n = std::min<uint32_t>(recomp::Rd32(pool + 0x0Cu), 4096u);
    if (!entries) continue;
    for (uint32_t j = 0; j < n; ++j) {
      recomp::Wr32(entries + j * 8u + 4u, kPoolCount99FloatBits);
      touched_entries++;
    }
    RefreshSettlementUi(c, settlement);
    touched_settlements++;
  }

  char msg[128];
  std::snprintf(msg, sizeof msg,
                "Refilled recruitment pools (99) across %u settlements (%u entries)",
                touched_settlements, touched_entries);
  recomp::PutStr(out_va, msg);
  return true;
}

bool HandleFinishAllQueue(::recomp::Ctx& c, const mfmtw::qol::ParsedExtraCommand& cmd,
                          uint32_t out_va, bool recruitment) {
  const uint32_t faction = ResolveFaction(c, cmd.target, out_va);
  if (!faction) return false;

  const uint32_t arr = recomp::Rd32(faction + 0x128u);
  const uint32_t cnt = std::min<uint32_t>(recomp::Rd32(faction + 0x130u), 2048u);
  uint32_t done = 0;
  for (uint32_t i = 0; i < cnt && arr; ++i) {
    const uint32_t settlement = recomp::Rd32(arr + i * 4u);
    if (!settlement) continue;
    c.ecx = settlement;
    recomp::CallGuest(c, recruitment ? kFnProcessRq : kFnProcessCq, {});
    RefreshSettlementUi(c, settlement);
    done++;
  }

  char msg[128];
  std::snprintf(msg, sizeof msg, "Completed %s queues in %u settlements",
                recruitment ? "recruitment" : "construction", done);
  recomp::PutStr(out_va, msg);
  return true;
}

uint32_t RefillFactionMovement(::recomp::Ctx& c, uint32_t faction) {
  const uint32_t arr = recomp::Rd32(faction + 0x104u);
  const uint32_t cnt = std::min<uint32_t>(recomp::Rd32(faction + 0x10Cu), 4096u);
  uint32_t done = 0;
  for (uint32_t i = 0; i < cnt && arr; ++i) {
    const uint32_t ch = recomp::Rd32(arr + i * 4u);
    if (!ch) continue;
    c.ecx = ch;
    recomp::CallGuest(c, kFnGetCharMaxMp, {});
    const uint64_t f64_bits = recomp::x87::StoreF64(c.fpu);
    recomp::x87::Pop(c.fpu);
    double max_mp = std::bit_cast<double>(f64_bits);
    if (!(max_mp > 0.0 && max_mp < 100000.0)) max_mp = 150.0;
    const uint32_t f32_bits = std::bit_cast<uint32_t>(static_cast<float>(max_mp));
    c.ecx = ch;
    recomp::CallGuest(c, kFnSetCharMp, {f32_bits});
    done++;
  }

  return done;
}

bool HandleRefillMp(::recomp::Ctx& c, const mfmtw::qol::ParsedExtraCommand& cmd,
                    uint32_t out_va) {
  const uint32_t faction = ResolveFaction(c, cmd.target, out_va);
  if (!faction) return false;
  const uint32_t done = RefillFactionMovement(c, faction);
  char msg[96];
  std::snprintf(msg, sizeof msg, "Refilled movement points for %u characters", done);
  recomp::PutStr(out_va, msg);
  return true;
}

bool HandleMaxPopulation(::recomp::Ctx& c, const mfmtw::qol::ParsedExtraCommand& cmd,
                         uint32_t out_va) {
  const uint32_t faction = ResolveFaction(c, cmd.target, out_va);
  if (!faction) return false;

  const uint32_t arr = recomp::Rd32(faction + 0x128u);
  const uint32_t cnt = std::min<uint32_t>(recomp::Rd32(faction + 0x130u), 2048u);
  uint32_t boosted = 0;
  for (uint32_t i = 0; i < cnt && arr; ++i) {
    const uint32_t settlement = recomp::Rd32(arr + i * 4u);
    if (!settlement) continue;
    const uint32_t vtbl = recomp::Rd32(settlement);
    const uint32_t get_pop_va = recomp::Rd32(vtbl + 0x88u);
    c.ecx = settlement;
    const int32_t cur = static_cast<int32_t>(recomp::CallGuest(c, get_pop_va, {}));
    if (cur < 50000) {
      c.ecx = settlement + 0x16F0u;
      recomp::CallGuest(c, kFnSetPopulation, {50000u});
      boosted++;
    }
  }

  char msg[112];
  std::snprintf(msg, sizeof msg, "Set population to >= 50,000 in %u settlements", boosted);
  recomp::PutStr(out_va, msg);
  return true;
}

// The vanilla dispatcher, run on another command line as if it had been typed.
// `esp0` / `ecx0`: the stack pointer and console object at our entry; the lifted
// function pops its return address and two arguments (ret 8), so each run
// starts again from the entry state.
struct EntryState {
  uint32_t esp0, ecx0, cmdline_va, out_va;
  uint32_t ebx, esi, edi, ebp;
};

bool RunVanilla(::recomp::Ctx& c, const EntryState& e, const std::string& line) {
  GuestStr s(line);
  if (!s.addr()) {
    recomp::PutStr(e.out_va, "err: out of guest memory");
    return false;
  }
  c.esp = e.esp0;
  c.ecx = e.ecx0;
  c.ebx = e.ebx;
  c.esi = e.esi;
  c.edi = e.edi;
  c.ebp = e.ebp;
  recomp::Wr32(e.esp0 + 4u, s.addr());
  recomp::Wr32(e.esp0 + 8u, e.out_va);
  recomp::Wr8(e.out_va, 0);
  f_00D279B0_lifted(c);
  recomp::Wr32(e.esp0 + 4u, e.cmdline_va);
  return (c.eax & 0xFFu) != 0;
}

// The faction type index for a name (0x1F: none), and whether it is in the campaign.
int32_t FactionIndex(::recomp::Ctx& c, const std::string& name) {
  GuestStr g(name);
  if (!g.addr()) return 0x1F;
  return static_cast<int32_t>(recomp::CallGuest(c, kFnLookupFactionIdx, {g.addr()}));
}

bool FactionInCampaign(::recomp::Ctx& c, int32_t idx) {
  const uint32_t faction_mgr = recomp::Rd32(kFactionTableMgrVa);
  if (!faction_mgr || idx < 0 || idx == 0x1F) return false;
  c.ecx = faction_mgr;
  return recomp::CallGuest(c, kFnGetFactionByIdx, {static_cast<uint32_t>(idx)}) != 0;
}

// The local player's faction type name (from descr_sm_factions.txt), or "".
std::string PlayerFactionName(::recomp::Ctx& c) {
  const uint32_t player_mgr = recomp::Rd32(kPlayerFactionMgrVa);
  if (!player_mgr) return {};
  c.ecx = player_mgr;
  const int32_t player = static_cast<int32_t>(recomp::CallGuest(c, kFnGetPlayerFactionIdx, {}));
  for (const std::string& n : mfmtw::qol::FactionNames())
    if (FactionIndex(c, n) == player) return n;
  return {};
}

std::string Quoted(const std::string& name) {
  return name.find(' ') == std::string::npos ? name : "\"" + name + "\"";
}

bool HandleDiplomacy(::recomp::Ctx& c, const EntryState& e,
                     const mfmtw::qol::ParsedExtraCommand& cmd) {
  std::string other = cmd.target2;
  if (other.empty()) other = PlayerFactionName(c);
  if (other.empty()) {
    recomp::PutStr(e.out_va, "err: campaign not active (or your faction is unknown)");
    return false;
  }
  if (!RunVanilla(c, e, "diplomatic_stance " + cmd.target + " " + other + " " + cmd.stance))
    return false;
  recomp::PutStr(e.out_va, cmd.target + " and " + other + " are now " +
                               (cmd.stance == "neutral" ? "at peace" : cmd.stance == "war" ? "at war" : "allied"));
  return true;
}

bool HandleStanceAll(::recomp::Ctx& c, const EntryState& e,
                     const mfmtw::qol::ParsedExtraCommand& cmd) {
  const std::string self = cmd.target.empty() ? PlayerFactionName(c) : cmd.target;
  if (self.empty() || mfmtw::qol::FactionNames().empty()) {
    recomp::PutStr(e.out_va, "err: campaign not active or factions unknown");
    return false;
  }
  const int32_t self_idx = FactionIndex(c, self);
  if (!FactionInCampaign(c, self_idx)) {
    recomp::PutStr(e.out_va, "err: faction not found");
    return false;
  }
  uint32_t done = 0;
  for (const std::string& n : mfmtw::qol::FactionNames()) {
    const int32_t idx = FactionIndex(c, n);
    if (idx == self_idx || !FactionInCampaign(c, idx)) continue;
    if (RunVanilla(c, e, "diplomatic_stance " + self + " " + n + " " + cmd.stance)) done++;
  }
  char msg[160];
  std::snprintf(msg, sizeof msg, "%s is now %s with %u factions", self.c_str(),
                cmd.stance == "neutral" ? "at peace" : cmd.stance == "war" ? "at war" : "allied",
                done);
  recomp::PutStr(e.out_va, msg);
  return done > 0;
}

bool HandleListFactions(::recomp::Ctx& c, const EntryState& e) {
  if (mfmtw::qol::FactionNames().empty()) {
    recomp::PutStr(e.out_va, "err: factions unknown (no descr_sm_factions.txt)");
    return false;
  }
  const std::string player = PlayerFactionName(c);
  std::string line = "Factions:";
  for (const std::string& n : mfmtw::qol::FactionNames()) {
    if (recomp::Rd32(kFactionTableMgrVa) && !FactionInCampaign(c, FactionIndex(c, n))) continue;
    line += " " + n + (n == player ? " (you)" : "");
  }
  recomp::PutStr(e.out_va, line);
  return true;
}

bool HandleSettlementQueues(::recomp::Ctx& c, const EntryState& e,
                            const mfmtw::qol::ParsedExtraCommand& cmd) {
  using K = mfmtw::qol::ParsedExtraCommand::Kind;
  const std::string name = Quoted(cmd.target);
  bool ok = true;
  // Vanilla process_cq / process_rq complete what the queue can; the queue
  // refills from its waiting slots, so run them until nothing changes (at most
  // one pass per slot).
  if (cmd.kind != K::FinishRecruitment)
    for (int i = 0; i < 6 && ok; i++) ok = RunVanilla(c, e, "process_cq " + name);
  if (ok && cmd.kind != K::FinishBuildings)
    for (int i = 0; i < 9 && ok; i++) ok = RunVanilla(c, e, "process_rq " + name);
  if (!ok) return false;  // the vanilla error is in the output
  recomp::PutStr(e.out_va, std::string(cmd.kind == K::FinishRecruitment ? "Recruited"
                                       : cmd.kind == K::FinishBuildings ? "Built"
                                                                        : "Built and recruited") +
                               " everything queued in " + cmd.target);
  return true;
}

// ---- Engine-side garrisons and replenishment --------------------------------
// Run from the event dispatcher hook (f_008969B0) at every faction's turn
// start / end, so they work in existing saves. Every pointer read from the
// game's structures is checked first: an unexpected layout skips the work
// instead of faulting.

bool Mapped(uint32_t va, uint32_t len = 4) {
  return va >= 0x10000u && recomp::g_proc && recomp::g_proc->mem.IsCommitted(va) &&
         recomp::g_proc->mem.IsCommitted(va + len - 1);
}
uint8_t SafeRd8(uint32_t va) { return Mapped(va, 1) ? recomp::Rd8(va) : 0; }
uint16_t SafeRd16(uint32_t va) { return Mapped(va, 2) ? recomp::Rd16(va) : 0; }
uint32_t SafeRd32(uint32_t va) { return Mapped(va) ? recomp::Rd32(va) : 0; }
float RdF32(uint32_t va) { return std::bit_cast<float>(SafeRd32(va)); }
void SafeWr8(uint32_t va, uint8_t v) { if (Mapped(va, 1)) recomp::Wr8(va, v); }
void SafeWr16(uint32_t va, uint16_t v) { if (Mapped(va, 2)) recomp::Wr16(va, v); }
void SafeWr32(uint32_t va, uint32_t v) { if (Mapped(va, 4)) recomp::Wr32(va, v); }
void WrF32(uint32_t va, float v) { SafeWr32(va, std::bit_cast<uint32_t>(v)); }

bool AllowThrottledDiag(std::chrono::steady_clock::time_point* last, int min_ms = 1000) {
  if (!mfmtw::qol::GetConfig().diagnostic_log) return false;
  const auto now = std::chrono::steady_clock::now();
  if (last->time_since_epoch().count() != 0 &&
      std::chrono::duration_cast<std::chrono::milliseconds>(now - *last).count() < min_ms)
    return false;
  *last = now;
  return true;
}

constexpr uint32_t kBuildingDb = 0x01861438u;         // chains: 008A3C50(i)
constexpr uint32_t kBuildingDbCount = 0x018616C8u;
constexpr uint32_t kFnChainAt = 0x008A3C50u;
constexpr uint32_t kChainLevels = 0x88u, kChainLevelCount = 0x90u, kLevelSize = 0x26Cu;
constexpr uint32_t kFnLevelName = 0x005FBB20u;        // thiscall(level) -> {char* name, ...}
constexpr uint32_t kSettBuildings = 0x5B4u, kSettBuildingCount = 0x9B4u;
constexpr uint32_t kFnSettBuildingAt = 0x005EA980u;   // thiscall(sett+0x5B4)(i)
constexpr uint32_t kBuildingChain = 0x38u, kBuildingLevel = 0x3Cu;

std::string Lower(std::string s) {
  for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return s;
}

// The core_building / core_castle_building chain records, found by their
// first level's name (the mod's export_descr_buildings.txt).
struct CoreChains {
  uint32_t city = 0, castle = 0;
};
CoreChains FindCoreChains(::recomp::Ctx& c) {
  static CoreChains cached;
  if (cached.city || cached.castle) return cached;
  const auto& data = mfmtw::garrison::Data();
  if (!data.loaded) return {};
  const std::string city0 = data.city_levels.empty() ? "" : Lower(data.city_levels[0]);
  const std::string castle0 = data.castle_levels.empty() ? "" : Lower(data.castle_levels[0]);
  const uint32_t count = std::min<uint32_t>(SafeRd32(kBuildingDbCount), 512u);
  CoreChains found;
  for (uint32_t i = 0; i < count; i++) {
    c.ecx = kBuildingDb;
    const uint32_t chain = static_cast<uint32_t>(recomp::CallGuest(c, kFnChainAt, {i}));
    const uint32_t levels = SafeRd32(chain + kChainLevels);
    if (!levels || SafeRd32(chain + kChainLevelCount) == 0) continue;
    c.ecx = levels;  // level 0
    const uint32_t name_rec = static_cast<uint32_t>(recomp::CallGuest(c, kFnLevelName, {}));
    const uint32_t name_va = SafeRd32(name_rec);
    if (!Mapped(name_va, 1)) continue;
    const std::string name = Lower(recomp::GStr(name_va));
    if (name == city0) found.city = chain;
    if (name == castle0) found.castle = chain;
  }
  if (found.city || found.castle) cached = found;
  return found;
}

// The settlement's core building tier (0: none, 1-5) and whether it is a castle.
void SettlementTier(::recomp::Ctx& c, uint32_t sett, int* tier, bool* castle) {
  *tier = 0;
  *castle = false;
  const CoreChains core = FindCoreChains(c);
  if (!core.city && !core.castle) return;
  const uint32_t n = std::min<uint32_t>(SafeRd32(sett + kSettBuildingCount), 64u);
  for (uint32_t i = 0; i < n; i++) {
    c.ecx = sett + kSettBuildings;
    const uint32_t b = static_cast<uint32_t>(recomp::CallGuest(c, kFnSettBuildingAt, {i}));
    if (!Mapped(b + kBuildingLevel, 1)) continue;
    const uint32_t chain = recomp::Rd32(b + kBuildingChain);
    const int level = int(recomp::Rd8(b + kBuildingLevel)) + 1;
    if (chain && chain == core.city) *tier = std::clamp(level, 1, 5);
    if (chain && chain == core.castle) {
      *tier = std::clamp(level, 1, 5);
      *castle = true;
    }
  }
}

uint32_t FindSettlement(::recomp::Ctx& c, const std::string& name) {
  GuestStr g(name);
  if (!g.addr()) return 0;
  const uint32_t trimmed = static_cast<uint32_t>(recomp::CallGuest(c, kFnTrimName, {g.addr()}));
  return static_cast<uint32_t>(recomp::CallGuest(c, kFnLookupSettlement, {trimmed}));
}

uint32_t ArmyUnitCount(uint32_t army) {
  return army ? std::min<uint32_t>(SafeRd32(army + kArmyUnitCount), kMaxArmyUnits) : 0u;
}

// The garrison a settlement keeps: its tier and what it can recruit now.
struct GarrisonPlan {
  int tier = 0;
  bool castle = false;
  bool from_capabilities = false;
  std::vector<std::pair<std::string, int>> units;
  int size() const {
    int n = 0;
    for (const auto& u : units) n += u.second;
    return n;
  }
};
// The plan's units in raising order (best of each role first, roles mixed).
std::vector<std::string> RaisingOrder(const GarrisonPlan& p) {
  std::vector<std::string> order;
  std::vector<std::pair<std::string, int>> left = p.units;
  bool any = true;
  while (any) {
    any = false;
    for (auto& [name, count] : left)
      if (count > 0) {
        order.push_back(name);
        count--;
        any = true;
      }
  }
  return order;
}

// A unit type's name (EDU "type"): the first char* of the EDU entry.
std::string UnitTypeName(uint32_t type) {
  const uint32_t p = SafeRd32(type);
  std::string name;
  for (uint32_t i = 0; p && i < 96; i++) {
    if (!Mapped(p + i, 1)) return {};
    const char ch = static_cast<char>(recomp::Rd8(p + i));
    if (!ch) return name;
    if (static_cast<unsigned char>(ch) < 0x20) return {};
    name += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return {};
}

// Recruitment capabilities are the 0x830-byte snapshot used by the
// engine's capabilities command. Its 64 unit buckets are indexed by EDU ID.
constexpr uint32_t kEduDb = 0x018C2BA8u;
constexpr uint32_t kEduEntrySize = 0x3E4u;
constexpr uint32_t kEduCount = kEduDb + 0x79954u;

uint32_t EduEntryAddr(uint32_t db, uint32_t idx);
bool EduEntryHasFaction(uint32_t entry, uint32_t faction_index);
int EduEntryFactionPopcount(uint32_t entry);
constexpr uint32_t kEduOwnership = 0x380u;

std::string FactionNameForIndex(::recomp::Ctx& c, uint32_t idx) {
  static std::map<uint32_t, std::string> cache;
  if (auto it = cache.find(idx); it != cache.end()) return it->second;
  for (const std::string& n : mfmtw::qol::FactionNames()) {
    const int32_t fi = FactionIndex(c, n);
    if (fi >= 0 && static_cast<uint32_t>(fi) == idx) return cache[idx] = Lower(n);
  }
  return {};
}

GarrisonPlan PlanFor(::recomp::Ctx& c, uint32_t sett,
                     std::map<std::string, uint32_t>* unit_indices = nullptr) {
  GarrisonPlan plan;
  SettlementTier(c, sett, &plan.tier, &plan.castle);
  const uint32_t saved_stack = c.esp;
  constexpr uint32_t capability_size = 0x830u;
  const uint32_t capabilities = saved_stack - capability_size;
  c.esp = capabilities;
  c.ecx = capabilities;
  recomp::CallGuest(c, 0x005F7D00u, {});
  c.ecx = sett;
  recomp::CallGuest(c, 0x005EC790u, {capabilities});

  const auto& types = mfmtw::garrison::Data().units;
  std::vector<std::string> available;
  const uint32_t count = std::min(SafeRd32(capabilities + 0x828u), 64u);
  const uint32_t edu_count = std::min(SafeRd32(kEduCount), 2048u);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t index = SafeRd32(capabilities + 0x328u + i * 20u);
    if (index >= edu_count) continue;
    const uint32_t entry = EduEntryAddr(kEduDb, index);
    if (!entry) continue;
    const std::string type = UnitTypeName(entry);
    if (!types.contains(type)) continue;
    available.push_back(type);
    if (unit_indices) unit_indices->emplace(type, index);
  }
  c.esp = saved_stack;
  plan.units = mfmtw::garrison::PlanGarrison(plan.tier, plan.castle, available, types);
  if (!plan.units.empty()) {
    plan.from_capabilities = true;
    return plan;
  }

  // If live capabilities returned no non-mercenary units (for example, on
  // Turn 1 before script event_counters initialize), inspect the settlement's
  // built buildings against export_descr_buildings.txt recruit_pool entries.
  const uint32_t owner = SafeRd32(sett + kSettlementOwner);
  const uint32_t faction_index = SafeRd32(owner + kFactionIndex);
  if (!owner || faction_index >= 64u) return plan;

  std::map<std::string, uint32_t> edu_by_name;
  for (uint32_t i = 0; i < edu_count; ++i) {
    const uint32_t entry = EduEntryAddr(kEduDb, i);
    if (!entry || !EduEntryHasFaction(entry, faction_index)) continue;
    const std::string name = UnitTypeName(entry);
    if (!name.empty()) edu_by_name.emplace(name, i);
  }

  const std::string fac_name = FactionNameForIndex(c, faction_index);
  const auto& building_recruits = mfmtw::garrison::Data().building_recruits;
  std::vector<std::string> building_available;
  std::set<std::string> seen_units;
  const uint32_t b_count = std::min<uint32_t>(SafeRd32(sett + kSettBuildingCount), 64u);
  for (uint32_t i = 0; i < b_count; ++i) {
    c.ecx = sett + kSettBuildings;
    const uint32_t b = static_cast<uint32_t>(recomp::CallGuest(c, kFnSettBuildingAt, {i}));
    if (!Mapped(b + kBuildingLevel, 1)) continue;
    const uint32_t chain = recomp::Rd32(b + kBuildingChain);
    const uint32_t lvl_idx = recomp::Rd8(b + kBuildingLevel);
    const uint32_t levels = SafeRd32(chain + kChainLevels);
    const uint32_t level_count = SafeRd32(chain + kChainLevelCount);
    if (!chain || !levels || lvl_idx >= level_count) continue;
    c.ecx = levels + lvl_idx * kLevelSize;
    const uint32_t name_rec = static_cast<uint32_t>(recomp::CallGuest(c, kFnLevelName, {}));
    const uint32_t name_va = SafeRd32(name_rec);
    if (!Mapped(name_va, 1)) continue;
    const std::string level_name = Lower(recomp::GStr(name_va));
    const auto rec_it = building_recruits.find(level_name);
    if (rec_it == building_recruits.end()) continue;
    for (const auto& rec : rec_it->second) {
      if (!fac_name.empty() && !rec.factions.empty() &&
          std::find(rec.factions.begin(), rec.factions.end(), fac_name) == rec.factions.end()) {
        continue;
      }
      const auto edu_it = edu_by_name.find(rec.unit);
      if (edu_it == edu_by_name.end()) continue;
      if (seen_units.insert(rec.unit).second) {
        building_available.push_back(rec.unit);
        if (unit_indices) unit_indices->emplace(rec.unit, edu_it->second);
      }
    }
  }
  plan.units = mfmtw::garrison::PlanGarrison(plan.tier, plan.castle, building_available, types);
  if (!plan.units.empty()) return plan;

  // A settlement can lack a recruitment building, especially after capture.
  // Pick the owner's most faction-specific, cheapest available infantry.
  std::string militia;
  uint32_t militia_index = 0;
  int militia_pop = 0;
  int militia_cost = 0;
  for (uint32_t i = 0; i < edu_count; ++i) {
    const uint32_t entry = EduEntryAddr(kEduDb, i);
    if (!entry || !EduEntryHasFaction(entry, faction_index)) continue;
    const auto type = types.find(UnitTypeName(entry));
    if (type == types.end() || type->second.role != mfmtw::garrison::Role::Melee) continue;
    const int pop = EduEntryFactionPopcount(entry);
    if (!militia.empty() &&
        (pop > militia_pop || (pop == militia_pop && type->second.cost >= militia_cost)))
      continue;
    militia = type->first;
    militia_index = i;
    militia_pop = pop;
    militia_cost = type->second.cost;
  }
  if (!militia.empty()) {
    plan.units.emplace_back(militia, mfmtw::garrison::GarrisonSize(plan.tier, plan.castle));
    if (unit_indices) unit_indices->emplace(militia, militia_index);
  }
  return plan;
}

std::set<uint32_t> ArmyUnits(uint32_t army) {
  std::set<uint32_t> units_present;
  const uint32_t units = SafeRd32(army + kArmyUnits);
  const uint32_t n = ArmyUnitCount(army);
  for (uint32_t i = 0; i < n && units; i++)
    if (const uint32_t unit = SafeRd32(units + i * 4u)) units_present.insert(unit);
  return units_present;
}

// The native unit nickname is saved by 00744240 and restored by 0074A0E0.
// Name only units successfully raised by us. The ordinary unit name still
// comes from the EDU, and the nickname identifies the defender in its details.
constexpr uint32_t kUnitNickname = 0x2078u;
constexpr uint32_t kUnitArmy = 0x284u;
constexpr uint32_t kFnUiStringCtor = 0x00F01EB0u;
constexpr uint32_t kFnUiStringAssign = 0x00EFF4D0u;
constexpr uint32_t kFnUiStringDtor = 0x00F00400u;
constexpr std::string_view kDefenderNickname = "Mod for Mac TW Garrison";
constexpr uint32_t kFnGameNew = 0x011D318Au;
constexpr uint32_t kFnArmyCtor = 0x00713130u;
constexpr uint32_t kFnSetArmyResidence = 0x0070F4F0u;
constexpr uint32_t kFnSetArmyFaction = 0x00710B60u;
constexpr uint32_t kFnRegisterArmy = 0x004EFDB0u;
constexpr uint32_t kFnAddArmyUnit = 0x00719AB0u;
constexpr uint32_t kFnSetSettlementArmy = 0x004C19E0u;
constexpr uint32_t kFnDisbandArmy = 0x00717B10u;
constexpr uint32_t kFnCreateArmyCaptain = 0x007149A0u;
constexpr uint32_t kStratMapDirectVa = 0x02C1B8D4u;
constexpr uint32_t kSettlementRegionId = 0x1A8u;
constexpr uint32_t kFnRegisterArmyRegion = 0x004A4580u;

bool IsGarrisonUnit(uint32_t unit) {
  // Native Unicode string layout (00EFF8B0, 00EFF9F0).
  const uint32_t storage = SafeRd32(SafeRd32(unit + kUnitNickname));
  if (!Mapped(storage, 6u + 2u * kDefenderNickname.size())) return false;
  if (recomp::Rd16(storage + 2u) != kDefenderNickname.size()) return false;
  for (uint32_t i = 0; i < kDefenderNickname.size(); ++i)
    if (recomp::Rd16(storage + 6u + 2u * i) != kDefenderNickname[i]) return false;
  return true;
}

void NameRaisedDefender(::recomp::Ctx& c, uint32_t unit, uint32_t nickname) {
  const uint32_t scratch = c.esp - 4u;
  c.esp = scratch;
  c.ecx = scratch;
  recomp::CallGuest(c, kFnUiStringCtor, {nickname});
  c.ecx = unit + kUnitNickname;
  recomp::CallGuest(c, kFnUiStringAssign, {scratch});
  c.ecx = scratch;
  recomp::CallGuest(c, kFnUiStringDtor, {});
  c.esp = scratch + 4u;
}

bool IsDefenderArmy(uint32_t army) {
  const uint32_t units = SafeRd32(army + kArmyUnits);
  const uint32_t n = ArmyUnitCount(army);
  if (!units || !n) return false;
  for (uint32_t i = 0; i < n; ++i)
    if (!IsGarrisonUnit(SafeRd32(units + 4u * i))) return false;
  return true;
}

bool HasGarrisonUnit(uint32_t army) {
  const uint32_t units = SafeRd32(army + kArmyUnits);
  const uint32_t n = ArmyUnitCount(army);
  for (uint32_t i = 0; units && i < n; ++i)
    if (IsGarrisonUnit(SafeRd32(units + 4u * i))) return true;
  return false;
}

uint32_t DetachedGarrison(uint32_t sett) {
  const uint32_t faction = SafeRd32(sett + kSettlementOwner);
  if (!faction) return 0;
  const uint32_t primary = SafeRd32(sett + kSettlementArmy);
  const uint32_t armies = SafeRd32(faction + 0x110u);
  const uint32_t count = std::min(SafeRd32(faction + 0x118u), 4096u);
  for (uint32_t i = 0; armies && i < count; ++i) {
    const uint32_t army = SafeRd32(armies + 4u * i);
    if (army && army != primary && SafeRd32(army + kArmyResidence) == sett &&
        IsDefenderArmy(army)) return army;
  }
  return 0;
}

std::set<uint32_t> GarrisonUnits(uint32_t sett) {
  std::set<uint32_t> defenders;
  for (const uint32_t unit : ArmyUnits(SafeRd32(sett + kSettlementArmy)))
    if (IsGarrisonUnit(unit)) defenders.insert(unit);
  if (const uint32_t detached = DetachedGarrison(sett)) {
    const auto reserve = ArmyUnits(detached);
    defenders.insert(reserve.begin(), reserve.end());
  }
  return defenders;
}

uint32_t CreateDetachedGarrison(::recomp::Ctx& c, uint32_t sett, uint32_t faction) {
  // The reserve has a tracked residence, no commander and no map-region
  // registration. Its faction owns and serializes it after the first add.
  const auto memory = recomp::CallGuest(c, kFnGameNew, {0x164});
  if (!memory) return 0;
  c.ecx = static_cast<uint32_t>(memory);
  const auto army = static_cast<uint32_t>(recomp::CallGuest(c, kFnArmyCtor, {0, 0}));
  c.ecx = army;
  recomp::CallGuest(c, kFnSetArmyFaction, {faction});
  c.ecx = army;
  recomp::CallGuest(c, kFnSetArmyResidence, {sett});
  return army;
}

void RegisterDetachedGarrison(::recomp::Ctx& c, uint32_t faction, uint32_t sett,
                              uint32_t army) {
  c.ecx = faction;
  recomp::CallGuest(c, kFnRegisterArmy, {army});
  if (const uint32_t strat_map = SafeRd32(kStratMapDirectVa)) {
    c.ecx = strat_map;
    recomp::CallGuest(c, kFnRegisterArmyRegion, {army, SafeRd32(sett + kSettlementRegionId)});
  }
}

void SeparateExistingDefenders(::recomp::Ctx& c, uint32_t sett, uint32_t faction) {
  const uint32_t primary = SafeRd32(sett + kSettlementArmy);
  if (!primary || IsDefenderArmy(primary)) return;
  uint32_t reserve = DetachedGarrison(sett);
  for (const uint32_t unit : ArmyUnits(primary)) {
    if (!IsGarrisonUnit(unit)) continue;
    const bool create = reserve == 0;
    if (create) reserve = CreateDetachedGarrison(c, sett, faction);
    if (!reserve) return;
    c.ecx = reserve;
    recomp::CallGuest(c, kFnAddArmyUnit, {unit, 0});
    if (create) {
      RegisterDetachedGarrison(c, faction, sett, reserve);
    }
  }
}

void DetachMixedGarrisonIfResident(::recomp::Ctx& c, uint32_t army) {
  if (!mfmtw::qol::GetConfig().garrisons || !army) return;
  if (!HasGarrisonUnit(army) || IsDefenderArmy(army)) return;
  const uint32_t residence = SafeRd32(army + kArmyResidence);
  if (!residence) return;
  const auto saved = c;
  const uint32_t get_sett = SafeRd32(SafeRd32(residence) + 0x20u);
  c.ecx = residence;
  const uint32_t sett = get_sett
      ? static_cast<uint32_t>(recomp::CallGuest(c, get_sett, {}))
      : 0;
  if (sett && SafeRd32(sett + kSettlementArmy) == army) {
    const uint32_t owner = SafeRd32(sett + kSettlementOwner);
    if (owner && owner == SafeRd32(army + kArmyFaction)) {
      SeparateExistingDefenders(c, sett, owner);
      mfmtw::qol::DiagLog("garrison", "detached mixed resident garrison sett=0x%08X army=0x%08X",
                          sett, army);
    }
  }
  c = saved;
}

// One-shot diagnostics for factions whose garrisons never appear.
void GarrisonTrace(uint32_t faction, const char* fmt, ...) {
  static std::map<uint32_t, int> lines;
  const uint32_t fid = SafeRd32(faction + kFactionIndex);
  if (++lines[fid] > 12) return;
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  mfmtw::qol::DiagLog("garrison", "trace fid=%u %s", fid, buf);
}

uint32_t RaiseDefender(::recomp::Ctx& c, uint32_t sett, uint32_t faction,
                       uint32_t army, uint32_t index, uint32_t nickname) {
  // Same native unit factory and region/faction arguments as the
  // settlement branch of create_unit. Add straight to the reserve.
  c.ecx = sett;
  const uint32_t region = static_cast<uint32_t>(recomp::CallGuest(c, 0x005DBBD0u, {}));
  c.ecx = kEduDb;
  const uint32_t unit = static_cast<uint32_t>(recomp::CallGuest(
      c, 0x008ECFE0u, {region, index, SafeRd32(faction + kFactionIndex), 0, UINT32_MAX}));
  if (!unit) {
    GarrisonTrace(faction, "unit factory failed edu=%u region=%u", index, region);
    return 0;
  }
  NameRaisedDefender(c, unit, nickname);
  c.ecx = army;
  recomp::CallGuest(c, kFnAddArmyUnit, {unit, 0});
  if (!IsGarrisonUnit(unit))
    std::fprintf(stderr, "garrison: could not verify saved defender marker for EDU %u\n", index);
  if (SafeRd32(unit + kUnitArmy) != army) {
    GarrisonTrace(faction, "unit not added to army edu=%u unit_army=0x%08X army=0x%08X",
                  index, SafeRd32(unit + kUnitArmy), army);
    return 0;
  }
  return unit;
}

// Establish the initial roster immediately. Subsequent turns replace one
// lost unit. An occupied settlement uses a separate native army.
int MusterGarrison(::recomp::Ctx& c, uint32_t sett, uint32_t faction, bool initial_only) {
  auto defenders = GarrisonUnits(sett);
  if (initial_only && !defenders.empty()) return 0;
  std::map<std::string, uint32_t> indices;
  const GarrisonPlan plan = PlanFor(c, sett, &indices);
  if (!initial_only && plan.from_capabilities && !defenders.empty()) {
    bool any_match = false;
    for (const uint32_t unit : defenders) {
      const std::string uname = Lower(UnitTypeName(SafeRd32(unit + kUnitType)));
      for (const auto& [planned_name, _] : plan.units) {
        if (Lower(planned_name) == uname) {
          any_match = true;
          break;
        }
      }
      if (any_match) break;
    }
    if (!any_match) {
      uint32_t old_army = DetachedGarrison(sett);
      if (!old_army) {
        const uint32_t p = SafeRd32(sett + kSettlementArmy);
        if (IsDefenderArmy(p)) old_army = p;
      }
      if (old_army) {
        c.ecx = old_army;
        recomp::CallGuest(c, kFnDisbandArmy, {0, 0, 0, 0, 0});
        defenders = GarrisonUnits(sett);
      }
    }
  }
  if (plan.size() == 0)
    GarrisonTrace(faction, "empty plan sett=0x%08X tier=%d castle=%d caps=%d", sett, plan.tier,
                  int(plan.castle), int(plan.from_capabilities));
  if (defenders.size() >= static_cast<size_t>(plan.size())) return 0;
  const GuestStr nickname{std::string(kDefenderNickname)};
  if (!nickname.addr()) return 0;

  uint32_t army = DetachedGarrison(sett);
  const uint32_t primary = SafeRd32(sett + kSettlementArmy);
  bool register_reserve = false;
  if (!army && !primary) {
    c.ecx = sett;
    army = static_cast<uint32_t>(recomp::CallGuest(c, 0x005DC290u, {}));
  } else if (!army && IsDefenderArmy(primary)) {
    army = primary;
  } else if (!army) {
    army = CreateDetachedGarrison(c, sett, faction);
    register_reserve = true;
  }
  if (!army) {
    GarrisonTrace(faction, "no garrison army sett=0x%08X primary=0x%08X", sett, primary);
    return 0;
  }

  std::map<std::string, int> have;
  for (const auto defender : defenders) ++have[UnitTypeName(SafeRd32(defender + kUnitType))];
  int raised = 0;
  const int limit = defenders.empty() ? plan.size() : 1;
  for (const auto& type : RaisingOrder(plan)) {
    if (raised == limit || ArmyUnitCount(army) == kMaxArmyUnits) break;
    if (--have[Lower(type)] >= 0) continue;
    if (!RaiseDefender(c, sett, faction, army, indices.at(type), nickname.addr())) break;
    if (register_reserve) {
      RegisterDetachedGarrison(c, faction, sett, army);
      register_reserve = false;
    }
    ++raised;
  }
  if (register_reserve && !ArmyUnitCount(army)) {
    c.ecx = army;
    recomp::CallGuest(c, SafeRd32(SafeRd32(army)), {1});
  }
  return raised;
}

void MaintainGarrisons(::recomp::Ctx& c, uint32_t faction) {
  const uint32_t setts = SafeRd32(faction + 0x128u);
  const uint32_t n = std::min<uint32_t>(SafeRd32(faction + 0x130u), 512u);
  for (uint32_t i = std::min(SafeRd32(faction + 0x118u), 4096u); i > 0; --i) {
    const uint32_t armies = SafeRd32(faction + 0x110u);
    const uint32_t army = SafeRd32(armies + 4u * (i - 1));
    const uint32_t residence = SafeRd32(army + kArmyResidence);
    const uint32_t owner = SafeRd32(residence + kSettlementOwner);
    if (!owner || owner == faction || !IsDefenderArmy(army)) continue;
    c.ecx = army;
    recomp::CallGuest(c, kFnDisbandArmy, {0, 0, 0, 0, 0});
  }
  int raised = 0;
  int64_t refund = 0;
  const auto& types = mfmtw::garrison::Data().units;
  for (uint32_t i = 0; i < n && setts; i++) {
    const uint32_t sett = SafeRd32(setts + i * 4u);
    if (!sett) continue;
    SeparateExistingDefenders(c, sett, faction);
    raised += MusterGarrison(c, sett, faction, false);
    for (const uint32_t unit : GarrisonUnits(sett)) {
      const auto entry = types.find(UnitTypeName(SafeRd32(unit + kUnitType)));
      if (entry != types.end()) refund += entry->second.upkeep;
    }
  }
  if (refund > 0) ApplyTreasuryDelta(c, faction, refund);
  if (raised || refund)
    std::fprintf(stderr, "garrison: faction %u raised %d defenders, upkeep refund %lld\n",
                 SafeRd32(faction + kFactionIndex), raised, static_cast<long long>(refund));
}

// Soldiers added to the units of one army at `rate` (share of full strength).
int ReplenishArmy(::recomp::Ctx& c, uint32_t army, double rate) {
  if (!army || rate <= 0) return 0;
  const uint32_t units = SafeRd32(army + kArmyUnits);
  const uint32_t n = std::min<uint32_t>(SafeRd32(army + kArmyUnitCount), 64u);
  int added = 0;
  for (uint32_t i = 0; i < n && units; i++) {
    const uint32_t unit = SafeRd32(units + i * 4u);
    if (!Mapped(unit + kUnitSoldiers)) continue;
    const uint32_t type = recomp::Rd32(unit + kUnitType);
    if (!Mapped(type)) continue;
    c.ecx = type;
    const int full = static_cast<int>(recomp::CallGuest(c, kFnUnitFullSoldiers, {}));
    const int cur = static_cast<int>(recomp::Rd32(unit + kUnitSoldiers));
    const int add = mfmtw::garrison::SoldiersToAdd(cur, full, rate);
    if (add <= 0) continue;
    // New soldiers' experience, as the game's own replenishment computes it.
    uint32_t exp = recomp::Rd32(unit + kUnitExp);
    if (const uint32_t b = SafeRd32(unit + kUnitExpBonus))
      exp += SafeRd32(SafeRd32(b + 0x80u) + 0x1D4u);
    exp = std::min<uint32_t>(exp, 9u);
    c.ecx = unit;
    recomp::CallGuest(c, kFnUnitAddSoldiers, {static_cast<uint32_t>(add), exp});
    added += add;
  }
  return added;
}

// The owner (faction index) of the map tile a character stands on, or -1.
int TileOwner(::recomp::Ctx& c, uint32_t ch) {
  const uint32_t map = SafeRd32(kStratMapVa);
  const uint32_t vfn = SafeRd32(SafeRd32(ch) + kCharPosVfn);
  if (!map || !vfn) return -1;
  c.ecx = ch;
  const uint32_t pos = static_cast<uint32_t>(recomp::CallGuest(c, vfn, {}));
  if (!Mapped(pos, 8)) return -1;
  const int32_t x = static_cast<int32_t>(recomp::Rd32(pos));
  const int32_t y = static_cast<int32_t>(recomp::Rd32(pos + 4u));
  const int32_t w = static_cast<int32_t>(SafeRd32(map + 0x2Cu));
  const uint32_t tiles = SafeRd32(map + 0x48u);
  if (x < 0 || y < 0 || w <= 0 || x >= w || !tiles) return -1;
  const uint32_t tile = tiles + (static_cast<uint32_t>(y) * uint32_t(w) + uint32_t(x)) * 0x34u;
  if (!Mapped(tile + 0x1Cu)) return -1;
  const uint32_t owner = recomp::Rd32(tile + 0x1Cu) & 0x1Fu;
  return owner == 0x1Fu ? -1 : static_cast<int>(owner);
}

// Faction turn end: gradual replenishment. Field armies on friendly ground
// (faster camped, fastest in a settlement or fort) and settlement garrisons.
void ReplenishFaction(::recomp::Ctx& c, uint32_t faction) {
  const auto rates = mfmtw::garrison::RatesForLevel(mfmtw::qol::GetConfig().replenish);
  const int faction_idx = static_cast<int>(SafeRd32(faction + kFactionIndex));
  std::set<uint32_t> done;  // armies already topped up (a general inside a settlement)
  int soldiers = 0;
  const uint32_t chars = SafeRd32(faction + 0x104u);
  const uint32_t nchars = std::min<uint32_t>(SafeRd32(faction + 0x10Cu), 4096u);
  for (uint32_t i = 0; i < nchars && chars; i++) {
    const uint32_t ch = SafeRd32(chars + i * 4u);
    const uint32_t army = ch ? SafeRd32(ch + kCharArmy) : 0;
    if (!army || !done.insert(army).second) continue;
    double rate = 0;
    uint32_t settlement = 0;
    if (const uint32_t res = SafeRd32(ch + kCharResidence)) {
      if (const uint32_t vfn = SafeRd32(SafeRd32(res) + 0x20u)) {
        c.ecx = res;
        settlement = static_cast<uint32_t>(recomp::CallGuest(c, vfn, {}));
      }
    }
    if (settlement) {
      rate = rates.city;
    } else if (TileOwner(c, ch) == faction_idx) {
      const float mp = RdF32(ch + kCharMp), max_mp = RdF32(ch + kCharMaxMp);
      rate = (max_mp > 0 && mp >= 0.9f * max_mp) ? rates.camp : rates.field;
    }
    soldiers += ReplenishArmy(c, army, rate);
  }
  const uint32_t setts = SafeRd32(faction + 0x128u);
  const uint32_t nsetts = std::min<uint32_t>(SafeRd32(faction + 0x130u), 2048u);
  for (uint32_t i = 0; i < nsetts && setts; i++) {
    const uint32_t sett = SafeRd32(setts + i * 4u);
    if (!sett) continue;
    for (const uint32_t army : {SafeRd32(sett + kSettlementArmy), DetachedGarrison(sett)})
      if (army && done.insert(army).second) soldiers += ReplenishArmy(c, army, rates.city);
  }
  if (soldiers)
    std::fprintf(stderr, "replenish: faction %d +%d soldiers\n", faction_idx, soldiers);
}

uint32_t PlayerFaction(::recomp::Ctx& c) {
  const uint32_t player_mgr = SafeRd32(kPlayerFactionMgrVa);
  const uint32_t faction_mgr = SafeRd32(kFactionTableMgrVa);
  if (!player_mgr || !faction_mgr) return 0;
  c.ecx = player_mgr;
  const uint32_t idx = static_cast<uint32_t>(recomp::CallGuest(c, kFnGetPlayerFactionIdx, {}));
  c.ecx = faction_mgr;
  return static_cast<uint32_t>(recomp::CallGuest(c, kFnGetFactionByIdx, {idx}));
}

bool HandleGarrisonInfo(::recomp::Ctx& c, const EntryState& e,
                        const mfmtw::qol::ParsedExtraCommand& cmd) {
  if (!mfmtw::garrison::Data().loaded) {
    recomp::PutStr(e.out_va, "err: mod data not found (MFMTW_MOD_DIR)");
    return false;
  }
  const uint32_t sett = FindSettlement(c, cmd.target);
  if (!sett) {
    recomp::PutStr(e.out_va, "err: settlement not found");
    return false;
  }
  const GarrisonPlan plan = PlanFor(c, sett);
  const auto have = GarrisonUnits(sett).size();
  std::string text = "Garrison of " + cmd.target + " (" + (plan.castle ? "castle" : "city") +
                     " tier " + std::to_string(plan.tier) + "): " + std::to_string(have) +
                     "/" + std::to_string(plan.size()) + " defenders present" +
                     (mfmtw::qol::GetConfig().garrisons ? "" : " (automatic garrisons are off)");
  for (const auto& [unit, count] : plan.units) text += "\n  " + std::to_string(count) + "x " + unit;
  recomp::PutStr(e.out_va, text);
  return true;
}

}  // namespace

void f_00D279B0(::recomp::Ctx& c) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.expanded_console && !cfg.garrisons) {
    f_00D279B0_lifted(c);
    return;
  }

  const uint32_t cmdline_va = recomp::Rd32(c.esp + 4u);
  const uint32_t out_va = recomp::Rd32(c.esp + 8u);
  const std::string line = recomp::GStr(cmdline_va);
  const auto parsed = mfmtw::qol::ParseExtraConsoleCommand(line);
  using K = mfmtw::qol::ParsedExtraCommand::Kind;
  const bool garrison_cmd = parsed.kind == K::GarrisonInfo;
  if (parsed.kind == K::None || (!garrison_cmd && !cfg.expanded_console)) {
    f_00D279B0_lifted(c);
    return;
  }
  // If hotseat console restriction is active, let vanilla handle typed commands.
  if (!garrison_cmd && recomp::Rd32(kHotseatActiveVa) != 0 &&
      recomp::Rd8(kHotseatRestrictVa) != 0) {
    f_00D279B0_lifted(c);
    return;
  }

  const EntryState entry{c.esp, c.ecx, cmdline_va, out_va, c.ebx, c.esi, c.edi, c.ebp};

  bool ok = false;
  if (!parsed.valid) {
    recomp::PutStr(out_va, parsed.error);
  } else {
    switch (parsed.kind) {
      case K::Help: {
        std::string text;
        for (const std::string& l : mfmtw::qol::ExtraHelpLines()) text += l + "\n";
        text.pop_back();
        recomp::PutStr(out_va, text);
        ok = true;
        break;
      }
      case K::AddMoney:
      case K::SetMoney:
        ok = HandleMoneyCommand(c, parsed, out_va);
        break;
      case K::AddPopulation:
        ok = HandlePopulationCommand(c, parsed, out_va);
        break;
      case K::RemoveUnitCaps:
        ok = HandleRemoveUnitCaps(c, parsed, out_va);
        break;
      case K::FinishAllBuildings:
        ok = HandleFinishAllQueue(c, parsed, out_va, /*recruitment=*/false);
        break;
      case K::FinishAllRecruitment:
        ok = HandleFinishAllQueue(c, parsed, out_va, /*recruitment=*/true);
        break;
      case K::RefillMp:
        ok = HandleRefillMp(c, parsed, out_va);
        break;
      case K::UnlimitedMovement:
        if (parsed.target == "off") {
          g_unlimited_movement_faction = 0;
          recomp::PutStr(out_va, "Unlimited movement is off.");
          ok = true;
        } else if (const uint32_t faction = ResolveFaction(c, {}, out_va)) {
          RefillFactionMovement(c, faction);
          g_unlimited_movement_faction = faction;
          recomp::PutStr(out_va, "Unlimited movement is on for your faction.");
          ok = true;
        }
        break;
      case K::MovementStatus: {
        const uint32_t player = PlayerFaction(c);
        recomp::PutStr(out_va, player && player == g_unlimited_movement_faction
                                   ? "Unlimited movement is on."
                                   : "Unlimited movement is off.");
        ok = true;
        break;
      }
      case K::MaxPopulation:
        ok = HandleMaxPopulation(c, parsed, out_va);
        break;
      case K::FinishBuildings:
      case K::FinishRecruitment:
      case K::FinishQueues:
        ok = HandleSettlementQueues(c, entry, parsed);
        break;
      case K::Diplomacy:
        ok = HandleDiplomacy(c, entry, parsed);
        break;
      case K::StanceAll:
        ok = HandleStanceAll(c, entry, parsed);
        break;
      case K::Yesman:
        ok = RunVanilla(c, entry, parsed.vanilla);
        if (ok)
          recomp::PutStr(out_va, parsed.vanilla == "force_diplomacy off"
                                     ? "Yesman off: the AI judges your offers again"
                                     : "Yesman on: the AI accepts every offer you make");
        break;
      case K::ForwardVanilla:
        ok = RunVanilla(c, entry, parsed.vanilla);
        break;
      case K::ListFactions:
        ok = HandleListFactions(c, entry);
        break;
      case K::GarrisonInfo:
        ok = HandleGarrisonInfo(c, entry, parsed);
        break;
      case K::None:
        break;
    }
  }

  mfmtw::qol::DiagLog("console", "cmd='%s' ok=%d out='%s'", line.c_str(), int(ok),
                      recomp::GStr(out_va).c_str());

  c.ebx = entry.ebx;
  c.esi = entry.esi;
  c.edi = entry.edi;
  c.ebp = entry.ebp;
  c.ecx = entry.ecx0;
  c.eax = (c.eax & ~0xFFu) | (ok ? 1u : 0u);
  c.esp = entry.esp0 + 12u;  // __thiscall ret 0x08 (return address + 2 stack args)
}


// The campaign event dispatcher (cdecl, the event object as its argument):
// every script event goes through it. After the game's own handling, the
// faction turn events drive automatic garrisons and replenishment, which
// therefore work in existing saves (the campaign script lives in the save).
namespace {
constexpr uint32_t kEvFactionTurnStart = 0x013242F4u;  // vtable; faction at +4
constexpr uint32_t kEvFactionTurnEnd = 0x01324D4Cu;
}  // namespace

void f_008969B0(::recomp::Ctx& c) {
  const uint32_t event = recomp::Rd32(c.esp + 4u);
  f_008969B0_lifted(c);
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.garrisons && cfg.replenish == 0 && !cfg.diagnostic_log) return;
  const uint32_t vt = SafeRd32(event);
  if (vt != kEvFactionTurnStart && vt != kEvFactionTurnEnd) return;
  const uint32_t faction = SafeRd32(event + 4u);
  if (!faction) return;

  // Our work calls back into the game: keep what the caller sees.
  const uint32_t eax = c.eax, ebx = c.ebx, ecx = c.ecx, edx = c.edx;
  const uint32_t esi = c.esi, edi = c.edi, ebp = c.ebp, esp = c.esp;
  const bool is_player = faction == PlayerFaction(c);
  mfmtw::qol::DiagLog("turn", "%s faction=%u is_player=%d data_loaded=%d",
                      vt == kEvFactionTurnStart ? "FactionTurnStart" : "FactionTurnEnd",
                      SafeRd32(faction + kFactionIndex), int(is_player),
                      int(mfmtw::garrison::Data().loaded));
  if (mfmtw::garrison::Data().loaded) {
    if (vt == kEvFactionTurnStart && cfg.garrisons && (cfg.garrison_all || is_player))
      MaintainGarrisons(c, faction);
    if (vt == kEvFactionTurnEnd && cfg.replenish > 0 && (cfg.replenish_all || is_player))
      ReplenishFaction(c, faction);
  }
  c.eax = eax; c.ebx = ebx; c.ecx = ecx; c.edx = edx;
  c.esi = esi; c.edi = edi; c.ebp = ebp; c.esp = esp;
}

namespace {

constexpr uint32_t kMatchCampaignTimescale = 0x0047EEEDu;
constexpr uint32_t kMatchCampaignSetupTimescale = 0x00D05446u;
constexpr uint32_t kSkipCampaignTimescale = 0x00CE3C89u;
constexpr uint32_t kReadCampaignTimescale = 0x0047EF64u;
constexpr uint32_t kReadCampaignSetupTimescale = 0x00D0546Fu;
constexpr uint32_t kTimescaleKeyword = 0x012EFE0Cu;
constexpr std::string_view kTurnsPerYear = "turns_per_year";

struct PendingTurnsPerYear {
  const ::recomp::Ctx* ctx = nullptr;
  uint32_t parser = 0;
  uint32_t return_address = 0;
};

thread_local PendingTurnsPerYear pending_turns_per_year;

constexpr uint32_t kCultureVecVa = 0x0161F0F0u;
constexpr uint32_t kCultureCountVa = 0x0161F0F8u;
constexpr uint32_t kCultureStride = 0x1B38u;
constexpr uint32_t kFactionVecVa = 0x0161F3B0u;
constexpr uint32_t kFactionCountVa = 0x0161F3B8u;
constexpr uint32_t kFactionStride = 0xE0u;

constexpr uint32_t kMaxEduEntries = 2048u;
constexpr uint32_t kStockEduCap = 500u;
constexpr uint32_t kEduEntryStride = 0x3E4u;
constexpr uint32_t kRelocEduBase = 0x28000000u;

std::mutex g_extender_mutex;
std::unordered_map<uint32_t, std::array<uint64_t, 4>> g_edu_ownership;
std::set<uint32_t> g_homeless_factions;
thread_local uint32_t g_active_edu_entry = 0;
uint32_t g_edu_constructed = 0;

constexpr uint32_t kHiddenResDbVa = 0x01861438u;
constexpr uint32_t kStockHiddenResCap = 64u;
// Regions hold hidden resources in a 3-word bitset (region +0x1CC: word count 3,
// bits at +0x1D0; set up by the region constructor at 0x4AD1E0), so 96 fit.
constexpr uint32_t kMaxHiddenRes = 96u;
uint32_t g_extra_hidden_res_base = 0;

std::unordered_map<uint32_t, uint64_t> g_req_factions_masks;
thread_local bool g_in_edb_req_factions = false;
thread_local uint64_t g_edb_req_factions = 0;
thread_local uint32_t g_edb_req_cultures = 0;
thread_local uint32_t g_real_cultures = 0;
thread_local uint32_t g_real_factions = 0;

struct ScopedLimitClamp {
  uint32_t prev_c;
  uint32_t prev_f;
  ScopedLimitClamp() {
    prev_c = SafeRd32(kCultureCountVa);
    prev_f = SafeRd32(kFactionCountVa);
    if (prev_c > g_real_cultures) g_real_cultures = prev_c;
    if (prev_f > g_real_factions) g_real_factions = prev_f;
    if (prev_c > 7u) SafeWr32(kCultureCountVa, 7u);
    if (prev_f > 31u) SafeWr32(kFactionCountVa, 31u);
  }
  ~ScopedLimitClamp() {
    SafeWr32(kCultureCountVa, prev_c);
    SafeWr32(kFactionCountVa, prev_f);
  }
};

struct ScopedLimitUnclamp {
  uint32_t prev_c;
  uint32_t prev_f;
  ScopedLimitUnclamp() {
    prev_c = SafeRd32(kCultureCountVa);
    prev_f = SafeRd32(kFactionCountVa);
    if (g_real_cultures > prev_c) SafeWr32(kCultureCountVa, g_real_cultures);
    if (g_real_factions > prev_f) SafeWr32(kFactionCountVa, g_real_factions);
  }
  ~ScopedLimitUnclamp() {
    SafeWr32(kCultureCountVa, prev_c);
    SafeWr32(kFactionCountVa, prev_f);
  }
};

uint32_t EduEntryAddr(uint32_t db, uint32_t idx) {
  if (idx >= kMaxEduEntries) return 0;
  if (db != 0u && db != kEduDb) return db + 4u + idx * kEduEntryStride;
  return kRelocEduBase + idx * kEduEntryStride;
}

uint32_t EnsureEduEntrySlot(::recomp::Ctx& c, uint32_t db, uint32_t idx) {
  if (idx >= kMaxEduEntries) return 0;
  if (db != kEduDb) return db + 4u + idx * kEduEntryStride;
  while (g_edu_constructed <= idx) {
    const uint32_t slot = kRelocEduBase + g_edu_constructed * kEduEntryStride;
    const auto saved = c;
    c.ecx = slot;
    recomp::CallGuest(c, 0x008EF720u, {});  // EduEntry::EduEntry()
    c = saved;
    ++g_edu_constructed;
  }
  return kRelocEduBase + idx * kEduEntryStride;
}

bool IsLexerAtKeyword(uint32_t parser, std::string_view kw) {
  const uint32_t cursor = SafeRd32(parser + 0x10u);
  const uint32_t end = SafeRd32(parser + 0x08u);
  if (!cursor || cursor > end || end - cursor < kw.size()) return false;
  for (size_t i = 0; i < kw.size(); ++i) {
    if (SafeRd8(cursor + uint32_t(i)) != static_cast<uint8_t>(kw[i])) return false;
  }
  if (end - cursor > kw.size()) {
    const uint8_t next = SafeRd8(cursor + uint32_t(kw.size()));
    if (next != ' ' && next != '\t' && next != '\r' && next != '\n') return false;
  }
  return true;
}

std::string ReadGuestCString(uint32_t va, size_t max_len = 256) {
  std::string out;
  if (!va) return out;
  for (size_t i = 0; i < max_len; ++i) {
    const uint8_t ch = SafeRd8(va + uint32_t(i));
    if (ch == 0) break;
    out.push_back(static_cast<char>(ch));
  }
  return out;
}

bool EqIgnoreCase(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

uint64_t ComputeCultureFactionMask(uint32_t culture_id) {
  const uint32_t c_base = SafeRd32(kCultureVecVa);
  const uint32_t c_count = SafeRd32(kCultureCountVa);
  const uint32_t f_base = SafeRd32(kFactionVecVa);
  const uint32_t f_count = SafeRd32(kFactionCountVa);
  if (!c_base || !f_base || culture_id >= c_count) return 0;
  const uint32_t culture_ptr = c_base + culture_id * kCultureStride;
  uint64_t mask = 0;
  const uint32_t limit = std::min<uint32_t>(f_count, 64u);
  for (uint32_t i = 0; i < limit; ++i) {
    if (SafeRd32(f_base + i * kFactionStride + 0x44u) == culture_ptr) {
      mask |= (1ULL << i);
    }
  }
  return mask;
}

void RecordEduMask(uint32_t edu, uint32_t era, uint64_t bits) {
  if (!edu || era >= 4u) return;
  std::lock_guard<std::mutex> lock(g_extender_mutex);
  g_edu_ownership[edu][era] |= bits;
}

void SetEduMask(uint32_t edu, uint32_t era, uint64_t mask) {
  if (!edu || era >= 4u) return;
  std::lock_guard<std::mutex> lock(g_extender_mutex);
  g_edu_ownership[edu][era] = mask;
}

bool EduEntryHasFaction(uint32_t entry, uint32_t faction_index) {
  if (!entry || faction_index >= 64u) return false;
  uint64_t mask = SafeRd32(entry + kEduOwnership);
  {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    if (auto it = g_edu_ownership.find(entry); it != g_edu_ownership.end()) {
      mask = it->second[3];
    }
  }
  return ((mask >> faction_index) & 1ULL) != 0;
}

int EduEntryFactionPopcount(uint32_t entry) {
  if (!entry) return 0;
  uint64_t mask = SafeRd32(entry + kEduOwnership);
  {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    if (auto it = g_edu_ownership.find(entry); it != g_edu_ownership.end()) {
      mask = it->second[3];
    }
  }
  return __builtin_popcountll(mask);
}

constexpr uint32_t kExtraResStartId = 29u;
constexpr uint32_t kExtraResMaxCount = 3u;
constexpr uint32_t kExtraResStride = 0x2Cu;
std::vector<std::string> g_extra_res_names;
uint32_t g_extra_res_base = 0;

std::string ToLowerAscii(std::string s) {
  for (char& ch : s) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  }
  return s;
}

uint32_t ExtraResEntry(uint32_t id) {
  if (id < kExtraResStartId || id >= kExtraResStartId + kExtraResMaxCount) return 0;
  std::lock_guard<std::mutex> lock(g_extender_mutex);
  if (!g_extra_res_base) {
    g_extra_res_base = static_cast<uint32_t>(
        recomp::HeapAllocProcess(uint64_t(kExtraResMaxCount * kExtraResStride), true));
  }
  return g_extra_res_base ? (g_extra_res_base + (id - kExtraResStartId) * kExtraResStride) : 0;
}

uint32_t LookupOrRegisterExtraRes(const std::string& name, bool register_new) {
  const std::string lower = ToLowerAscii(name);
  if (lower.empty()) return 0;
  std::lock_guard<std::mutex> lock(g_extender_mutex);
  for (size_t i = 0; i < g_extra_res_names.size(); ++i) {
    if (g_extra_res_names[i] == lower) {
      return kExtraResStartId + static_cast<uint32_t>(i);
    }
  }
  if (register_new && g_extra_res_names.size() < kExtraResMaxCount) {
    const uint32_t id = kExtraResStartId + static_cast<uint32_t>(g_extra_res_names.size());
    g_extra_res_names.push_back(lower);
    return id;
  }
  return 0;
}

// ---------------------------------------------------------------------------
// Ironcrown Extender: character types and per-culture character tables
// ---------------------------------------------------------------------------
// descr_character.txt fills 12 static character types of 0x784 bytes at
// 018617A0 (count at 01861788). Each type holds a faction -> entry pointer
// table of 31 slots at +0x0C and 31 entries of 0x38 bytes at +0x88 (entry
// count at +0x750); types 3 and 6 also index the entries by faction id. The
// per-culture table that follows at 018671D0 has 7 slots of 0x14C bytes.
// With more than 31 factions or 7 cultures the stock code writes past both
// tables, over the descr_names database at 01867D30, whose reset when a
// campaign or battle is set up then crashed. Factions 31..63, entries 31..63
// and cultures 7..15 live in guest-heap side storage instead; the static
// tables keep the stock indices, so the legacy layout is unchanged.
constexpr uint32_t kCtBaseVa = 0x018617A0u;
constexpr uint32_t kCtStride = 0x784u;
constexpr uint32_t kCtCountVa = 0x01861788u;
constexpr uint32_t kCtMaxTypes = 12u;
constexpr uint32_t kCtFacPtrOff = 0x0Cu;
constexpr uint32_t kCtEntriesOff = 0x88u;
constexpr uint32_t kCtEntryStride = 0x38u;
constexpr uint32_t kCtEntryCountOff = 0x750u;
constexpr uint32_t kCtActionsOff = 0x754u;
constexpr uint32_t kCtStockSlots = 31u;
constexpr uint32_t kCtMaxSlots = 64u;
// One spare entry per type absorbs entries past kCtMaxSlots.
constexpr uint32_t kCtExtEntrySlots = kCtMaxSlots - kCtStockSlots + 1u;
constexpr uint32_t kCtExtFacSlots = kCtMaxSlots - kCtStockSlots;
constexpr uint32_t kFnCtEntryCtor = 0x008B6530u;  // thiscall(entry)
constexpr uint32_t kCuBaseVa = 0x018671D0u;
constexpr uint32_t kCuStride = 0x14Cu;
constexpr uint32_t kCuStockSlots = 7u;
constexpr uint32_t kCuMaxSlots = 16u;
constexpr uint32_t kFnCuSlotCtor = 0x008B6690u;  // thiscall(slot)

uint32_t g_ct_ext_entries = 0;  // [kCtMaxTypes][kCtExtEntrySlots] x 0x38
uint32_t g_ct_ext_facptr = 0;   // [kCtMaxTypes][kCtExtFacSlots] x 4
uint32_t g_cu_ext = 0;          // [kCuMaxSlots - kCuStockSlots] x 0x14C

uint32_t CtType(uint32_t t) { return kCtBaseVa + t * kCtStride; }

bool CtTypeIndex(uint32_t type_va, uint32_t* t) {
  if (type_va < kCtBaseVa) return false;
  const uint32_t off = type_va - kCtBaseVa;
  if (off % kCtStride != 0u || off / kCtStride >= kCtMaxTypes) return false;
  *t = off / kCtStride;
  return true;
}

// The character data is loaded on the guest's main thread; the side storage
// is allocated once and kept for the life of the process, like the static
// tables it extends.
bool EnsureCtExt(::recomp::Ctx& c) {
  if (g_ct_ext_entries && g_ct_ext_facptr) return true;
  const uint32_t entries = static_cast<uint32_t>(recomp::HeapAllocProcess(
      uint64_t(kCtMaxTypes) * kCtExtEntrySlots * kCtEntryStride, true));
  const uint32_t facptr = static_cast<uint32_t>(
      recomp::HeapAllocProcess(uint64_t(kCtMaxTypes) * kCtExtFacSlots * 4u, true));
  if (!entries || !facptr) {
    mfmtw::qol::DiagLog("extender", "character types: side storage allocation failed");
    return false;
  }
  const auto saved = c;
  for (uint32_t i = 0; i < kCtMaxTypes * kCtExtEntrySlots; ++i) {
    c.ecx = entries + i * kCtEntryStride;
    recomp::CallGuest(c, kFnCtEntryCtor, {});
  }
  c = saved;
  g_ct_ext_entries = entries;
  g_ct_ext_facptr = facptr;
  mfmtw::qol::DiagLog("extender", "character types: storage for factions and entries %u..%u",
                      kCtStockSlots, kCtMaxSlots - 1u);
  return true;
}

// Entry `i` of type `t`; indices at or past kCtMaxSlots share the spare entry.
uint32_t CtEntry(uint32_t t, uint32_t i) {
  if (t >= kCtMaxTypes) return 0;
  if (i < kCtStockSlots) return CtType(t) + kCtEntriesOff + i * kCtEntryStride;
  if (!g_ct_ext_entries) return 0;
  const uint32_t ext = std::min(i - kCtStockSlots, kCtExtEntrySlots - 1u);
  return g_ct_ext_entries + (t * kCtExtEntrySlots + ext) * kCtEntryStride;
}

uint32_t CtFacPtrSlot(uint32_t t, uint32_t f) {
  if (t >= kCtMaxTypes) return 0;
  if (f < kCtStockSlots) return CtType(t) + kCtFacPtrOff + f * 4u;
  if (!g_ct_ext_facptr || f >= kCtMaxSlots) return 0;
  return g_ct_ext_facptr + (t * kCtExtFacSlots + (f - kCtStockSlots)) * 4u;
}

uint32_t CtFacPtr(uint32_t t, uint32_t f) {
  const uint32_t slot = CtFacPtrSlot(t, f);
  return slot ? SafeRd32(slot) : 0u;
}

bool EnsureCuExt(::recomp::Ctx& c) {
  if (g_cu_ext) return true;
  const uint32_t n = kCuMaxSlots - kCuStockSlots;
  const uint32_t slots =
      static_cast<uint32_t>(recomp::HeapAllocProcess(uint64_t(n) * kCuStride, true));
  if (!slots) {
    mfmtw::qol::DiagLog("extender", "culture character slots: allocation failed");
    return false;
  }
  const auto saved = c;
  for (uint32_t i = 0; i < n; ++i) {
    c.ecx = slots + i * kCuStride;
    recomp::CallGuest(c, kFnCuSlotCtor, {});
  }
  c = saved;
  g_cu_ext = slots;
  mfmtw::qol::DiagLog("extender", "culture character slots: storage for cultures %u..%u",
                      kCuStockSlots, kCuMaxSlots - 1u);
  return true;
}

uint32_t CuSlot(uint32_t i) {
  if (i < kCuStockSlots) return kCuBaseVa + i * kCuStride;
  if (!g_cu_ext || i >= kCuMaxSlots) return 0;
  return g_cu_ext + (i - kCuStockSlots) * kCuStride;
}

// Stock code walks entries [0, count) of every type in the static table.
// While it runs, counts above 31 are clamped; the caller then walks the
// extra entries itself.
struct CtEntryCountClamp {
  uint32_t counts[kCtMaxTypes] = {};
  uint32_t types = 0;
  CtEntryCountClamp() {
    types = std::min(SafeRd32(kCtCountVa), kCtMaxTypes);
    for (uint32_t t = 0; t < types; ++t) {
      counts[t] = SafeRd32(CtType(t) + kCtEntryCountOff);
      if (counts[t] > kCtStockSlots) SafeWr32(CtType(t) + kCtEntryCountOff, kCtStockSlots);
    }
  }
  ~CtEntryCountClamp() {
    for (uint32_t t = 0; t < types; ++t) {
      if (counts[t] > kCtStockSlots) SafeWr32(CtType(t) + kCtEntryCountOff, counts[t]);
    }
  }
  template <typename F>
  void ForEachExtraEntry(F&& f) const {
    for (uint32_t t = 0; t < types; ++t) {
      for (uint32_t i = kCtStockSlots; i < counts[t]; ++i) {
        if (const uint32_t e = CtEntry(t, i)) f(t, i, e);
      }
    }
  }
};

// The descr_character loader (008B5450) writes each new entry through
// esi = type + 0x88 + count * 0x38 and each faction's entry pointer through
// [type + 0x0C + 4 * faction]. Both are redirected at the lexer calls that
// follow them (see the 00D491B0, 00D60B80 and 00D49080 hooks).
struct CtLoaderPending {
  bool entry = false;
  uint32_t entry_addr = 0;
  uint32_t entry_old = 0;
  bool slot = false;
  uint32_t slot_addr = 0;
  uint32_t slot_old = 0;
};
thread_local CtLoaderPending g_ct_pending;

// 008B4E90 copies captain card and portrait strings from the entry of the
// character's faction; the type it was called for, while it runs.
thread_local int32_t g_ct_string_type = -1;
uint32_t g_ct_empty_string = 0;

// After the "faction" keyword matched, ebx is the type and the loader is
// about to write [esi + 0x34] of entry `count`.
void CtPrepareEntryRedirect(uint32_t type_va) {
  uint32_t t = 0;
  if (!CtTypeIndex(type_va, &t)) return;
  const uint32_t count = SafeRd32(type_va + kCtEntryCountOff);
  if (count < kCtStockSlots) return;
  g_ct_pending.entry = true;
  g_ct_pending.entry_addr = type_va + kCtEntriesOff + count * kCtEntryStride + 0x34u;
  g_ct_pending.entry_old = SafeRd32(g_ct_pending.entry_addr);
}

// At the lexer call after `esi` was set: undo the stock write past the
// static entries and point esi at the side entry instead.
void CtFinishEntryRedirect(::recomp::Ctx& c) {
  if (!g_ct_pending.entry) return;
  g_ct_pending.entry = false;
  SafeWr32(g_ct_pending.entry_addr, g_ct_pending.entry_old);
  uint32_t t = 0;
  if (!CtTypeIndex(c.ebx, &t) || !EnsureCtExt(c)) return;
  const uint32_t count = SafeRd32(c.ebx + kCtEntryCountOff);
  if (count >= kCtMaxSlots) {
    mfmtw::qol::DiagLog("extender", "character type %u: entry %u past %u ignored", t, count,
                        kCtMaxSlots);
  }
  const uint32_t e = CtEntry(t, count);
  c.esi = e;
  SafeWr32(e + 0x34u, c.ebx + kCtActionsOff);
}

// Faction ids 31..63 found by the loader: store the entry pointer in the
// side table and let the stock write go to slot 30, restored afterwards.
void CtRedirectFactionSlot(::recomp::Ctx& c, uint32_t faction) {
  uint32_t t = 0;
  if (!CtTypeIndex(c.ebx, &t) || !EnsureCtExt(c)) return;
  if (const uint32_t slot = CtFacPtrSlot(t, faction)) SafeWr32(slot, c.esi);
  g_ct_pending.slot = true;
  g_ct_pending.slot_addr = c.ebx + kCtFacPtrOff + 30u * 4u;
  g_ct_pending.slot_old = SafeRd32(g_ct_pending.slot_addr);
  c.eax = 30u;
}

void CtRestoreFactionSlot() {
  if (!g_ct_pending.slot) return;
  g_ct_pending.slot = false;
  SafeWr32(g_ct_pending.slot_addr, g_ct_pending.slot_old);
}

// 00D60B80 returns 0x1F both for "not found" and for faction 31.
bool IsFaction31Name(uint32_t name_ptr) {
  if (!name_ptr || SafeRd32(kFactionCountVa) <= 31u) return false;
  const uint32_t f_base = SafeRd32(kFactionVecVa);
  const std::string q = ReadGuestCString(name_ptr);
  const std::string f31 = ReadGuestCString(SafeRd32(f_base + 31u * kFactionStride + 4u));
  return !q.empty() && EqIgnoreCase(q, f31);
}

}  // namespace

// The campaign loaders check "timescale" and then parse a floating-point
// value. Recognize the alternate keyword at those same call sites, keeping
// the original lexer in charge of token boundaries and cursor movement.
void f_00D491B0(::recomp::Ctx& c) {
  const uint32_t return_address = recomp::Rd32(c.esp);

  // descr_character loader: "faction" starts a new entry (see CtLoaderPending).
  if (return_address == 0x008B574Du || return_address == 0x008B5AEEu) {
    f_00D491B0_lifted(c);
    if ((c.eax & 0xFFu) != 0u) CtPrepareEntryRedirect(c.ebx);
    return;
  }

  // Consume optional `no_destroy` directive before `levels` in export_descr_buildings.txt.
  if (return_address == 0x008AC14Au && IsLexerAtKeyword(c.ecx, "no_destroy")) {
    const auto saved = c;
    c.ecx = saved.ecx;
    recomp::CallGuest(c, 0x00D48FA0u, {});
    c = saved;
  }

  // Parse extra resources (IDs 29..31, e.g. `livestock`) in descr_sm_resources.txt (f_008E3CE0).
  if (return_address == 0x008E3E7Eu) {
    const uint32_t lexer = c.ecx;
    while (IsLexerAtKeyword(lexer, "type")) {
      const auto saved = c;
      const uint32_t saved_cursor = SafeRd32(lexer + 0x10u);
      SafeWr32(lexer + 0x10u, saved_cursor + 4u);
      c.ecx = lexer;
      recomp::CallGuest(c, 0x00D48F40u, {});
      c.ecx = lexer;
      const uint32_t tok = recomp::CallGuest(c, 0x00D493C0u, {});
      std::string res_name;
      if (tok) {
        for (uint32_t i = 0; i < 128u; ++i) {
          const uint8_t ch = SafeRd8(tok + i);
          if (!ch) break;
          res_name.push_back(static_cast<char>(ch));
        }
      }
      uint32_t res_id = 0x1Cu;
      if (!res_name.empty()) {
        GuestStr g_res(res_name);
        res_id = recomp::CallGuest(c, 0x00D562F0u, {g_res.addr()});
      }
      if (res_id < 29u || res_id >= 32u) {
        SafeWr32(lexer + 0x10u, saved_cursor);
        c = saved;
        break;
      }

      const uint32_t entry = ExtraResEntry(res_id);
      if (!entry) {
        SafeWr32(lexer + 0x10u, saved_cursor);
        c = saved;
        break;
      }

      GuestStr g_name(res_name);
      c.ecx = entry;
      recomp::CallGuest(c, 0x00D47330u, {g_name.addr()});
      c.ecx = lexer;
      recomp::CallGuest(c, 0x00D48FA0u, {});

      uint16_t trade_value = 0;
      for (int iter = 0; iter < 16; ++iter) {
        if (IsLexerAtKeyword(lexer, "trade_value")) {
          SafeWr32(lexer + 0x10u, SafeRd32(lexer + 0x10u) + 11u);
          c.ecx = lexer;
          recomp::CallGuest(c, 0x00D48F40u, {});
          c.ecx = lexer;
          const uint32_t tv = recomp::CallGuest(c, 0x00D4A6B0u, {});
          trade_value = static_cast<uint16_t>(tv & 0xFFFFu);
          SafeWr16(entry + 0x1Cu, trade_value);
          c.ecx = lexer;
          recomp::CallGuest(c, 0x00D48FA0u, {});
        } else if (IsLexerAtKeyword(lexer, "item")) {
          SafeWr32(lexer + 0x10u, SafeRd32(lexer + 0x10u) + 4u);
          c.ecx = lexer;
          recomp::CallGuest(c, 0x00D48F40u, {});
          c.ecx = lexer;
          const uint32_t p = recomp::CallGuest(c, 0x00D493C0u, {});
          if (p) {
            c.ecx = entry + 0x10u;
            recomp::CallGuest(c, 0x00D47330u, {p});
          }
          c.ecx = lexer;
          recomp::CallGuest(c, 0x00D48FA0u, {});
        } else if (IsLexerAtKeyword(lexer, "icon")) {
          SafeWr32(lexer + 0x10u, SafeRd32(lexer + 0x10u) + 4u);
          c.ecx = lexer;
          recomp::CallGuest(c, 0x00D48F40u, {});
          c.ecx = lexer;
          const uint32_t p = recomp::CallGuest(c, 0x00D493C0u, {});
          if (p) {
            c.ecx = entry + 0x20u;
            recomp::CallGuest(c, 0x00D47330u, {p});
          }
          c.ecx = lexer;
          recomp::CallGuest(c, 0x00D48FA0u, {});
        } else if (IsLexerAtKeyword(lexer, "has_mine")) {
          SafeWr8(entry + 0x28u, 1u);
          c.ecx = lexer;
          recomp::CallGuest(c, 0x00D48FA0u, {});
        } else {
          break;
        }
      }
      mfmtw::qol::DiagLog("extender", "registered extra resource id=%u name=%s trade_value=%u",
                          res_id, res_name.c_str(), trade_value);
      c = saved;
    }
  }

  // Consume `can_homeless yes/no` in descr_sm_factions.txt (f_008D3C80).
  if (return_address >= 0x008D3C80u && return_address <= 0x008D4B00u) {
    const uint32_t parser = c.ecx;
    while (IsLexerAtKeyword(parser, "can_homeless")) {
      const auto saved = c;
      const uint32_t cursor = SafeRd32(parser + 0x10u);
      SafeWr32(parser + 0x10u, cursor + 12u);  // advance past "can_homeless"
      c.ecx = parser;
      recomp::CallGuest(c, 0x00D48F40u, {});   // skip whitespace
      const bool is_yes = IsLexerAtKeyword(parser, "yes");
      if (is_yes) {
        const uint32_t faction_idx = SafeRd32(kFactionCountVa);
        std::lock_guard<std::mutex> lock(g_extender_mutex);
        g_homeless_factions.insert(faction_idx);
      }
      c.ecx = parser;
      recomp::CallGuest(c, 0x00D48FA0u, {});   // advance to next line
      mfmtw::qol::DiagLog("extender", "faction[%u] can_homeless=%s",
                          SafeRd32(kFactionCountVa), is_yes ? "yes" : "no");
      c = saved;
    }
  }

  // Parse `hidden_resources` in export_descr_buildings.txt (f_008AC7F0) beyond stock 64 cap.
  if (return_address >= 0x008AC7F0u && return_address <= 0x008AD500u) {
    const uint32_t parser = c.ecx;
    if (IsLexerAtKeyword(parser, "hidden_resources")) {
      const auto saved = c;
      const uint32_t cursor = SafeRd32(parser + 0x10u);
      SafeWr32(parser + 0x10u, cursor + 16u);  // advance past "hidden_resources"
      c.ecx = parser;
      recomp::CallGuest(c, 0x00D48F40u, {});   // skip whitespace
      while (true) {
        c.ecx = parser;
        recomp::CallGuest(c, 0x00D49160u, {});
        if (static_cast<int32_t>(c.eax) <= 0) break;
        c.ecx = parser;
        const uint32_t tok = recomp::CallGuest(c, 0x00D493C0u, {});
        const std::string name = ReadGuestCString(tok);
        const uint32_t count = SafeRd32(kHiddenResDbVa + 0x200u);
        bool dup = false;
        for (uint32_t i = 0; i < count; ++i) {
          const uint32_t slot = (i < kStockHiddenResCap)
                                    ? (kHiddenResDbVa + i * 8u)
                                    : (g_extra_hidden_res_base + (i - kStockHiddenResCap) * 8u);
          if (ReadGuestCString(SafeRd32(slot)) == name) {
            dup = true;
            break;
          }
        }
        if (!dup && count >= kMaxHiddenRes) {
          mfmtw::qol::DiagLog("extender",
                              "hidden resource '%s' ignored: past the %u the region data holds",
                              name.c_str(), kMaxHiddenRes);
        } else if (!dup && count < kMaxHiddenRes) {
          uint32_t dst = 0;
          if (count < kStockHiddenResCap) {
            dst = kHiddenResDbVa + count * 8u;
          } else {
            if (!g_extra_hidden_res_base) {
              g_extra_hidden_res_base = static_cast<uint32_t>(
                  recomp::HeapAllocProcess((kMaxHiddenRes - kStockHiddenResCap) * 8u, true));
            }
            if (g_extra_hidden_res_base) {
              dst = g_extra_hidden_res_base + (count - kStockHiddenResCap) * 8u;
            }
          }
          if (dst) {
            c.ecx = dst;
            recomp::CallGuest(c, 0x00D47330u, {tok});
            SafeWr32(kHiddenResDbVa + 0x200u, count + 1u);
          }
        }
        c.ecx = parser;
        recomp::CallGuest(c, 0x00D48F40u, {});
      }
      c.ecx = parser;
      recomp::CallGuest(c, 0x00D48FA0u, {});
      mfmtw::qol::DiagLog("extender", "hidden_resources loaded %u unique entries",
                          SafeRd32(kHiddenResDbVa + 0x200u));
      c = saved;
    }
  }

  // Consume optional `seasons ...` line after `timescale`/`turns_per_year` in descr_strat.txt.
  if (return_address == 0x0047EF9Du || return_address == 0x00D054A9u ||
      return_address == 0x00CE3CA0u) {
    while (IsLexerAtKeyword(c.ecx, "seasons")) {
      const auto saved = c;
      recomp::CallGuest(c, 0x00D48FA0u, {});
      c = saved;
      mfmtw::qol::DiagLog("campaign", "consumed descr_strat seasons directive (ret=0x%08X)",
                          return_address);
    }
  }

  if ((return_address != kMatchCampaignTimescale &&
       return_address != kMatchCampaignSetupTimescale &&
       return_address != kSkipCampaignTimescale) ||
      recomp::Rd32(c.esp + 4) != kTimescaleKeyword) {
    f_00D491B0_lifted(c);
    return;
  }

  const uint32_t parser = c.ecx;
  if (return_address != kSkipCampaignTimescale) pending_turns_per_year = {};
  const uint32_t cursor = SafeRd32(parser + 0x10);
  const uint32_t end = SafeRd32(parser + 0x08);
  if (cursor > end || end - cursor < kTurnsPerYear.size()) {
    f_00D491B0_lifted(c);
    return;
  }
  for (size_t i = 0; i < kTurnsPerYear.size(); ++i) {
    if (SafeRd8(cursor + uint32_t(i)) != kTurnsPerYear[i]) {
      f_00D491B0_lifted(c);
      return;
    }
  }

  GuestStr keyword(std::string{kTurnsPerYear});
  if (!keyword.addr()) {
    f_00D491B0_lifted(c);
    return;
  }
  recomp::Wr32(c.esp + 4, keyword.addr());
  f_00D491B0_lifted(c);
  if (!(c.eax & 0xffu) || return_address == kSkipCampaignTimescale) return;
  const uint32_t number_return = return_address == kMatchCampaignTimescale
                                     ? kReadCampaignTimescale : kReadCampaignSetupTimescale;
  pending_turns_per_year = {&c, parser, number_return};
}

// The existing calendar stores years per turn. Convert the alternate
// directive after the stock number reader has consumed it, before either
// campaign loader stores the result. Legacy timescale uses the original path.
void f_00D4A700(::recomp::Ctx& c) {
  const auto& pending = pending_turns_per_year;
  if (pending.ctx != &c || pending.parser != c.ecx ||
      pending.return_address != recomp::Rd32(c.esp)) {
    f_00D4A700_lifted(c);
    return;
  }
  pending_turns_per_year = {};
  f_00D4A700_lifted(c);

  const double turns = std::bit_cast<double>(recomp::x87::StoreF64(c.fpu));
  recomp::x87::Pop(c.fpu);
  const bool valid = turns >= 1.0 && turns <= UINT32_MAX && turns == std::floor(turns);
  const double timescale = valid ? 1.0 / turns : 0.5;
  if (!valid) {
    std::fprintf(stderr, "campaign: invalid turns_per_year (%g), using the default timescale\n", turns);
  } else {
    mfmtw::qol::DiagLog("campaign", "turns_per_year=%.0f (timescale %.9g)", turns, timescale);
  }
  recomp::x87::LoadF64(c.fpu, std::bit_cast<uint64_t>(timescale));
}

// Startup can reject the data files before it creates the object cleared here.
// The same object is optional in the rest of the shutdown routine.
void f_005664A0(::recomp::Ctx& c) {
  if (c.ecx != 0) {
    f_005664A0_lifted(c);
    return;
  }
  c.esp += 4;  // thiscall ret with no arguments on the stack
}

// Medieval II's campaign mesh loader welds vertices using three strict
// coordinate comparisons. The original also shifts the remaining vertices
// and rewrites every triangle each time it removes a vertex.
void f_00D42360(::recomp::Ctx& c) {
  constexpr uint32_t vertex_size = 36;
  constexpr uint32_t triangle_size = 6;
  const uint32_t mesh = c.ecx;
  const uint32_t count = SafeRd32(mesh + 8);
  const uint32_t triangles = SafeRd32(mesh + 12);
  const uint32_t vertices_va = SafeRd32(mesh);
  const uint32_t triangles_va = SafeRd32(mesh + 4);
  auto mapped_range = [](uint32_t start, uint64_t size) {
    if (!size) return true;
    if (uint64_t(start) + size > (1ull << 32) || !Mapped(start, uint32_t(size))) return false;
    const uint64_t page_size = recomp::GuestMemory::kPageSize;
    for (uint64_t p = (uint64_t(start) & ~(page_size - 1)) + page_size;
         p < uint64_t(start) + size; p += page_size)
      if (!recomp::g_proc->mem.IsCommitted(p)) return false;
    return true;
  };
  if (count < 64 || count > 65536 || !Mapped(mesh, 17) ||
      !mapped_range(vertices_va, uint64_t(count) * vertex_size) ||
      !mapped_range(triangles_va, uint64_t(triangles) * triangle_size)) {
    f_00D42360_lifted(c);
    return;
  }

  auto* vertices = recomp::GPtr(vertices_va);
  std::vector<mfmtw::MeshPosition> positions(count);
  for (uint32_t i = 0; i < count; ++i)
    std::memcpy(positions[i].data(), vertices + i * vertex_size, 3 * sizeof(float));

  std::vector<uint32_t> remap, kept;
  if (!mfmtw::BuildMeshWeldRemap(positions, RdF32(c.esp + 4), remap, kept)) {
    f_00D42360_lifted(c);
    return;
  }

  const uint32_t removed = count - uint32_t(kept.size());
  if (removed) {
    for (uint32_t i = 0; i < kept.size(); ++i)
      if (kept[i] != i)
        std::memcpy(vertices + i * vertex_size, vertices + kept[i] * vertex_size, vertex_size);
    for (uint64_t offset = 0; offset < uint64_t(triangles) * triangle_size; offset += 2) {
      const uint32_t index = recomp::Rd16(triangles_va + offset);
      recomp::Wr16(triangles_va + offset, index < count ? remap[index] : index - removed);
    }
    recomp::Wr32(mesh + 8, uint32_t(kept.size()));
  }
  recomp::Wr8(mesh + 16, 1);
  c.esp += 8;  // thiscall ret 4
}

// ---- Campaign UI: unit card health bars, settlement Garrison tab -------------
// Found in medieval2.exe (SHA ac75b431...):
// - Campaign unit card (vtable 01369D74) draws itself in 00B56E70; its unit
//   is [card+0x384], position [card+0x40/+0x44], size [card+0x10/+0x14].
// - A plain coloured quad: the sprite struct the battle "aisa" cards use for
//   their men bar (00B55BE0): +0x10 w, +0x14 h, +0x18 D3DCOLOR, +0x24..26
//   flags = 1; 00B64E60(ui 02C6C780)(sprite, -1) gives it the plain texture,
//   0095C600(sprite)(x, y) draws it.
// - Campaign HUD (vtable 013A096C): four tab buttons at +0x1BC..+0x1C8
//   (units, buildings, agents, passengers), current tab +0x1CC, card list
//   +0x1D8 (children [+0x4C], count [+0x54]; unit cards have [card+4] 0x16).
//   00C35210 sets the tab captions and enabled state. 00C3CE50 creates the
//   cards for a selected settlement (ref[4], tab). Tab 3 is unused there.
namespace {

constexpr uint32_t kUiSpriteMgr = 0x02C6C780u;
constexpr uint32_t kFnSpriteSetTexture = 0x00B64E60u;
constexpr uint32_t kFnPrepareSprite = 0x0095C5A0u;
constexpr uint32_t kFnDrawUiQuad = 0x00F1E0F0u;
constexpr uint32_t kFnFlushUiQuads = 0x00F1CB80u;
constexpr uint32_t kD3dDeviceVa = 0x02C9E080u;
constexpr uint32_t kFnUnitRefValid = 0x00ABE130u;
constexpr uint32_t kCardUnitRef = 0x384u;
constexpr uint32_t kHudCurrentTab = 0x1CCu, kHudCardList = 0x1D8u, kHudTab3 = 0x1C8u;
constexpr uint32_t kHudSettlementRef = 0x20Cu;
constexpr uint32_t kFnHudLayout = 0x00C35B50u;
constexpr uint32_t kFnSettlementRefValid = 0x00AB29F0u;  // thiscall(ref) -> al
constexpr uint32_t kFnSettlementRefGet = 0x00AB2030u;    // thiscall(ref) -> settlement
constexpr uint32_t kUiWidgetMgrVa = 0x02C2BFD4u;
constexpr uint32_t kFnUiReleaseWidget = 0x00B29EE0u;
constexpr uint32_t kFnUiText = 0x00CD5BE0u;
constexpr uint32_t kTextGarrison = 0x13u, kTextShowGarrison = 0x8Fu;

void EnableWidget(::recomp::Ctx& c, uint32_t widget, bool enable) {
  c.ecx = widget;
  recomp::CallGuest(c, SafeRd32(SafeRd32(widget) + 0x78u), {enable});
}

uint32_t g_bar_sprite = 0;
bool PrepareFlatSprite(::recomp::Ctx& c) {
  if (!g_bar_sprite) {
    const uint32_t s = static_cast<uint32_t>(recomp::HeapAllocProcess(0x60, true));
    if (!s) return false;
    for (uint32_t o = 0; o < 0x60; o += 4) recomp::Wr32(s + o, 0);
    recomp::Wr8(s + 0x24, 1); recomp::Wr8(s + 0x25, 1); recomp::Wr8(s + 0x26, 1);
    recomp::Wr8(s + 0x28, 0xFF);
    recomp::Wr32(s + 0x2C, 0xFFFFFFFFu);
    recomp::Wr32(s + 0x40, 0xFFFFFFFFu);
    c.ecx = kUiSpriteMgr;
    recomp::CallGuest(c, kFnSpriteSetTexture, {s, 0xFFFFFFFFu});
    g_bar_sprite = s;
  }
  c.ecx = g_bar_sprite;
  return (recomp::CallGuest(c, kFnPrepareSprite, {}) & 0xFFu) != 0;
}

void DrawQuad(::recomp::Ctx& c, int x, int y, int w, int h, uint32_t argb) {
  constexpr uint32_t kUiDiffuseColor = 0x02C9F360u;
  const uint32_t previous = recomp::Rd32(kUiDiffuseColor);
  recomp::Wr32(kUiDiffuseColor, argb);
  recomp::CallGuest(c, kFnDrawUiQuad,
                    {uint32_t(x), uint32_t(y), uint32_t(x + w), uint32_t(y + h), 0, 0, 0, 0});
  recomp::Wr32(kUiDiffuseColor, previous);
}

// Men left as a bar along the bottom of the card: green, yellow under two
// thirds, red under one third.
void DrawHealthBar(::recomp::Ctx& c, uint32_t card) {
  if (!(SafeRd32(card + 0x28u) & 0x8u)) return;  // not visible
  // The pointer is the first word of a tracked reference. Match the native
  // draw routine's validity check before following it on pooled cards.
  c.ecx = card + kCardUnitRef;
  if (!(recomp::CallGuest(c, kFnUnitRefValid, {}) & 0xFFu)) return;
  const uint32_t unit = SafeRd32(card + kCardUnitRef);
  if (!Mapped(unit + kUnitSoldiers)) return;
  const uint32_t type = recomp::Rd32(unit + kUnitType);
  if (!Mapped(type)) return;
  c.ecx = type;
  const int full = static_cast<int>(recomp::CallGuest(c, kFnUnitFullSoldiers, {}));
  const int cur = static_cast<int>(recomp::Rd32(unit + kUnitSoldiers));
  if (full <= 0 || cur < 0) return;
  const int x = static_cast<int>(SafeRd32(card + 0x40u));
  const int y = static_cast<int>(SafeRd32(card + 0x44u));
  const int w = static_cast<int>(SafeRd32(card + 0x10u));
  const int h = static_cast<int>(SafeRd32(card + 0x14u));
  if (w < 16 || w > 256 || h < 16 || h > 320) return;
  const int bw = w - 6, bh = 4, bx = x + 3, by = y + h - bh - 3;
  const int strength = std::min(cur, full);
  uint32_t colour = 0xFFD8322Au;
  if (3LL * strength >= 2LL * full) colour = 0xFF2EC23Au;
  else if (3LL * strength >= full) colour = 0xFFE6C220u;
  recomp::CallGuest(c, kFnFlushUiQuads, {});
  if (!PrepareFlatSprite(c)) return;

  // An untextured UI batch must select vertex diffuse explicitly. The
  // texture modulation path can sample black with the port's null texture.
  const uint32_t device = SafeRd32(kD3dDeviceVa);
  const uint32_t vtable = SafeRd32(device);
  if (!vtable) return;
  const uint32_t get_stage_state = SafeRd32(vtable + 0x108u);
  const uint32_t set_stage_state = SafeRd32(vtable + 0x10Cu);
  constexpr std::array states{1u, 2u, 4u, 5u};  // COLOROP, COLORARG1, ALPHAOP, ALPHAARG1
  constexpr std::array diffuse{2u, 0u, 2u, 0u}; // SELECTARG1, DIFFUSE
  std::array<uint32_t, states.size()> previous{};
  c.esp -= 4;
  const uint32_t scratch = c.esp;
  for (size_t i = 0; i < states.size(); ++i) {
    if (recomp::CallGuest(c, get_stage_state, {device, 0, states[i], scratch}) != 0) {
      c.esp += 4;
      return;
    }
    previous[i] = recomp::Rd32(scratch);
  }
  for (size_t i = 0; i < states.size(); ++i)
    recomp::CallGuest(c, set_stage_state, {device, 0, states[i], diffuse[i]});
  DrawQuad(c, bx - 1, by - 1, bw + 2, bh + 2, 0xC0000000u);
  const int fill = static_cast<int>((int64_t(strength) * bw + full / 2) / full);
  if (fill > 0) DrawQuad(c, bx, by, fill, bh, colour);
  recomp::CallGuest(c, kFnFlushUiQuads, {});
  for (size_t i = 0; i < states.size(); ++i)
    recomp::CallGuest(c, set_stage_state, {device, 0, states[i], previous[i]});
  c.esp += 4;
}

uint32_t SettlementFromRef(::recomp::Ctx& c, uint32_t ref) {
  c.ecx = ref;
  if (!(recomp::CallGuest(c, kFnSettlementRefValid, {}) & 0xFFu)) return 0;
  c.ecx = ref;
  return static_cast<uint32_t>(recomp::CallGuest(c, kFnSettlementRefGet, {}));
}

bool UsesGarrison(::recomp::Ctx& c, uint32_t settlement) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!settlement || !cfg.garrisons || !mfmtw::garrison::Data().loaded) return false;
  const uint32_t owner = SafeRd32(settlement + 0x170u);
  return owner && (cfg.garrison_all || owner == PlayerFaction(c));
}

uint32_t SelectedHudSettlement(::recomp::Ctx& c, uint32_t hud) {
  // The click handler reads the current selection from the UI manager.
  // The HUD's own reference is a snapshot from its last selection update.
  const uint32_t ui = SafeRd32(0x02C2BFCCu);
  if (ui)
    if (const uint32_t live = SettlementFromRef(c, ui + 0x188u)) return live;
  return SettlementFromRef(c, hud + kHudSettlementRef);
}

// Pooled campaign unit cards (00B518B0) retain their +0xC9 interactive flag
// across reuse. Track every card we lock on the Garrison tab so its +0x28
// bit 0 and +0xC9 byte are restored before the card is recycled for a
// regular Army or field-army unit.
struct SavedCardFlags {
  uint8_t bit0_28 = 1;
  uint8_t byte_c9 = 1;
};
std::map<uint32_t, SavedCardFlags> g_locked_garrison_cards;

void LockGarrisonCard(uint32_t card) {
  if (!Mapped(card, 0xCAu) || SafeRd32(card + 4u) != 0x16u) return;
  if (!g_locked_garrison_cards.contains(card)) {
    const uint8_t curC9 = recomp::Rd8(card + 0xC9u);
    g_locked_garrison_cards[card] = {1u, curC9 ? curC9 : uint8_t{1}};
  }
  recomp::Wr8(card + 0x28u, recomp::Rd8(card + 0x28u) & ~0x1u);
  recomp::Wr8(card + 0xC8u, 0);
  recomp::Wr8(card + 0xC9u, 0);
}

void UnlockGarrisonCard(uint32_t card) {
  const auto it = g_locked_garrison_cards.find(card);
  if (it == g_locked_garrison_cards.end()) return;
  if (Mapped(card, 0xCAu) && SafeRd32(card + 4u) == 0x16u) {
    if (it->second.bit0_28)
      recomp::Wr8(card + 0x28u, recomp::Rd8(card + 0x28u) | 0x1u);
    recomp::Wr8(card + 0xC9u, it->second.byte_c9);
  }
  g_locked_garrison_cards.erase(it);
}

void UnlockAllGarrisonCards() {
  for (const auto& [card, saved] : g_locked_garrison_cards) {
    if (Mapped(card, 0xCAu) && SafeRd32(card + 4u) == 0x16u) {
      if (saved.bit0_28)
        recomp::Wr8(card + 0x28u, recomp::Rd8(card + 0x28u) | 0x1u);
      recomp::Wr8(card + 0xC9u, saved.byte_c9);
    }
  }
  g_locked_garrison_cards.clear();
}

void LockCardsInList(uint32_t list) {
  if (!list) return;
  const uint32_t children = SafeRd32(list + 0x4Cu);
  const uint32_t count = std::min(SafeRd32(list + 0x54u), 256u);
  for (uint32_t i = 0; children && i < count; ++i) {
    const uint32_t card = SafeRd32(children + i * 4u);
    if (card) LockGarrisonCard(card);
  }
}

void SyncGarrisonCardLock(::recomp::Ctx& c, uint32_t card) {
  const bool tracked = g_locked_garrison_cards.contains(card);
  const bool garrisons_on = mfmtw::qol::GetConfig().garrisons;
  if (!tracked && !garrisons_on) return;
  if (!Mapped(card, 0x390u) || SafeRd32(card + 4u) != 0x16u) return;
  const auto saved = c;
  c.ecx = card + kCardUnitRef;
  const bool valid = (recomp::CallGuest(c, kFnUnitRefValid, {}) & 0xFFu) != 0;
  c = saved;
  const uint32_t unit = valid ? SafeRd32(card + kCardUnitRef) : 0;
  if (garrisons_on && unit && IsGarrisonUnit(unit)) {
    LockGarrisonCard(card);
  } else if (tracked) {
    UnlockGarrisonCard(card);
  }
}

void ShowGarrisonRoster(::recomp::Ctx& c, uint32_t hud, uint32_t settlement) {
  const uint32_t owner = SafeRd32(settlement + kSettlementOwner);
  if (owner) SeparateExistingDefenders(c, settlement, owner);
  if (owner == PlayerFaction(c)) MusterGarrison(c, settlement, owner, true);
  const auto defenders = GarrisonUnits(settlement);
  UnlockAllGarrisonCards();
  c.ecx = hud;
  recomp::CallGuest(c, 0x00C35CB0u, {});
  const uint32_t ui = SafeRd32(0x02C2BFCCu);
  const uint32_t list = SafeRd32(hud + kHudCardList);
  if (!ui || !list) return;

  // Build the same native cards as the Army tab, using tracked unit refs
  // from the reserve itself. The selected/primary army is never swapped.
  const uint32_t saved_stack = c.esp;
  const uint32_t ref = saved_stack - 0x10u;
  c.esp = ref;
  uint32_t index = 0;
  for (const auto unit : defenders) {
    c.ecx = ref;
    recomp::CallGuest(c, 0x00ABDA40u, {unit});
    c.ecx = ui;
    const uint32_t card = static_cast<uint32_t>(recomp::CallGuest(c, 0x00B518B0u, {0}));
    if (!card) break;
    const uint32_t vtable = SafeRd32(card);
    c.ecx = card;
    recomp::CallGuest(c, SafeRd32(vtable + 0x1A0u), {ref, index++, 1, 1, 0});
    c.ecx = card;
    recomp::CallGuest(c, SafeRd32(vtable + 0x134u), {1});
    c.ecx = card;
    recomp::CallGuest(c, SafeRd32(vtable + 0x68u), {1});
    EnableWidget(c, card, true);
    // Keep garrison cards strictly read-only: cannot be marked, dragged,
    // disbanded, or moved out of the settlement (matching foreign unit cards).
    // Tracked cards are restored before reuse so regular pooled cards keep
    // hover tooltips and selection highlights.
    LockGarrisonCard(card);
    c.ecx = list;
    recomp::CallGuest(c, SafeRd32(SafeRd32(list) + 0x50u), {card});
  }
  c.esp = saved_stack;
  recomp::Wr32(hud + kHudCurrentTab, 3);
  c.ecx = hud;
  recomp::CallGuest(c, kFnHudLayout, {});
  LockCardsInList(list);
  std::fprintf(stderr, "garrison: settlement roster %zu defenders, %u cards\n",
               defenders.size(), SafeRd32(list + 0x54u));
  mfmtw::qol::DiagLog("garrison",
                      "show_roster sett=0x%08X owner=0x%08X defenders=%zu cards=%u locked=%zu",
                      settlement, owner, defenders.size(), SafeRd32(list + 0x54u),
                      g_locked_garrison_cards.size());
}

bool BuildSelectedGarrison(::recomp::Ctx& c, uint32_t tab_offset, uint32_t arg_bytes) {
  if (!mfmtw::qol::GetConfig().garrisons || SafeRd32(c.esp + tab_offset) != 3u)
    return false;
  const auto entry = c;
  const uint32_t settlement = SelectedHudSettlement(c, entry.ecx);
  const bool enabled = UsesGarrison(c, settlement);
  if (enabled) ShowGarrisonRoster(c, entry.ecx, settlement);
  c = entry;
  if (enabled) c.esp += 4u + arg_bytes;
  return enabled;
}

// Takes one card out of the HUD card list, as the game's own clear does
// (00C35CB0).
void RemoveCard(::recomp::Ctx& c, uint32_t list, uint32_t card) {
  bool pooled = false;
  if (SafeRd32(card + 4u) == 0x16u) {
    c.ecx = card;
    pooled = recomp::CallGuest(c, SafeRd32(SafeRd32(card) + 0xC0u), {}) & 0xFFu;
  }
  if (pooled) {
    c.ecx = list;
    recomp::CallGuest(c, SafeRd32(SafeRd32(list) + 0x8Cu), {card});
  } else {
    c.ecx = SafeRd32(kUiWidgetMgrVa);
    recomp::CallGuest(c, kFnUiReleaseWidget, {card});
  }
}

void StripGarrisonCardsFromHud(::recomp::Ctx& c, uint32_t hud) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.garrisons) return;
  const uint32_t list = SafeRd32(hud + kHudCardList);
  if (!list) return;
  const uint32_t player = cfg.garrison_all ? 0u : PlayerFaction(c);
  bool removed = false;
  for (uint32_t i = std::min(SafeRd32(list + 0x54u), 256u); i > 0; --i) {
    const uint32_t card = SafeRd32(SafeRd32(list + 0x4Cu) + (i - 1u) * 4u);
    if (!card || SafeRd32(card + 4u) != 0x16u) continue;
    c.ecx = card + kCardUnitRef;
    if (!(recomp::CallGuest(c, kFnUnitRefValid, {}) & 0xFFu)) continue;
    const uint32_t unit = SafeRd32(card + kCardUnitRef);
    if (!unit || !IsGarrisonUnit(unit)) continue;
    if (!cfg.garrison_all) {
      const uint32_t army = SafeRd32(unit + kUnitArmy);
      if (!army || SafeRd32(army + kArmyFaction) != player) continue;
    }
    RemoveCard(c, list, card);
    removed = true;
  }
  if (removed) {
    c.ecx = hud;
    recomp::CallGuest(c, kFnHudLayout, {});
    mfmtw::qol::DiagLog("garrison", "stripped garrison cards from Army tab hud=0x%08X", hud);
  }
}

}  // namespace

void f_00B56E70(::recomp::Ctx& c) {
  const uint32_t card = c.ecx;
  {
    const auto saved = c;
    SyncGarrisonCardLock(c, card);
    c = saved;
  }
  f_00B56E70_lifted(c);
  if (!mfmtw::qol::GetConfig().health_bars) return;
  const auto saved = c;
  DrawHealthBar(c, card);
  c = saved;
}

// Per-frame HUD card-list sync (thiscall, ret 0x28 -> esp += 44).
// Vanilla tab 3 expects a fleet with a boarded army and clears the card
// list (00C35CB0) on the next frame for settlements.
void f_00C3A850(::recomp::Ctx& c) {
  const uint32_t hud = c.ecx;
  if (mfmtw::qol::GetConfig().garrisons && SafeRd32(hud + kHudCurrentTab) == 3u) {
    const auto entry = c;
    const uint32_t settlement = SelectedHudSettlement(c, hud);
    if (UsesGarrison(c, settlement)) {
      const uint32_t list = SafeRd32(hud + kHudCardList);
      const uint32_t shown = list ? SafeRd32(list + 0x54u) : 0u;
      const bool force = Mapped(entry.esp + 0x28u, 1) && recomp::Rd8(entry.esp + 0x28u) != 0;
      const auto defenders = GarrisonUnits(settlement);
      if (force || defenders.size() != shown) {
        ShowGarrisonRoster(c, hud, settlement);
      } else {
        LockCardsInList(list);
      }
      c = entry;
      c.esp += 44u;
      return;
    }
    c = entry;
  }
  UnlockAllGarrisonCards();
  f_00C3A850_lifted(c);
}

// The native click can dispatch via a character, settlement, or army
// depending on which selection takes precedence.
void f_00C3AC70(::recomp::Ctx& c) {
  if (BuildSelectedGarrison(c, 0x14u, 0x14u)) return;
  const uint32_t hud = c.ecx;
  const uint32_t tab = SafeRd32(c.esp + 0x14u);
  UnlockAllGarrisonCards();
  f_00C3AC70_lifted(c);
  if (mfmtw::qol::GetConfig().garrisons && tab == 0u) {
    const auto saved = c;
    StripGarrisonCardsFromHud(c, hud);
    c = saved;
  }
}

void f_00C3D290(::recomp::Ctx& c) {
  if (BuildSelectedGarrison(c, 0x8u, 0x8u)) return;
  const uint32_t hud = c.ecx;
  const uint32_t tab = SafeRd32(c.esp + 0x8u);
  UnlockAllGarrisonCards();
  f_00C3D290_lifted(c);
  if (mfmtw::qol::GetConfig().garrisons && tab == 0u) {
    const auto saved = c;
    StripGarrisonCardsFromHud(c, hud);
    c = saved;
  }
}

void f_00C3CE50(::recomp::Ctx& c) {
  if (BuildSelectedGarrison(c, 0x14u, 0x14u)) return;
  UnlockAllGarrisonCards();
  const uint32_t hud = c.ecx;
  const uint32_t tab = recomp::Rd32(c.esp + 0x14u);
  if (!mfmtw::qol::GetConfig().garrisons || tab != 0) {
    f_00C3CE50_lifted(c);
    return;
  }
  const auto entry = c;
  const uint32_t settlement = SettlementFromRef(c, c.esp + 4u);
  std::set<uint32_t> defenders;
  if (UsesGarrison(c, settlement)) {
    const uint32_t owner = SafeRd32(settlement + kSettlementOwner);
    if (owner) SeparateExistingDefenders(c, settlement, owner);
    defenders = GarrisonUnits(settlement);
  }
  c = entry;
  f_00C3CE50_lifted(c);
  if (defenders.empty()) return;
  const auto saved = c;
  const uint32_t list = SafeRd32(hud + kHudCardList);
  for (uint32_t i = std::min(SafeRd32(list + 0x54u), 256u); i > 0; --i) {
    const uint32_t card = SafeRd32(SafeRd32(list + 0x4Cu) + (i - 1u) * 4u);
    if (SafeRd32(card + 4u) == 0x16u && defenders.contains(SafeRd32(card + kCardUnitRef)))
      RemoveCard(c, list, card);
  }
  c.ecx = hud;
  recomp::CallGuest(c, kFnHudLayout, {});
  c = saved;
}

void f_00C35210(::recomp::Ctx& c) {
  const uint32_t hud = c.ecx;
  if (SafeRd32(hud + kHudCurrentTab) != 3u) UnlockAllGarrisonCards();
  f_00C35210_lifted(c);
  if (!mfmtw::qol::GetConfig().garrisons) return;
  const auto saved = c;
  const uint32_t settlement = SettlementFromRef(c, hud + kHudSettlementRef);
  const uint32_t tab3 = SafeRd32(hud + kHudTab3);
  if (UsesGarrison(c, settlement) && tab3) {
    EnableWidget(c, tab3, true);
    const uint32_t vtable = SafeRd32(tab3);
    const auto label = recomp::CallGuest(c, kFnUiText, {kTextGarrison});
    if (SafeRd32(vtable + 0x16Cu) == 0x00C33900u) {
      c.ecx = tab3;
      recomp::CallGuest(c, 0x00C33900u, {label});
    }
    const auto tooltip = recomp::CallGuest(c, kFnUiText, {kTextShowGarrison});
    c.ecx = tab3;
    recomp::CallGuest(c, SafeRd32(vtable + 0x154u), {tooltip, 0});
  }
  c = saved;
}

void f_00C1DD20(::recomp::Ctx& c) {
  f_00C1DD20_lifted(c);
}

// Settlement::retrain_unit(unit) returns false in AL on rejection.
void f_005E46C0(::recomp::Ctx& c) {
  if (mfmtw::qol::GetConfig().garrisons) {
    const uint32_t unit = SafeRd32(c.esp + 4u);
    const uint32_t army = SafeRd32(c.ecx + kSettlementArmy);
    if (army && SafeRd32(unit + kUnitArmy) == army && IsGarrisonUnit(unit)) {
      mfmtw::qol::DiagLog("garrison", "rejected retrain for garrison unit=0x%08X", unit);
      c.eax &= ~0xFFu;
      c.esp += 8u;  // thiscall ret 4
      return;
    }
  }
  f_005E46C0_lifted(c);
}

void f_00599530(::recomp::Ctx& c) {
  // Debit zero while preserving the game's normal propagation to the
  // character's unit, passengers and attached army.
  const uint32_t character_faction = SafeRd32(SafeRd32(c.ecx + 0x84u));
  const uint32_t cost = c.esp + 4u;
  if (g_unlimited_movement_faction && character_faction == g_unlimited_movement_faction &&
      RdF32(cost) > 0.0f) {
    recomp::Wr32(cost, 0);
  }
  f_00599530_lifted(c);
}

namespace {
bool FastAiTurn() {
  if (!mfmtw::qol::GetConfig().fast_campaign_turns) return false;
  const uint32_t factions = SafeRd32(kFactionTableMgrVa);
  const uint32_t battle = SafeRd32(0x02BB706Cu);
  const uint32_t active_faction = SafeRd32(factions + 0x340u);
  return active_faction && Mapped(active_faction + 0xD4u) &&
      SafeRd32(active_faction + 0xD4u) == 0 &&
      Mapped(battle + 0x4Eu, 1) && SafeRd32(battle + 0x20u) != 3 &&
      !(recomp::Rd8(0x01B63C18u) && recomp::Rd8(battle + 0x4Eu));
}
}  // namespace

void f_004CCA50(::recomp::Ctx& c) {
  // Native "move without presentation" path. The stock routine takes it
  // for unseen movement, while the fast-turn option also uses it for
  // visible movement with no player target.
  const uint32_t factions = SafeRd32(kFactionTableMgrVa);
  const uint32_t options = SafeRd32(0x02C2BF24u);
  const uint32_t actor = SafeRd32(c.esp + 4u);
  if (actor && options && Mapped(options + 0x362u, 1) && FastAiTurn() &&
      !recomp::Rd8(options + 0x362u) &&
      SafeRd32(SafeRd32(actor + 0x84u)) == SafeRd32(factions + 0x340u)) {
    const auto entry = c;
    const bool targets_player =
        (recomp::CallGuest(c, 0x004C6CA0u, {actor}) & 0xFFu) != 0;
    c = entry;
    if (!targets_player) {
      recomp::Wr8(options + 0x361u, 1);
      c.eax = (c.eax & ~0xFFu) | 1u;
      c.esp += 16u;
      return;
    }
  }
  f_004CCA50_lifted(c);
}

void f_00467C10(::recomp::Ctx& c) {
  const uint32_t options = c.ecx;
  if (FastAiTurn() && Mapped(options + 0x362u, 1) &&
      recomp::Rd8(options + 0x361u) && !recomp::Rd8(options + 0x362u)) {
    recomp::x87::LoadI32(c.fpu, 99);
    c.esp += 4u;
    return;
  }
  f_00467C10_lifted(c);
}

namespace {
// Keep the campaign fog texture bound even when the user reveals the map.
// In that render pass the texture is generated as fully visible. The native
// toggle and the campaign's stored exploration state remain independent.
thread_local bool g_render_revealed_fog = false;

void RenderFog(::recomp::Ctx& c, void (*original)(::recomp::Ctx&)) {
  const bool prior = g_render_revealed_fog;
  const uint32_t options = SafeRd32(0x02C2BF24u);
  g_render_revealed_fog = prior ||
      (Mapped(options + 0x34Cu, 1) && !recomp::Rd8(options + 0x34Cu));
  original(c);
  g_render_revealed_fog = prior;
}
}  // namespace

void f_0098DBA0(::recomp::Ctx& c) { RenderFog(c, f_0098DBA0_lifted); }
void f_0098C800(::recomp::Ctx& c) { RenderFog(c, f_0098C800_lifted); }

void f_004679C0(::recomp::Ctx& c) {
  if (g_render_revealed_fog) {
    c.eax = (c.eax & ~0xFFu) | 1u;
    c.esp += 4u;
    return;
  }
  f_004679C0_lifted(c);
}

bool IsPlayerOwnedTile(int32_t x, int32_t y) {
  const uint32_t player_mgr = SafeRd32(0x02C2BF38u);
  if (!player_mgr || !Mapped(player_mgr + 8u, 1) || !recomp::Rd8(player_mgr + 8u)) return false;
  const uint32_t player_idx = SafeRd32(player_mgr);
  const uint32_t map = SafeRd32(kStratMapVa);
  const int32_t w = static_cast<int32_t>(SafeRd32(map + 0x2Cu));
  const int32_t h = static_cast<int32_t>(SafeRd32(map + 0x30u));
  const uint32_t tiles = SafeRd32(map + 0x48u);
  if (!map || !tiles || x < 0 || y < 0 || w <= 0 || h <= 0 || x >= w || y >= h) return false;
  const uint32_t tile =
      tiles + (static_cast<uint32_t>(y) * static_cast<uint32_t>(w) + static_cast<uint32_t>(x)) * 0x34u;
  const uint32_t region_id = SafeRd32(tile + 0x14u);
  if (region_id >= 256u) return false;
  const uint32_t owner = SafeRd32(map + region_id * 540u + 0x26Cu);
  return owner && SafeRd32(owner + kFactionIndex) == player_idx;
}

bool OverrideTileVisibility(::recomp::Ctx& c) {
  if (g_render_revealed_fog) {
    c.eax = (c.eax & ~0xFFu) | 3u;
    c.esp += 12u;
    return true;
  }
  if (!mfmtw::qol::GetConfig().owned_territory_vision) return false;
  if (Mapped(c.ecx + 0x6Cu, 1) && recomp::Rd8(c.ecx + 0x6Cu) != 0) return false;
  const int32_t x = static_cast<int32_t>(SafeRd32(c.esp + 4u));
  const int32_t y = static_cast<int32_t>(SafeRd32(c.esp + 8u));
  if (!IsPlayerOwnedTile(x, y)) return false;
  c.eax = (c.eax & ~0xFFu) | 3u;
  c.esp += 12u;
  return true;
}

void f_004CB6F0(::recomp::Ctx& c) {
  if (OverrideTileVisibility(c)) return;
  f_004CB6F0_lifted(c);
}

void f_004CB730(::recomp::Ctx& c) {
  if (OverrideTileVisibility(c)) return;
  f_004CB730_lifted(c);
}

void f_00C357C0(::recomp::Ctx& c) {
  const uint32_t hud = c.ecx;
  const uint32_t button = SafeRd32(c.esp + 4u);
  const bool garrison_click = mfmtw::qol::GetConfig().garrisons && button &&
      SafeRd32(c.esp + 8u) == 1u && button == SafeRd32(hud + kHudTab3);
  if (!garrison_click) {
    UnlockAllGarrisonCards();
    f_00C357C0_lifted(c);
    return;
  }
  const auto entry = c;
  const uint32_t settlement = SelectedHudSettlement(c, hud);
  if (!UsesGarrison(c, settlement)) {
    c = entry;
    UnlockAllGarrisonCards();
    f_00C357C0_lifted(c);
    return;
  }
  const uint32_t tabs = SafeRd32(hud + 0x1B8u);
  c.ecx = tabs;
  recomp::CallGuest(c, SafeRd32(SafeRd32(tabs) + 0x184u), {3});
  ShowGarrisonRoster(c, hud, settlement);
  c = entry;
  c.esp += 12u;
}

void f_00614840(::recomp::Ctx& c) {
  const uint32_t battle = c.ecx;
  const uint32_t primary = SafeRd32(c.esp + 4u);
  const uint32_t settlement = SafeRd32(primary + kArmyResidence);
  const uint32_t reserve = settlement && SafeRd32(settlement + kSettlementArmy) == primary
                               ? DetachedGarrison(settlement)
                               : 0;
  const auto ensure_captain = [&](uint32_t army) {
    if (SafeRd32(army + kArmyCommander)) return true;
    const auto before = c;
    c.ecx = settlement;
    const uint32_t get_position = SafeRd32(SafeRd32(settlement) + kCharPosVfn);
    const auto position = static_cast<uint32_t>(recomp::CallGuest(c, get_position, {}));
    if (position) {
      // Create a native captain without borrowing a general from the
      // settlement's other army or posting a campaign notification.
      c.ecx = army;
      recomp::CallGuest(c, kFnCreateArmyCaptain, {position, 0});
    }
    c = before;
    return SafeRd32(army + kArmyCommander) != 0;
  };
  if (settlement && IsDefenderArmy(primary) && !ensure_captain(primary)) {
    c.esp += 8u;
    return;
  }
  mfmtw::qol::DiagLog("battle",
                      "register_army battle=0x%08X primary=0x%08X sett=0x%08X reserve=0x%08X primary_defender=%d",
                      battle, primary, settlement, reserve, int(IsDefenderArmy(primary)));
  if (battle >= 0x10000u && battle == SafeRd32(kRelocBattlePtrVa) && primary >= 0x10000u) {
    const auto saved_fac = c;
    c.ecx = primary;
    const uint32_t fac = static_cast<uint32_t>(recomp::CallGuest(c, 0x0070E8E0u, {}));
    c = saved_fac;
    if (fac >= 0x10000u) {
      const uint32_t fid = SafeRd32(fac + kFactionIndex);
      const uint32_t num_all = SafeRd32(battle + 0xCA78u);
      if (fid < 64u && num_all > 0u &&
          SafeRd32(kRelocBattleAllianceVa + fid * 4u) >= num_all) {
        const bool fallback_def =
            num_all > 1u &&
            (IsDefenderArmy(primary) ||
             (SafeRd32(battle + 0x18F4u) > 0u && SafeRd32(battle + 0x192Cu + 0x18F4u) == 0u));
        const uint32_t assigned = fallback_def ? 1u : 0u;
        mfmtw::qol::DiagLog(
            "battle",
            "register_army fallback alliance=%u for fid=%u army=0x%08X num_all=%u",
            assigned, fid, primary, num_all);
        SafeWr32(kRelocBattleAllianceVa + fid * 4u, assigned);
      }
    }
  }
  f_00614840_lifted(c);
  if (!reserve || !ensure_captain(reserve)) return;
  const auto saved = c;
  c.ecx = battle;
  recomp::CallGuest(c, 0x00614840u, {reserve});
  c = saved;
}

void f_00718380(::recomp::Ctx& c) {
  const uint32_t target = c.ecx;
  const uint32_t source = SafeRd32(c.esp + 4u);
  DetachMixedGarrisonIfResident(c, source);
  const uint32_t residence = SafeRd32(target + kArmyResidence);
  const bool target_is_reserve = residence && SafeRd32(residence + kSettlementArmy) != target &&
                                 IsDefenderArmy(target);
  if (IsDefenderArmy(source) || target_is_reserve) {
    static auto last_merge_diag = std::chrono::steady_clock::time_point{};
    if (AllowThrottledDiag(&last_merge_diag)) {
      mfmtw::qol::DiagLog("garrison", "rejected merge target=0x%08X source=0x%08X target_reserve=%d",
                          target, source, int(target_is_reserve));
    }
    c.eax &= ~0xFFu;
    c.esp += 12u;
    return;
  }
  f_00718380_lifted(c);
}

void f_00717E00(::recomp::Ctx& c) {
  DetachMixedGarrisonIfResident(c, c.ecx);
  if (IsDefenderArmy(c.ecx)) {
    static auto last_move1_diag = std::chrono::steady_clock::time_point{};
    if (AllowThrottledDiag(&last_move1_diag)) {
      mfmtw::qol::DiagLog("garrison", "rejected move (00717E00) defender_army=0x%08X", c.ecx);
    }
    c.eax &= ~0xFFu;
    c.esp += 12u;
    return;
  }
  f_00717E00_lifted(c);
}

void f_00717F70(::recomp::Ctx& c) {
  DetachMixedGarrisonIfResident(c, c.ecx);
  if (IsDefenderArmy(c.ecx)) {
    static auto last_move2_diag = std::chrono::steady_clock::time_point{};
    if (AllowThrottledDiag(&last_move2_diag)) {
      mfmtw::qol::DiagLog("garrison", "rejected move (00717F70) defender_army=0x%08X", c.ecx);
    }
    c.eax &= ~0xFFu;
    c.esp += 12u;
    return;
  }
  f_00717F70_lifted(c);
}

void f_004BFF50(::recomp::Ctx& c) {
  const uint32_t residence = c.ecx;
  const auto before = c;
  const uint32_t get_settlement = SafeRd32(SafeRd32(residence) + 0x20u);
  const uint32_t settlement = get_settlement
      ? static_cast<uint32_t>(recomp::CallGuest(c, get_settlement, {})) : 0;
  const uint32_t reserve = settlement == residence ? DetachedGarrison(settlement) : 0;
  c = before;
  f_004BFF50_lifted(c);
  if (!reserve || SafeRd32(settlement + kSettlementArmy) ||
      SafeRd32(reserve + kArmyFaction) != SafeRd32(settlement + kSettlementOwner)) return;
  // A settlement with no field army must still have a primary defender
  // for siege and capture checks. Use the native tracked assignment.
  const auto saved = c;
  c.ecx = settlement;
  recomp::CallGuest(c, kFnSetSettlementArmy, {reserve});
  mfmtw::qol::DiagLog("garrison", "promoted reserve=0x%08X to primary for empty sett=0x%08X",
                      reserve, settlement);
  c = saved;
}

void f_00595490(::recomp::Ctx& c) {
  if (mfmtw::qol::GetConfig().easy_nightfight && c.ecx && SafeRd32(c.ecx + 0x80u)) {
    c.eax = (c.eax & ~0xFFu) | 1u;
    c.esp += 4u;
    return;
  }
  f_00595490_lifted(c);
}

// ---------------------------------------------------------------------------
// Battle Formation Drag & Rotate + Responsive Right-Click Drag
// ---------------------------------------------------------------------------
namespace {

std::atomic<uint32_t> g_battle_menu_ptr{0};
// steady_clock milliseconds of the last battle menu frame (f_00B77D70).
std::atomic<int64_t> g_battle_menu_frame_ms{0};

int64_t SteadyMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

struct BattleDragSession {
  struct RotatedUnitTarget {
    uint32_t card_addr = 0;
    float x = 0.0f;
    float z = 0.0f;
    uint16_t heading = 0;
    uint32_t width_bits = 0;
  };

  bool active = false;
  bool just_finished = false;
  mfmtw::qol::FormationDragMode mode = mfmtw::qol::FormationDragMode::None;
  bool ghosts_active = false;
  bool last_valid = false;
  uint16_t saved_angle_i16 = 0;
  uint16_t current_angle_i16 = 0;
  float rot_angle_accum = 0.0f;
  float centroid_x = 0.0f;
  float centroid_z = 0.0f;
  float last_x = 0.0f;
  float last_z = 0.0f;
  int32_t last_area_id = -1;
  std::vector<uint32_t> card_addrs;
  std::vector<RotatedUnitTarget> rotated_targets;
};
BattleDragSession g_drag_session{};

constexpr uint32_t kBattleSelMgrVa = 0x02C2BFCCu;
constexpr uint32_t kBattleStateVa = 0x02C2BF30u;
constexpr uint32_t kGhostRendererVa = 0x01839A98u;
constexpr uint32_t kTempGroupVtable = 0x01353690u;
constexpr float kRadToAngleI16 = 10430.3779296875f;

constexpr uint32_t kFnSelMgrGetCount = 0x00B49300u;
constexpr uint32_t kFnSelMgrNextSelected = 0x00B49420u;
constexpr uint32_t kFnSelMgrIsRunning = 0x00B4C790u;
constexpr uint32_t kFnResolveUnitHandle = 0x00ABDC70u;
constexpr uint32_t kFnTempGroupCtor = 0x0071F9C0u;
constexpr uint32_t kFnTempGroupAdd = 0x00ABC630u;
constexpr uint32_t kFnTempGroupFinalize = 0x00ABC660u;
constexpr uint32_t kFnTempGroupDtor = 0x0064F830u;
constexpr uint32_t kFnMultiDragInit = 0x0075F2F0u;
constexpr uint32_t kFnGhostAddMulti = 0x0075D610u;
constexpr uint32_t kFnGhostRemoveMulti = 0x0075DC00u;
constexpr uint32_t kFnMultiDragClear = 0x0075DB20u;
constexpr uint32_t kFnMultiDragUpdate = 0x0075EBF0u;
constexpr uint32_t kFnDeploymentZoneCheck = 0x00616E30u;
constexpr uint32_t kFnOrderMoveKeepForm = 0x00ABCA90u;
constexpr uint32_t kFnSingleOrderMoveKeepFacing = 0x00ABE740u;
constexpr uint32_t kFnSingleOrderMoveWithAngle = 0x00ABE820u;
constexpr uint32_t kFnOrderRotateInPlace = 0x00B51530u;

void ClearMultiGhosts(::recomp::Ctx& c, uint32_t menu) {
  if (!g_drag_session.ghosts_active || !menu) return;
  const uint32_t multi_drag = menu + 0x4FCu;
  const auto saved = c;
  c.ecx = kGhostRendererVa;
  recomp::CallGuest(c, kFnGhostRemoveMulti, {multi_drag});
  c.ecx = multi_drag;
  recomp::CallGuest(c, kFnMultiDragClear, {});
  c = saved;
  g_drag_session.ghosts_active = false;
}

std::vector<uint32_t> CollectSelectedUnitCards(::recomp::Ctx& c) {
  std::vector<uint32_t> cards;
  const uint32_t sel_mgr = SafeRd32(kBattleSelMgrVa);
  if (!sel_mgr) return cards;
  const auto saved = c;
  SafeWr32(sel_mgr + 0x178u, 0);
  while (true) {
    c.ecx = sel_mgr;
    const uint32_t card = static_cast<uint32_t>(recomp::CallGuest(c, kFnSelMgrNextSelected, {0}));
    if (!card) break;
    c.ecx = card + 0x384u;
    const uint32_t unit = static_cast<uint32_t>(recomp::CallGuest(c, kFnResolveUnitHandle, {}));
    if (unit && SafeRd32(unit + 0x2A0u) != 0x0Du) {
      cards.push_back(card);
    }
  }
  c = saved;
  return cards;
}

bool InitMultiDragFromCards(::recomp::Ctx& c, uint32_t menu, const std::vector<uint32_t>& cards) {
  if (cards.empty()) return false;
  const auto saved = c;
  const uint32_t scratch_esp = c.esp - 0xA0u;
  c.esp = scratch_esp;
  const uint32_t temp_group = scratch_esp;

  c.ecx = temp_group;
  recomp::CallGuest(c, kFnTempGroupCtor, {});
  SafeWr32(temp_group, kTempGroupVtable);
  for (const uint32_t card : cards) {
    c.ecx = temp_group;
    recomp::CallGuest(c, kFnTempGroupAdd, {card + 0x384u});
  }
  c.ecx = temp_group;
  recomp::CallGuest(c, kFnTempGroupFinalize, {});

  const float cx = RdF32(temp_group + 0x70u);
  const float cz = RdF32(temp_group + 0x74u);
  const uint16_t heading = SafeRd16(temp_group + 0x78u);

  const uint32_t multi_drag = menu + 0x4FCu;
  c.ecx = multi_drag;
  recomp::CallGuest(c, kFnMultiDragInit, {temp_group});
  c.ecx = kGhostRendererVa;
  recomp::CallGuest(c, kFnGhostAddMulti, {multi_drag});

  c.ecx = temp_group;
  recomp::CallGuest(c, kFnTempGroupDtor, {});
  c = saved;

  WrF32(menu + 0x314u, cx);
  WrF32(menu + 0x318u, cz);
  SafeWr16(menu + 0x586u, heading);

  g_drag_session.centroid_x = cx;
  g_drag_session.centroid_z = cz;
  g_drag_session.last_x = cx;
  g_drag_session.last_z = cz;
  g_drag_session.last_area_id = static_cast<int32_t>(SafeRd32(menu + 0x2CCu));
  g_drag_session.saved_angle_i16 = heading;
  g_drag_session.current_angle_i16 = heading;
  g_drag_session.rot_angle_accum = static_cast<float>(heading);
  g_drag_session.ghosts_active = true;
  return true;
}

void CaptureRotatedUnitTargets(::recomp::Ctx& c, uint32_t menu) {
  g_drag_session.rotated_targets.clear();
  if (!menu) return;
  const uint32_t multi_drag = menu + 0x4FCu;

  struct BlockUnitInfo {
    uint32_t width_bits = 0;
    uint16_t heading = 0;
  };
  std::map<uint32_t, BlockUnitInfo> block_info;
  const uint32_t blocks = SafeRd32(multi_drag + 0x1Cu);
  const uint32_t block_count = std::min<uint32_t>(SafeRd32(multi_drag + 0x24u), 64u);
  for (uint32_t b = 0; b < block_count && blocks; ++b) {
    const uint32_t block = blocks + b * 0xD8u;
    const uint32_t entries = SafeRd32(block + 0x00u);
    const uint32_t entry_count = std::min<uint32_t>(SafeRd32(block + 0x08u), 128u);
    const uint16_t rel_heading = SafeRd16(block + 0x20u);
    const uint16_t heading =
        static_cast<uint16_t>(g_drag_session.current_angle_i16 + rel_heading);
    for (uint32_t e = 0; e < entry_count && entries; ++e) {
      const uint32_t entry = entries + e * 0x20u;
      const uint32_t unit = SafeRd32(entry + 0x00u);
      const uint32_t width_bits = SafeRd32(entry + 0x04u);
      if (unit) {
        block_info[unit] = {width_bits, heading};
      }
    }
  }

  std::map<uint32_t, std::pair<float, float>> ghost_pos;
  const uint32_t ghosts = SafeRd32(multi_drag + 0x60u);
  const uint32_t ghost_count = std::min<uint32_t>(SafeRd32(multi_drag + 0x64u), 128u);
  for (uint32_t k = 0; k < ghost_count && ghosts; ++k) {
    const uint32_t elem = ghosts + k * 0x1E0u;
    const uint32_t unit = SafeRd32(elem + 0x04u);
    if (unit) {
      ghost_pos[unit] = {RdF32(elem + 0x19Cu), RdF32(elem + 0x1A0u)};
    }
  }

  const auto saved = c;
  for (const uint32_t card : g_drag_session.card_addrs) {
    c.ecx = card + 0x384u;
    const uint32_t unit = static_cast<uint32_t>(recomp::CallGuest(c, kFnResolveUnitHandle, {}));
    if (!unit) continue;
    const auto bi = block_info.find(unit);
    const auto gp = ghost_pos.find(unit);
    if (bi != block_info.end() && gp != ghost_pos.end()) {
      g_drag_session.rotated_targets.push_back(
          {card, gp->second.first, gp->second.second, bi->second.heading, bi->second.width_bits});
    }
  }
  c = saved;
}

bool UpdateMultiDragGhost(::recomp::Ctx& c, uint32_t menu, float x, float z,
                          uint16_t angle_i16, int32_t area_id, bool rotate_around_centroid) {
  const auto saved = c;
  const uint32_t scratch_esp = c.esp - 0x20u;
  c.esp = scratch_esp;
  WrF32(scratch_esp, x);
  WrF32(scratch_esp + 4u, z);

  c.ecx = menu + 0x4FCu;
  const uint32_t ok = static_cast<uint32_t>(recomp::CallGuest(
      c, kFnMultiDragUpdate,
      {scratch_esp, static_cast<uint32_t>(angle_i16), static_cast<uint32_t>(area_id),
       rotate_around_centroid ? 1u : 0u}));
  c = saved;
  return (ok & 0xFFu) != 0;
}

bool CheckDeploymentValid(::recomp::Ctx& c, float x, float z) {
  const uint32_t battle_state = SafeRd32(kBattleStateVa);
  if (!battle_state) return true;
  const auto saved = c;
  const uint32_t scratch_esp = c.esp - 0x20u;
  c.esp = scratch_esp;
  WrF32(scratch_esp, x);
  WrF32(scratch_esp + 4u, 0.0f);
  WrF32(scratch_esp + 8u, z);
  c.ecx = battle_state;
  const uint32_t ok = static_cast<uint32_t>(recomp::CallGuest(c, kFnDeploymentZoneCheck, {scratch_esp}));
  c = saved;
  return (ok & 0xFFu) == 0;
}

void CommitBattleFormationOrder(::recomp::Ctx& c, bool shift_down) {
  const uint32_t sel_mgr = SafeRd32(kBattleSelMgrVa);
  if (!sel_mgr || g_drag_session.card_addrs.empty()) return;

  const auto saved = c;
  if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Translate) {
    const bool deploy_valid =
        CheckDeploymentValid(c, g_drag_session.last_x, g_drag_session.last_z);
    if (!g_drag_session.last_valid || !deploy_valid) {
      std::fprintf(stderr,
                   "qol: formation drag commit skipped (mode=translate valid=%d deploy=%d pos=%.2f,%.2f area=%d)\n",
                   int(g_drag_session.last_valid), int(deploy_valid),
                   g_drag_session.last_x, g_drag_session.last_z,
                   g_drag_session.last_area_id);
      c = saved;
      return;
    }
    c.ecx = sel_mgr;
    uint32_t run = (static_cast<uint32_t>(recomp::CallGuest(c, kFnSelMgrIsRunning, {})) & 0xFFu) != 0 ? 1u : 0u;
    if (mfmtw::qol::GetConfig().run_by_default) run = mfmtw::qol::IsWalkModifierHeld() ? 0u : 1u;

    const uint32_t scratch_esp = c.esp - 0xB0u;
    c.esp = scratch_esp;
    const uint32_t xz_ptr = scratch_esp;

    if (g_drag_session.current_angle_i16 != g_drag_session.saved_angle_i16 &&
        !g_drag_session.rotated_targets.empty()) {
      for (const auto& t : g_drag_session.rotated_targets) {
        WrF32(xz_ptr, t.x);
        WrF32(xz_ptr + 4u, t.z);
        c.ecx = t.card_addr + 0x384u;
        recomp::CallGuest(c, kFnSingleOrderMoveWithAngle,
                          {run, xz_ptr, static_cast<uint32_t>(g_drag_session.last_area_id),
                           static_cast<uint32_t>(t.heading), t.width_bits,
                           shift_down ? 1u : 0u});
      }
      std::fprintf(stderr,
                   "qol: formation drag committed (mode=translate+rotate cards=%zu angle=%u pos=%.2f,%.2f area=%d run=%u shift=%d)\n",
                   g_drag_session.rotated_targets.size(),
                   static_cast<unsigned>(g_drag_session.current_angle_i16),
                   g_drag_session.last_x, g_drag_session.last_z,
                   g_drag_session.last_area_id, run, int(shift_down));
    } else {
      WrF32(xz_ptr, g_drag_session.last_x);
      WrF32(xz_ptr + 4u, g_drag_session.last_z);

      if (g_drag_session.card_addrs.size() == 1) {
        c.ecx = g_drag_session.card_addrs[0] + 0x384u;
        recomp::CallGuest(c, kFnSingleOrderMoveKeepFacing,
                          {run, xz_ptr, static_cast<uint32_t>(g_drag_session.last_area_id),
                           shift_down ? 1u : 0u});
      } else {
        const uint32_t temp_group = scratch_esp + 0x10u;
        c.ecx = temp_group;
        recomp::CallGuest(c, kFnTempGroupCtor, {});
        SafeWr32(temp_group, kTempGroupVtable);
        for (const uint32_t card : g_drag_session.card_addrs) {
          c.ecx = temp_group;
          recomp::CallGuest(c, kFnTempGroupAdd, {card + 0x384u});
        }
        c.ecx = temp_group;
        recomp::CallGuest(c, kFnTempGroupFinalize, {});
        c.ecx = temp_group;
        recomp::CallGuest(c, kFnOrderMoveKeepForm,
                          {run, xz_ptr, static_cast<uint32_t>(g_drag_session.last_area_id),
                           shift_down ? 1u : 0u});
        c.ecx = temp_group;
        recomp::CallGuest(c, kFnTempGroupDtor, {});
      }
      std::fprintf(stderr,
                   "qol: formation drag committed (mode=translate cards=%zu pos=%.2f,%.2f area=%d run=%u shift=%d)\n",
                   g_drag_session.card_addrs.size(), g_drag_session.last_x,
                   g_drag_session.last_z, g_drag_session.last_area_id, run,
                   int(shift_down));
    }
  } else if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Rotate) {
    const uint32_t scratch_esp = c.esp - 0x10u;
    c.esp = scratch_esp;
    SafeWr16(scratch_esp, g_drag_session.current_angle_i16);
    c.ecx = sel_mgr;
    recomp::CallGuest(c, kFnOrderRotateInPlace, {scratch_esp});
    std::fprintf(stderr,
                 "qol: formation drag committed (mode=rotate cards=%zu angle=%u)\n",
                 g_drag_session.card_addrs.size(),
                 static_cast<unsigned>(g_drag_session.current_angle_i16));
  }
  c = saved;
}

void ResetBattleDragSession() {
  g_drag_session.active = false;
  g_drag_session.mode = mfmtw::qol::FormationDragMode::None;
  g_drag_session.ghosts_active = false;
  g_drag_session.last_valid = false;
  g_drag_session.rot_angle_accum = 0.0f;
  g_drag_session.card_addrs.clear();
  g_drag_session.rotated_targets.clear();
}

}  // namespace

void f_00B6BA50(::recomp::Ctx& c) {
  g_battle_menu_ptr.store(0, std::memory_order_relaxed);
  ResetBattleDragSession();
  f_00B6BA50_lifted(c);
}

void f_00B77A40(::recomp::Ctx& c) {
  if (g_drag_session.active || g_drag_session.just_finished) {
    g_drag_session.just_finished = false;
    c.eax = 0;
    c.esp += 4u;
    return;
  }
  const uint32_t menu = c.ecx;
  f_00B77A40_lifted(c);

  // If the click neither dragged a selection box nor hit a unit on the field
  // (returned 0), deselect currently selected units when clicking empty ground.
  if ((c.eax & 0xFFu) == 0u && menu != 0u && SafeRd8(menu + 0x26Cu) != 0u) {
    const uint32_t sel_mgr = SafeRd32(kBattleSelMgrVa);
    if (sel_mgr != 0u && SafeRd32(sel_mgr + 0x18u) > 0u) {
      const auto saved = c;
      c.ecx = 0x02C3D968u;
      recomp::CallGuest(c, 0x00AEBAC0u, {});
      const bool special = (c.eax & 0xFFu) != 0u;
      bool shift_held = false;
      bool ctrl_held = false;
      if (!special) {
        c.ecx = 0x02C6BAC8u;
        recomp::CallGuest(c, 0x00B5CB30u, {1u});
        shift_held = (c.eax & 0xFFu) != 0u;
        c.ecx = 0x02C6BAC8u;
        recomp::CallGuest(c, 0x00B5CB30u, {2u});
        ctrl_held = (c.eax & 0xFFu) != 0u;
      }
      if (!special && !shift_held && !ctrl_held) {
        c.ecx = sel_mgr;
        recomp::CallGuest(c, 0x00B49CE0u, {1u});
        c = saved;
        c.eax = (c.eax & ~0xFFu) | 1u;
      } else {
        c = saved;
      }
    }
  }
}

void f_00B77D70(::recomp::Ctx& c) {
  const uint32_t menu = c.ecx;
  g_battle_menu_ptr.store(menu, std::memory_order_relaxed);
  g_battle_menu_frame_ms.store(SteadyMs(), std::memory_order_relaxed);
  g_drag_session.just_finished = false;

  if (!mfmtw::qol::GetConfig().cmd_drag) {
    if (g_drag_session.active) {
      ClearMultiGhosts(c, menu);
      ResetBattleDragSession();
    }
    f_00B77D70_lifted(c);
    return;
  }

  const auto snap = mfmtw::qol::ConsumeFormationDragInput();
  if (snap.cancel_pending) {
    ClearMultiGhosts(c, menu);
    ResetBattleDragSession();
    f_00B77D70_lifted(c);
    return;
  }

  if (snap.mode == mfmtw::qol::FormationDragMode::None && !g_drag_session.active) {
    f_00B77D70_lifted(c);
    return;
  }

  // Suppress normal left-click selection box while formation drag is active.
  SafeWr8(menu + 0x1B0u, 0u);
  SafeWr8(menu + 0x1B8u, 0u);

  if (!g_drag_session.active) {
    auto cards = CollectSelectedUnitCards(c);
    if (cards.empty()) {
      ResetBattleDragSession();
      c.esp += 4u;
      return;
    }
    g_drag_session.active = true;
    g_drag_session.mode = snap.mode;
    g_drag_session.card_addrs = std::move(cards);
    g_drag_session.last_valid = false;
    if (!InitMultiDragFromCards(c, menu, g_drag_session.card_addrs)) {
      ResetBattleDragSession();
      c.esp += 4u;
      return;
    }
    std::fprintf(stderr,
                 "qol: formation drag started (mode=%s cards=%zu centroid=%.2f,%.2f heading=%u)\n",
                 g_drag_session.mode == mfmtw::qol::FormationDragMode::Translate ? "translate"
                                                                                  : "rotate",
                 g_drag_session.card_addrs.size(), g_drag_session.centroid_x,
                 g_drag_session.centroid_z,
                 static_cast<unsigned>(g_drag_session.saved_angle_i16));
  }

  if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Translate) {
    if (snap.option_rotate_held) {
      g_drag_session.rot_angle_accum += snap.rotate_dx * (0.45f * (65536.0f / 360.0f));
      g_drag_session.current_angle_i16 =
          static_cast<uint16_t>(static_cast<int32_t>(std::lround(g_drag_session.rot_angle_accum)));
      g_drag_session.last_valid = UpdateMultiDragGhost(
          c, menu, g_drag_session.last_x, g_drag_session.last_z,
          g_drag_session.current_angle_i16, g_drag_session.last_area_id, false);
    } else if (SafeRd8(menu + 0x26Cu) != 0) {
      const float cur_x = RdF32(menu + 0x270u);
      const float cur_z = RdF32(menu + 0x278u);
      const int32_t area_id = static_cast<int32_t>(SafeRd32(menu + 0x2CCu));
      g_drag_session.last_x = cur_x;
      g_drag_session.last_z = cur_z;
      g_drag_session.last_area_id = area_id;
      g_drag_session.last_valid = UpdateMultiDragGhost(
          c, menu, cur_x, cur_z, g_drag_session.current_angle_i16, area_id, false);
    }
  } else if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Rotate &&
             SafeRd8(menu + 0x26Cu) != 0) {
    const float cur_x = RdF32(menu + 0x270u);
    const float cur_z = RdF32(menu + 0x278u);
    const int32_t area_id = static_cast<int32_t>(SafeRd32(menu + 0x2CCu));
    const float dx = cur_x - g_drag_session.centroid_x;
    const float dz = cur_z - g_drag_session.centroid_z;
    if (dx * dx + dz * dz > 0.25f) {
      const float ang = std::atan2(dx, dz) * kRadToAngleI16;
      g_drag_session.current_angle_i16 = static_cast<uint16_t>(static_cast<int32_t>(ang));
    }
    g_drag_session.last_valid = UpdateMultiDragGhost(
        c, menu, g_drag_session.centroid_x, g_drag_session.centroid_z,
        g_drag_session.current_angle_i16, area_id, true);
  }

  if (snap.release_pending) {
    if (g_drag_session.mode == mfmtw::qol::FormationDragMode::Translate &&
        g_drag_session.current_angle_i16 != g_drag_session.saved_angle_i16 &&
        g_drag_session.last_valid) {
      CaptureRotatedUnitTargets(c, menu);
    }
    ClearMultiGhosts(c, menu);
    CommitBattleFormationOrder(c, snap.shift_down);
    ResetBattleDragSession();
    g_drag_session.just_finished = true;
  }

  c.esp += 4u;
}

// ---------------------------------------------------------------------------
// Run by Default (battle move orders)
// ---------------------------------------------------------------------------
// The selection manager's move orders take a `run` flag as their last
// argument; the battle UI passes 0 for a right-click and 1 for a double
// right-click (and the radar likewise):
//   00B512C0 thiscall(sel_mgr)(const float* pos, int area, bool run), ret 0xC
//            (right-click on the ground, radar clicks)
//   00B50FD0 thiscall(sel_mgr)(..., bool run) with five arguments, ret 0x14
//            (right-click drag of a formation)
// With the option on, both run; holding Control walks instead.
namespace {
void ApplyRunDefault(uint32_t run_arg_va) {
  if (!mfmtw::qol::GetConfig().run_by_default || !Mapped(run_arg_va)) return;
  const uint32_t run = mfmtw::qol::IsWalkModifierHeld() ? 0u : 1u;
  if ((recomp::Rd32(run_arg_va) & 0xFFu) != run)
    mfmtw::qol::DiagLog("battle", "move order run=%u (run by default)", run);
  recomp::Wr32(run_arg_va, run);
}
}  // namespace

void f_00B512C0(::recomp::Ctx& c) {
  ApplyRunDefault(c.esp + 12u);
  f_00B512C0_lifted(c);
}

void f_00B50FD0(::recomp::Ctx& c) {
  ApplyRunDefault(c.esp + 20u);
  f_00B50FD0_lifted(c);
}

// ---------------------------------------------------------------------------
// Battle Speed up to 12x
// ---------------------------------------------------------------------------
// 00AAAFF0 thiscall(clock [02C2BF2C])(float speed): 0 pauses, otherwise sets
// the speed, stored at [[clock]+0x58]. Callers: Play (1), Ultra Fast-Forward
// (6), Ctrl+T (1 <-> 6), Accelerate / Decelerate (00B879F0 / 00B87BE0) which
// step through {0, 1, 2, 6}, or +/-0.1 with Shift, capped at 6.
// With the option on, Ultra Fast-Forward at 6x and Accelerate at 6x or more
// go on to 12x; Decelerate from 12x steps back to 6x through the stock table.
namespace {
constexpr uint32_t kBattleClockVa = 0x02C2BF2Cu;
constexpr uint32_t kClockSpeedOffset = 0x58u;
constexpr uint32_t kFnClockIsPaused = 0x00AA9F50u;    // thiscall(clock) -> al
constexpr uint32_t kFnClockSpeedAllowed = 0x00AA9C10u;
constexpr uint32_t kFnBattleSpeedBlocked = 0x00AEB690u;
constexpr uint32_t kFnSetBattleSpeed = 0x00AAAFF0u;
constexpr uint32_t kKeyStateVa = 0x02C6BAC8u;
constexpr uint32_t kFnModifierDown = 0x00B5CB30u;     // thiscall(keys)(2: Shift) -> al

bool ReadBattleSpeed(uint32_t clock, float* out) {
  const uint32_t inner = SafeRd32(clock);
  if (!inner || !Mapped(inner + kClockSpeedOffset)) return false;
  *out = RdF32(inner + kClockSpeedOffset);
  return true;
}

bool BattleClockPaused(::recomp::Ctx& c, uint32_t clock) {
  const auto saved = c;
  c.ecx = clock;
  const bool paused = (recomp::CallGuest(c, kFnClockIsPaused, {}) & 0xFFu) != 0;
  c = saved;
  return paused;
}
}  // namespace

void f_00AAAFF0(::recomp::Ctx& c) {
  if (mfmtw::qol::GetConfig().battle_speed_12x && c.ecx && Mapped(c.esp + 4u)) {
    const uint32_t ret_va = Mapped(c.esp) ? Rd32(c.esp) : 0u;
    const bool from_decelerate = (ret_va >= 0x00B87BE0u && ret_va < 0x00B87CA0u);
    float current = 0.0f;
    if (!from_decelerate && ReadBattleSpeed(c.ecx, &current)) {
      const float requested = RdF32(c.esp + 4u);
      const float speed = mfmtw::qol::ExtendedBattleSpeedRequest(
          requested, current, BattleClockPaused(c, c.ecx));
      if (speed != requested) {
        WrF32(c.esp + 4u, speed);
        mfmtw::qol::DiagLog("battle", "battle speed %.1fx -> %.1fx (12x option)", current, speed);
      }
    }
  }
  f_00AAAFF0_lifted(c);
}

void f_00B879F0(::recomp::Ctx& c) {
  if (mfmtw::qol::GetConfig().battle_speed_12x) {
    const uint32_t clock = SafeRd32(kBattleClockVa);
    float current = 0.0f;
    if (clock && ReadBattleSpeed(clock, &current)) {
      if (current >= 9.95f && !BattleClockPaused(c, clock)) {
        // Battle::SetPlayerSpeed clamps [battle + 0x58] to 10.0f; already at 12x.
        c.esp += 4u;
        return;
      }
      if (mfmtw::qol::ExtendedBattleSpeedAccel(current, false) > 0.0f) {
        // The stock guards, then the step the stock table cannot make.
        const auto saved = c;
        bool allowed = true;
        const uint32_t state = SafeRd32(kBattleStateVa);
        if (static_cast<int32_t>(SafeRd32(state + 4u)) <= 4) {
          c.ecx = clock;
          allowed = (recomp::CallGuest(c, kFnClockSpeedAllowed, {}) & 0xFFu) != 0;
        }
        if (allowed) allowed = static_cast<uint32_t>(recomp::CallGuest(c, kFnBattleSpeedBlocked, {})) == 0;
        c = saved;
        if (allowed && !BattleClockPaused(c, clock)) {
          c.ecx = kKeyStateVa;
          const bool fine = (recomp::CallGuest(c, kFnModifierDown, {2u}) & 0xFFu) != 0;
          const float next = mfmtw::qol::ExtendedBattleSpeedAccel(current, fine);
          c = saved;
          c.ecx = clock;
          recomp::CallGuest(c, kFnSetBattleSpeed, {std::bit_cast<uint32_t>(next)});
          mfmtw::qol::DiagLog("battle", "battle speed %.1fx -> %.1fx (accelerate, 12x option)",
                              current, next);
          c = saved;
          c.esp += 4u;
          return;
        }
      }
    }
  }
  f_00B879F0_lifted(c);
}

// ---------------------------------------------------------------------------
// 360-Degree Rotatable Campaign Map Camera
// ---------------------------------------------------------------------------
namespace {

float g_strat_yaw = 0.0f;
float g_pan_acc_x = 0.0f;
float g_pan_acc_y = 0.0f;
std::chrono::steady_clock::time_point g_last_cam_tick{};
std::chrono::steady_clock::time_point g_last_pan_tick{};

}  // namespace

void f_0097E890(::recomp::Ctx& c) {
  g_strat_yaw = 0.0f;
  g_pan_acc_x = 0.0f;
  g_pan_acc_y = 0.0f;
  const uint32_t view = c.ecx;
  f_0097E890_lifted(c);
  if (mfmtw::qol::GetConfig().campaign_rotate_camera && view) {
    const int32_t r = std::max({
        static_cast<int32_t>(SafeRd32(view + 0x10u)),
        static_cast<int32_t>(SafeRd32(view + 0x18u)),
        static_cast<int32_t>(SafeRd32(view + 0x1Cu)),
    });
    if (r > 0 && r < 256) {
      SafeWr32(view + 0x10u, static_cast<uint32_t>(r));
      SafeWr32(view + 0x18u, static_cast<uint32_t>(r));
      SafeWr32(view + 0x1Cu, static_cast<uint32_t>(r));
      SafeWr32(view + 0x20u, static_cast<uint32_t>(2 * r + 2));
      SafeWr32(view + 0x24u, static_cast<uint32_t>(2 * r + 2));
    }
  }
}

void f_0097FA90(::recomp::Ctx& c) {
  const uint32_t view = c.ecx;
  const uint32_t out_eye = SafeRd32(c.esp + 4u);
  const uint32_t out_look = SafeRd32(c.esp + 8u);
  const uint8_t use_zoom_curve = SafeRd8(c.esp + 20u);

  const auto now = std::chrono::steady_clock::now();
  float dt = 0.016f;
  if (g_last_cam_tick.time_since_epoch().count() != 0) {
    dt = std::chrono::duration<float>(now - g_last_cam_tick).count();
    dt = std::clamp(dt, 0.0f, 0.1f);
  }
  g_last_cam_tick = now;

  bool q_down = false, e_down = false, reset_yaw = false;
  float mmb_dx = 0.0f;
  mfmtw::qol::ConsumeStratCameraInput(&q_down, &e_down, &mmb_dx, &reset_yaw);

  const bool enabled = mfmtw::qol::GetConfig().campaign_rotate_camera;
  if (!enabled || reset_yaw) {
    g_strat_yaw = 0.0f;
  } else {
    constexpr float kKeyRotSpeed = 1.8f;
    constexpr float kMouseRotSpeed = 0.005f;
    constexpr float kPi = 3.14159265358979323846f;
    const float key_dir = (e_down ? 1.0f : 0.0f) - (q_down ? 1.0f : 0.0f);
    g_strat_yaw += key_dir * kKeyRotSpeed * dt + mmb_dx * kMouseRotSpeed;
    while (g_strat_yaw > kPi) g_strat_yaw -= 2.0f * kPi;
    while (g_strat_yaw < -kPi) g_strat_yaw += 2.0f * kPi;
  }

  f_0097FA90_lifted(c);

  if (!enabled || !use_zoom_curve || !view || !out_eye || !out_look) return;
  if (SafeRd8(view + 0x7659u) != 0) return;
  if (std::fabs(g_strat_yaw) <= 1e-6f) return;

  const float t = RdF32(view + 0x7688u);
  const float tx = RdF32(view + 0x7148u) * t + RdF32(view + 0x7154u) * (1.0f - t);
  const float tz = RdF32(view + 0x7150u) * t + RdF32(view + 0x715Cu) * (1.0f - t);
  const float s = std::sin(g_strat_yaw);
  const float co = std::cos(g_strat_yaw);

  const float d_eye = RdF32(out_eye + 8u) - tz;
  const float d_look = RdF32(out_look + 8u) - tz;
  const float ex = tx + s * d_eye;
  const float ez = tz + co * d_eye;
  const float lx = tx + s * d_look;
  const float lz = tz + co * d_look;

  WrF32(out_eye + 0u, ex);
  WrF32(out_eye + 8u, ez);
  WrF32(out_look + 0u, lx);
  WrF32(out_look + 8u, lz);
  WrF32(view + 0x71ACu, ex);
  WrF32(view + 0x71B4u, ez);
  WrF32(view + 0x71B8u, lx);
  WrF32(view + 0x71C0u, lz);
}

void f_0098E0B0(::recomp::Ctx& c) {
  if (mfmtw::qol::GetConfig().campaign_rotate_camera && std::fabs(g_strat_yaw) > 1e-6f) {
    const auto now = std::chrono::steady_clock::now();
    if (g_last_pan_tick.time_since_epoch().count() != 0 &&
        std::chrono::duration<float>(now - g_last_pan_tick).count() > 0.15f) {
      g_pan_acc_x = 0.0f;
      g_pan_acc_y = 0.0f;
    }
    g_last_pan_tick = now;

    const float dx = static_cast<float>(static_cast<int32_t>(SafeRd32(c.esp + 4u)));
    const float dy = static_cast<float>(static_cast<int32_t>(SafeRd32(c.esp + 8u)));
    const float s = std::sin(g_strat_yaw);
    const float co = std::cos(g_strat_yaw);
    g_pan_acc_x += dx * co + dy * s;
    g_pan_acc_y += -dx * s + dy * co;
    const int32_t wdx = static_cast<int32_t>(std::trunc(g_pan_acc_x));
    const int32_t wdy = static_cast<int32_t>(std::trunc(g_pan_acc_y));
    g_pan_acc_x -= static_cast<float>(wdx);
    g_pan_acc_y -= static_cast<float>(wdy);
    if (wdx == 0 && wdy == 0) {
      c.esp += 4u;
      return;
    }
    SafeWr32(c.esp + 4u, static_cast<uint32_t>(wdx));
    SafeWr32(c.esp + 8u, static_cast<uint32_t>(wdy));
  }
  f_0098E0B0_lifted(c);
}

// ---------------------------------------------------------------------------
// Extra QoL Hooks: Universal Armour, Population on Disband
// ---------------------------------------------------------------------------
void f_008EFD50(::recomp::Ctx& c) {
  const uint32_t edu = c.ecx;
  const uint32_t prev_edu = g_active_edu_entry;
  g_active_edu_entry = edu;
  f_008EFD50_lifted(c);
  g_active_edu_entry = prev_edu;

  if ((c.eax & 0xFFu) != 0 && edu) {
    std::array<uint64_t, 4> masks{};
    bool has_masks = false;
    {
      std::lock_guard<std::mutex> lock(g_extender_mutex);
      if (auto it = g_edu_ownership.find(edu); it != g_edu_ownership.end()) {
        masks = it->second;
        has_masks = true;
      }
    }
    if (has_masks) {
      // Sync low 32 bits back to guest memory so any dummy bit 0 from >=31 IDs is cleared.
      SafeWr32(edu + 0x380u, static_cast<uint32_t>(masks[3] & 0xFFFFFFFFu));
      const uint32_t era_begin = SafeRd32(edu + 0x388u);
      const uint32_t era_end = SafeRd32(edu + 0x38Cu);
      if (era_begin && era_end > era_begin) {
        const uint32_t n_eras = std::min<uint32_t>((era_end - era_begin) / 4u, 3u);
        for (uint32_t e = 0; e < n_eras; ++e) {
          SafeWr32(era_begin + e * 4u, static_cast<uint32_t>(masks[e] & 0xFFFFFFFFu));
        }
      }
    }
  }

  if (!mfmtw::qol::GetConfig().universal_armour || (c.eax & 0xFFu) == 0 || !edu) return;

  constexpr uint32_t kFnVecPushU8 = 0x008EF3D0u;
  constexpr uint32_t kFnVecPushHashedStr = 0x0060C850u;
  const auto saved = c;
  const uint32_t scratch_esp = c.esp - 0x10u;
  c.esp = scratch_esp;

  // Pad armour_ug_levels (edu + 0x200) up to 4 tiers (base + 3 upgrades).
  while (true) {
    const uint32_t first = SafeRd32(edu + 0x204u);
    const uint32_t last = SafeRd32(edu + 0x208u);
    if (!first || last <= first || (last - first) >= 4u) break;
    const uint8_t next_lvl = static_cast<uint8_t>(SafeRd8(last - 1u) + 1u);
    SafeWr8(scratch_esp, next_lvl);
    c.ecx = edu + 0x200u;
    recomp::CallGuest(c, kFnVecPushU8, {scratch_esp});
  }

  // Pad armour_ug_models (edu + 0x210, 8-byte HashedString elements) up to 4 entries.
  while (true) {
    const uint32_t first = SafeRd32(edu + 0x214u);
    const uint32_t last = SafeRd32(edu + 0x218u);
    if (!first || last <= first || (last - first) / 8u >= 4u) break;
    const uint32_t w0 = SafeRd32(last - 8u);
    const uint32_t w1 = SafeRd32(last - 4u);
    SafeWr32(scratch_esp, w0);
    SafeWr32(scratch_esp + 4u, w1);
    c.ecx = edu + 0x210u;
    recomp::CallGuest(c, kFnVecPushHashedStr, {scratch_esp});
  }

  c = saved;
}

void f_00ABF760(::recomp::Ctx& c) {
  uint32_t refund_sett = 0;
  int32_t refund_men = 0;

  if (mfmtw::qol::GetConfig().pop_on_disband && c.ecx) {
    const uint32_t unit = SafeRd32(c.ecx);
    const uint32_t army = unit ? SafeRd32(unit + 0x284u) : 0;
    const uint32_t residence = army ? SafeRd32(army + kArmyResidence) : 0;
    const uint32_t army_fac = army ? SafeRd32(army + kArmyFaction) : 0;
    const int32_t soldiers = unit ? static_cast<int32_t>(SafeRd32(unit + kUnitSoldiers)) : 0;
    if (residence && army_fac && soldiers > 0) {
      const auto saved = c;
      const uint32_t get_sett = SafeRd32(SafeRd32(residence) + 0x20u);
      const uint32_t sett = get_sett
          ? static_cast<uint32_t>(recomp::CallGuest(c, get_sett, {}))
          : 0;
      c = saved;
      if (sett && SafeRd32(sett + kSettlementOwner) == army_fac) {
        refund_sett = sett;
        refund_men = soldiers;
      }
    }
  }

  f_00ABF760_lifted(c);

  if (refund_sett && refund_men > 0) {
    const auto saved = c;
    c.ecx = refund_sett;
    const uint32_t get_pop = SafeRd32(SafeRd32(refund_sett) + 0x88u);
    const int32_t cur_pop = get_pop
        ? static_cast<int32_t>(recomp::CallGuest(c, get_pop, {}))
        : 0;
    const int32_t new_pop = cur_pop + refund_men;
    c.ecx = refund_sett + 0x16F0u;
    recomp::CallGuest(c, kFnSetPopulation, {static_cast<uint32_t>(new_pop)});
    RefreshSettlementUi(c, refund_sett);
    mfmtw::qol::DiagLog("qol", "pop_on_disband sett=0x%08X +%d -> %d", refund_sett, refund_men,
                        new_pop);
    c = saved;
  }
}

// ---------------------------------------------------------------------------
// Ironcrown Extender: extended limits (religions, cultures, factions, event images, EDU)
// ---------------------------------------------------------------------------

void f_008E2ED0(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  f_008E2ED0_lifted(c);
  if (ret == 0x00411E0Cu && c.eax > 10u) {
    mfmtw::qol::DiagLog("extender", "allowing %u religions past stock 10-religion guard", c.eax);
    c.eax = 10u;
  }
}

void f_008BC120(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  if (ret == 0x008BD204u && SafeRd32(c.esp + 0x34u) > SafeRd32(kCultureCountVa)) {
    const auto saved = c;
    c.ecx = kCultureVecVa;
    recomp::CallGuest(c, 0x008BC5E0u, {saved.ecx});
    c = saved;
  }
  f_008BC120_lifted(c);
}

void f_008D2CB0(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  if (ret == 0x008D4A03u && SafeRd32(c.esp + 0x38u) > SafeRd32(kFactionCountVa)) {
    const auto saved = c;
    c.ecx = kFactionVecVa;
    recomp::CallGuest(c, 0x008D39A0u, {saved.ecx});
    c = saved;
  }
  f_008D2CB0_lifted(c);
}

void f_008D04F0(::recomp::Ctx& c) {
  ScopedLimitClamp clamp;
  f_008D04F0_lifted(c);
}

void f_008CFC40(::recomp::Ctx& c) {
  const uint32_t faction = SafeRd32(c.esp + 8u);
  uint32_t orig_fid = 0;
  uint32_t orig_cid = 0;
  bool patched_fid = false;
  bool patched_cid = false;
  if (faction && Mapped(faction + 0xB8u, 4)) {
    orig_fid = SafeRd32(faction + 0xB4u);
    orig_cid = SafeRd32(faction + 0xB8u);
    if (orig_fid >= 31u) {
      SafeWr32(faction + 0xB4u, 0u);
      patched_fid = true;
    }
    if (orig_cid >= 7u) {
      SafeWr32(faction + 0xB8u, 0u);
      patched_cid = true;
    }
  }
  f_008CFC40_lifted(c);
  if (patched_fid) SafeWr32(faction + 0xB4u, orig_fid);
  if (patched_cid) SafeWr32(faction + 0xB8u, orig_cid);
}

void f_00D60B80(::recomp::Ctx& c) {
  ScopedLimitUnclamp unclamp;
  const uint32_t ret = SafeRd32(c.esp);
  const uint32_t saved_esp = c.esp;
  const uint32_t name_ptr = SafeRd32(c.esp + 4u);
  f_00D60B80_lifted(c);
  const uint32_t f_count_lookup = SafeRd32(kFactionCountVa);
  g_last_faction_lookup_found =
      (c.eax < f_count_lookup) &&
      (c.eax != 0x1Fu || IsFaction31Name(name_ptr));

  if (ret == 0x008B579Fu) {
    // descr_character loader, faction list of an entry. 0x1F is both "not
    // found" (left to the stock error path) and faction 31.
    const bool not_found = (c.eax == 0x1Fu) && !IsFaction31Name(name_ptr);
    if (!not_found && c.eax >= kCtStockSlots) CtRedirectFactionSlot(c, c.eax);
    return;
  }

  if (ret == 0x008F27ADu || ret == 0x008F296Du) {
    // Any faction that exists: 0..30, 31 by name (0x1F is also "not found"),
    // and 32..63 (dropping those made every unit unowned for them).
    const bool is_hit = g_last_faction_lookup_found;
    if (is_hit && g_active_edu_entry && c.eax < 64u) {
      const uint32_t era = (ret == 0x008F27ADu) ? 3u : SafeRd32(saved_esp + 0x14u);
      RecordEduMask(g_active_edu_entry, era, 1ULL << c.eax);
      if (c.eax >= 31u) {
        c.eax = 0u;  // avoid 0x1F sentinel and shl %cl wraparound in EDU parser
      }
    }
  } else if (ret == 0x008A55AAu && g_in_edb_req_factions) {
    // Any faction that exists: 0..30, 31 by name (0x1F is also "not found"),
    // and 32..63 (dropping those made every unit unowned for them).
    const bool is_hit = g_last_faction_lookup_found;
    if (is_hit && c.eax < 64u) {
      g_edb_req_factions |= (1ULL << c.eax);
      if (c.eax >= 31u) c.eax = 0u;
    }
  } else if (ret == 0x00CA3F4Eu) {
    // Campaign preview faction blocks: the preview table now has 64 slots
    // (see CampSel below). 0x1F stays the "skip" sentinel, so faction 31
    // itself cannot be listed.
    if (!g_last_faction_lookup_found || c.eax == 0x1Fu || c.eax >= 64u) c.eax = 0x1Fu;
  } else if (ret == 0x00CA419Fu) {
    // Win-condition requirement bitmask only has 31 bits.
    if (!g_last_faction_lookup_found || c.eax >= 0x1Fu) c.eax = 0x1Fu;
  } else if (ret == 0x00CA4064u) {
    // descr_win_conditions.txt loop treats edi == 0x1F as end-of-loop. Faction
    // 31 (found) becomes 0x3F so parsing continues; 32..63 index the 64-slot
    // preview table directly (hook_00CA40B6).
    if (g_last_faction_lookup_found && (c.eax == 0x1Fu || c.eax >= 64u)) c.eax = 0x3Fu;
  }
}

void f_00D60BF0(::recomp::Ctx& c) {
  ScopedLimitUnclamp unclamp;
  const uint32_t ret = SafeRd32(c.esp);
  const uint32_t saved_esp = c.esp;
  const uint32_t name_ptr = SafeRd32(c.esp + 4u);
  f_00D60BF0_lifted(c);
  {
    const uint32_t c_count_all = SafeRd32(kCultureCountVa);
    bool found_culture = (c.eax < 7u) || (c.eax > 7u && c.eax < c_count_all);
    if (c.eax == 7u && c_count_all > 7u && name_ptr) {
      const uint32_t c_base = SafeRd32(kCultureVecVa);
      const std::string q = ReadGuestCString(name_ptr);
      const std::string c7 = ReadGuestCString(SafeRd32(c_base + 7u * kCultureStride + 4u));
      if (!q.empty() && EqIgnoreCase(q, c7)) found_culture = true;
    }
    g_last_culture_lookup_found = found_culture;
  }

  if (ret == 0x008F27BAu || ret == 0x008F2978u) {
    const uint32_t c_count = SafeRd32(kCultureCountVa);
    bool is_hit = (c.eax < 7u);
    if (c.eax == 7u && c_count > 7u && name_ptr) {
      const uint32_t c_base = SafeRd32(kCultureVecVa);
      const std::string q = ReadGuestCString(name_ptr);
      const std::string c7 = ReadGuestCString(SafeRd32(c_base + 7u * kCultureStride + 4u));
      if (!q.empty() && EqIgnoreCase(q, c7)) is_hit = true;
    }
    if (is_hit && g_active_edu_entry) {
      const uint32_t era = (ret == 0x008F27BAu) ? 3u : SafeRd32(saved_esp + 0x14u);
      RecordEduMask(g_active_edu_entry, era, ComputeCultureFactionMask(c.eax));
      if (c.eax >= 7u) {
        c.eax = 0u;  // avoid 7 sentinel in EDU parser
      }
    }
  } else if (ret == 0x008A55BFu && g_in_edb_req_factions) {
    const uint32_t c_count = SafeRd32(kCultureCountVa);
    bool is_hit = (c.eax < 7u);
    if (c.eax == 7u && c_count > 7u && name_ptr) {
      const uint32_t c_base = SafeRd32(kCultureVecVa);
      const std::string q = ReadGuestCString(name_ptr);
      const std::string c7 = ReadGuestCString(SafeRd32(c_base + 7u * kCultureStride + 4u));
      if (!q.empty() && EqIgnoreCase(q, c7)) is_hit = true;
    }
    if (is_hit && c.eax < 32u) {
      g_edb_req_cultures |= (1u << c.eax);
      if (c.eax >= 7u) c.eax = 0u;
    }
  }
}

void f_00D48090(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  const uint32_t out_ptr = c.ecx;
  const uint32_t n = SafeRd32(kFactionCountVa);
  const uint64_t full_mask = (n >= 64u) ? ~0ULL : ((1ULL << n) - 1ULL);
  if (g_active_edu_entry && (ret == 0x008F28E4u || ret == 0x008F2AB9u)) {
    const uint32_t era = (ret == 0x008F28E4u) ? 3u : SafeRd32(c.esp + 0x10u);
    SetEduMask(g_active_edu_entry, era, full_mask);
  } else if (g_in_edb_req_factions && (ret == 0x008A54E4u || ret == 0x008A5592u)) {
    g_edb_req_factions |= full_mask;
  }
  if (n >= 32u) {
    SafeWr32(out_ptr, 0xFFFFFFFFu);
    c.eax = out_ptr;
    c.esp += 4u;
    return;
  }
  f_00D48090_lifted(c);
}

void f_008EEED0(::recomp::Ctx& c) {
  const uint32_t edu = c.ecx;
  const uint32_t faction_id = SafeRd32(c.esp + 4u);
  const uint32_t era = SafeRd32(c.esp + 8u);
  if (edu && era <= 3u) {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    if (auto it = g_edu_ownership.find(edu); it != g_edu_ownership.end()) {
      const bool owned = faction_id < 64u && ((it->second[era] >> faction_id) & 1ULL) != 0;
      c.eax = owned ? 1u : 0u;
      c.esp += 12u;  // __thiscall ret 8
      return;
    }
  }
  f_008EEED0_lifted(c);
}

void f_008EEF20(::recomp::Ctx& c) {
  const uint32_t edu = c.ecx;
  const uint32_t faction_id = SafeRd32(c.esp + 4u);
  if (edu) {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    if (auto it = g_edu_ownership.find(edu); it != g_edu_ownership.end()) {
      const uint32_t era_begin = SafeRd32(edu + 0x388u);
      const uint32_t era_end = SafeRd32(edu + 0x38Cu);
      const uint32_t n_eras = (era_begin && era_end > era_begin)
                                  ? std::min<uint32_t>((era_end - era_begin) / 4u, 3u)
                                  : 0u;
      if (faction_id < 64u) {
        for (uint32_t e = 0; e < n_eras; ++e) {
          if (((it->second[e] >> faction_id) & 1ULL) != 0) {
            c.eax = e;
            c.esp += 8u;  // __thiscall ret 4
            return;
          }
        }
        if (((it->second[3] >> faction_id) & 1ULL) != 0) {
          c.eax = 3u;
          c.esp += 8u;
          return;
        }
      }
      c.eax = 0xFFFFFFFFu;
      c.esp += 8u;
      return;
    }
  }
  f_008EEF20_lifted(c);
}

void f_00408130(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  if (ret == 0x008EFC4Fu && SafeRd32(c.esp + 12u) == kStockEduCap) {
    SafeWr32(c.esp + 12u, kMaxEduEntries);
  }
  f_00408130_lifted(c);
}

void f_008EC9E0(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  if (ret == 0x008EFCCBu && SafeRd32(c.esp + 12u) == kStockEduCap) {
    SafeWr32(c.esp + 12u, kMaxEduEntries);
  }
  f_008EC9E0_lifted(c);
}

void f_008F32E0(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t lexer = SafeRd32(c.esp + 4u);
  if (!db || !lexer) {
    c.eax = 0u;
    c.esp += 12u;
    return;
  }
  const auto saved = c;
  const uint32_t scratch = c.esp - 0x20u;
  c.esp = scratch;

  bool ok = true;
  while (SafeRd32(lexer + 0x10u) < SafeRd32(lexer + 0x08u)) {
    const uint32_t idx = SafeRd32(db + 0x79954u);
    if (idx >= kMaxEduEntries) {
      mfmtw::qol::DiagLog("extender", "EDU max records (%u) exceeded", kMaxEduEntries);
      ok = false;
      break;
    }
    const uint32_t entry = EnsureEduEntrySlot(c, db, idx);
    if (!entry) {
      ok = false;
      break;
    }
    SafeWr32(db + 0x79954u, idx + 1u);

    c.ecx = entry;
    recomp::CallGuest(c, 0x008EFD50u, {lexer});
    if ((c.eax & 0xFFu) == 0) {
      ok = false;
      break;
    }

    const uint32_t name_ptr = SafeRd32(entry);
    SafeWr32(scratch, name_ptr);
    c.ecx = db + 0x79958u;
    recomp::CallGuest(c, 0x00438130u, {scratch});
    if (c.eax != 0 && SafeRd8(scratch) != 0) {
      const std::string uname = ReadGuestCString(name_ptr);
      mfmtw::qol::DiagLog("extender", "duplicate EDU unit '%s' at index %u", uname.c_str(), idx);
      ok = false;
      break;
    }

    SafeWr32(scratch + 4u, idx);
    SafeWr32(scratch + 8u, name_ptr);
    c.ecx = db + 0x79958u;
    recomp::CallGuest(c, 0x00437BD0u, {scratch + 8u, scratch + 4u});
  }

  mfmtw::qol::DiagLog("extender", "EDU loaded %u units (ok=%d)", SafeRd32(db + 0x79954u), ok ? 1 : 0);
  c = saved;
  c.eax = ok ? 1u : 0u;
  c.esp += 12u;  // __thiscall ret 8
}

void f_008ECEA0(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t count = SafeRd32(db + 0x79954u);
  const auto saved = c;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t entry = EduEntryAddr(db, i);
    if (!entry) break;
    const uint32_t edi = entry + 0x110u;  // db + 0x114 + i * 0x3E4
    recomp::CallGuest(c, 0x00A01410u, {edi - 0xCu});
    const int32_t idx = static_cast<int32_t>(c.eax);
    if (idx == -1) {
      SafeWr32(edi, 0u);
      SafeWr32(edi - 4u, 0xFFFFu);
    } else {
      recomp::CallGuest(c, 0x00A013F0u, {static_cast<uint32_t>(idx)});
      SafeWr32(edi, c.eax);
      SafeWr32(edi - 4u, static_cast<uint32_t>(idx));
    }
    const uint32_t sub_count = SafeRd32(edi + 0xECu);
    for (uint32_t j = 0; j < sub_count; ++j) {
      const uint32_t esi = edi + 0xBCu + j * 0x14u;
      recomp::CallGuest(c, 0x00A01410u, {esi - 0xCu});
      const int32_t sidx = static_cast<int32_t>(c.eax);
      if (sidx == -1) {
        SafeWr32(esi, 0u);
        SafeWr32(esi - 4u, 0xFFFFu);
      } else {
        recomp::CallGuest(c, 0x00A013F0u, {static_cast<uint32_t>(sidx)});
        SafeWr32(esi, c.eax);
        SafeWr32(esi - 4u, static_cast<uint32_t>(sidx));
      }
    }
  }
  c = saved;
  c.eax = 1u;
  c.esp += 4u;
}

void f_008ECF80(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t count = SafeRd32(db + 0x79954u);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t entry = EduEntryAddr(db, i);
    if (!entry) break;
    const uint32_t edx = entry + 0x1FCu;  // db + 0x200 + i * 0x3E4
    SafeWr32(edx - 0xECu, 0u);
    SafeWr32(edx - 0xF0u, 0xFFFFFFFFu);
    const uint32_t sub_count = SafeRd32(edx);
    for (uint32_t j = 0; j < sub_count; ++j) {
      const uint32_t slot = edx - 0x34u + j * 0x14u;
      SafeWr32(slot + 4u, 0u);
      SafeWr32(slot, 0xFFFFFFFFu);
    }
  }
  c.esp += 4u;
}

void f_008ED0D0(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t count = SafeRd32(db + 0x79954u);
  const uint32_t query = SafeRd32(c.esp + 4u);
  const uint32_t q_str = query ? SafeRd32(query) : 0u;
  const uint32_t q_hash = query ? SafeRd32(query + 4u) : 0u;
  const std::string q_s = ReadGuestCString(q_str);
  uint32_t found = 0xFFFFFFFFu;
  if (!q_s.empty()) {
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t entry = EduEntryAddr(db, i);
      if (!entry) break;
      const uint32_t e_str = SafeRd32(entry);
      if (!e_str || SafeRd8(e_str) == 0) continue;
      if (SafeRd32(entry + 4u) != q_hash) continue;
      if (ReadGuestCString(e_str) == q_s) {
        found = i;
        break;
      }
    }
  }
  c.eax = found;
  c.esp += 8u;  // __thiscall ret 4
}

void f_008ED140(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t faction_id = SafeRd32(c.esp + 4u);
  const uint32_t count = SafeRd32(db + 0x79954u);
  bool any = false;
  if (faction_id < 64u) {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t entry = EduEntryAddr(db, i);
      if (!entry) break;
      if ((SafeRd8(entry + 0x3AFu) & 0x40u) == 0) continue;
      uint64_t mask = SafeRd32(entry + 0x380u);
      if (auto it = g_edu_ownership.find(entry); it != g_edu_ownership.end()) {
        mask = it->second[3];
      }
      if (((mask >> faction_id) & 1ULL) != 0) {
        any = true;
        break;
      }
    }
  }
  c.eax = any ? 1u : 0u;
  c.esp += 8u;  // __thiscall ret 4
}

void f_008EEF80(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t count = SafeRd32(db + 0x79954u);
  const auto saved = c;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t entry = EduEntryAddr(db, i);
    if (!entry) break;
    c.ecx = entry;
    recomp::CallGuest(c, 0x008EBC00u, {});
  }
  c = saved;
  SafeWr32(db + 0x79954u, 0u);  // let lifted clear hash/enums tables cleanly
  f_008EEF80_lifted(c);
}

void f_008EF050(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  if (!db) {
    c.eax = 0u;
    c.esp += 4u;
    return;
  }
  const auto saved = c;
  const uint32_t scratch = c.esp - 0x40u;
  c.esp = scratch;

  // Open data/export_descr_unit.txt into lexer (scratch+0x00..0x24, size >= 0x20).
  const uint32_t str_obj = scratch + 0x28u;
  const uint32_t lexer = scratch;
  SafeWr32(str_obj, 0u);
  SafeWr32(str_obj + 4u, 0u);
  recomp::CallGuest(c, 0x0041C020u, {0x01335194u});  // "data/export_descr_unit.txt"
  c.ecx = str_obj;
  recomp::CallGuest(c, 0x00F01EB0u, {c.eax});
  SafeWr32(lexer, 0u);
  c.ecx = lexer;
  recomp::CallGuest(c, 0x00D4A4D0u, {str_obj, 0u});
  c.ecx = str_obj;
  recomp::CallGuest(c, 0x00F00400u, {});

  SafeWr32(db + 0x7A938u, 0u);
  const uint32_t vtbl = SafeRd32(db);
  c.ecx = db;
  recomp::CallGuest(c, SafeRd32(vtbl + 4u), {});     // clear()
  c.ecx = db;
  recomp::CallGuest(c, SafeRd32(vtbl + 0x14u), {lexer, 0u});  // load_units()
  if ((c.eax & 0xFFu) == 0) {
    c.ecx = lexer;
    recomp::CallGuest(c, 0x00D45E90u, {});
    c = saved;
    c.eax = 0u;
    c.esp += 4u;
    return;
  }

  for (uint32_t k = 0; k < 6u; ++k) {
    recomp::Wr16(0x0193D4E4u + k * 2u, 0u);
    recomp::Wr16(0x0193D4F0u + k * 2u, 0xFFFFu);
  }

  const uint32_t count = SafeRd32(db + 0x79954u);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t entry = EduEntryAddr(db, i);
    if (!entry) break;
    const uint32_t cat = SafeRd32(entry + 0x3Cu);
    const uint16_t men = SafeRd16(entry + 0xCEu);
    if (cat < 6u) {
      if (men > recomp::Rd16(0x0193D4E4u + cat * 2u)) recomp::Wr16(0x0193D4E4u + cat * 2u, men);
      if (men < recomp::Rd16(0x0193D4F0u + cat * 2u)) recomp::Wr16(0x0193D4F0u + cat * 2u, men);
    }
    c.ecx = entry;
    recomp::CallGuest(c, 0x008EE080u, {});
    recomp::CallGuest(c, 0x00F1EBC0u, {SafeRd32(db + 0x7A938u), c.eax});
    SafeWr32(db + 0x7A938u, c.eax);
  }

  const uint32_t f_count = SafeRd32(kFactionCountVa);
  for (uint32_t f = 0; f < f_count; ++f) {
    uint32_t era_mask = 0;
    if (f < 64u) {
      std::lock_guard<std::mutex> lock(g_extender_mutex);
      for (uint32_t i = 0; i < count; ++i) {
        const uint32_t entry = EduEntryAddr(db, i);
        if (!entry) break;
        const uint32_t era_begin = SafeRd32(entry + 0x388u);
        const uint32_t era_end = SafeRd32(entry + 0x38Cu);
        const uint32_t n_eras = (era_begin && era_end > era_begin)
                                    ? std::min<uint32_t>((era_end - era_begin) / 4u, 4u)
                                    : 0u;
        auto it = g_edu_ownership.find(entry);
        for (uint32_t e = 0; e < n_eras; ++e) {
          uint64_t mask = SafeRd32(era_begin + e * 4u);
          if (it != g_edu_ownership.end() && e < 4u) mask = it->second[e];
          if (((mask >> f) & 1ULL) != 0) era_mask |= (1u << e);
        }
      }
    }
    recomp::CallGuest(c, 0x008D1ED0u, {f});
    const uint32_t fac = c.eax;
    if (fac && SafeRd8(fac + 0xBCu) != 0) {
      for (uint32_t e = 0; e < 4u; ++e) {
        if ((era_mask & (1u << e)) == 0) {
          SafeWr32(fac + 0xC0u, SafeRd32(fac + 0xC0u) & ~(1u << e));
        }
      }
    }
  }

  const uint32_t anim_mgr = SafeRd32(0x016A0B98u);
  if (anim_mgr) {
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t entry = EduEntryAddr(db, i);
      if (!entry) break;
      c.ecx = anim_mgr + 0x84u;
      recomp::CallGuest(c, 0x010E8EE0u, {SafeRd32(entry + 0x104u)});
    }
  }

  c.ecx = lexer;
  recomp::CallGuest(c, 0x00D45E90u, {});
  c = saved;
  c.eax = 1u;
  c.esp += 4u;
}

void f_008A4570(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t count = SafeRd32(db + 0x200u);
  if (count <= kStockHiddenResCap || db != kHiddenResDbVa) {
    f_008A4570_lifted(c);
    return;
  }
  const uint32_t query = SafeRd32(c.esp + 4u);
  const uint32_t q_str = query ? SafeRd32(query) : 0u;
  const uint32_t q_hash = query ? SafeRd32(query + 4u) : 0u;
  const std::string q_s = ReadGuestCString(q_str);
  uint32_t found = 0xFFFFFFFFu;
  if (!q_s.empty()) {
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t slot = (i < kStockHiddenResCap)
                                ? (db + i * 8u)
                                : (g_extra_hidden_res_base + (i - kStockHiddenResCap) * 8u);
      const uint32_t s_ptr = SafeRd32(slot);
      if (!s_ptr || SafeRd32(slot + 4u) != q_hash) continue;
      if (ReadGuestCString(s_ptr) == q_s) {
        found = i;
        break;
      }
    }
  }
  c.eax = found;
  c.esp += 8u;  // __thiscall ret 4
}

void f_008A45E0(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t idx = SafeRd32(c.esp + 4u);
  const uint32_t count = SafeRd32(db + 0x200u);
  if (db == kHiddenResDbVa && idx >= kStockHiddenResCap && idx < count &&
      g_extra_hidden_res_base) {
    c.eax = g_extra_hidden_res_base + (idx - kStockHiddenResCap) * 8u;
    c.esp += 8u;  // __thiscall ret 4
    return;
  }
  f_008A45E0_lifted(c);
}

// Building database clear: its string loop walks the hidden-resource count over
// the 64 inline slots only, so past 64 it would run into +0x200 (the count) and
// the fields after it. Free the extra names here and hand it 64.
void f_008AB900(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t count = SafeRd32(db + 0x200u);
  if (db == kHiddenResDbVa && count > kStockHiddenResCap) {
    if (g_extra_hidden_res_base) {
      const recomp::Ctx saved = c;
      for (uint32_t i = kStockHiddenResCap; i < count; ++i) {
        const uint32_t slot = g_extra_hidden_res_base + (i - kStockHiddenResCap) * 8u;
        c.ecx = slot;
        recomp::CallGuest(c, 0x00D45D50u, {});
        SafeWr32(slot, 0u);
        SafeWr32(slot + 4u, 0u);
      }
      c = saved;
    }
    SafeWr32(db + 0x200u, kStockHiddenResCap);
  }
  f_008AB900_lifted(c);
}

// Building level pictures and names (008A6630, thiscall(.., .., L, mask)
// with L = level + 8). A level keeps three faction tables of 31 slots at
// L+0, L+0x7C and L+0xF8, and three culture tables of 7 slots (8 bytes
// each) plus a default at level+0x17C, +0x1BC and +0x1FC. The loader walks
// one pointer per faction (+4) and one per culture (+8) over those tables,
// so with more factions or cultures it wrote into the next table, and the
// readers (005FC900..005FCC13) read garbage for culture >= 7 or faction
// >= 31 (TE: nordic/breton/heretic building pictures crashed the UI).
// Factions >= 31 and cultures >= 7 get side blocks that keep the table
// spacing the loader's code hardcodes, keyed by L; the stock tables and
// indices are unchanged.
namespace bl_ext {
constexpr uint32_t kFacStock = 31u, kFacPerBlock = 31u, kFacTblGap = 0x7Cu;
constexpr uint32_t kCulStock = 7u, kCulPerBlock = 8u, kCulTblGap = 0x40u;
constexpr uint32_t kMaxBlocks = 4u;
struct Ext {
  uint32_t fac[kMaxBlocks] = {};
  uint32_t cul[kMaxBlocks] = {};
};
std::mutex g_mu;
std::unordered_map<uint32_t, Ext> g_ext;

uint32_t Block(uint32_t L, bool cul, uint32_t idx, bool create) {
  if (idx >= kMaxBlocks) return 0;
  std::lock_guard<std::mutex> lk(g_mu);
  auto it = g_ext.find(L);
  if (it == g_ext.end()) {
    if (!create) return 0;
    it = g_ext.emplace(L, Ext{}).first;
  }
  uint32_t& b = cul ? it->second.cul[idx] : it->second.fac[idx];
  if (!b && create) {
    const uint32_t size = cul ? 3u * kCulTblGap : 3u * kFacTblGap;
    b = static_cast<uint32_t>(recomp::HeapAllocProcess(size, true));
  }
  return b;
}

// Address of faction slot f (>= 31) in table t (0..2), or 0.
uint32_t FacSlot(uint32_t L, uint32_t t, uint32_t f, bool create) {
  const uint32_t r = f - kFacStock;
  const uint32_t b = Block(L, false, r / kFacPerBlock, create);
  return b ? b + t * kFacTblGap + (r % kFacPerBlock) * 4u : 0u;
}

uint32_t CulSlot(uint32_t L, uint32_t t, uint32_t cu, bool create) {
  const uint32_t r = cu - kCulStock;
  const uint32_t b = Block(L, true, r / kCulPerBlock, create);
  return b ? b + t * kCulTblGap + (r % kCulPerBlock) * 8u : 0u;
}

std::atomic<uint32_t> g_miss_logs{0};

// Write target when side storage cannot be had, so the loader never
// overwrites a stock slot (the tables there are 0xC0 / 0x174 bytes).
uint32_t Scratch() {
  static const uint32_t s = static_cast<uint32_t>(recomp::HeapAllocProcess(0x400u, true));
  return s;
}

// Reader: eax = table entry for index eax of level `level`.
void ReadFac(::recomp::Ctx& c, uint32_t level, uint32_t t) {
  const uint32_t f = static_cast<uint32_t>(c.eax);
  const uint32_t L = level + 8u;
  if (f < kFacStock) { c.eax = SafeRd32(L + t * kFacTblGap + f * 4u); return; }
  uint32_t slot = FacSlot(L, t, f, false);
  if (!slot) {
    if (g_miss_logs.fetch_add(1) < 4u)
      mfmtw::qol::DiagLog("extender", "building level %08X: no faction %u name, using faction 0",
                          level, f);
    slot = L + t * kFacTblGap;
  }
  c.eax = SafeRd32(slot);
}

void ReadCul(::recomp::Ctx& c, uint32_t level, uint32_t tbl_off) {
  const uint32_t cu = static_cast<uint32_t>(c.eax);
  if (cu < kCulStock) { c.eax = SafeRd32(level + tbl_off + cu * 8u); return; }
  const uint32_t t = (tbl_off - 0x17Cu) / kCulTblGap;
  const uint32_t slot = CulSlot(level + 8u, t, cu, false);
  // 0 makes the caller use the table's default picture.
  c.eax = slot ? SafeRd32(slot) : 0u;
}
}  // namespace bl_ext

void f_008A6630(::recomp::Ctx& c) {
  // The side blocks take every faction and culture past the stock tables.
  ScopedLimitUnclamp unclamp;
  f_008A6630_lifted(c);
}

// 008A6D1D add ebx,4: next faction's slot pointer (edi = next faction).
void hook_008A6D1D(::recomp::Ctx& c) {
  const uint32_t f = static_cast<uint32_t>(c.edi);
  if (f < bl_ext::kFacStock) { c.ebx = static_cast<uint32_t>(c.ebx) + 4u; return; }
  const uint32_t L = SafeRd32(static_cast<uint32_t>(c.esp) + 0x1C4u);
  // ebx addresses table 2; tables 0 and 1 sit at -0xF8 and -0x7C.
  const uint32_t slot0 = bl_ext::FacSlot(L, 0u, f, true);
  c.ebx = (slot0 ? slot0 : bl_ext::Scratch()) + 2u * bl_ext::kFacTblGap;
}

// 008A74BC add [esp+20h],8: next culture's slot pointer ([esp+24h] = this culture).
void hook_008A74BC(::recomp::Ctx& c) {
  const uint32_t esp = static_cast<uint32_t>(c.esp);
  const uint32_t next = SafeRd32(esp + 0x24u) + 1u;
  const uint32_t cur = SafeRd32(esp + 0x20u);
  if (next < bl_ext::kCulStock) { SafeWr32(esp + 0x20u, cur + 8u); return; }
  const uint32_t L = SafeRd32(esp + 0x1C4u);
  // The pointer addresses table 1; tables 0 and 2 sit at -0x40 and +0x40.
  const uint32_t slot0 = bl_ext::CulSlot(L, 0u, next, true);
  SafeWr32(esp + 0x20u, (slot0 ? slot0 : bl_ext::Scratch()) + bl_ext::kCulTblGap);
}

void hook_005FC90D(::recomp::Ctx& c) { bl_ext::ReadCul(c, static_cast<uint32_t>(c.esi), 0x17Cu); }
void hook_005FC93D(::recomp::Ctx& c) { bl_ext::ReadCul(c, static_cast<uint32_t>(c.esi), 0x1BCu); }
void hook_005FC96D(::recomp::Ctx& c) { bl_ext::ReadCul(c, static_cast<uint32_t>(c.esi), 0x1FCu); }
void hook_005FCA2D(::recomp::Ctx& c) { bl_ext::ReadCul(c, static_cast<uint32_t>(c.esi), 0x17Cu); }
void hook_005FCB93(::recomp::Ctx& c) { bl_ext::ReadCul(c, static_cast<uint32_t>(c.esi), 0x17Cu); }
void hook_005FCBD3(::recomp::Ctx& c) { bl_ext::ReadCul(c, static_cast<uint32_t>(c.esi), 0x1BCu); }
void hook_005FCC13(::recomp::Ctx& c) { bl_ext::ReadCul(c, static_cast<uint32_t>(c.esi), 0x1FCu); }
void hook_005FC994(::recomp::Ctx& c) { bl_ext::ReadFac(c, static_cast<uint32_t>(c.ecx), 0u); }
void hook_005FC9A4(::recomp::Ctx& c) { bl_ext::ReadFac(c, static_cast<uint32_t>(c.ecx), 1u); }
void hook_005FC9B4(::recomp::Ctx& c) { bl_ext::ReadFac(c, static_cast<uint32_t>(c.ecx), 2u); }
void hook_005FCA54(::recomp::Ctx& c) { bl_ext::ReadFac(c, static_cast<uint32_t>(c.ecx), 0u); }
void hook_005FCA64(::recomp::Ctx& c) { bl_ext::ReadFac(c, static_cast<uint32_t>(c.ecx), 1u); }

void BlReadFacFromArr(::recomp::Ctx& c, uint32_t level_va, uint32_t fid, uint32_t t, uint32_t ret_bytes) {
  c.eax = fid;
  bl_ext::ReadFac(c, level_va, t);
  c.esp += ret_bytes;
}
void f_005FCD60(::recomp::Ctx& c) {
  const uint32_t lvl = SafeRd32(c.esp + 4u);
  const uint32_t fid = SafeRd32(c.esp + 8u);
  const uint32_t base = SafeRd32(c.ecx + 0x88u);
  BlReadFacFromArr(c, base + lvl * 0x26Cu, fid, 0u, 12u);
}
void f_005FCDD0(::recomp::Ctx& c) {
  const uint32_t lvl = SafeRd32(c.esp + 4u);
  const uint32_t fid = SafeRd32(c.esp + 8u);
  const uint32_t base = SafeRd32(c.ecx + 0x88u);
  BlReadFacFromArr(c, base + lvl * 0x26Cu, fid, 1u, 12u);
}
void f_005FCE00(::recomp::Ctx& c) {
  const uint32_t lvl = SafeRd32(c.esp + 4u);
  const uint32_t fid = SafeRd32(c.esp + 8u);
  const uint32_t base = SafeRd32(c.ecx + 0x88u);
  BlReadFacFromArr(c, base + lvl * 0x26Cu, fid, 2u, 12u);
}
void f_005FCD90(::recomp::Ctx& c) {
  const uint32_t chain = SafeRd32(c.esp + 4u);
  const uint32_t lvl = SafeRd32(c.esp + 8u);
  const uint32_t fid = SafeRd32(c.esp + 12u);
  const uint32_t chains = SafeRd32(c.ecx + 0x94u);
  const uint32_t levels = SafeRd32(chains + chain * 40u + 0x1Cu);
  BlReadFacFromArr(c, levels + lvl * 0x25Cu, fid, 0u, 16u);
}
void f_005FCE30(::recomp::Ctx& c) {
  const uint32_t chain = SafeRd32(c.esp + 4u);
  const uint32_t lvl = SafeRd32(c.esp + 8u);
  const uint32_t fid = SafeRd32(c.esp + 12u);
  const uint32_t chains = SafeRd32(c.ecx + 0x94u);
  const uint32_t levels = SafeRd32(chains + chain * 40u + 0x1Cu);
  BlReadFacFromArr(c, levels + lvl * 0x25Cu, fid, 1u, 16u);
}

thread_local std::vector<std::string> g_building_levels;

std::string ReadGuestCStr(uint32_t va, size_t max_len = 512) {
  std::string out;
  if (!va) return out;
  for (size_t i = 0; i < max_len; ++i) {
    const uint8_t ch = SafeRd8(va + static_cast<uint32_t>(i));
    if (ch == 0) break;
    out.push_back(static_cast<char>(ch));
  }
  return out;
}

void f_008ABDB0(::recomp::Ctx& c) {
  ScopedLimitClamp clamp;
  auto prev_levels = std::move(g_building_levels);
  g_building_levels.clear();
  f_008ABDB0_lifted(c);
  g_building_levels = std::move(prev_levels);
}

void f_00D49160(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  if (ret != 0x008AC1A1u) {
    f_00D49160_lifted(c);
    return;
  }
  const uint32_t lexer = c.ecx;
  const uint32_t building = c.esi;
  const uint32_t saved_ebx = c.ebx;
  const uint32_t saved_esi = c.esi;
  const uint32_t saved_edi = c.edi;
  const uint32_t saved_ebp = c.ebp;

  f_00D49160_lifted(c);
  if (static_cast<int32_t>(c.eax) <= 0) {
    c.ebx = saved_ebx;
    c.esi = saved_esi;
    c.edi = saved_edi;
    c.ebp = saved_ebp;
    return;
  }

  g_building_levels.clear();
  while (static_cast<int32_t>(c.eax) > 0 && g_building_levels.size() < 256u) {
    c.ecx = lexer;
    const uint32_t tok = recomp::CallGuest(c, 0x00D493C0u, {});
    g_building_levels.push_back(ReadGuestCStr(tok));
    c.ecx = lexer;
    recomp::CallGuest(c, 0x00D48F40u, {});
    c.ecx = lexer;
    c.esp -= 4u;
    SafeWr32(c.esp, 0u);
    f_00D49160_lifted(c);
  }

  SafeWr32(building + 0x90u, static_cast<uint32_t>(g_building_levels.size()));
  if (g_building_levels.size() >= 10u) {
    static int logged = 0;
    if (++logged <= 8) {
      mfmtw::qol::DiagLog("extender", "building levels line loaded %zu levels",
                          g_building_levels.size());
    }
  }

  c.ebx = saved_ebx;
  c.esi = saved_esi;
  c.edi = saved_edi;
  c.ebp = saved_ebp;
  c.eax = 0u;  // Skip 10-slot stack loop; L_008AC1EE advances line and allocates [esi+0x90].
}

void f_00D45D90(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  // 008B4E90 reads card/portrait strings of entry `faction` of type
  // g_ct_string_type; entries 31.. are in the side storage.
  if (g_ct_string_type >= 0 && (ret == 0x008B5030u || ret == 0x008B503Fu ||
                                ret == 0x008B50B4u || ret == 0x008B50C3u)) {
    const uint32_t t = static_cast<uint32_t>(g_ct_string_type);
    const uint32_t src = SafeRd32(c.esp + 4u);
    const uint32_t first = CtType(t) + kCtEntriesOff;
    if (src >= first) {
      const uint32_t index = (src - first) / kCtEntryStride;
      const uint32_t off = (src - first) % kCtEntryStride;
      if (index >= kCtStockSlots) {
        const uint32_t e = CtEntry(t, index);
        if (!e && !g_ct_empty_string) {
          g_ct_empty_string = static_cast<uint32_t>(recomp::HeapAllocProcess(8u, true));
        }
        SafeWr32(c.esp + 4u, e ? e + off : g_ct_empty_string);
      }
    }
  }
  if (ret != 0x008AC2A0u || g_building_levels.empty()) {
    f_00D45D90_lifted(c);
    return;
  }
  const uint32_t dst = c.ecx;
  const uint32_t idx = c.ebp;
  const uint32_t saved_esp = c.esp;
  const uint32_t saved_ebx = c.ebx;
  const uint32_t saved_esi = c.esi;
  const uint32_t saved_edi = c.edi;
  const uint32_t saved_ebp = c.ebp;

  if (idx < g_building_levels.size()) {
    GuestStr name(g_building_levels[idx]);
    c.ecx = dst;
    recomp::CallGuest(c, 0x00D47330u, {name.addr()});
  }

  c.ebx = saved_ebx;
  c.esi = saved_esi;
  c.edi = saved_edi;
  c.ebp = saved_ebp;
  c.esp = saved_esp + 8u;  // __thiscall ret 4
  c.eax = dst;
}

void f_00D45D40(::recomp::Ctx& c) {
  f_00D45D40_lifted(c);
}

void f_008A54B0(::recomp::Ctx& c) {
  ScopedLimitUnclamp unclamp;
  const bool prev_in = g_in_edb_req_factions;
  const uint64_t prev_f = g_edb_req_factions;
  const uint32_t prev_c = g_edb_req_cultures;
  g_in_edb_req_factions = true;
  g_edb_req_factions = 0;
  g_edb_req_cultures = 0;
  f_008A54B0_lifted(c);
  g_in_edb_req_factions = prev_in;
  g_edb_req_factions = prev_f;
  g_edb_req_cultures = prev_c;
}

void f_00609B50(::recomp::Ctx& c) {
  ScopedLimitUnclamp unclamp;
  const uint32_t ret = SafeRd32(c.esp);
  const uint32_t cond = c.ecx;
  const bool invert = SafeRd8(c.esp + 12u) != 0;
  const bool from_edb = (ret == 0x008A5626u && g_in_edb_req_factions);
  const uint64_t req_f = g_edb_req_factions;
  const uint32_t req_c = g_edb_req_cultures;
  f_00609B50_lifted(c);
  if (from_edb && cond) {
    uint64_t mask = req_f;
    const uint32_t c_count = std::min<uint32_t>(SafeRd32(kCultureCountVa), 32u);
    for (uint32_t cid = 0; cid < c_count; ++cid) {
      if ((req_c & (1u << cid)) != 0) mask |= ComputeCultureFactionMask(cid);
    }
    if (invert) {
      const uint32_t n = SafeRd32(kFactionCountVa);
      const uint64_t all = (n >= 64u) ? ~0ULL : ((1ULL << n) - 1ULL);
      mask = all & ~mask;
    }
    {
      std::lock_guard<std::mutex> lock(g_extender_mutex);
      g_req_factions_masks[cond] = mask;
    }
    SafeWr32(cond + 4u, static_cast<uint32_t>(mask & 0xFFFFFFFFu));
  }
}

void f_00609B30(::recomp::Ctx& c) {
  const uint32_t cond = c.ecx;
  if (cond) {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    if (auto it = g_req_factions_masks.find(cond); it != g_req_factions_masks.end()) {
      const uint32_t fid = SafeRd32(c.esp + 4u);
      c.eax = (fid < 64u && ((it->second >> fid) & 1ULL) != 0) ? 1u : 0u;
      c.esp += 8u;  // __thiscall ret 4
      return;
    }
  }
  f_00609B30_lifted(c);
}

void f_00609BE0(::recomp::Ctx& c) {
  const uint32_t cond = c.ecx;
  const uint32_t arg = SafeRd32(c.esp + 4u);
  if (cond && arg) {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    if (auto it = g_req_factions_masks.find(cond); it != g_req_factions_masks.end()) {
      const uint32_t fid = SafeRd32(arg + 8u);
      c.eax = (fid < 64u && ((it->second >> fid) & 1ULL) != 0) ? 1u : 0u;
      c.esp += 8u;  // __thiscall ret 4
      return;
    }
  }
  f_00609BE0_lifted(c);
}

void f_00609C00(::recomp::Ctx& c) {
  const uint32_t cond = c.ecx;
  const uint32_t arg = SafeRd32(c.esp + 4u);
  if (cond && arg) {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    if (auto it = g_req_factions_masks.find(cond); it != g_req_factions_masks.end()) {
      const uint32_t fid = SafeRd32(arg + 12u);
      c.eax = (fid < 64u && ((it->second >> fid) & 1ULL) != 0) ? 1u : 0u;
      c.esp += 8u;  // __thiscall ret 4
      return;
    }
  }
  f_00609C00_lifted(c);
}

void f_008AAE00(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t lexer = SafeRd32(c.esp + 4u);
  const uint32_t chain = SafeRd32(c.esp + 8u);
  const uint32_t parent_building = SafeRd32(c.esp + 12u);
  if (!db || !lexer || !chain || !parent_building) {
    c.eax = 0u;
    c.esp += 16u;
    return;
  }

  const auto saved = c;
  const uint32_t scratch = c.esp - 0x40u;
  c.esp = scratch;

  const uint32_t expected_name = SafeRd32(chain + 0x14u);
  c.ecx = lexer;
  recomp::CallGuest(c, 0x00D491B0u, {expected_name});
  if ((c.eax & 0xFFu) == 0) {
    c.ecx = lexer;
    const uint32_t tok = recomp::CallGuest(c, 0x00D493C0u, {});
    c.ecx = db;
    recomp::CallGuest(c, 0x008A3980u, {lexer, 0x0132D6D4u, expected_name, tok});
    c = saved;
    c.eax = 0u;
    c.esp += 16u;
    return;
  }
  c.ecx = lexer;
  recomp::CallGuest(c, 0x00D48FA0u, {});

  c.ecx = db;
  recomp::CallGuest(c, 0x008A3B70u, {lexer});
  if ((c.eax & 0xFFu) == 0) {
    c = saved;
    c.eax = 0u;
    c.esp += 16u;
    return;
  }

  c.ecx = lexer;
  recomp::CallGuest(c, 0x00D491B0u, {0x012F0430u});  // "requires"
  if ((c.eax & 0xFFu) != 0) {
    c.ecx = lexer;
    recomp::CallGuest(c, 0x00D48F40u, {});
    c.ecx = db;
    recomp::CallGuest(c, 0x008A54B0u, {lexer, chain});
    if ((c.eax & 0xFFu) == 0) {
      c = saved;
      c.eax = 0u;
      c.esp += 16u;
      return;
    }
    c.ecx = lexer;
    recomp::CallGuest(c, 0x00D48FA0u, {});
  } else {
    const uint32_t tmp_req = scratch;
    c.ecx = tmp_req;
    recomp::CallGuest(c, 0x005FC490u, {});
    SafeWr32(chain + 0x04u, SafeRd32(tmp_req + 0x04u));
    SafeWr32(chain + 0x08u, SafeRd32(tmp_req + 0x08u));
    SafeWr32(chain + 0x0Cu, SafeRd32(tmp_req + 0x0Cu));
    SafeWr8(chain + 0x10u, SafeRd8(tmp_req + 0x10u));
    SafeWr8(chain + 0x11u, SafeRd8(tmp_req + 0x11u));
  }

  c.ecx = db;
  recomp::CallGuest(c, 0x008A3B30u, {lexer, 0x0132E368u});  // "levels"
  if ((c.eax & 0xFFu) == 0) {
    c = saved;
    c.eax = 0u;
    c.esp += 16u;
    return;
  }
  c.ecx = lexer;
  recomp::CallGuest(c, 0x00D48F40u, {});

  constexpr uint32_t kMaxBuildingLevels = 128u;
  const uint32_t names_buf =
      static_cast<uint32_t>(recomp::HeapAllocProcess(kMaxBuildingLevels * 8u, true));
  if (!names_buf) {
    c = saved;
    c.eax = 0u;
    c.esp += 16u;
    return;
  }
  for (uint32_t i = 0; i < kMaxBuildingLevels; ++i) {
    c.ecx = names_buf + i * 8u;
    recomp::CallGuest(c, 0x00404880u, {});
  }

  uint32_t level_count = 0;
  SafeWr32(chain + 0x24u, 0u);
  while (true) {
    c.ecx = lexer;
    recomp::CallGuest(c, 0x00D49160u, {});
    if (static_cast<int32_t>(c.eax) <= 0) break;
    if (level_count >= kMaxBuildingLevels) {
      mfmtw::qol::DiagLog("extender", "building chain exceeded %u levels", kMaxBuildingLevels);
      break;
    }
    c.ecx = lexer;
    const uint32_t tok = recomp::CallGuest(c, 0x00D493C0u, {});
    c.ecx = names_buf + level_count * 8u;
    recomp::CallGuest(c, 0x00D47330u, {tok});
    c.ecx = lexer;
    recomp::CallGuest(c, 0x00D48F40u, {});
    ++level_count;
    SafeWr32(chain + 0x24u, level_count);
  }

  c.ecx = lexer;
  recomp::CallGuest(c, 0x00D48FA0u, {});
  c.ecx = db;
  recomp::CallGuest(c, 0x008A3B70u, {lexer});
  if ((c.eax & 0xFFu) == 0) {
    for (uint32_t i = 0; i < kMaxBuildingLevels; ++i) {
      c.ecx = names_buf + i * 8u;
      recomp::CallGuest(c, 0x00D45D40u, {});
    }
    recomp::HeapFreeProcess(names_buf);
    c = saved;
    c.eax = 0u;
    c.esp += 16u;
    return;
  }

  c.ecx = chain + 0x1Cu;
  recomp::CallGuest(c, 0x008A4980u, {level_count});
  c.ecx = chain + 0x20u;
  recomp::CallGuest(c, 0x00402C30u, {level_count});

  // Combine faction mask from chain and parent_building (mirrors 0x8AAF8C..0x8AAFC7).
  const uint32_t chain_vtbl = SafeRd32(chain);
  const uint32_t parent_vtbl = SafeRd32(parent_building);
  c.ecx = parent_building;
  const uint32_t parent_mask_ptr =
      recomp::CallGuest(c, SafeRd32(parent_vtbl + 0x0Cu), {scratch + 0x10u});
  c.ecx = chain;
  const uint32_t ch_mask_ptr = recomp::CallGuest(c, SafeRd32(chain_vtbl + 0x0Cu), {scratch + 0x20u});
  const uint32_t combined = SafeRd32(parent_mask_ptr) & SafeRd32(ch_mask_ptr);
  const uint32_t masks_arr = SafeRd32(chain + 0x20u);
  if (masks_arr) SafeWr32(masks_arr, combined);

  const uint32_t levels_arr = SafeRd32(chain + 0x1Cu);
  for (uint32_t i = 0; i < level_count; ++i) {
    c.ecx = levels_arr + i * 0x25Cu;
    recomp::CallGuest(c, 0x00D45D90u, {names_buf + i * 8u});
  }

  bool ok = true;
  for (uint32_t i = 0; i < level_count; ++i) {
    c.ecx = db;
    recomp::CallGuest(c, 0x008AA7A0u, {lexer, chain, i, parent_building});
    if ((c.eax & 0xFFu) == 0) {
      ok = false;
      break;
    }
  }

  if (ok) {
    c.ecx = lexer;
    recomp::CallGuest(c, 0x00D491B0u, {0x012F03DCu});
    if ((c.eax & 0xFFu) != 0) {
      c.ecx = db;
      recomp::CallGuest(c, 0x008A3BE0u, {lexer});
      if ((c.eax & 0xFFu) != 0) {
        c.ecx = db;
        recomp::CallGuest(c, 0x008A3BE0u, {lexer});
        ok = (c.eax & 0xFFu) != 0;
      } else {
        ok = false;
      }
    } else {
      c.ecx = db;
      recomp::CallGuest(c, 0x008A37E0u, {lexer, 0x0132E318u});
      ok = false;
    }
  }

  for (uint32_t i = 0; i < kMaxBuildingLevels; ++i) {
    c.ecx = names_buf + i * 8u;
    recomp::CallGuest(c, 0x00D45D40u, {});
  }
  recomp::HeapFreeProcess(names_buf);
  c = saved;
  c.eax = ok ? 1u : 0u;
  c.esp += 16u;  // __thiscall ret 12
}

void f_00D562F0(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  const std::string name = ReadGuestCStr(SafeRd32(c.esp + 4u), 128u);
  f_00D562F0_lifted(c);
  if (c.eax == 0x1Cu && !name.empty()) {
    const bool allow_register =
        (ret == 0x008A7914u || ret == 0x008E3EAFu || ret == 0x008D957Fu);
    if (const uint32_t extra_id = LookupOrRegisterExtraRes(name, allow_register)) {
      c.eax = extra_id;
    }
  }
}

void f_008E4410(::recomp::Ctx& c) {
  const uint32_t id = SafeRd32(c.esp + 4u);
  if (const uint32_t entry = ExtraResEntry(id)) {
    c.eax = entry + 0x20u;
    c.esp += 4u;
    return;
  }
  f_008E4410_lifted(c);
}

void f_008E4430(::recomp::Ctx& c) {
  const uint32_t id = SafeRd32(c.esp + 4u);
  if (const uint32_t entry = ExtraResEntry(id)) {
    c.eax = (SafeRd32(entry) != 0u) ? 1u : 0u;
    c.esp += 4u;
    return;
  }
  f_008E4430_lifted(c);
}

void f_008E4370(::recomp::Ctx& c) {
  const uint32_t id = SafeRd32(c.esp + 4u);
  const uint32_t entry = ExtraResEntry(id);
  if (!entry) {
    f_008E4370_lifted(c);
    return;
  }
  const uint32_t arg2 = SafeRd32(c.esp + 8u);
  const auto saved = c;
  const uint32_t obj = recomp::CallGuest(c, 0x011D318Au, {0x38u});
  uint32_t result = 0u;
  if (obj) {
    c.ecx = obj;
    result = recomp::CallGuest(c, 0x004C4420u, {id, arg2});
    if (result) {
      SafeWr32(result + 0x24u, entry + 0x0Cu);
      SafeWr32(entry + 0x18u, id);
    }
  }
  c = saved;
  c.eax = result;
  c.esp += 4u;  // cdecl caller cleans args
}

void f_008E4450(::recomp::Ctx& c) {
  const uint32_t hs_va = SafeRd32(c.esp + 4u);
  const uint32_t arg2 = SafeRd32(c.esp + 8u);
  const auto saved = c;
  f_008E4450_lifted(c);
  if (c.eax != 0u) return;

  const std::string target = ToLowerAscii(ReadGuestCStr(SafeRd32(hs_va), 128u));
  if (target.empty()) return;

  for (uint32_t id = kExtraResStartId; id < kExtraResStartId + kExtraResMaxCount; ++id) {
    const uint32_t entry = ExtraResEntry(id);
    if (!entry) continue;
    const std::string entry_name = ToLowerAscii(ReadGuestCStr(SafeRd32(entry), 128u));
    if (entry_name == target) {
      c = saved;
      const uint32_t res = recomp::CallGuest(c, 0x008E4370u, {id, arg2});
      c = saved;
      c.eax = res;
      c.esp += 4u;  // cdecl caller cleans args
      return;
    }
  }
}

thread_local bool g_descr_names_redirect32 = false;

void f_008C2EE0(::recomp::Ctx& c) {
  const uint32_t self = c.ecx;
  f_008C2EE0_lifted(c);
  const uint32_t zero_va = static_cast<uint32_t>(recomp::HeapAllocProcess(16u, true));
  if (zero_va) {
    const auto saved = c;
    for (uint32_t i = 0; i < 32u; ++i) {
      const uint32_t end_va = SafeRd32(self + 0x08u);
      c.ecx = self;
      recomp::CallGuest(c, 0x008C0020u, {end_va, 1u, zero_va, self, self});
    }
    c = saved;
    recomp::HeapFreeProcess(zero_va);
  }
  const uint32_t begin_va = SafeRd32(self + 0x04u);
  const uint32_t end_va = SafeRd32(self + 0x08u);
  mfmtw::qol::DiagLog("extender", "descr_names vector expanded to %u faction slots",
                      (end_va >= begin_va) ? ((end_va - begin_va) / 0x10u) : 0u);
}

void f_00D5F6A0(::recomp::Ctx& c) {
  const std::string q = ReadGuestCString(SafeRd32(c.esp + 4u));
  if (!q.empty()) {
    const uint32_t f_count = SafeRd32(kFactionCountVa);
    const uint32_t f_base = SafeRd32(kFactionVecVa);
    if (f_base && f_count > 0u) {
      const uint32_t limit = std::min<uint32_t>(f_count, 63u);
      for (uint32_t i = 0; i < limit; ++i) {
        const std::string fname = ReadGuestCString(SafeRd32(f_base + i * kFactionStride + 4u));
        if (!fname.empty() && EqIgnoreCase(q, fname)) {
          if (i == 0x20u) {
            g_descr_names_redirect32 = true;
            c.eax = 63u;
          } else {
            c.eax = i;
          }
          c.esp += 4u;  // cdecl caller cleans arg
          return;
        }
      }
    }
  }
  f_00D5F6A0_lifted(c);
}

void f_008C30F0(::recomp::Ctx& c) {
  g_descr_names_redirect32 = false;
  f_008C30F0_lifted(c);
  if (g_descr_names_redirect32) {
    g_descr_names_redirect32 = false;
    const uint32_t begin_va = SafeRd32(0x01867D30u + 0x04u);
    const uint32_t end_va = SafeRd32(0x01867D30u + 0x08u);
    if (begin_va && end_va >= begin_va + 64u * 0x10u) {
      const uint32_t slot32 = begin_va + 32u * 0x10u;
      const uint32_t slot63 = begin_va + 63u * 0x10u;
      for (uint32_t off = 0; off < 0x10u; off += 4u) {
        SafeWr32(slot32 + off, SafeRd32(slot63 + off));
        SafeWr32(slot63 + off, 0u);
      }
    }
  }
}

uint32_t g_extra_names_base = 0;

uint32_t EnsureExtraNamesVec(::recomp::Ctx& c, uint32_t cat, uint32_t faction_id) {
  if (cat >= 3u || faction_id < 31u || faction_id >= 64u) return 0;
  uint32_t base = 0;
  bool need_ctor = false;
  {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    if (!g_extra_names_base) {
      g_extra_names_base =
          static_cast<uint32_t>(recomp::HeapAllocProcess(3u * 33u * 20u, true));
      need_ctor = (g_extra_names_base != 0);
    }
    base = g_extra_names_base;
  }
  if (!base) return 0;
  if (need_ctor) {
    const auto saved = c;
    for (uint32_t i = 0; i < 3u * 33u; ++i) {
      c.ecx = base + i * 20u;
      recomp::CallGuest(c, 0x008DCC60u, {});
    }
    c = saved;
  }
  return base + (cat * 33u + (faction_id - 31u)) * 20u;
}

void f_008DCB80(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  if (ret >= 0x008DD160u && ret <= 0x008DD1D0u) {
    const uint32_t cat = c.edi;
    if (cat < 3u && c.ecx >= 0x018C0700u) {
      const uint32_t off = c.ecx - 0x018C0700u;
      if (off % 20u == 0u) {
        const uint32_t flat = off / 20u;
        if (flat >= cat * 31u) {
          const uint32_t faction_id = flat - cat * 31u;
          if (faction_id >= 31u && faction_id < 64u) {
            if (const uint32_t vec = EnsureExtraNamesVec(c, cat, faction_id)) {
              static bool logged = false;
              if (!logged) {
                logged = true;
                mfmtw::qol::DiagLog("extender", "descr_names redirected overflow faction %u cat %u",
                                    faction_id, cat);
              }
              c.ecx = vec;
            }
          }
        }
      }
    }
  }
  f_008DCB80_lifted(c);
}

std::unordered_map<std::string, uint32_t> g_extra_ui_textures;

void f_00C98A70(::recomp::Ctx& c) {
  const uint32_t mgr = c.ecx;
  const uint32_t count = SafeRd32(mgr + 0x1EDC4u);
  if (count < 400u) {
    f_00C98A70_lifted(c);
    return;
  }

  const std::string path = ReadGuestCString(SafeRd32(c.esp + 4u));
  uint32_t found = 0u;

  for (uint32_t i = 0; i < 400u; ++i) {
    const uint32_t slot = mgr + i * 0x13Cu;
    if (ReadGuestCString(slot + 4u) == path) {
      found = slot;
      break;
    }
  }

  if (!found) {
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    const auto it = g_extra_ui_textures.find(path);
    if (it != g_extra_ui_textures.end()) {
      found = it->second;
    }
  }

  if (found) {
    const uint32_t vtbl = SafeRd32(found);
    if (vtbl) {
      const auto saved = c;
      c.ecx = found;
      recomp::CallGuest(c, SafeRd32(vtbl + 4u), {});
      c = saved;
    }
    c.eax = found;
    c.esp += 8u;  // __thiscall ret 4
    return;
  }

  const uint32_t entry = static_cast<uint32_t>(recomp::HeapAllocProcess(0x13Cu, true));
  if (entry) {
    const uint32_t vtbl = SafeRd32(mgr);
    SafeWr32(entry, vtbl);
    const size_t n = std::min<size_t>(path.size(), 300u);
    for (size_t i = 0; i < n; ++i) {
      SafeWr8(entry + 4u + static_cast<uint32_t>(i), static_cast<uint8_t>(path[i]));
    }
    SafeWr8(entry + 4u + static_cast<uint32_t>(n), 0u);
    if (vtbl) {
      const auto saved = c;
      c.ecx = entry;
      recomp::CallGuest(c, SafeRd32(vtbl + 4u), {});
      c = saved;
    }
    std::lock_guard<std::mutex> lock(g_extender_mutex);
    g_extra_ui_textures[path] = entry;
    static bool logged = false;
    if (!logged) {
      logged = true;
      mfmtw::qol::DiagLog("extender", "UI texture manager expanded past 400-texture cap");
    }
  }

  c.eax = entry;
  c.esp += 8u;  // __thiscall ret 4
}

void f_008DCA50(::recomp::Ctx& c) {
  const uint32_t cat = SafeRd32(c.esp + 4u);
  const uint32_t faction_id = SafeRd32(c.esp + 8u);
  const int32_t idx = static_cast<int32_t>(SafeRd32(c.esp + 12u));
  if (cat < 3u && faction_id >= 31u && faction_id < 64u) {
    const uint32_t vec = EnsureExtraNamesVec(c, cat, faction_id);
    if (vec && idx >= 0 && static_cast<uint32_t>(idx) < SafeRd32(vec + 8u)) {
      const uint32_t arr = SafeRd32(vec);
      const uint32_t item = arr ? SafeRd32(arr + static_cast<uint32_t>(idx) * 4u) : 0u;
      c.eax = item ? SafeRd32(item) : 0u;
    } else {
      c.eax = 0u;
    }
    c.esp += 4u;
    return;
  }
  f_008DCA50_lifted(c);
}

void f_008DCA90(::recomp::Ctx& c) {
  const uint32_t cat = SafeRd32(c.esp + 4u);
  const uint32_t faction_id = SafeRd32(c.esp + 8u);
  const uint32_t str_va = SafeRd32(c.esp + 12u);
  if (cat < 3u && faction_id >= 31u && faction_id < 64u) {
    uint32_t res = 0xFFFFFFFFu;
    if (str_va) {
      if (const uint32_t vec = EnsureExtraNamesVec(c, cat, faction_id)) {
        const auto saved = c;
        c.ecx = vec;
        res = recomp::CallGuest(c, 0x008DC880u, {str_va});
        c = saved;
      }
    }
    c.eax = res;
    c.esp += 4u;
    return;
  }
  f_008DCA90_lifted(c);
}

void f_008DCAC0(::recomp::Ctx& c) {
  const uint32_t cat = SafeRd32(c.esp + 4u);
  const uint32_t faction_id = SafeRd32(c.esp + 8u);
  const uint32_t arg3 = SafeRd32(c.esp + 12u);
  if (cat < 3u && faction_id >= 31u && faction_id < 64u) {
    uint32_t res = 0u;
    if (const uint32_t vec = EnsureExtraNamesVec(c, cat, faction_id)) {
      const auto saved = c;
      c.ecx = vec;
      res = recomp::CallGuest(c, 0x008DC810u, {arg3});
      c = saved;
    }
    c.eax = res;
    c.esp += 4u;
    return;
  }
  f_008DCAC0_lifted(c);
}

void f_008DCE30(::recomp::Ctx& c) {
  if (SafeRd32(c.esp) == 0x008DD2F5u) {
    const uint32_t cat = SafeRd32(c.esp + 0x128u);
    const uint32_t faction_id = SafeRd32(c.esp + 0x12Cu);
    if (cat < 3u && faction_id >= 31u && faction_id < 64u) {
      if (const uint32_t vec = EnsureExtraNamesVec(c, cat, faction_id)) {
        c.ecx = vec;
      }
    }
  }
  f_008DCE30_lifted(c);
}

void f_008DD340(::recomp::Ctx& c) {
  const uint32_t cat = SafeRd32(c.esp + 4u);
  const uint32_t faction_id = SafeRd32(c.esp + 8u);
  const int32_t idx = static_cast<int32_t>(SafeRd32(c.esp + 12u));
  if (cat < 3u && faction_id >= 31u) {
    uint32_t res = 0u;
    if (faction_id < 64u && idx >= 0) {
      if (const uint32_t vec = EnsureExtraNamesVec(c, cat, faction_id)) {
        if (static_cast<uint32_t>(idx) < SafeRd32(vec + 8u)) {
          const auto saved = c;
          c.ecx = vec;
          recomp::CallGuest(c, 0x008DCDC0u, {static_cast<uint32_t>(idx)});
          c = saved;
          const uint32_t arr = SafeRd32(vec);
          const uint32_t item = arr ? SafeRd32(arr + static_cast<uint32_t>(idx) * 4u) : 0u;
          res = item ? SafeRd32(item + 8u) : 0u;
        }
      }
    }
    c.eax = res;
    c.esp += 4u;
    return;
  }
  f_008DD340_lifted(c);
}

void f_008DD390(::recomp::Ctx& c) {
  const uint32_t faction_id = SafeRd32(c.esp + 8u);
  const uint32_t cat = (SafeRd8(c.esp + 12u) == 0u) ? 1u : 0u;
  const uint32_t out1_ptr = SafeRd32(c.esp + 16u);
  const uint32_t out2_ptr = SafeRd32(c.esp + 20u);
  if (faction_id >= 31u) {
    auto draw_name_idx = [&](uint32_t category) -> uint32_t {
      if (faction_id >= 64u) return 0xFFFFFFFFu;
      const uint32_t vec = EnsureExtraNamesVec(c, category, faction_id);
      if (!vec || SafeRd32(vec + 8u) == 0u) return 0xFFFFFFFFu;
      if (static_cast<int32_t>(SafeRd32(vec + 0x10u)) <= 0) {
        const auto saved = c;
        c.ecx = vec;
        recomp::CallGuest(c, 0x008DCD50u, {});
        c = saved;
      }
      const uint32_t next = SafeRd32(vec + 0x10u) - 1u;
      SafeWr32(vec + 0x10u, next);
      const uint32_t arr = SafeRd32(vec + 0x0Cu);
      return arr ? SafeRd32(arr + next * 4u) : 0xFFFFFFFFu;
    };
    const uint32_t r1 = draw_name_idx(cat);
    if (out1_ptr) SafeWr32(out1_ptr, r1);
    const uint32_t r2 = draw_name_idx(2u);
    if (out2_ptr) SafeWr32(out2_ptr, r2);
    c.eax = r2;
    c.esp += 4u;
    return;
  }
  f_008DD390_lifted(c);
}

void f_008DCF50(::recomp::Ctx& c) {
  f_008DCF50_lifted(c);
  if (!g_extra_names_base) return;
  const auto saved = c;
  for (uint32_t cat = 0; cat < 3u; ++cat) {
    for (uint32_t fid = 31u; fid < 64u; ++fid) {
      const uint32_t vec = g_extra_names_base + (cat * 33u + (fid - 31u)) * 20u;
      if (SafeRd32(vec + 8u) > 0u) {
        c.ecx = vec;
        recomp::CallGuest(c, 0x008DCD50u, {});
      }
    }
  }
  c = saved;
}

void f_008DD420(::recomp::Ctx& c) {
  const uint32_t arg = SafeRd32(c.esp + 4u);
  f_008DD420_lifted(c);
  if (!g_extra_names_base) return;
  const auto saved = c;
  for (uint32_t cat = 0; cat < 3u; ++cat) {
    for (uint32_t fid = 31u; fid < 64u; ++fid) {
      const uint32_t vec = g_extra_names_base + (cat * 33u + (fid - 31u)) * 20u;
      c.ecx = vec;
      recomp::CallGuest(c, 0x008DC8D0u, {arg});
    }
  }
  c = saved;
}

thread_local std::string g_active_font_name;
std::unordered_map<std::string, uint32_t> g_cuf_font_strings;

void f_00D493C0(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  f_00D493C0_lifted(c);
  if (ret == 0x00C445D8u) {
    g_active_font_name = ToLowerAscii(ReadGuestCString(c.eax));
  } else if (ret == 0x00C44067u) {
    const std::string tok = ToLowerAscii(ReadGuestCString(c.eax));
    if (tok.size() >= 4 && tok.compare(tok.size() - 4, 4, ".ttf") == 0) {
      std::string cuf = "font_14.cuf";
      if (g_active_font_name == "tnr") cuf = "font_18.cuf";
      else if (g_active_font_name == "tnr_med") cuf = "font_14.cuf";
      else if (g_active_font_name == "tnr_sml") cuf = "font_10.cuf";
      else if (g_active_font_name == "verdana_sml") cuf = "sml_font_10.cuf";
      else if (g_active_font_name == "verdana") cuf = "KP_18.CUF";
      else if (g_active_font_name == "verdana_med") cuf = "KP_14.CUF";
      else if (g_active_font_name == "kpl_60") cuf = "KPL_60.cuf";
      std::lock_guard<std::mutex> lock(g_extender_mutex);
      auto& va = g_cuf_font_strings[cuf];
      if (!va) {
        va = static_cast<uint32_t>(recomp::HeapAllocProcess(uint64_t(cuf.size() + 1), true));
        if (va) recomp::PutStr(va, cuf);
      }
      if (va) {
        mfmtw::qol::DiagLog("extender", "remapped v2.02 font %s (%s) -> %s",
                            g_active_font_name.c_str(), tok.c_str(), cuf.c_str());
        c.eax = va;
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Ironcrown Extender: character types and culture character slots (hooks)
// ---------------------------------------------------------------------------
// See CtEntry / CuSlot for the storage.

// descr_character.txt loader. The stock code clears the static faction
// pointers at its start; clear the side table with them.
void f_008B5450(::recomp::Ctx& c) {
  if (g_ct_ext_facptr) {
    for (uint32_t i = 0; i < kCtMaxTypes * kCtExtFacSlots; ++i) {
      SafeWr32(g_ct_ext_facptr + i * 4u, 0u);
    }
  }
  g_ct_pending = CtLoaderPending{};
  f_008B5450_lifted(c);
  // An unterminated redirect would leave a stock write in place: undo it.
  if (g_ct_pending.entry) SafeWr32(g_ct_pending.entry_addr, g_ct_pending.entry_old);
  CtRestoreFactionSlot();
  g_ct_pending = CtLoaderPending{};
}

// Lexer "more tokens on this line?" check; in the descr_character loader it
// follows the entry and faction pointer writes.
void f_00D49080(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  f_00D49080_lifted(c);
  if (ret == 0x008B5788u) {
    CtFinishEntryRedirect(c);
  } else if (ret == 0x008B57B8u) {
    CtRestoreFactionSlot();
  }
}

// Resolves the items of every entry; fails (al = 0) on an unknown one.
void f_008B3D60(::recomp::Ctx& c) {
  CtEntryCountClamp clamp;
  f_008B3D60_lifted(c);
  if ((c.eax & 0xFFu) == 0u) return;
  const auto saved = c;
  bool ok = true;
  clamp.ForEachExtraEntry([&](uint32_t t, uint32_t i, uint32_t e) {
    if (!ok) return;
    const uint32_t n = SafeRd32(e + 0x0Cu);
    const uint32_t items = SafeRd32(e + 0x04u);
    for (uint32_t j = 0; j < n && ok; ++j) {
      const uint32_t item = items + j * 0x0Cu;
      const uint32_t v = static_cast<uint32_t>(recomp::CallGuest(c, 0x00A01360u, {item}));
      SafeWr32(item + 0x08u, v);
      if (!v) {
        mfmtw::qol::DiagLog("extender", "character type %u entry %u: item %u not found", t, i, j);
        ok = false;
      }
    }
  });
  c = saved;
  if (!ok) c.eax &= 0xFFFFFF00u;
}

// Resolves the model of every entry.
void f_008B3EE0(::recomp::Ctx& c) {
  CtEntryCountClamp clamp;
  f_008B3EE0_lifted(c);
  const auto saved = c;
  clamp.ForEachExtraEntry([&](uint32_t, uint32_t, uint32_t e) {
    const uint32_t p = SafeRd32(e + 0x30u);
    if (!p) return;
    const int32_t idx = static_cast<int32_t>(recomp::CallGuest(c, 0x00A01410u, {p}));
    if (idx < 0) return;
    const uint32_t v = static_cast<uint32_t>(
        recomp::CallGuest(c, 0x00A013F0u, {static_cast<uint32_t>(idx)}));
    SafeWr32(p + 0x0Cu, v);
    SafeWr32(p + 0x08u, static_cast<uint32_t>(idx));
  });
  c = saved;
}

// Clears the resolved items of every entry.
void f_008B3F70(::recomp::Ctx& c) {
  CtEntryCountClamp clamp;
  f_008B3F70_lifted(c);
  clamp.ForEachExtraEntry([&](uint32_t, uint32_t, uint32_t e) {
    const uint32_t n = SafeRd32(e + 0x0Cu);
    const uint32_t items = SafeRd32(e + 0x04u);
    for (uint32_t j = 0; j < n; ++j) SafeWr32(items + j * 0x0Cu + 0x08u, 0u);
  });
}

// thiscall(type): releases a type's entries and sets its count to 0.
void f_008B5370(::recomp::Ctx& c) {
  const uint32_t type_va = c.ecx;
  uint32_t t = 0;
  const uint32_t count = SafeRd32(type_va + kCtEntryCountOff);
  if (!CtTypeIndex(type_va, &t) || count <= kCtStockSlots) {
    f_008B5370_lifted(c);
    return;
  }
  SafeWr32(type_va + kCtEntryCountOff, kCtStockSlots);
  f_008B5370_lifted(c);
  const auto saved = c;
  for (uint32_t i = kCtStockSlots; i < count; ++i) {
    const uint32_t e = CtEntry(t, i);
    if (!e) continue;
    while (const uint32_t n = SafeRd32(e + 0x0Cu)) {
      SafeWr32(e + 0x0Cu, n - 1u);
      c.ecx = SafeRd32(e + 0x04u) + (n - 1u) * 0x0Cu;
      recomp::CallGuest(c, 0x008B3810u, {});
    }
    c.ecx = e + 0x10u;
    recomp::CallGuest(c, 0x00D45D50u, {});
    c.ecx = e + 0x18u;
    recomp::CallGuest(c, 0x00D45D50u, {});
    if (const uint32_t p = SafeRd32(e + 0x30u)) {
      c.ecx = p;
      recomp::CallGuest(c, 0x00735590u, {});
      recomp::CallGuest(c, 0x011D3CCEu, {p});  // operator delete
      SafeWr32(e + 0x30u, 0u);
    }
  }
  c = saved;
}

// cdecl(type, faction) -> faction has an entry with items.
void f_008B4100(::recomp::Ctx& c) {
  const uint32_t t = SafeRd32(c.esp + 4u);
  const uint32_t faction = SafeRd32(c.esp + 8u);
  if (faction < kCtStockSlots || t >= kCtMaxTypes) {
    f_008B4100_lifted(c);
    return;
  }
  const uint32_t e = CtFacPtr(t, faction);
  c.eax = (e && SafeRd32(e + 0x0Cu) != 0u) ? 1u : 0u;
  c.esp += 4u;
}

// cdecl(type, other_faction, faction) -> entry. Types 3, 6 and 7 may use the
// other faction's entry (stock logic, see 008B422D).
void f_008B4200(::recomp::Ctx& c) {
  const uint32_t t = SafeRd32(c.esp + 4u);
  const uint32_t other = SafeRd32(c.esp + 8u);
  const uint32_t faction = SafeRd32(c.esp + 12u);
  if (t >= kCtMaxTypes ||
      (faction < kCtStockSlots && (other < kCtStockSlots || other == 0x1Fu))) {
    f_008B4200_lifted(c);
    return;
  }
  uint32_t result = 0;
  if (t != 3u && t != 6u && t != 7u) {
    result = CtFacPtr(t, faction);
  } else {
    const auto saved = c;
    c.ecx = SafeRd32(0x02C2BF1Cu);
    const uint32_t obj = static_cast<uint32_t>(recomp::CallGuest(c, 0x0046C500u, {faction}));
    c = saved;
    bool use_other = false;
    if (SafeRd8(0x0161E8FCu) != 0u) {
      use_other = !obj || SafeRd8(SafeRd32(obj + 0xD0u) + 0x8Bu) != 0u;
    }
    if (use_other && other != 0x1Fu) result = CtFacPtr(t, other);
    if (!result) result = CtFacPtr(t, faction);
  }
  c.eax = result;
  c.esp += 4u;
}

// cdecl(character, other): sets the character's type entry and, from
// `other`, its card and portrait strings. Reimplemented from 008B6850 so the
// entry and faction lookups use the extended storage.
void f_008B6850(::recomp::Ctx& c) {
  const uint32_t ch = SafeRd32(c.esp + 4u);
  const uint32_t other = SafeRd32(c.esp + 8u);
  const auto saved = c;
  uint32_t t = 0;
  if (other) {
    c.ecx = other + 0x30u;
    t = static_cast<uint32_t>(recomp::CallGuest(c, SafeRd32(SafeRd32(other + 0x30u) + 0x0Cu), {}));
  } else {
    c.ecx = ch;
    const uint32_t info = static_cast<uint32_t>(recomp::CallGuest(c, 0x005955A0u, {}));
    t = SafeRd8(info + 0x90u) ? 3u : 6u;
  }
  c.ecx = ch;
  const uint32_t fac = static_cast<uint32_t>(recomp::CallGuest(c, 0x00593060u, {}));
  const uint32_t data = SafeRd32(ch + 0x80u);
  const uint32_t faction = SafeRd32(fac + 0xB4u);
  const uint32_t entry = (t < kCtMaxTypes)
                             ? CtFacPtr(t, faction)
                             : SafeRd32(0x018617ACu + 4u * (t * (kCtStride / 4u) + faction));
  SafeWr32(ch + 0x88u, entry);
  if (other) {
    const uint32_t other_data = SafeRd32(other + 0x80u);
    c.ecx = data;
    recomp::CallGuest(c, 0x005A45D0u, {other_data, t});
    if (t != 6u && t != 3u) {
      c.ecx = data + 0x258u;
      recomp::CallGuest(c, 0x00D45D90u, {other_data + 0x258u});
      c.ecx = data + 0x250u;
      recomp::CallGuest(c, 0x00D45D90u, {other_data + 0x250u});
    } else {
      c.ecx = other + 0x30u;
      const uint32_t other_fac = static_cast<uint32_t>(
          recomp::CallGuest(c, SafeRd32(SafeRd32(other + 0x30u) + 0x08u), {}));
      if (const uint32_t e = CtEntry(t, SafeRd32(other_fac + 0xB4u))) {
        c.ecx = data + 0x250u;
        recomp::CallGuest(c, 0x00D45D90u, {e + 0x10u});
        c.ecx = data + 0x258u;
        recomp::CallGuest(c, 0x00D45D90u, {e + 0x18u});
      }
    }
  } else {
    c.ecx = data;
    recomp::CallGuest(c, 0x005A4200u, {0u, 0u, 0u, 7u, 0u});
    recomp::CallGuest(c, 0x008B6410u, {ch});
  }
  c = saved;
  c.esp += 4u;
}

// cdecl(character, type, faction, other_faction): card and portrait strings.
void f_008B4E90(::recomp::Ctx& c) {
  const uint32_t t = SafeRd32(c.esp + 8u);
  const int32_t prev = g_ct_string_type;
  g_ct_string_type = (t < kCtMaxTypes) ? static_cast<int32_t>(t) : -1;
  f_008B4E90_lifted(c);
  g_ct_string_type = prev;
}

// Loads every culture's character data into its slot.
void f_008B5140(::recomp::Ctx& c) {
  const uint32_t n = SafeRd32(kCultureCountVa);
  const uint32_t cultures = SafeRd32(kCultureVecVa);
  const auto saved = c;
  if (n > kCuStockSlots) EnsureCuExt(c);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t slot = CuSlot(i);
    if (!slot) {
      mfmtw::qol::DiagLog("extender", "culture %u: no character slot (max %u)", i, kCuMaxSlots);
      continue;
    }
    c.ecx = slot;
    recomp::CallGuest(c, 0x008B48F0u, {cultures + i * kCultureStride});
  }
  c = saved;
  c.esp += 4u;
}

// thiscall(slot, ...): culture slots past the 7 static ones are computed by
// the stock code as 018671D0 + culture * 0x14C; use the side slot.
void f_008B4AD0(::recomp::Ctx& c) {
  const uint32_t slot = c.ecx;
  const uint32_t first_extra = kCuBaseVa + kCuStockSlots * kCuStride;
  if (slot >= first_extra && (slot - kCuBaseVa) % kCuStride == 0u) {
    const uint32_t i = (slot - kCuBaseVa) / kCuStride;
    const uint32_t ext = EnsureCuExt(c) ? CuSlot(i) : 0u;
    c.ecx = ext ? ext : kCuBaseVa;
  }
  f_008B4AD0_lifted(c);
}

void f_008D3C80(::recomp::Ctx& c) {
  f_008D3C80_lifted(c);
  if ((c.eax & 0xFFu) == 0u) return;
  // Stock 0x008D4087 uses `shll %cl, %edx` on faction_id, aliasing factions >= 32
  // onto bits 0..5 of CultureRecord+0x444. Recompute the true low-32-bit masks.
  const uint32_t c_base = SafeRd32(kCultureVecVa);
  const uint32_t c_count = SafeRd32(kCultureCountVa);
  if (c_base && c_count > 0u) {
    for (uint32_t cid = 0; cid < c_count; ++cid) {
      SafeWr32(c_base + cid * kCultureStride + 0x444u,
               static_cast<uint32_t>(ComputeCultureFactionMask(cid) & 0xFFFFFFFFu));
    }
  }
}

void f_00F0E520(::recomp::Ctx& c) {
  const uint32_t ep = SafeRd32(c.esp + 4u);
  const uint32_t er = ep ? SafeRd32(ep) : 0u;
  const uint32_t ctx = ep ? SafeRd32(ep + 4u) : 0u;
  const uint32_t code = er ? SafeRd32(er) : 0u;
  const uint32_t flags = er ? SafeRd32(er + 4u) : 0u;
  const uint32_t addr = er ? SafeRd32(er + 12u) : 0u;
  const uint32_t nparams = er ? std::min<uint32_t>(SafeRd32(er + 16u), 4u) : 0u;
  const uint32_t info0 = (nparams >= 1u) ? SafeRd32(er + 20u) : 0u;
  const uint32_t info1 = (nparams >= 2u) ? SafeRd32(er + 24u) : 0u;
  const uint32_t eip = ctx ? SafeRd32(ctx + 0xB8u) : 0u;
  const uint32_t esp = ctx ? SafeRd32(ctx + 0xC4u) : 0u;
  const uint32_t ebp = ctx ? SafeRd32(ctx + 0xB4u) : 0u;
  std::fprintf(stderr,
               "[diag][crash] top-level SEH filter 0x00F0E520: code=0x%08X flags=0x%08X "
               "exaddr=0x%08X info0=0x%X info1=0x%08X ctx_eip=0x%08X ctx_esp=0x%08X ctx_ebp=0x%08X\n",
               code, flags, addr, info0, info1, eip, esp, ebp);
  std::fflush(stderr);
  void* frames[32];
  int nf = backtrace(frames, 32);
  backtrace_symbols_fd(frames, nf, STDERR_FILENO);
  f_00F0E520_lifted(c);
}

void hook_0063403C(::recomp::Ctx& c) {
  c.eax = EduEntryAddr(c.edi, c.eax);
}

// UI_FACTION_MAP / UI_FACTION_LEADER (campaign faction select): the stock
// allocation is 0xA0 bytes, a header of 0x24 and 31 per-faction slots, while
// their constructors (00CAD3B0 / 00CAD590 / 00CAD880) fill one slot for every
// faction loaded. With more than 31 factions they wrote past the widget into
// the UI arena and the screen crashed on leaving it. Replaces `push 0xA0`
// before the UI arena allocator with a size that fits every faction.
void PushFactionArtWidgetSize(::recomp::Ctx& c) {
  constexpr uint32_t kStockSize = 0xA0u;
  constexpr uint32_t kSlotsBase = 0x24u;
  constexpr uint32_t kMaxFactions = 64u;
  const uint32_t factions =
      std::min(std::max(SafeRd32(kFactionCountVa), g_real_factions), kMaxFactions);
  const uint32_t size = std::max(kStockSize, kSlotsBase + 4u * factions);
  c.esp -= 4u;
  recomp::Wr32(c.esp, size);
}

void hook_00C8EED3(::recomp::Ctx& c) { PushFactionArtWidgetSize(c); }
void hook_00C8EF1A(::recomp::Ctx& c) { PushFactionArtWidgetSize(c); }

void hook_006340C7(::recomp::Ctx& c) {
  c.eax = EduEntryAddr(c.edi, 0u);
}

void hook_008EC39F(::recomp::Ctx& c) {
  const uint32_t unit_idx = SafeRd32(c.esp + 0xC4u);
  c.esi = EduEntryAddr(c.ecx, unit_idx);
}

void f_00D480B0(::recomp::Ctx& c) {
  const uint32_t mask_ptr = c.ecx;
  const uint32_t n = SafeRd32(kFactionCountVa);
  const uint32_t valid = (n >= 32u) ? 0xFFFFFFFFu : ((n == 0u) ? 0u : ((1u << n) - 1u));
  if (mask_ptr) {
    const uint32_t cur = SafeRd32(mask_ptr);
    SafeWr32(mask_ptr, (~cur) & valid);
  }
  c.eax = mask_ptr;
  c.esp += 4u;
}

void hook_008ECFF2(::recomp::Ctx& c) {
  const uint32_t entry = EduEntryAddr(c.ecx, c.ebp);
  if (entry) SafeWr32(entry + 0x0Cu, SafeRd32(entry + 0x0Cu) + 1u);
}

void hook_008ECFFE(::recomp::Ctx& c) {
  c.esi = EduEntryAddr(c.ecx, c.ebp);
}

void hook_008EEB10(::recomp::Ctx& c) {
  c.edi = EduEntryAddr(c.edi, c.ebx);
}

void f_008EE870(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t count = SafeRd32(db + 0x79954u);
  const uint32_t anim_mgr = SafeRd32(0x016A0B98u);
  if (anim_mgr && count > 0u) {
    const auto saved = c;
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t entry = EduEntryAddr(db, i);
      if (!entry) break;
      c.ecx = anim_mgr + 0x84u;
      recomp::CallGuest(c, 0x010E8EE0u, {SafeRd32(entry + 0x104u)});
    }
    c = saved;
  }
  c.eax = 1u;
  c.esp += 4u;
}

void f_008ED190(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t faction_id = SafeRd32(c.esp + 4u);
  const uint32_t count = SafeRd32(db + 0x79954u);
  uint32_t found = 0u;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t entry = EduEntryAddr(db, i);
    if (!entry) break;
    if ((SafeRd8(entry + 0x3AFu) & 0x20u) != 0 && EduEntryHasFaction(entry, faction_id)) {
      found = entry;
      break;
    }
  }
  c.eax = found;
  c.esp += 8u;  // __thiscall ret 4
}

void f_008ED1E0(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t faction_id = SafeRd32(c.esp + 4u);
  const uint32_t count = SafeRd32(db + 0x79954u);
  int32_t sum = 0;
  int32_t n = 0;
  if (count > 0u) {
    const auto saved = c;
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t entry = EduEntryAddr(db, i);
      if (!entry) break;
      if (!EduEntryHasFaction(entry, faction_id)) continue;
      c.ecx = SafeRd32(0x02C2BF24u);
      recomp::CallGuest(c, 0x004679B0u, {});
      const float scale = static_cast<float>(std::bit_cast<double>(recomp::x87::StoreF64(c.fpu)));
      recomp::x87::Pop(c.fpu);
      c.ecx = entry;
      recomp::CallGuest(c, 0x008EAE10u, {std::bit_cast<uint32_t>(scale)});
      sum += static_cast<int32_t>(c.eax);
      ++n;
    }
    c = saved;
  }
  c.eax = (n > 0) ? static_cast<uint32_t>(sum / n) : 0u;
  c.esp += 8u;  // __thiscall ret 4
}

void f_008EEC30(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t arg0 = SafeRd32(c.esp + 4u);
  int32_t arg1 = static_cast<int32_t>(SafeRd32(c.esp + 8u));
  const uint32_t arg2 = SafeRd32(c.esp + 12u);
  const uint32_t arg3 = SafeRd32(c.esp + 16u);
  uint32_t entry = SafeRd32(c.esp + 20u);

  const uint32_t s = arg0 ? SafeRd32(arg0 + 0x80u) : 0u;
  int32_t tmp = s ? static_cast<int32_t>(SafeRd32(s + 0x1D4u)) : 0;
  if (tmp < 0) tmp = 0;
  arg1 += tmp;

  const auto saved = c;
  c.ecx = arg0;
  recomp::CallGuest(c, 0x00593060u, {});
  const uint32_t fac = c.eax;
  const uint32_t fid = fac ? SafeRd32(fac + 0xB4u) : 0u;

  if (!entry) {
    const uint32_t count = SafeRd32(db + 0x79954u);
    const uint32_t mgr = SafeRd32(0x02C2BF24u);
    if (mgr && SafeRd8(mgr + 0x3E0u) != 0) {
      for (uint32_t i = 0; i < count; ++i) {
        const uint32_t e = EduEntryAddr(db, i);
        if (!e) break;
        if ((SafeRd8(e + 0x3AFu) & 0x40u) != 0 && EduEntryHasFaction(e, fid)) {
          entry = e;
          break;
        }
      }
    }
    if (!entry) {
      for (uint32_t i = 0; i < count; ++i) {
        const uint32_t e = EduEntryAddr(db, i);
        if (!e) break;
        if ((SafeRd8(e + 0x3AFu) & 0x20u) != 0 && EduEntryHasFaction(e, fid)) {
          entry = e;
          break;
        }
      }
    }
    if (!entry) {
      c = saved;
      c.eax = 0u;
      c.esp += 0x18u;  // __thiscall ret 0x14
      return;
    }
  }

  const uint32_t flags = s ? SafeRd32(s + 0x3Cu) : 0u;
  uint32_t soldiers = SafeRd16(entry + 0x118u);
  if ((flags & 1u) != 0) {
    soldiers += 6u;
  } else if ((flags & 2u) != 0) {
    soldiers += 4u;
  }
  if (s) soldiers += SafeRd32(s + 0xC8u) + SafeRd32(s + 0x9Cu);
  if (soldiers < 4u) soldiers = 4u;
  else if (soldiers > 31u) soldiers = 31u;

  c.ecx = SafeRd32(0x02C2BF24u);
  recomp::CallGuest(c, 0x004679B0u, {});
  const float scale = static_cast<float>(std::bit_cast<double>(recomp::x87::StoreF64(c.fpu)));
  recomp::x87::Pop(c.fpu);
  const int32_t scaled = static_cast<int32_t>(scale * static_cast<float>(soldiers));

  const uint32_t unit_id = SafeRd32(entry + 8u);
  c.ecx = arg0;
  recomp::CallGuest(c, 0x005932E0u, {});
  const uint32_t c_ret = c.eax;

  c.ecx = db;
  recomp::CallGuest(c, 0x008ECFE0u,
                    {c_ret, unit_id, fid, static_cast<uint32_t>(arg1), static_cast<uint32_t>(scaled)});
  const uint32_t unit = c.eax;
  if (unit) {
    if (arg3 != 0) {
      c.ecx = unit;
      recomp::CallGuest(c, 0x0073C470u, {arg3});
    }
    if (arg2 != 0) {
      c.ecx = unit;
      recomp::CallGuest(c, 0x0073C290u, {arg2});
    }
    if (arg1 != 0) SafeWr32(unit + 0x500u, static_cast<uint32_t>(arg1));
  }

  c = saved;
  c.eax = unit;
  c.esp += 0x18u;  // __thiscall ret 0x14
}

void f_00C57720(::recomp::Ctx& c) {
  const uint32_t out_vec = SafeRd32(c.esp + 4u);
  const uint32_t fac = SafeRd32(c.esp + 8u);
  if (!out_vec) {
    c.esp += 4u;
    return;
  }
  const auto saved = c;
  const uint32_t scratch = c.esp - 0x20u;
  c.esp = scratch;

  const uint32_t old_buf = SafeRd32(out_vec + 4u);
  if (old_buf) recomp::CallGuest(c, 0x011D3CCEu, {old_buf});
  SafeWr32(out_vec + 4u, 0u);
  SafeWr32(out_vec + 8u, 0u);
  SafeWr32(out_vec + 12u, 0u);

  const uint32_t count = SafeRd32(kEduCount);
  const uint32_t fid = fac ? SafeRd32(fac + 0xB4u) : 0u;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t entry = EduEntryAddr(kEduDb, i);
    if (!entry) break;
    if (!EduEntryHasFaction(entry, fid)) continue;
    if (static_cast<int32_t>(SafeRd32(entry + 0x3Cu)) > 2) continue;
    if ((SafeRd8(entry + 0x3AFu) & 0x20u) != 0) continue;

    c.ecx = SafeRd32(0x02C2BF1Cu);
    recomp::CallGuest(c, 0x00467D60u, {1u, 12u});
    c.ecx = c.eax;
    recomp::CallGuest(c, 0x00F1EB60u, {});
    const int32_t res = static_cast<int32_t>(c.eax);
    const int32_t prod = static_cast<int32_t>(SafeRd16(entry + 0x118u)) * res;

    SafeWr32(scratch, entry);
    SafeWr32(scratch + 4u, static_cast<uint32_t>(res));
    SafeWr32(scratch + 8u, static_cast<uint32_t>(prod));
    c.ecx = out_vec;
    recomp::CallGuest(c, 0x0074E400u, {scratch});
  }

  c = saved;
  c.esp += 4u;  // cdecl ret
}

void f_00D480D0(::recomp::Ctx& c) {
  const uint32_t mask = c.ecx ? SafeRd32(c.ecx) : 0u;
  uint32_t res = 0x1Fu;
  if (mask) {
    const uint32_t limit = std::min<uint32_t>(SafeRd32(kFactionCountVa), 32u);
    for (uint32_t i = 0; i < limit; ++i) {
      if ((mask & (1u << i)) != 0u) {
        res = i;
        break;
      }
    }
  }
  c.eax = res;
  c.esp += 4u;
}

void f_004301E0(::recomp::Ctx& c) {
  const uint32_t cfg = SafeRd32(c.esp + 4u);
  const uint32_t mode = cfg ? SafeRd32(cfg + 0x70u) : 0u;
  uint32_t ok = 1u;
  if (mode == 2u) {
    uint32_t fac_team[64];
    for (uint32_t& t : fac_team) t = 0xFFFFFFFFu;
    uint32_t distinct = 0u;
    for (uint32_t s = 0; s < 31u; ++s) {
      const uint32_t slot = c.ecx + s * 0x1E4u;
      if (SafeRd8(slot) == 0u) continue;
      const uint32_t fid = SafeRd32(slot + 4u);
      const uint32_t team = SafeRd32(slot + 0x0Cu);
      if (fid >= 64u) {
        ok = 0u;
        break;
      }
      if (fac_team[fid] == 0xFFFFFFFFu) {
        fac_team[fid] = team;
        ++distinct;
      } else if (fac_team[fid] != team) {
        ok = 0u;
        break;
      }
    }
    if (ok && distinct <= 1u) ok = 0u;
  }
  c.eax = ok;
  c.esp += 8u;  // __thiscall ret 4
}

void hook_007C27B8(::recomp::Ctx& c) {
  c.eax = (c.eax > 3u) ? (c.eax - 3u) : 0u;
}

void hook_00414A54(::recomp::Ctx& c) {
  c.eax = 0xFFFFFFFFu;
}

void hook_0063991C(::recomp::Ctx& c) {
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  const uint32_t fac_vec = SafeRd32(kFactionVecVa);
  const uint32_t era = SafeRd32(c.ebx + 0xEC0u);

  std::vector<uint32_t> eligible;
  const uint32_t capped = std::min<uint32_t>(fcnt, 64u);
  if (fac_vec) {
    for (uint32_t f = 0; f < capped; ++f) {
      const uint32_t entry = fac_vec + f * kFactionStride;
      if (SafeRd8(entry + 0xBCu) == 0u) continue;
      if (era == 4u || (era < 4u && (SafeRd32(entry + 0xC0u) & (1u << era)) != 0u)) {
        eligible.push_back(f);
      }
    }
  }
  if (eligible.empty()) {
    for (uint32_t f = 0; f < capped; ++f) eligible.push_back(f);
  }

  uint32_t rng_state = c.eax ^ 0x9E3779B9u;
  auto next_idx = [&](uint32_t mod) -> uint32_t {
    if (mod == 0u) return 0u;
    rng_state = rng_state * 1664525u + 1013904223u;
    return (rng_state >> 16) % mod;
  };

  auto is_eligible = [&](uint32_t f) -> bool {
    if (f >= fcnt) return false;
    for (uint32_t e : eligible) {
      if (e == f) return true;
    }
    return false;
  };

  uint32_t player_fid = c.ebp;
  uint32_t ai_fid = c.eax;
  if (!is_eligible(player_fid) && !eligible.empty()) {
    player_fid = eligible[next_idx(static_cast<uint32_t>(eligible.size()))];
  }
  if (!is_eligible(ai_fid) || ai_fid == player_fid) {
    std::vector<uint32_t> others;
    for (uint32_t e : eligible) {
      if (e != player_fid) others.push_back(e);
    }
    if (!others.empty()) {
      ai_fid = others[next_idx(static_cast<uint32_t>(others.size()))];
    } else if (!eligible.empty()) {
      ai_fid = eligible[0];
    } else {
      ai_fid = 0u;
    }
  }

  c.ebp = player_fid;
  c.edi = ai_fid;
  SafeWr32(c.esp + 0x28u, player_fid);
  SafeWr32(c.esp + 0x30u, ai_fid);
}

void hook_0063A0D6(::recomp::Ctx& c) {
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  const uint8_t active = (c.ebp < fcnt) ? 1u : 0u;
  c.ecx = (c.ecx & ~0xFFu) | active;
  SafeWr8(c.esi, active);
}

void hook_0063A163(::recomp::Ctx& c) {
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  const uint32_t ai_fid = SafeRd32(c.esp + 0x30u);
  const uint8_t active = (ai_fid < fcnt) ? 1u : 0u;
  c.ecx = (c.ecx & ~0xFFu) | active;
  SafeWr8(c.esi, active);
}

void hook_0063355D(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esi + c.edx * 8u + 0x68u);
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  if (fid >= fcnt) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void hook_006335A2(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.eax);
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  if (fid >= fcnt) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void hook_006358D9(::recomp::Ctx& c) {
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  if (c.eax >= fcnt) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void hook_006328DA(::recomp::Ctx& c) {
  SafeWr32(c.esi + 0x04u, 0x40u);
}

void hook_0063294B(::recomp::Ctx& c) {
  SafeWr32(c.esi + 0x08u, 0x40u);
}

void hook_00637F17(::recomp::Ctx& c) {
  SafeWr32(c.edi + 0x14u, 0x40u);
}

void hook_00638416(::recomp::Ctx& c) {
  SafeWr32(c.esi + 0x38u, 0x40u);
}

void hook_006390D6(::recomp::Ctx& c) {
  SafeWr32(c.esi + 0x14u, 0x40u);
}

void hook_00631A66(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.ecx + c.eax * 8u + 0x68u);
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  if (fid >= fcnt) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void hook_00631AA0(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.eax);
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  if (fid >= fcnt) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void hook_00631FBB(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esi + 0x14u);
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  if (fid >= fcnt) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void hook_00633355(::recomp::Ctx& c) {
  const uint8_t active = (SafeRd32(c.ebx) < SafeRd32(kFactionCountVa)) ? 1u : 0u;
  c.ecx = (c.ecx & ~0xFFu) | active;
  SafeWr8(c.edi, active);
}

void hook_006349EA(::recomp::Ctx& c) {
  c.ecx = c.esi;
  const uint8_t active = (SafeRd32(c.ebp) < SafeRd32(kFactionCountVa)) ? 1u : 0u;
  c.edx = (c.edx & ~0xFFu) | active;
  SafeWr8(c.esi, active);
}

void hook_00636E40(::recomp::Ctx& c) {
  const uint8_t active = (c.edi < SafeRd32(kFactionCountVa)) ? 1u : 0u;
  c.edx = (c.edx & ~0xFFu) | active;
  SafeWr32(c.ecx + 0x0Cu, c.eax);
  SafeWr8(c.ecx, active);
}

void hook_00636EAE(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esi + 0x14u);
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  if (fid >= fcnt) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void hook_00638C0D(::recomp::Ctx& c) {
  const uint8_t active = (c.ecx < SafeRd32(kFactionCountVa)) ? 1u : 0u;
  c.eax = (c.eax & ~0xFFu) | active;
  SafeWr32(c.edi + 0x04u, c.edx);
  SafeWr8(c.ebx, active);
}

void f_00620EB0(::recomp::Ctx& c) {
  SafeWr32(kRelocBattlePtrVa, c.ecx);
  for (uint32_t i = 0; i < 64u; ++i) {
    SafeWr32(kRelocBattleAllianceVa + i * 4u, 0xFFFFFFFFu);
  }
  g_battle_setup_masks[0] = 0ULL;
  g_battle_setup_masks[1] = 0ULL;
  g_battle_hist_mask = 0ULL;
  g_battle_single_mask = 0ULL;
  f_00620EB0_lifted(c);
}

void f_006112B0(::recomp::Ctx& c) {
  SafeWr32(kRelocBattlePtrVa, c.ecx);
  for (uint32_t i = 0; i < 64u; ++i) {
    SafeWr32(kRelocBattleAllianceVa + i * 4u, 0xFFFFFFFFu);
  }
  g_battle_setup_masks[0] = 0ULL;
  g_battle_setup_masks[1] = 0ULL;
  g_battle_hist_mask = 0ULL;
  g_battle_single_mask = 0ULL;
  f_006112B0_lifted(c);
}

namespace {
inline void RecordBattleSetupMaskBit(::recomp::Ctx& c, uint64_t& target_mask) {
  const uint32_t fid = c.eax;
  if (fid < 64u) {
    target_mask |= (1ULL << fid);
  }
  c.edx = (fid < 32u) ? (1u << fid) : 0u;
}
}  // namespace

void f_00D48070(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  const uint32_t out_ptr = c.ecx;
  const uint32_t fid = SafeRd32(c.esp + 4u);
  if (ret == 0x0061C9B3u || ret == 0x0061DA1Eu || ret == 0x0061E499u) {
    g_battle_setup_masks[0] = (fid < 64u) ? (1ULL << fid) : 0ULL;
  } else if (ret == 0x0061C9CAu || ret == 0x0061DA35u || ret == 0x0061E4B3u) {
    g_battle_setup_masks[1] = (fid < 64u) ? (1ULL << fid) : 0ULL;
  } else if (ret == 0x00AC1973u) {
    g_battle_single_mask = (fid < 64u) ? (1ULL << fid) : 0ULL;
  }
  const uint32_t all_factions = SafeRd32(0x0161F3B8u);
  uint32_t mask32 = (fid < 32u) ? (1u << fid) : 0u;
  if (fid == all_factions) {
    mask32 = (fid >= 32u) ? 0xFFFFFFFFu : ((1u << fid) - 1u);
  }
  if (out_ptr) SafeWr32(out_ptr, mask32);
  c.edx = out_ptr;
  c.ecx = fid;
  c.eax = mask32;
  c.esp += 8u;  // ret 4
}

void hook_0061CA03(::recomp::Ctx& c) { RecordBattleSetupMaskBit(c, g_battle_setup_masks[0]); }
void hook_0061DA5D(::recomp::Ctx& c) { RecordBattleSetupMaskBit(c, g_battle_setup_masks[0]); }
void hook_0061E4EF(::recomp::Ctx& c) { RecordBattleSetupMaskBit(c, g_battle_setup_masks[0]); }

void hook_0061CA83(::recomp::Ctx& c) { RecordBattleSetupMaskBit(c, g_battle_setup_masks[1]); }
void hook_0061DA91(::recomp::Ctx& c) { RecordBattleSetupMaskBit(c, g_battle_setup_masks[1]); }
void hook_0061E55F(::recomp::Ctx& c) { RecordBattleSetupMaskBit(c, g_battle_setup_masks[1]); }

void hook_00471727(::recomp::Ctx& c) { RecordBattleSetupMaskBit(c, g_battle_hist_mask); }

void hook_00612EA6(::recomp::Ctx& c) {
  c.edx = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 0x100u) : 0u;
}

void hook_008C4DBB(::recomp::Ctx& c) {
  if (c.edi >= 0x10000u) SafeWr32(c.edi + 0x0Cu, 0xFFFFFFFFu);
}

void hook_008C4DD4(::recomp::Ctx& c) {
  if (!g_last_culture_lookup_found) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void f_008C5740(::recomp::Ctx& c) {
  const uint32_t db = c.ecx;
  const uint32_t engine_type = SafeRd32(c.esp + 4u);
  const uint32_t culture_id = SafeRd32(c.esp + 8u);
  const uint32_t tier = SafeRd32(c.esp + 12u);
  const int32_t count = (db >= 0x10000u) ? static_cast<int32_t>(SafeRd32(db + 0x3AE04u)) : 0;

  uint32_t exact = 0u;
  uint32_t fallback_tier = 0u;
  uint32_t fallback_type = 0u;
  for (int32_t i = 0; i < count; ++i) {
    const uint32_t e = db + 4u + static_cast<uint32_t>(i) * 0x75Cu;
    const uint32_t e_type = SafeRd32(e + 0xB4u);
    if (e_type != engine_type) continue;
    if (!fallback_type) fallback_type = e;
    const uint32_t e_tier = SafeRd32(e + 0xB8u);
    const bool tier_ok = (e_tier == 0u || e_tier == tier);
    if (tier_ok && !fallback_tier) fallback_tier = e;
    const uint32_t e_mask = SafeRd32(e + 0x0Cu);
    const bool culture_ok =
        (e_mask == 0xFFFFFFFFu) ||
        (culture_id < 32u && (e_mask & (1u << culture_id)) != 0u);
    if (culture_ok && tier_ok) {
      exact = e;
      break;
    }
  }

  uint32_t result = exact;
  if (!result) {
    result = fallback_tier ? fallback_tier : fallback_type;
    if (result) {
      static std::atomic<uint32_t> fallback_logs{0};
      if (fallback_logs.fetch_add(1) < 16u) {
        mfmtw::qol::DiagLog(
            "extender",
            "EngineDB::GetEngine fallback type=%u culture=%u tier=%u -> 0x%08X",
            engine_type, culture_id, tier, result);
      }
    }
  }
  c.eax = result;
  c.esp += 16u;  // ret 0xC
}

void f_0064BCA0(::recomp::Ctx& c) {
  if (SafeRd32(c.esp + 4u) < 0x10000u) {
    c.eax = 0u;
    c.esp += 12u;  // ret 8
    return;
  }
  f_0064BCA0_lifted(c);
}

void f_004758F0(::recomp::Ctx& c) {
  for (uint64_t& m : g_battle_team_masks) m = 0ULL;
  f_004758F0_lifted(c);
}

void hook_00475C95(::recomp::Ctx& c) {
  const uint32_t fid = c.esi;
  const uint32_t team = c.eax;
  if (team < 8u && fid < 64u) {
    g_battle_team_masks[team] |= (1ULL << fid);
  }
  const uint32_t bit = 1u << (fid & 31u);
  c.edx = bit;
  c.ecx = 0x1Fu;
  SafeWr32(c.esp + 0x94u, fid);
  if (team < 8u) {
    const uint32_t slot = c.esp + team * 4u + 0x98u;
    SafeWr32(slot, SafeRd32(slot) | bit);
  }
}

void f_00611400(::recomp::Ctx& c) {
  const uint32_t ret = SafeRd32(c.esp);
  const uint32_t battle = c.ecx;
  const uint32_t mask32 = SafeRd32(c.esp + 4u);
  const uint32_t team_idx = c.esi;
  const uint32_t alliance_idx = (battle >= 0x10000u) ? SafeRd32(battle + 0xCA78u) : 0u;
  uint64_t mask64 = static_cast<uint64_t>(mask32);
  bool have_64 = false;
  if ((ret == 0x004765E4u || ret == 0x0047661Bu) && team_idx < 8u &&
      g_battle_team_masks[team_idx] != 0ULL) {
    mask64 = g_battle_team_masks[team_idx];
    have_64 = true;
  } else if (ret == 0x0061CAEDu || ret == 0x0061DABFu || ret == 0x0061E5C2u) {
    if (g_battle_setup_masks[0] != 0ULL) {
      mask64 = g_battle_setup_masks[0];
      have_64 = true;
    }
    g_battle_setup_masks[0] = 0ULL;
  } else if (ret == 0x0061CB15u || ret == 0x0061DAE4u || ret == 0x0061E5EDu) {
    if (g_battle_setup_masks[1] != 0ULL) {
      mask64 = g_battle_setup_masks[1];
      have_64 = true;
    }
    g_battle_setup_masks[1] = 0ULL;
  } else if (ret == 0x00471783u) {
    if (g_battle_hist_mask != 0ULL) {
      mask64 = g_battle_hist_mask;
      have_64 = true;
    }
    g_battle_hist_mask = 0ULL;
  } else if (ret == 0x00AC197Eu) {
    if (g_battle_single_mask != 0ULL) {
      mask64 = g_battle_single_mask;
      have_64 = true;
    }
    g_battle_single_mask = 0ULL;
  }
  if (have_64) {
    SafeWr32(c.esp + 4u, static_cast<uint32_t>(mask64 & 0xFFFFFFFFULL));
  }
  f_00611400_lifted(c);
  if (battle >= 0x10000u && battle == SafeRd32(kRelocBattlePtrVa)) {
    for (uint32_t fid = 0; fid < 64u; ++fid) {
      if ((mask64 & (1ULL << fid)) != 0ULL) {
        SafeWr32(kRelocBattleAllianceVa + fid * 4u, alliance_idx);
      }
    }
  }
}

void hook_00616174(::recomp::Ctx& c) {
  if (!g_last_faction_lookup_found) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void hook_00413ED5(::recomp::Ctx& c) {
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  if (c.esi >= fcnt || (c.esi == 0x1Fu && !g_last_faction_lookup_found)) {
    c.eflags |= 0x40u;
  } else {
    c.eflags &= ~0x40u;
  }
}

void hook_006339D2(::recomp::Ctx& c) {
  const uint32_t mgr = c.edi;
  const uint32_t fcnt = SafeRd32(kFactionCountVa);
  const bool free_team = ((c.ebx & 0xFFu) == 0u) &&
                         (SafeRd32(mgr + 0x30u) == 6u) &&
                         (SafeRd32(mgr + 0x40u) == 0xFFFFFFFFu);
  uint32_t fac_team[64];
  for (uint32_t& t : fac_team) t = 0xFFFFFFFFu;
  bool conflict = false;
  for (uint32_t s = 0; s < 8u; ++s) {
    const uint32_t slot = mgr + 0x64u + s * 0x1C8u;
    if (SafeRd8(slot) == 0u) continue;
    const uint32_t fid = SafeRd32(slot + 4u);
    if (fid >= fcnt || fid >= 64u) continue;
    const uint32_t raw_team = SafeRd32(slot + 0x10u);
    const uint32_t team = free_team ? (raw_team & 3u) : (raw_team & 1u);
    if (fac_team[fid] == 0xFFFFFFFFu) {
      fac_team[fid] = team;
    } else if (fac_team[fid] != team) {
      conflict = true;
      break;
    }
  }
  c.ebx = SafeRd32(c.esp);
  c.ebp = SafeRd32(c.esp + 4u);
  c.edi = SafeRd32(c.esp + 8u);
  c.esp += 12u;
  c.eax = conflict ? 0xBu : 5u;
}

constexpr uint32_t kRelocCampInOrderVa = 0x28200000u;
constexpr uint32_t kRelocCampByIdVa = 0x28200200u;
constexpr uint32_t kRelocCampPtrVa = 0x28200F00u;
constexpr uint32_t kRelocUiFlagsPtrVa = 0x28200F10u;
constexpr uint32_t kRelocUiHudPtrVa = 0x28200F20u;
constexpr uint32_t kRelocUiHudVa = 0x28210000u;
constexpr uint32_t kRelocUiFlagsVa = 0x28210200u;
constexpr uint32_t kRelocMapMatPrimaryVa = 0x28211000u;
constexpr uint32_t kRelocMapMatSecondaryVa = 0x28212100u;
constexpr uint32_t kRelocDiploMatrixAVa = 0x28218000u;  // 64 * 64 * 4 = 0x4000 (16 KB)
constexpr uint32_t kRelocDiploTableVa = 0x28220000u;

void f_00478660(::recomp::Ctx& c) {
  SafeWr32(kRelocCampPtrVa, c.ecx);
  for (uint32_t i = 0; i < 64u; ++i) {
    SafeWr32(kRelocCampInOrderVa + i * 4u, 0u);
    SafeWr32(kRelocCampByIdVa + i * 4u, 0u);
  }
  f_00478660_lifted(c);
}

void f_004783A0(::recomp::Ctx& c) {
  const uint32_t this_va = c.ecx;
  f_004783A0_lifted(c);
  if (SafeRd32(kRelocCampPtrVa) == this_va) {
    SafeWr32(kRelocCampPtrVa, 0u);
  }
}

void f_00474450(::recomp::Ctx& c) {
  const uint32_t camp = c.ecx;
  if (camp && camp == SafeRd32(kRelocCampPtrVa)) {
    for (uint32_t i = 0; i < 64u; ++i) {
      SafeWr32(kRelocCampByIdVa + i * 4u, 0u);
    }
  }
  f_00474450_lifted(c);
  if (camp && camp == SafeRd32(kRelocCampPtrVa)) {
    for (uint32_t i = 0; i < 31u; ++i) {
      SafeWr32(camp + 0x228u + i * 4u, SafeRd32(kRelocCampInOrderVa + i * 4u));
      SafeWr32(camp + 0x2A4u + i * 4u, SafeRd32(kRelocCampByIdVa + i * 4u));
    }
  }
}

void f_0046C510(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esp + 4u);
  uint32_t fac = 0u;
  if (c.ecx && c.ecx == SafeRd32(kRelocCampPtrVa)) {
    if (fid < 64u) fac = SafeRd32(kRelocCampByIdVa + fid * 4u);
  } else if (fid < 31u && c.ecx) {
    fac = SafeRd32(c.ecx + 0x2A4u + fid * 4u);
  }
  c.eax = (fac != 0u) ? 1u : 0u;
  c.esp += 8u;
}

// Settlement::GetCulture (stock 005D8DE0): the owner faction's culture, or the
// faction type's culture when the faction is not in the campaign. Looks the
// faction up through the relocated 64-slot table so owners 31+ resolve, and
// falls back to the faction type when the slot holds no live faction (for
// instance while the campaign is being torn down) instead of reading through
// a stale pointer.
// UI::TEXTURE_CACHE_DETAILS release (00B65AF0, thiscall(pool, node), ret 4).
// A node's destructor releases its three child nodes (+0x20..+0x28) through
// this function before clearing the slots, so a node reachable from its own
// subtree recursed until the guest stack ran out (TE settlement panel). A
// node already being released on this thread is skipped: it is freed once,
// by the outer release.
void f_00B65AF0(::recomp::Ctx& c) {
  thread_local std::vector<uint32_t> releasing;
  const uint32_t node = SafeRd32(static_cast<uint32_t>(c.esp) + 4u);
  if (std::find(releasing.begin(), releasing.end(), node) != releasing.end() ||
      releasing.size() >= 256u) {
    static std::atomic<uint32_t> logs{0};
    if (logs.fetch_add(1) < 8u) {
      mfmtw::qol::DiagLog("extender",
                          "ui texture cache: node %08X re-entered at depth %zu (children %08X %08X %08X)",
                          node, releasing.size(), SafeRd32(node + 0x20u), SafeRd32(node + 0x24u),
                          SafeRd32(node + 0x28u));
    }
    c.eax = (static_cast<uint32_t>(c.eax) & ~0xFFu) | 1u;
    c.esp = static_cast<uint32_t>(c.esp) + 8u;  // ret 4
    return;
  }
  const uint32_t vtbl = (node >= 0x10000u && Mapped(node, 4u)) ? SafeRd32(node) : 0u;
  const uint32_t dtor =
      (vtbl >= 0x012E0000u && vtbl < 0x01500000u && Mapped(vtbl, 4u)) ? SafeRd32(vtbl) : 0u;
  if (dtor < 0x00401000u || dtor >= 0x012E0000u) {
    c.eax = (static_cast<uint32_t>(c.eax) & ~0xFFu) | 1u;
    c.esp = static_cast<uint32_t>(c.esp) + 8u;  // ret 4
    return;
  }
  releasing.push_back(node);
  f_00B65AF0_lifted(c);
  releasing.pop_back();
}

// UniString handle check: a handle object holds a pointer to a refcounted
// buffer whose first word is the count.
bool ValidUniHandle(uint32_t h) {
  if (!h || !Mapped(h, 4)) return false;
  const uint32_t buf = SafeRd32(h);
  return buf != 0u && Mapped(buf, 2);
}

uint32_t EmptyUniHandle(::recomp::Ctx& c) {
  static uint32_t handle = 0;
  if (!handle) {
    const uint32_t h = static_cast<uint32_t>(recomp::HeapAllocProcess(16u, true));
    if (!h) return 0;
    const auto saved = c;
    c.ecx = h;
    recomp::CallGuest(c, 0x00F01EB0u, {0x012E93E0u});  // UniString(const char* "")
    c = saved;
    handle = h;
  }
  return handle;
}

// 008DA354 push eax, before settlement->name_localised (+0x1F8) = region's
// localised name (eax). A region whose localised name handle was empty
// crashed loading a custom campaign (TE Stormcloak); it gets an empty name.
void hook_008DA354(::recomp::Ctx& c) {
  uint32_t src = static_cast<uint32_t>(c.eax);
  const uint32_t esi = static_cast<uint32_t>(c.esi);
  const uint32_t dst = esi + 0x1F8u;
  const bool src_ok = ValidUniHandle(src);
  const bool dst_ok = ValidUniHandle(dst);
  if (!src_ok || !dst_ok) {
    static std::atomic<uint32_t> logs{0};
    if (logs.fetch_add(1) < 8u) {
      mfmtw::qol::DiagLog("extender",
                          "settlement %08X (%s): localised region name handle %08X ok=%d, dest ok=%d (edi %08X)",
                          esi, ReadGuestCString(SafeRd32(esi + 0x10u)).c_str(), src, src_ok ? 1 : 0,
                          dst_ok ? 1 : 0, static_cast<uint32_t>(c.edi));
    }
    if (!dst_ok) {
      const auto saved = c;
      c.ecx = dst;
      recomp::CallGuest(c, 0x00F01EB0u, {0x012E93E0u});
      c = saved;
    }
    if (!src_ok) {
      const uint32_t e = EmptyUniHandle(c);
      if (e) src = e;
    }
  }
  c.esp = static_cast<uint32_t>(c.esp) - 4u;
  recomp::Wr32(static_cast<uint32_t>(c.esp), src);
}

// Playable-faction masks. 008D36C0 (cdecl(uint32_t* out, kind)) builds a
// 32-bit mask of the factions whose descriptor allows `kind` (4 = any), and
// 006319C0 (thiscall(campaign setup 02C6F2B8, fid)) tests bit fid of the copy
// at +0x1C. `1 << fid` wraps at 32, so faction 34 (TE volkiharclan) read the
// bit of faction 2. The low word keeps stock bits 0..31; bits 32..63 live
// here per kind, and the setup's current kind is at +0xEC0.
std::array<std::atomic<uint32_t>, 5> g_playable_hi{};

void f_008D36C0(::recomp::Ctx& c) {
  const uint32_t esp = static_cast<uint32_t>(c.esp);
  const uint32_t out = SafeRd32(esp + 4u);
  const uint32_t kind = SafeRd32(esp + 8u);
  if (kind > 4u) { f_008D36C0_lifted(c); return; }
  const uint32_t base = SafeRd32(kFactionVecVa);
  const uint32_t count = std::min<uint32_t>(std::max(SafeRd32(kFactionCountVa), g_real_factions), 64u);
  uint64_t mask = 0;
  for (uint32_t f = 0; base && f < count; ++f) {
    const uint32_t d = base + f * kFactionStride;
    if (SafeRd8(d + 0xBCu) == 0) continue;
    if (kind == 4u || (SafeRd32(d + 0xC0u + 4u * (kind >> 5)) & (1u << (kind & 31u))) != 0)
      mask |= uint64_t{1} << f;
  }
  g_playable_hi[kind].store(static_cast<uint32_t>(mask >> 32));
  SafeWr32(out, static_cast<uint32_t>(mask));
  c.eax = out;
  c.esp = esp + 4u;  // cdecl ret
}

void f_006319C0(::recomp::Ctx& c) {
  const uint32_t esp = static_cast<uint32_t>(c.esp);
  const uint32_t self = static_cast<uint32_t>(c.ecx);
  const uint32_t fid = SafeRd32(esp + 4u);
  bool on = false;
  if (fid < 32u) {
    on = (SafeRd32(self + 0x1Cu) & (1u << fid)) != 0;
  } else if (fid < 64u) {
    const uint32_t kind = SafeRd32(self + 0xEC0u);
    if (kind <= 4u) on = (g_playable_hi[kind].load() & (1u << (fid - 32u))) != 0;
  }
  c.eax = on ? 1u : 0u;
  c.esp = esp + 8u;  // thiscall ret 4
}

// Campaign map settlements: 200 -> 256. The strat map (02C2BF0C, inside the
// game blob at 02C2BF00 + 0x2165C, 0x1B7D8 bytes) keeps its settlements
// inline, 200 entries of 0x21C at +0x7C, followed by other fields from
// +0x1A65C. Custom campaigns with more regions (TE Stormcloak and 4Crisis
// have 224; M2EX allows 255) wrote past it. The lift relocates the map to
// 28310000 with room for 256 entries and its tail fields to 28331D00
// (struct_remap on both pointers); these hooks raise the stock counts.
// The campaign world blob (static at 0x02BB7088) is built by a lazily-run
// constructor that can run before the CRT initialiser that stores its address
// in 0x02C2BF00. The strategy map relocation (struct_remap on 0x02C2BF00 /
// 0x02C2BF0C) keys on those pointers, so record them before the constructor
// runs; otherwise the map is built in place and later read at its relocated
// home (empty vtables -> fault at 004AF394 loading a campaign).
constexpr uint32_t kWorldBlobPtrVa = 0x02C2BF00u;
constexpr uint32_t kStratMapPtrVa = 0x02C2BF0Cu;
constexpr uint32_t kWorldBlobVa = 0x02BB7088u;
constexpr uint32_t kStratMapRelocVa = 0x28310000u;
void f_00AC3DE0(::recomp::Ctx& c) {
  const uint32_t blob = c.ecx;
  const uint32_t before = SafeRd32(kWorldBlobPtrVa);
  if (blob == kWorldBlobVa && before == 0u) SafeWr32(kWorldBlobPtrVa, blob);
  mfmtw::qol::DiagLog("extender", "world blob ctor this=%08X ptr was %08X", blob, before);
  f_00AC3DE0_lifted(c);
}
// The world-pointer table at 02C1B8B0 (static initialiser 012CED80) is filled
// from the blob address before 02C2BF00 is set, so its strategy map pointer
// (+0x24) kept the unrelocated address. Set the blob pointer first.
void f_00AC1F50(::recomp::Ctx& c) {
  const uint32_t blob = SafeRd32(c.esp + 4u);
  if (blob == kWorldBlobVa && SafeRd32(kWorldBlobPtrVa) == 0u) SafeWr32(kWorldBlobPtrVa, blob);
  f_00AC1F50_lifted(c);
  if (c.eax >= 0x10000u)
    mfmtw::qol::DiagLog("extender", "world pointer table: strategy map at %08X", SafeRd32(c.eax + 0x24u));
}
void f_004AF190(::recomp::Ctx& c) {
  mfmtw::qol::DiagLog("extender", "strategy map ctor this=%08X (map ptr %08X)", c.ecx,
                      SafeRd32(kStratMapPtrVa));
  if (c.ecx == kStratMapRelocVa) {
    SafeWr32(kStratMapPtrVa, kStratMapRelocVa);
    SafeWr32(0x02C2BF10u, kStratMapRelocVa);
  }
  f_004AF190_lifted(c);
}
constexpr uint32_t kMapSettlementSlots = 256u;
constexpr uint32_t kMapSettlementStride = 0x21Cu;

void SetCmpFlags(::recomp::Ctx& c, uint32_t a, uint32_t b) {
  const uint32_t r = a - b;
  uint32_t f = c.eflags & ~0x8D5u;
  if (a < b) f |= 0x1u;
  if (!(__builtin_popcount(r & 0xFFu) & 1)) f |= 0x4u;
  if ((a ^ b ^ r) & 0x10u) f |= 0x10u;
  if (r == 0) f |= 0x40u;
  if (r & 0x80000000u) f |= 0x80u;
  if (((a ^ b) & (a ^ r)) & 0x80000000u) f |= 0x800u;
  c.eflags = f;
}

void PushImm(::recomp::Ctx& c, uint32_t v) {
  c.esp = static_cast<uint32_t>(c.esp) - 4u;
  recomp::Wr32(static_cast<uint32_t>(c.esp), v);
}

// Map ctor / dtor: construct and destroy all entries.
void hook_004AF2CB(::recomp::Ctx& c) { PushImm(c, kMapSettlementSlots); }
void hook_004B0086(::recomp::Ctx& c) { PushImm(c, kMapSettlementSlots); }
// Map reset: reset all entries.
void hook_004AE690(::recomp::Ctx& c) { c.ebp = kMapSettlementSlots; }
// Add settlement: capacity check.
void hook_004AEE42(::recomp::Ctx& c) { SetCmpFlags(c, static_cast<uint32_t>(c.ecx), kMapSettlementSlots); }
// Script commands: settlement index range and the all-settlements walk.
void hook_00A84C16(::recomp::Ctx& c) {
  SetCmpFlags(c, static_cast<uint32_t>(c.esi), kMapSettlementSlots * kMapSettlementStride);
}
void hook_00A84A89(::recomp::Ctx& c) { SetCmpFlags(c, static_cast<uint32_t>(c.ebp), kMapSettlementSlots); }
void hook_00A84E25(::recomp::Ctx& c) { SetCmpFlags(c, static_cast<uint32_t>(c.ebp), kMapSettlementSlots); }
void hook_00A85325(::recomp::Ctx& c) { SetCmpFlags(c, static_cast<uint32_t>(c.ebp), kMapSettlementSlots); }

// Strategy map tail fields addressed without a plain base+disp (the lift's
// struct_remap only sees `[map + disp (+ index)]`): the settlement group
// array at +0x1A660 (stride 0x10, count at +0x1A7A0) in 004A4300 / 0049FA70.
uint32_t MapTailAddr(uint32_t map, uint32_t off) {
  if (map && map == SafeRd32(0x02C2BF0Cu) && off >= 0x1A65Cu && off < 0x1B7D8u)
    return 0x28331D00u + (off - 0x1A65Cu);
  return map + off;
}
void hook_004A4371(::recomp::Ctx& c) {  // lea ecx,[eax+0x1a66]; shl ecx,4; mov [ecx+esi],eax
  const uint32_t idx = c.eax;
  c.ecx = (idx + 0x1A66u) << 4;
  recomp::Wr32(MapTailAddr(c.esi, c.ecx), idx);
}
void hook_004A438B(::recomp::Ctx& c) {  // lea ecx,[eax+esi+0x1a664]
  c.ecx = MapTailAddr(c.esi, c.eax + 0x1A664u);
}
void hook_004A43A1(::recomp::Ctx& c) {  // add ecx,0x1a66; shl ecx,4; add ecx,esi
  c.ecx = MapTailAddr(c.esi, (c.ecx + 0x1A66u) << 4);
}
void hook_0049FAC9(::recomp::Ctx& c) {  // lea ecx,[edx+ebx+0x1a664]
  c.ecx = MapTailAddr(c.ebx, c.edx + 0x1A664u);
}

// Replaces 004A4600 whose 200x8-byte stack array overflows when settlement
// count >= 200 (e.g. TE Stormcloak/4Crisis with 224 settlements).
void f_004A4600(::recomp::Ctx& c) {
  const auto saved = c;
  const uint32_t saved_esp = c.esp;
  const uint32_t self = c.ecx;
  const uint32_t map_ptr = SafeRd32(0x02C2BF0Cu);
  const uint32_t sett_count = SafeRd32(MapTailAddr(self, 0x1A65Cu));
  const uint32_t group_count = SafeRd32(MapTailAddr(self, 0x1A7A0u));
  const uint32_t slots = std::max<uint32_t>(kMapSettlementSlots, sett_count);
  std::vector<float> vals(slots, 0.0f);
  std::vector<uint8_t> flags(slots, 0u);

  uint32_t attempts = 0u;
  for (uint32_t g = 0u; g < group_count; ++g) {
    const uint32_t grp_va = MapTailAddr(self, 0x1A664u + g * 0x10u);
    const uint32_t grp_arr = SafeRd32(grp_va);
    const uint32_t grp_len = SafeRd32(grp_va + 8u);
    const uint32_t target = (grp_len >> 2) + 1u;
    uint32_t picked = 0u;
    if (grp_len == 0u) continue;
    while (true) {
      c = saved;
      c.ecx = SafeRd32(0x02C2BF1Cu);
      const uint32_t rng = static_cast<uint32_t>(recomp::CallGuest(c, 0x00467D60u, {}));
      c = saved;
      c.ecx = rng;
      const uint32_t r = static_cast<uint32_t>(recomp::CallGuest(c, 0x00F1EB60u, {0u, grp_len - 1u}));
      const uint32_t s_idx = SafeRd32(grp_arr + r * 4u);
      if (s_idx < slots && flags[s_idx] == 0u) {
        const uint32_t s_va = self + s_idx * kMapSettlementStride;
        const uint32_t nb_cnt = SafeRd32(s_va + 0x230u);
        const uint32_t nb_arr = SafeRd32(s_va + 0x228u);
        bool nb_flagged = false;
        for (uint32_t k = 0u; k < nb_cnt; ++k) {
          const uint32_t nb_idx = SafeRd32(nb_arr + k * 0x58u + 4u);
          if (nb_idx < slots && flags[nb_idx] != 0u) {
            nb_flagged = true;
            break;
          }
        }
        if (!nb_flagged) {
          c = saved;
          c.ecx = SafeRd32(0x02C2BF1Cu);
          const uint32_t rng2 = static_cast<uint32_t>(recomp::CallGuest(c, 0x00467D60u, {}));
          c = saved;
          c.ecx = rng2;
          const uint32_t coin = static_cast<uint32_t>(recomp::CallGuest(c, 0x00F1EB20u, {1u}));
          float val = 0.0f;
          if (coin != 0u) {
            const uint32_t bits = SafeRd32(0x012ECF3Cu);
            std::memcpy(&val, &bits, sizeof(val));
          }
          ++picked;
          vals[s_idx] = val;
          flags[s_idx] = 1u;
        }
      }
      ++attempts;
      if (attempts == 0x3E8u) {
        attempts = 0u;
        break;
      }
      if (picked == target) break;
    }
  }

  c = saved;
  const uint32_t init_buf = static_cast<uint32_t>(recomp::CallGuest(c, 0x011D311Eu, {0x20u}));
  const uint32_t vec_va = static_cast<uint32_t>(recomp::HeapAllocProcess(12u, true));
  if (vec_va) {
    SafeWr32(vec_va + 0u, init_buf);
    SafeWr32(vec_va + 4u, 8u);
    SafeWr32(vec_va + 8u, 0u);
    c = saved;
    c.ecx = SafeRd32(0x02C2BF1Cu);
    recomp::CallGuest(c, 0x004736E0u, {vec_va});
    const uint32_t v_buf = SafeRd32(vec_va + 0u);
    const uint32_t v_cnt = SafeRd32(vec_va + 8u);
    for (uint32_t i = 0u; i < sett_count; ++i) {
      if (SafeRd8(map_ptr + i * kMapSettlementStride + 0xCCu) != 0u) continue;
      const uint32_t sett_ptr = self + 0x7Cu + i * kMapSettlementStride;
      for (uint32_t j = 0u; j < v_cnt; ++j) {
        const uint32_t item = SafeRd32(v_buf + j * 4u);
        c = saved;
        c.ecx = item;
        const uint32_t match = static_cast<uint32_t>(recomp::CallGuest(c, 0x00467850u, {sett_ptr}));
        if ((match & 0xFFu) != 0u) {
          vals[i] = 0.0f;
          flags[i] = 1u;
        }
      }
    }
    if (v_buf) {
      c = saved;
      recomp::CallGuest(c, 0x011D3C60u, {v_buf});
    }
    recomp::HeapFreeProcess(vec_va);
  }

  for (uint32_t i = 0u; i < sett_count; ++i) {
    if (SafeRd8(map_ptr + i * kMapSettlementStride + 0xCCu) != 0u) continue;
    const uint32_t nb_arr = SafeRd32(self + i * kMapSettlementStride + 0x228u);
    const uint32_t nb_cnt = SafeRd32(self + i * kMapSettlementStride + 0x230u);
    uint32_t used = 0u;
    for (uint32_t k = 0u; k < nb_cnt; ++k) {
      const uint32_t nb_idx = SafeRd32(nb_arr + k * 0x58u + 4u);
      if (SafeRd8(map_ptr + nb_idx * kMapSettlementStride + 0xCCu) == 0u && flags[i] == 0u) {
        if (nb_idx < slots) vals[i] += vals[nb_idx];
        ++used;
      }
    }
    if (used != 0u) {
      flags[i] = 1u;
      vals[i] /= static_cast<float>(used);
    }
  }

  for (uint32_t i = 0u; i < sett_count; ++i) {
    if (SafeRd8(map_ptr + i * kMapSettlementStride + 0xCCu) != 0u) continue;
    const uint32_t ebp = self + 0xA4u + i * kMapSettlementStride;
    int32_t iv = static_cast<int32_t>(std::lrint(vals[i]));
    if (iv < 0) iv = 0;
    else if (iv > 3) iv = 3;
    SafeWr32(ebp + 0x1E4u, static_cast<uint32_t>(iv));
    if (iv == 0) {
      const int32_t cur_v = static_cast<int32_t>(SafeRd32(ebp));
      if (cur_v < 4) SafeWr32(ebp, static_cast<uint32_t>(cur_v + 1));
    } else {
      SafeWr32(ebp, 0u);
    }
    const uint32_t arr48 = SafeRd32(self + 0x48u);
    const uint32_t cnt174 = SafeRd32(ebp + 0x174u);
    const uint32_t arr16c = SafeRd32(ebp + 0x16Cu);
    for (uint32_t k = 0u; k < cnt174; ++k) {
      const uint32_t obj_idx = SafeRd32(arr16c + k * 4u);
      const uint32_t obj_va = arr48 + obj_idx * 0x34u;
      if ((SafeRd8(obj_va + 0x20u) & 1u) != 0u) {
        c = saved;
        c.ecx = SafeRd32(0x02C2BF1Cu);
        const uint32_t rng3 = static_cast<uint32_t>(recomp::CallGuest(c, 0x00467D60u, {}));
        c = saved;
        c.ecx = rng3;
        const int32_t r3 = static_cast<int32_t>(recomp::CallGuest(c, 0x00F1EAE0u, {}));
        if (r3 <= 10) {
          SafeWr32(obj_va + 0x20u, SafeRd32(obj_va + 0x20u) & ~1u);
          c = saved;
          c.ecx = ebp - 0x28u;
          recomp::CallGuest(c, 0x004981A0u, {obj_idx});
        }
      }
    }
    c = saved;
    recomp::CallGuest(c, 0x0098E1C0u, {});
  }

  c = saved;
  c.esp = saved_esp + 4u;
}

// ---------------------------------------------------------------------------
// Factions 32..63 in the campaign picker.
//
// The front end uses faction id 31 (0x1F) as "no faction / random" and sizes
// its per-faction state for 31 factions, so with more factions (TE: 38)
// everything from 31 up was left out of the picker, or wrapped `1 << fid` onto
// faction fid-32. 0x1F stays the sentinel (it is compared in hundreds of
// places), and every real faction 32..63 is let through where the stock code
// asks "fid < 31"; with 31 or fewer factions nothing here changes behaviour.
uint32_t FacLim64() {
  return std::min<uint32_t>(std::max(SafeRd32(kFactionCountVa), g_real_factions), 64u);
}
bool HighFid(uint32_t v) { return v >= 32u && v < FacLim64(); }
// For a stock `cmp v, 0x1F` followed by an ordered jump/setcc meaning "is a
// real faction": factions 32..63 compare like faction 0.
void Fid32Cmp(::recomp::Ctx& c, uint32_t v) { SetCmpFlags(c, HighFid(v) ? 0u : v, 0x1Fu); }

// Campaign setup (02C6F2B8) playable test, 64-bit (see f_006319C0).
bool SetupPlayable(uint32_t self, uint32_t fid) {
  if (fid < 32u) return (SafeRd32(self + 0x1Cu) & (1u << fid)) != 0;
  if (fid < 64u) {
    const uint32_t kind = SafeRd32(self + 0xEC0u);
    if (kind <= 4u) return (g_playable_hi[kind].load() & (1u << (fid - 32u))) != 0;
  }
  return false;
}
// ZF = !playable, as after `test mask, 1 << fid`.
void SetPlayableFlags(::recomp::Ctx& c, bool playable) { SetCmpFlags(c, playable ? 1u : 0u, 0u); }

void hook_00CBCFF4(::recomp::Ctx& c) {  // faction button: keep, not hide
  static std::atomic<uint32_t> logs{0};
  if (logs.fetch_add(1) < 80u)
    mfmtw::qol::DiagLog("extender", "faction button %08X ordinal %u -> fid %u (lim %u)", static_cast<uint32_t>(c.esi),
                        SafeRd32(c.esi + 0x20u), static_cast<uint32_t>(c.eax), FacLim64());
  Fid32Cmp(c, c.eax);
}
void hook_00CB4BA6(::recomp::Ctx& c) { Fid32Cmp(c, c.eax); }  // faction button refresh
void hook_00CB3AD7(::recomp::Ctx& c) { Fid32Cmp(c, c.eax); }  // slot faction widget
void hook_00CB55F6(::recomp::Ctx& c) { Fid32Cmp(c, c.ecx); }
void hook_00C7EB91(::recomp::Ctx& c) { Fid32Cmp(c, c.esi); }

// Single-player campaign faction picker button ctor (vtable 0x013B8684, cursor
// 0x02C6F27C). Replaces 00CBD0C0 so the cursor skips sentinel 0x1F and keeps
// scanning playable entries 32..63 in CampSelTable.
void f_00CBD0C0(::recomp::Ctx& c) {
  const uint32_t saved_esp = c.esp;
  const uint32_t self = c.ecx;
  const uint32_t arg1 = SafeRd32(saved_esp + 4u);
  const uint32_t arg2 = SafeRd32(saved_esp + 8u);
  const uint32_t arg3 = SafeRd32(saved_esp + 12u);

  const auto saved = c;
  c.ecx = self;
  recomp::CallGuest(c, 0x00CB3620u, {arg1, arg2, arg3});
  c = saved;

  SafeWr32(self, 0x013B8684u);
  uint32_t cur = SafeRd32(0x02C6F27Cu);
  SafeWr32(self + 0x20u, cur);
  const uint32_t lim = std::max<uint32_t>(FacLim64(), 31u);

  bool assigned = false;
  while (cur < lim) {
    const uint32_t fid = cur++;
    SafeWr32(0x02C6F27Cu, cur);
    if (fid == 0x1Fu) continue;
    if (SafeRd8(0x02C6E52Cu + fid * 0x2Cu + 1u) != 0u) {
      SafeWr32(self + 0x24u, fid);
      mfmtw::qol::DiagLog("extender", "sp faction button %08X -> fid %u (lim %u)", self, fid, lim);
      assigned = true;
      break;
    }
  }
  if (!assigned) {
    SafeWr32(0x02C6F27Cu, lim);
    SafeWr32(self + 0x24u, 0x1Fu);
    const uint8_t fl = SafeRd8(self + 0x18u);
    SafeWr8(self + 0x18u, static_cast<uint8_t>((fl & ~2u) | 1u));
  }

  c.eax = self;
  c.esp = saved_esp + 16u;
}

// Wrap PlayerSlot[31] initialization (00430300) so a single-player human
// faction with fid >= 32 (e.g. Volkihar 34, Whiterun 32, Farrun 33) is placed
// into a free slot instead of wrapping 1<<(fid&31) onto slot fid-32.
void f_00430300(::recomp::Ctx& c) {
  const uint32_t slots = c.ecx;
  f_00430300_lifted(c);
  if (SafeRd32(kHotseatActiveVa) != 2u) {
    const uint32_t human_fid = SafeRd32(0x01639F74u);
    if (HighFid(human_fid)) {
      const uint32_t wrapped = human_fid - 32u;
      if (wrapped < 31u) {
        SafeWr8(slots + wrapped * 0x1E4u + 1u, 0u);
      }
      bool placed = false;
      for (uint32_t s = 0u; s < 31u; ++s) {
        const uint32_t slot = slots + s * 0x1E4u;
        if (SafeRd8(slot) == 0u) {
          SafeWr8(slot + 0x00u, 1u);
          SafeWr8(slot + 0x01u, 1u);
          SafeWr32(slot + 0x04u, human_fid);
          mfmtw::qol::DiagLog("extender", "assigned high human fid %u to player slot %u", human_fid, s);
          placed = true;
          break;
        }
      }
      if (!placed) {
        mfmtw::qol::DiagLog("extender", "WARNING: no free player slot for high human fid %u", human_fid);
      }
    }
  }
}

void f_0047FB90(::recomp::Ctx& c) {
  f_0047FB90_lifted(c);
  mfmtw::qol::DiagLog("extender", "Campaign::Load returned %u (sel_fid=%u)",
                      static_cast<uint32_t>(c.eax & 0xFFu), SafeRd32(0x01639F74u));
}

void hook_008B41A5(::recomp::Ctx& c) { c.eax = CtFacPtr(6u, c.eax); }
void hook_008B430B(::recomp::Ctx& c) { c.esi = CtFacPtr(7u, c.esi); }
void hook_008B4316(::recomp::Ctx& c) { c.esi = CtFacPtr(7u, c.edi); }
void hook_00B9068D(::recomp::Ctx& c) { SetCmpFlags(c, CtFacPtr(c.ebx, c.ebp), 0u); }
void hook_00CEE8CE(::recomp::Ctx& c) { c.eax = CtFacPtr(c.eax, SafeRd32(c.ecx - 0x34u)); }

// descr_strat.txt faction-block check against the 32-bit header mask
// [Campaign + 0x324]: factions 32..63 wrap (1 << (fid & 31)) onto unrelated
// low factions (e.g. fid 35 breton_kingdoms -> fid 3 sicily, absent in
// Stormcloak). Let high factions pass.
void hook_0047D9E0(::recomp::Ctx& c) {
  SafeWr32(c.esp + 0x10u, c.eax);
  const bool ok = HighFid(c.ebx) || ((SafeRd32(c.ecx + 0x324u) & c.eax) != 0u);
  SetPlayableFlags(c, ok);
}

void f_009E37F0(::recomp::Ctx& c) {
  if (SafeRd32(c.esp + 4u) < 0x10000u) {
    c.eax = 0u;
    c.esp += 16u;  // __thiscall ret 0xC
    return;
  }
  f_009E37F0_lifted(c);
}

// Allow out-of-order sibling ages in descr_strat.txt `relative` lines instead
// of aborting campaign load (e.g. Stormcloak line 7996).
void hook_0046AB86(::recomp::Ctx&) {}

void hook_00550819(::recomp::Ctx& c) {
  if (c.edi == 0u) {
    c.eax = 0u;
    c.edx = 0u;
    return;
  }
  const uint64_t num = (static_cast<uint64_t>(c.edx) << 32) | c.eax;
  c.eax = static_cast<uint32_t>(num / c.edi);
  c.edx = static_cast<uint32_t>(num % c.edi);
}

// Populate relocated AI faction stats entries (0x28350000, stride 0x40) for
// factions 31..FacLim64()-1 after stock 00518560 populates 0..30.
void f_00518560(::recomp::Ctx& c) {
  f_00518560_lifted(c);
  const uint32_t lim = FacLim64();
  if (lim <= 31u) return;
  const auto saved = c;
  for (uint32_t fid = 31u; fid < lim; ++fid) {
    const uint32_t esi = 0x28350000u + fid * 0x40u;
    for (uint32_t off = 0u; off < 0x40u; off += 4u) SafeWr32(esi + off, 0u);
    c = saved;
    c.ecx = SafeRd32(0x02C2BF1Cu);
    const uint32_t alive = static_cast<uint32_t>(recomp::CallGuest(c, 0x0046C510u, {fid}));
    if ((alive & 0xFFu) == 0u) continue;
    c = saved;
    c.ecx = SafeRd32(0x02C2BF1Cu);
    const uint32_t ebp = static_cast<uint32_t>(recomp::CallGuest(c, 0x0046C500u, {fid}));
    if (ebp < 0x10000u || SafeRd32(ebp + 0x194u) != 0u) continue;
    c = saved;
    SafeWr32(esi + 0x00u, static_cast<uint32_t>(recomp::CallGuest(c, 0x00514A20u, {ebp, esi + 0x08u})));
    c = saved;
    SafeWr32(esi + 0x04u, static_cast<uint32_t>(recomp::CallGuest(c, 0x00514A70u, {ebp})));
    c = saved;
    SafeWr32(esi + 0x0Cu, static_cast<uint32_t>(recomp::CallGuest(c, 0x005142F0u, {ebp})));
    c = saved;
    int32_t v2c = static_cast<int32_t>(recomp::CallGuest(c, 0x00514140u, {ebp, esi + 0x24u}));
    if (v2c < 1) v2c = 1;
    SafeWr32(esi + 0x2Cu, static_cast<uint32_t>(v2c));
    c = saved;
    const int32_t v20 = static_cast<int32_t>(recomp::CallGuest(c, 0x00514190u, {ebp, esi + 0x18u}));
    SafeWr32(esi + 0x20u, static_cast<uint32_t>(v20));
    c = saved;
    SafeWr32(esi + 0x30u, static_cast<uint32_t>(recomp::CallGuest(c, 0x00517740u, {ebp, esi + 0x38u})));
    const int32_t d18 = std::max<int32_t>(1, static_cast<int32_t>(SafeRd32(esi + 0x18u)));
    SafeWr32(esi + 0x1Cu, static_cast<uint32_t>(v20 / d18));
    const int32_t d24 = std::max<int32_t>(1, static_cast<int32_t>(SafeRd32(esi + 0x24u)));
    SafeWr32(esi + 0x28u, static_cast<uint32_t>(v2c / d24));
    c = saved;
    SafeWr32(esi + 0x34u, static_cast<uint32_t>(recomp::CallGuest(c, 0x00514500u, {fid})));
    c = saved;
    recomp::CallGuest(c, 0x00514AB0u, {ebp, esi + 0x10u, esi + 0x14u});
    SafeWr32(esi + 0x3Cu, 0x1Fu);
  }
  c = saved;
}

// descr_strat.txt `relative` parser (0046A5F0, __thiscall(parser, fac), ret 8):
// if a line has a mod typo (e.g. `relative Hrongar, end` with missing spouse),
// skip that line and re-enter so the remaining relatives and post-pass run.
void f_0046A5F0(::recomp::Ctx& c) {
  const uint32_t self = c.ecx;
  const uint32_t parser = SafeRd32(c.esp + 4u);
  const uint32_t fac = SafeRd32(c.esp + 8u);
  const uint32_t saved_esp = c.esp;
  for (int guard = 0; guard < 64; ++guard) {
    c.ecx = self;
    c.esp = saved_esp;
    SafeWr32(saved_esp + 4u, parser);
    SafeWr32(saved_esp + 8u, fac);
    f_0046A5F0_lifted(c);
    if ((c.eax & 0xFFu) != 0u) return;
    const auto saved = c;
    c.ecx = parser;
    recomp::CallGuest(c, 0x00D48FA0u, {});
    c = saved;
  }
  c.eax = 1u;
  c.esp = saved_esp + 12u;
}

// Texture-atlas node insert (00B668F0, __thiscall(w, h), ret 8): guard null node.
void f_00B668F0(::recomp::Ctx& c) {
  if (c.ecx < 0x10000u) {
    c.eax = 0u;
    c.esp += 12u;
    return;
  }
  f_00B668F0_lifted(c);
}

// Allow duplicate character names in descr_strat.txt instead of aborting load.
void hook_0047B00C(::recomp::Ctx&) {}

// Texture-atlas node parent-walk release (00B66690, __thiscall, ret):
// guard against parent cycles (same pool corruption as f_00B65AF0).
void f_00B66690(::recomp::Ctx& c) {
  const uint32_t saved_esp = c.esp;
  uint32_t cur = c.ecx;
  std::vector<uint32_t> seen;
  seen.reserve(16);
  const auto saved = c;
  while (cur >= 0x10000u && seen.size() < 128u) {
    if (std::find(seen.begin(), seen.end(), cur) != seen.end()) break;
    seen.push_back(cur);
    bool busy = false;
    for (uint32_t off = 0x20u; off <= 0x28u; off += 4u) {
      const uint32_t ch = SafeRd32(cur + off);
      if (ch >= 0x10000u && SafeRd32(ch + 0x18u) != 0u) {
        busy = true;
        break;
      }
    }
    if (busy) break;
    SafeWr32(cur + 0x18u, 0u);
    for (uint32_t off = 0x20u; off <= 0x28u; off += 4u) {
      const uint32_t ch = SafeRd32(cur + off);
      if (ch >= 0x10000u) {
        c = saved;
        c.ecx = 0x02C6C7D0u;
        recomp::CallGuest(c, 0x00B65AF0u, {ch});
      }
      SafeWr32(cur + off, 0u);
    }
    cur = SafeRd32(cur + 4u);
  }
  c = saved;
  c.esp = saved_esp + 4u;
}

uint32_t g_pf_cache_va = 0u;
uint32_t EnsurePfCache() {
  if (!g_pf_cache_va) {
    g_pf_cache_va = static_cast<uint32_t>(recomp::HeapAllocProcess(3u * kMapSettlementSlots * 0x18u, true));
    if (g_pf_cache_va) {
      for (uint32_t i = 0u; i < 3u * kMapSettlementSlots; ++i) {
        const uint32_t s = g_pf_cache_va + i * 0x18u;
        SafeWr32(s + 0x00u, 0xFFFFFFFFu);
        SafeWr32(s + 0x04u, 0xFFFFFFFFu);
      }
    }
  }
  return g_pf_cache_va;
}

// PathfinderCache::ClearBank (004D9210, __thiscall(bank), ret 4): clear 256
// settlement cache slots in our relocated 3x256 buffer.
void f_004D9210(::recomp::Ctx& c) {
  const uint32_t saved_esp = c.esp;
  const uint32_t bank = SafeRd32(saved_esp + 4u);
  const auto saved = c;
  const uint32_t base = EnsurePfCache();
  if (base && bank < 3u) {
    for (uint32_t i = 0u; i < kMapSettlementSlots; ++i) {
      const uint32_t s = base + (bank * kMapSettlementSlots + i) * 0x18u;
      SafeWr32(s + 0x00u, 0xFFFFFFFFu);
      SafeWr32(s + 0x04u, 0xFFFFFFFFu);
      const uint32_t p = SafeRd32(s + 0x0Cu);
      if (p) {
        c = saved;
        recomp::CallGuest(c, 0x011D3CCEu, {p});
      }
      SafeWr32(s + 0x0Cu, 0u);
      SafeWr32(s + 0x10u, 0u);
      SafeWr32(s + 0x14u, 0u);
    }
  }
  c = saved;
  c.esp = saved_esp + 8u;
}

void hook_004D97A1(::recomp::Ctx& c) { PushImm(c, kMapSettlementSlots); }
void hook_004D933F(::recomp::Ctx& c) {
  const uint32_t base = EnsurePfCache();
  const uint32_t bank = c.eax;
  const uint32_t idx = c.edi;
  const uint32_t slot = (base && bank < 3u && idx < kMapSettlementSlots)
                            ? (base + (bank * kMapSettlementSlots + idx) * 0x18u)
                            : (c.esi + 0x14u);
  c.esi = slot;
  SafeWr32(c.esp + 0x1Cu, slot);
  SetCmpFlags(c, SafeRd32(slot), c.ebx);
}
void hook_004D93A0(::recomp::Ctx& c) { c.eax = kMapSettlementSlots; }
void hook_004D93B1(::recomp::Ctx& c) { PushImm(c, kMapSettlementSlots); }

// Refcounted UniString copy ctor (00F013A0, __thiscall(const UniString* src), ret 4):
// if src is NULL (e.g. missing localized building text in 00C45250), construct
// an empty UniString via 00F01EB0("") instead of dereferencing 0.
void f_00F013A0(::recomp::Ctx& c) {
  if (SafeRd32(c.esp + 4u) < 0x10000u) {
    const uint32_t self = c.ecx;
    const uint32_t saved_esp = c.esp;
    const auto saved = c;
    c.ecx = self;
    recomp::CallGuest(c, 0x00F01EB0u, {0x012E93E0u});
    c = saved;
    c.eax = self;
    c.esp = saved_esp + 8u;
    return;
  }
  f_00F013A0_lifted(c);
}
// Setup slots: byte 0 is "slot holds a real faction" (fid < 31).
void hook_006311C3(::recomp::Ctx& c) { Fid32Cmp(c, c.esi); }
void hook_00636759(::recomp::Ctx& c) { Fid32Cmp(c, c.edi); }
void hook_006367F4(::recomp::Ctx& c) { Fid32Cmp(c, c.ebx); }
void hook_006368FE(::recomp::Ctx& c) { Fid32Cmp(c, c.ebx); }
void hook_006386B5(::recomp::Ctx& c) { Fid32Cmp(c, c.ebx); }
void hook_00638711(::recomp::Ctx& c) { Fid32Cmp(c, c.ebp); }
// Set slot faction (00636790 / 006368A0): `test [this+0x1C], 1 << fid`.
void hook_006367AC(::recomp::Ctx& c) {
  const uint32_t fid = c.ebx;
  c.ecx = fid;
  c.edx = 1u << (fid & 31u);
  SetPlayableFlags(c, SetupPlayable(c.edi, fid));
}
void hook_006368AD(::recomp::Ctx& c) {
  const uint32_t fid = c.ebx;
  c.ecx = fid;
  c.eax = 1u << (fid & 31u);
  SetPlayableFlags(c, SetupPlayable(c.edi, fid));
}
// Slot revalidation (00636640): keep the slot's faction if still playable...
void hook_0063667F(::recomp::Ctx& c) {
  const uint32_t fid = c.ecx;
  c.ebx = 1u << (fid & 31u);
  c.edi = 0x1Fu;
  SetPlayableFlags(c, SetupPlayable(c.ebp, fid));
}
// ...else take the next playable faction from edx on (0x1F when none). Falls
// through to 006366BD (`cmp edx, 0x1F; ...; jne take`).
void hook_00636699(::recomp::Ctx& c) {
  const uint32_t lim = std::max<uint32_t>(FacLim64(), 31u);
  uint32_t found = 0x1Fu;
  for (uint32_t f = c.edx; f < lim; ++f) {
    if (f == 0x1Fu) continue;
    if (SetupPlayable(c.ebp, f)) { found = f; break; }
  }
  c.edx = found;
  SafeWr32(c.esp + 0x10u, found);
}

// Next / previous faction of the selected setup slot (006369C0 / 00636A40):
// cycles through the playable factions and "random" (0x1F).
void SetupStepFaction(::recomp::Ctx& c, bool forward) {
  const uint32_t esp = c.esp;
  const uint32_t self = c.ecx;
  const uint32_t slot = SafeRd32(self + 0xEA4u);
  if (slot != 0xFFFFFFFFu) {
    const uint32_t cur = SafeRd32(self + slot * 0x1F8u + 0x68u);
    const uint32_t lim = std::max<uint32_t>(FacLim64(), 31u);
    const bool none = (cur == 0x1Fu || cur >= lim);
    uint32_t pick = 0x1Fu;
    if (forward) {
      for (uint32_t f = none ? 0u : cur + 1u; f < lim; ++f)
        if (f != 0x1Fu && SetupPlayable(self, f)) { pick = f; break; }
    } else {
      for (int32_t f = none ? static_cast<int32_t>(lim) - 1 : static_cast<int32_t>(cur) - 1; f >= 0; --f)
        if (f != 0x1F && SetupPlayable(self, static_cast<uint32_t>(f))) { pick = static_cast<uint32_t>(f); break; }
    }
    const auto saved = c;
    c.ecx = self;
    const uint32_t r = static_cast<uint32_t>(recomp::CallGuest(c, 0x00636790u, {pick, slot}));
    c = saved;
    c.eax = r;
  }
  c.esp = esp + 4u;
}
void f_006369C0(::recomp::Ctx& c) { SetupStepFaction(c, true); }
void f_00636A40(::recomp::Ctx& c) { SetupStepFaction(c, false); }

// Campaign preview ("CampSel", static at 02C6E4F8): per-faction table of 0x2C
// byte entries at +0x34, 31 of them, then a few fields at +0x588..+0x5B8.
// The table grows in place to 64 entries (02C6E52C..02C6F02C; the globals
// after it were relocated by the nation-screen remaps) and those fields move
// to 28340000 (remap + struct_remap on 28200F44).
constexpr uint32_t kCampSelVa = 0x02C6E4F8u;
constexpr uint32_t kCampSelPtrVa = 0x28200F44u;
constexpr uint32_t kCampSelEntries = 64u;
constexpr uint32_t kCampSelTableVa = kCampSelVa + 0x34u;
void f_00CA4510(::recomp::Ctx& c) {
  if (c.ecx == kCampSelVa) SafeWr32(kCampSelPtrVa, kCampSelVa);
  f_00CA4510_lifted(c);
}
void hook_00CA4568(::recomp::Ctx& c) {
  PushImm(c, (c.esi == kCampSelVa) ? kCampSelEntries : 31u);
}  // entry vector ctor count
void hook_00CA3643(::recomp::Ctx& c) {
  c.ebp = (c.esi == kCampSelVa) ? kCampSelEntries : 31u;
}  // entry reset loop
void hook_00CCDEFD(::recomp::Ctx& c) {                                    // playable entry walk
  SetCmpFlags(c, c.ebx, kCampSelTableVa + 1u + kCampSelEntries * 0x2Cu);
}
// Next / previous faction in the picker (00C6C7F0 / 00C6C860): the selected
// faction 01639F74 steps through entries whose "playable" byte is set.
void PreviewStepFaction(::recomp::Ctx& c, bool forward) {
  const uint32_t esp = c.esp;
  const uint32_t lim = std::max<uint32_t>(FacLim64(), 31u);
  const uint32_t cur = SafeRd32(0x01639F74u);
  const bool none = (cur == 0x1Fu || cur >= lim);
  for (uint32_t i = 0; i < lim; ++i) {
    uint32_t f;
    if (forward) {
      f = ((none ? 0u : cur + 1u) + i) % lim;
    } else {
      const uint32_t start = none ? lim - 1u : (cur == 0u ? lim - 1u : cur - 1u);
      f = (start + lim - i) % lim;
    }
    if (f == 0x1Fu) continue;
    if (SafeRd8(kCampSelTableVa + f * 0x2Cu + 1u) != 0) {
      SafeWr32(0x01639F74u, f);
      break;
    }
  }
  c.esp = esp + 4u;
}
void f_00C6C7F0(::recomp::Ctx& c) { PreviewStepFaction(c, true); }
void f_00C6C860(::recomp::Ctx& c) { PreviewStepFaction(c, false); }

void f_005D8DE0(::recomp::Ctx& c) {
  const uint32_t sett = c.ecx;
  const uint32_t fid = SafeRd32(sett + 0x19Cu);
  const uint32_t camp = SafeRd32(0x02C1B8D0u);
  uint32_t fac = 0u;
  if (camp && camp == SafeRd32(kRelocCampPtrVa)) {
    if (fid < 64u) fac = SafeRd32(kRelocCampByIdVa + fid * 4u);
  } else if (camp && fid < 31u) {
    fac = SafeRd32(camp + 0x2A4u + fid * 4u);
  }
  const uint32_t ret = SafeRd32(c.esp);
  if (fac && Mapped(fac + 0xB8u, 4)) {
    c.eax = SafeRd32(fac + 0xB8u);
    c.esp += 4u;
    return;
  }
  if (fac) {
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) < 4)
      mfmtw::qol::DiagLog("extender",
                          "settlement 0x%08X owner %u: faction pointer 0x%08X unmapped "
                          "(campaign 0x%08X, relocated 0x%08X, caller 0x%08X)",
                          sett, fid, fac, camp, SafeRd32(kRelocCampPtrVa), ret);
  }
  const auto saved = c;
  const uint32_t culture = static_cast<uint32_t>(recomp::CallGuest(c, 0x008D1FB0u, {fid}));
  c = saved;
  c.eax = culture;
  c.esp += 4u;
}

// Strat-map tile: the settlement or fort on tile (x, y) not owned by faction
// `fid` (stock 004C8A60, __stdcall(fid, const int* xy)). The stock code casts
// every type 0x1D / 0x1E tile thing through vtable slot 0x18 and dereferences
// the result; a fort whose base-class vtable is back in place (being torn
// down when its army leaves) casts to null and the end-turn AI crashed on it.
// Same walk, but a thing that casts to null is skipped.
void f_004C8A60(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esp + 4u);
  const uint32_t xy = SafeRd32(c.esp + 8u);
  const uint32_t map = SafeRd32(0x02C2BF0Cu);
  uint32_t result = 0u;
  if (map && xy) {
    const uint32_t x = SafeRd32(xy), y = SafeRd32(xy + 4u);
    const uint32_t tiles = SafeRd32(map + 0x48u);
    const uint32_t tile = (y * SafeRd32(map + 0x2Cu) + x) * 13u;  // 0x34-byte tiles
    uint32_t thing = SafeRd32(tiles + 4u * tile);
    const auto saved = c;
    auto vcall = [&](uint32_t obj, uint32_t slot) -> uint32_t {
      const uint32_t fn = SafeRd32(SafeRd32(obj) + slot);
      if (!fn) return 0u;
      c = saved;
      c.ecx = obj;
      return static_cast<uint32_t>(recomp::CallGuest(c, fn, {}));
    };
    for (uint32_t guard = 0; thing && guard < 4096u; ++guard) {
      const uint32_t type = vcall(thing, 0x10u);
      if (type == 0x1Du || type == 0x1Eu) {
        const uint32_t sf = vcall(thing, 0x18u);
        if (!sf) {
          static std::atomic<int> logged{0};
          if (logged.fetch_add(1) < 4)
            mfmtw::qol::DiagLog("extender",
                                "tile (%u,%u): type 0x%X thing 0x%08X (vtable 0x%08X) has no "
                                "settlement/fort; skipped",
                                x, y, type, thing, SafeRd32(thing));
        } else {
          result = (vcall(sf, 0x98u) == fid) ? 0u : sf;
          break;
        }
      }
      thing = SafeRd32(thing + 4u);
    }
    c = saved;
  }
  c.eax = result;
  c.esp += 12u;  // __stdcall ret 8
}

void f_0046C530(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esp + 4u);
  uint32_t fac = 0u;
  if (c.ecx && c.ecx == SafeRd32(kRelocCampPtrVa)) {
    if (fid < 64u) fac = SafeRd32(kRelocCampByIdVa + fid * 4u);
  } else if (fid < 31u && c.ecx) {
    fac = SafeRd32(c.ecx + 0x2A4u + fid * 4u);
  }
  const bool alive = (fac != 0u) && (SafeRd32(fac + 0x194u) == 0u);
  c.eax = alive ? 1u : 0u;
  c.esp += 8u;
}

void f_00504E20(::recomp::Ctx& c) {
  const uint32_t table_va = c.ecx;
  for (uint32_t off = 0; off < 0xF04u; off += 4u) {
    SafeWr32(table_va + off, 0u);
  }
  for (uint32_t i = 0; i < 64u * 64u; ++i) {
    SafeWr32(kRelocDiploMatrixAVa + i * 4u, 0u);
  }
  const auto saved = c;
  const uint32_t entries_base = table_va + 0xF04u;
  for (uint32_t i = 0; i < 64u * 64u; ++i) {
    c = saved;
    c.ecx = entries_base + i * 0x88u;
    recomp::CallGuest(c, 0x005C6C80u, {});
  }
  c = saved;
  c.eax = table_va;
  c.esp += 4u;
}

void f_00504500(::recomp::Ctx& c) {
  SafeWr32(0x016A7EE0u, 0u);
  SafeWr32(0x016A7EE4u, 0u);
  c.esp += 4u;
}

void hook_00502198(::recomp::Ctx& c) {
  const uint32_t table_va = SafeRd32(c.esp + 0x10u);
  const uint32_t a = c.esi;
  const uint32_t b = c.edi;
  if (table_va == kRelocDiploTableVa) {
    if (a < 64u && b < 64u) {
      const uint32_t slot_ab = kRelocDiploMatrixAVa + (a * 64u + b) * 4u;
      const uint32_t slot_ba = kRelocDiploMatrixAVa + (b * 64u + a) * 4u;
      SafeWr32(slot_ab, SafeRd32(slot_ab) + 1u);
      SafeWr32(slot_ba, SafeRd32(slot_ba) + 1u);
      c.eax = slot_ba;
    }
  } else if (table_va >= 0x10000u && a < 31u && b < 31u) {
    const uint32_t slot_ab = table_va + (a * 31u + b) * 4u;
    const uint32_t slot_ba = table_va + (b * 31u + a) * 4u;
    SafeWr32(slot_ab, SafeRd32(slot_ab) + 1u);
    SafeWr32(slot_ba, SafeRd32(slot_ba) + 1u);
    c.eax = slot_ba;
  }
}

void f_00502220(::recomp::Ctx& c) {
  const uint32_t a = SafeRd32(c.esp + 4u);
  const uint32_t b = SafeRd32(c.esp + 8u);
  const uint32_t table_va = c.ecx;
  uint32_t slot_ab = 0u;
  uint32_t slot_ba = 0u;
  if (table_va == kRelocDiploTableVa) {
    if (a < 64u && b < 64u) {
      slot_ab = kRelocDiploMatrixAVa + (a * 64u + b) * 4u;
      slot_ba = kRelocDiploMatrixAVa + (b * 64u + a) * 4u;
    }
  } else if (table_va >= 0x10000u && a < 31u && b < 31u) {
    slot_ab = table_va + (a * 31u + b) * 4u;
    slot_ba = table_va + (b * 31u + a) * 4u;
  }
  if (slot_ab && static_cast<int32_t>(SafeRd32(slot_ab)) >= 0 && a != b) {
    const uint32_t camp = SafeRd32(0x02C2BF1Cu);
    auto lookup_fac = [camp](uint32_t fid) -> uint32_t {
      if (!camp) return 0u;
      if (camp == SafeRd32(kRelocCampPtrVa)) {
        return (fid < 64u) ? SafeRd32(kRelocCampByIdVa + fid * 4u) : 0u;
      }
      return (fid < 31u) ? SafeRd32(camp + 0x2A4u + fid * 4u) : 0u;
    };
    if (lookup_fac(a) && lookup_fac(b)) {
      SafeWr32(slot_ab, SafeRd32(slot_ab) - 1u);
      SafeWr32(slot_ba, SafeRd32(slot_ba) - 1u);
    }
  }
  c.esp += 12u;
}

void f_005022C0(::recomp::Ctx& c) {
  const uint32_t a = SafeRd32(c.esp + 4u);
  const uint32_t b = SafeRd32(c.esp + 8u);
  uint32_t val = 0u;
  if (c.ecx == kRelocDiploTableVa) {
    if (a < 64u && b < 64u) {
      val = SafeRd32(kRelocDiploMatrixAVa + (a * 64u + b) * 4u);
    }
  } else if (c.ecx >= 0x10000u && a < 31u && b < 31u) {
    val = SafeRd32(c.ecx + (a * 31u + b) * 4u);
  }
  c.eax = val;
  c.esp += 12u;
}

void hook_004CD746(::recomp::Ctx& c) {
  // 004CD746 mov eax, [eax+0x44] lacks a null guard after [edx+0x20]/[edx+0x30]
  // returns null for empty tile objects; returning 0 feeds 004CD749 test eax, eax.
  c.eax = (c.eax >= 0x10000u) ? SafeRd32(c.eax + 0x44u) : 0u;
}

void hook_00BDEB57(::recomp::Ctx& c) {
  // UiFlags ctor (0x138D9C4): register instance for +0x2DC..+0x358 relocation.
  SafeWr32(c.ebp, 0x0138D9C4u);
  SafeWr32(kRelocUiFlagsPtrVa, c.ebp);
  for (uint32_t i = 0; i < 64u; ++i) {
    SafeWr32(kRelocUiFlagsVa + i * 4u, 0u);
  }
}

void hook_00BE0506(::recomp::Ctx& c) {
  // UiHud panel ctor (0x138EB14): register instance for +0x90..+0x10C relocation.
  SafeWr32(c.esi, 0x0138EB14u);
  SafeWr32(kRelocUiHudPtrVa, c.esi);
  for (uint32_t i = 0; i < 64u; ++i) {
    SafeWr32(kRelocUiHudVa + i * 4u, 0u);
  }
}

void hook_00BD82BC(::recomp::Ctx& c) {
  if (c.edi >= kRelocUiHudVa && c.edi < kRelocUiHudVa + 0x100u) {
    c.eax = SafeRd32(kRelocCampInOrderVa + (c.edi - kRelocUiHudVa));
  } else {
    c.eax = SafeRd32(c.edx + c.ecx + c.edi);
  }
}

void hook_00BD8480(::recomp::Ctx& c) {
  if (c.edi >= kRelocUiHudVa && c.edi < kRelocUiHudVa + 0x100u) {
    c.ecx = SafeRd32(kRelocCampInOrderVa + (c.edi - kRelocUiHudVa));
  } else {
    c.ecx = SafeRd32(c.edx + c.edi + c.ebp);
  }
}

void hook_00BD8548(::recomp::Ctx& c) {
  if (c.esi >= kRelocUiHudVa && c.esi < kRelocUiHudVa + 0x100u) {
    c.eax = SafeRd32(kRelocCampInOrderVa + (c.esi - kRelocUiHudVa));
  } else {
    c.eax = SafeRd32(c.edx + c.esi + c.ebp);
  }
}

void hook_00BD85AA(::recomp::Ctx& c) {
  if (c.esi >= kRelocUiHudVa && c.esi < kRelocUiHudVa + 0x100u) {
    c.edx = SafeRd32(kRelocCampInOrderVa + (c.esi - kRelocUiHudVa));
  } else {
    c.edx = SafeRd32(c.edx + c.ebx + c.esi);
  }
}

void hook_0083EECF(::recomp::Ctx& c) {
  // Battle unit card status icon lookup assumes a non-null unit pointer in edi.
  const int32_t kind = static_cast<int32_t>(SafeRd32(c.ebx + 0x10u));
  c.ecx = static_cast<uint32_t>(kind);
  c.eax = 0u;
  if (c.edi < 0x10000u) return;
  if (kind < 0x10) {
    c.esp -= 4u;
    SafeWr32(c.esp, 0u);
    c.esp -= 4u;
    SafeWr32(c.esp, static_cast<uint32_t>(kind));
    c.ecx = c.edi;
    c.esp -= 4u;
    SafeWr32(c.esp, 0x0083EF12u);
    ::recomp::Dispatch(c, 0x00711210u, 0x0083EF0Du);
    return;
  }
  switch (static_cast<uint32_t>(kind) + 0xFFFFFFEFu) {
    case 0u: c.eax = SafeRd8(c.edi + 0xB9u); break;
    case 1u: c.eax = SafeRd8(c.edi + 0xB8u); break;
    case 2u: c.eax = SafeRd8(c.edi + 0xB7u); break;
    case 3u:
      c.esp -= 4u;
      SafeWr32(c.esp, 0u);
      c.esp -= 4u;
      SafeWr32(c.esp, 0x14u);
      c.ecx = c.edi;
      c.esp -= 4u;
      SafeWr32(c.esp, 0x0083EF12u);
      ::recomp::Dispatch(c, 0x00711210u, 0x0083EF0Du);
      break;
    default: break;
  }
}

void hook_008A8D28(::recomp::Ctx& c) {
  // Callers of f_008A8CE0 allocate a 128-entry output array on the stack.
  const uint32_t out = SafeRd32(c.esp + 0x18u);
  c.edx = out;
  if (out && c.ebp < 128u) {
    SafeWr32(out + c.ebp * 4u, c.esi);
    ++c.ebp;
  }
}

void f_0098F2C0(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esp + 4u);
  c.eax = kRelocMapMatPrimaryVa + (fid < 64u ? fid : 0u) * 0x44u;
  c.esp += 4u;
}

void f_0098F2E0(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esp + 4u);
  c.eax = kRelocMapMatSecondaryVa + (fid < 64u ? fid : 0u) * 0x44u;
  c.esp += 4u;
}

void hook_00986F7B(::recomp::Ctx& c) {
  // Relocate both 0x44-byte faction material arrays (64 slots each) out of the
  // 0x76D0 renderer object so factions 31..63 do not overwrite +0x11B4..+0x11FC.
  const ::recomp::Ctx saved = c;
  for (uint32_t i = 0; i < 64u; ++i) {
    c = saved;
    c.ecx = kRelocMapMatPrimaryVa + i * 0x44u;
    recomp::CallGuest(c, 0x00F435A0u, {});
    c = saved;
    c.ecx = kRelocMapMatSecondaryVa + i * 0x44u;
    recomp::CallGuest(c, 0x00F435A0u, {});
  }
  c = saved;
}

void hook_00982408(::recomp::Ctx& c) {
  const uint32_t fcnt = std::min<uint32_t>(std::max(SafeRd32(kFactionCountVa), g_real_factions), 64u);
  const uint32_t scale_bits = SafeRd32(0x012EFF18u);
  const uint32_t one_bits = SafeRd32(0x012E8914u);
  float scale = 0.0f;
  std::memcpy(&scale, &scale_bits, sizeof(scale));
  static constexpr uint32_t kZeroOffs[] = {
      0x00u, 0x04u, 0x08u, 0x10u, 0x14u, 0x18u, 0x20u, 0x24u, 0x28u, 0x40u};
  const ::recomp::Ctx saved = c;
  for (uint32_t fid = 0; fid < fcnt; ++fid) {
    c = saved;
    const uint32_t rec = static_cast<uint32_t>(recomp::CallGuest(c, 0x008D1ED0u, {fid}));
    if (rec < 0x10000u) continue;
    const uint32_t m1 = kRelocMapMatPrimaryVa + fid * 0x44u;
    const uint32_t m2 = kRelocMapMatSecondaryVa + fid * 0x44u;
    for (uint32_t off : kZeroOffs) {
      SafeWr32(m1 + off, 0u);
      SafeWr32(m2 + off, 0u);
    }
    SafeWr32(m1 + 0x0Cu, one_bits);
    SafeWr32(m2 + 0x0Cu, one_bits);
    auto write_scaled = [scale](uint32_t dst, uint8_t byte_val) {
      const float v = static_cast<float>(byte_val) * scale;
      uint32_t bits = 0u;
      std::memcpy(&bits, &v, sizeof(bits));
      SafeWr32(dst, bits);
    };
    write_scaled(m1 + 0x30u, SafeRd8(rec + 0x72u));
    write_scaled(m1 + 0x34u, SafeRd8(rec + 0x71u));
    write_scaled(m1 + 0x38u, SafeRd8(rec + 0x70u));
    write_scaled(m2 + 0x30u, SafeRd8(rec + 0x75u));
    write_scaled(m2 + 0x34u, SafeRd8(rec + 0x74u));
    write_scaled(m2 + 0x38u, SafeRd8(rec + 0x73u));
  }
  c = saved;
  c.ebp = 0u;
}

void hook_00B56610(::recomp::Ctx& c) {
  if (c.ecx < 0x10000u) return;
  const uint32_t vtbl = SafeRd32(c.ecx);
  const uint32_t fn = vtbl ? SafeRd32(vtbl + 4u) : 0u;
  if (!fn) return;
  c.edx = vtbl;
  c.esp -= 4u;
  SafeWr32(c.esp, 0x00B56615u);
  ::recomp::Dispatch(c, fn, 0x00B56612u);
}

void f_006D5C30(::recomp::Ctx& c) {
  const uint32_t count = SafeRd32(c.esp + 4u);
  const uint32_t out_ptr_va = SafeRd32(c.esp + 8u);
  if (count == 0u || out_ptr_va < 0x10000u || SafeRd32(out_ptr_va) < 0x10000u) {
    c.eax = 0u;
    c.esp += 12u;
    return;
  }
  f_006D5C30_lifted(c);
}

void hook_00E36199(::recomp::Ctx& c) {
  const uint8_t flag27 = SafeRd8(c.esp + 0x27u);
  const uint32_t eax = SafeRd32(c.esp + 0x28u);
  const uint32_t edx = SafeRd32(c.esp + 0x0Cu);
  c.eax = eax;
  c.edx = edx;
  bool ok = (edx >= 0x10000u) &&
            (SafeRd8(edx + eax * 2u + (flag27 ? 0x1E0u : 0x1E1u)) != 0u);
  if (ok) {
    const uint32_t vert_begin = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 4u) : 0u;
    const uint32_t vert_end = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 8u) : 0u;
    const uint32_t num_verts =
        (vert_begin >= 0x10000u && vert_end >= vert_begin) ? ((vert_end - vert_begin) / 0x30u)
                                                           : 0u;
    const uint32_t poly_table = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 0xF4u) : 0u;
    const uint32_t poly_vec =
        (poly_table >= 0x10000u) ? (poly_table + ((c.edi >> 5) * 0x10u)) : 0u;
    const uint32_t poly_begin = poly_vec ? SafeRd32(poly_vec + 4u) : 0u;
    const uint32_t poly_end = poly_vec ? SafeRd32(poly_vec + 8u) : 0u;
    const uint32_t num_poly =
        (poly_begin >= 0x10000u && poly_end >= poly_begin) ? ((poly_end - poly_begin) / 0x10u)
                                                           : 0u;
    if (num_verts == 0u || num_poly < c.ebx ||
        (c.ebx > 0u && !Mapped(poly_begin, c.ebx * 0x10u))) {
      ok = false;
    } else {
      for (uint32_t k = 0; k < c.ebx; ++k) {
        const uint32_t vidx = SafeRd32(poly_begin + k * 0x10u);
        const uint64_t vaddr =
            static_cast<uint64_t>(vert_begin) + static_cast<uint64_t>(vidx) * 0x30ull;
        if (vidx >= num_verts || vaddr >= 0x100000000ull ||
            !Mapped(static_cast<uint32_t>(vaddr), 0x30u)) {
          ok = false;
          break;
        }
      }
    }
  }
  if (!ok) c.eflags |= 0x40u;
  else c.eflags &= ~0x40u;
}

void f_00BD8640(::recomp::Ctx& c) {
  const uint32_t this_va = c.ecx;
  f_00BD8640_lifted(c);
  if (this_va && SafeRd32(kRelocUiFlagsPtrVa) == this_va) {
    SafeWr32(kRelocUiFlagsPtrVa, 0u);
  }
}

void f_00BE06E0(::recomp::Ctx& c) {
  const uint32_t this_va = c.ecx;
  f_00BE06E0_lifted(c);
  if (this_va && SafeRd32(kRelocUiHudPtrVa) == this_va) {
    SafeWr32(kRelocUiHudPtrVa, 0u);
  }
}

void f_0073CAF0(::recomp::Ctx& c) {
  const uint32_t out_xy = SafeRd32(c.esp + 4u);
  if (c.ecx < 0x10000u || SafeRd32(c.ecx + 0x1E4Cu) < 0x10000u ||
      SafeRd32(c.ecx + 0x280u) < 0x10000u) {
    if (out_xy >= 0x10000u) {
      const uint32_t x = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 0x1EC0u) : 0u;
      const uint32_t y = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 0x1EC8u) : 0u;
      SafeWr32(out_xy, x);
      SafeWr32(out_xy + 4u, y);
    }
    c.eax = out_xy;
    c.esp += 8u;
    return;
  }
  f_0073CAF0_lifted(c);
}

void f_0073CBB0(::recomp::Ctx& c) {
  const uint32_t out_xy = SafeRd32(c.esp + 4u);
  if (c.ecx < 0x10000u || SafeRd32(c.ecx + 0x1E4Cu) < 0x10000u ||
      SafeRd32(c.ecx + 0x280u) < 0x10000u) {
    if (out_xy >= 0x10000u) {
      const uint32_t x = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 0x1EC0u) : 0u;
      const uint32_t y = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 0x1EC8u) : 0u;
      SafeWr32(out_xy, x);
      SafeWr32(out_xy + 4u, y);
    }
    c.eax = out_xy;
    c.esp += 8u;
    return;
  }
  f_0073CBB0_lifted(c);
}

void f_00741AA0(::recomp::Ctx& c) {
  if (c.ecx < 0x10000u || SafeRd32(c.ecx + 0x280u) < 0x10000u) {
    ::recomp::x87::LoadI32(c.fpu, 0);
    c.esp += 4u;
    return;
  }
  f_00741AA0_lifted(c);
}

void f_007422F0(::recomp::Ctx& c) {
  const uint32_t out_flags = SafeRd32(c.esp + 4u);
  if (c.ecx < 0x10000u || SafeRd32(c.ecx + 0x280u) < 0x10000u) {
    if (out_flags >= 0x10000u) {
      for (uint32_t i = 0u; i < 19u; ++i) SafeWr8(out_flags + i, 0u);
    }
    c.esp += 8u;
    return;
  }
  f_007422F0_lifted(c);
}

void hook_0094E253(::recomp::Ctx& c) {
  const uint32_t edx = (c.eax >= 0x10000u) ? SafeRd32(c.eax + 0x280u) : 0u;
  if (edx < 0x10000u) {
    const uint32_t a_bits = SafeRd32(0x01621E90u);
    const uint32_t b_bits = SafeRd32(0x012E891Cu);
    float a = 0.0f, b = 0.0f;
    std::memcpy(&a, &a_bits, sizeof(a));
    std::memcpy(&b, &b_bits, sizeof(b));
    const int32_t iv = static_cast<int32_t>(std::lrint(a * b));
    SafeWr16(0x0193F368u, static_cast<uint16_t>(iv));
    return;
  }
  SafeWr16(0x0193F368u, Mapped(edx + 0x4Cu, 2) ? recomp::Rd16(edx + 0x4Cu) : 0u);
  SafeWr32(0x0193F34Cu, SafeRd32(edx + 0x40u));
  SafeWr32(0x0193F350u, SafeRd32(edx + 0x44u));
  SafeWr32(0x0193F354u, SafeRd32(edx + 0x48u));
}

void hook_0094C5EC(::recomp::Ctx& c) {
  const uint32_t ptr = (c.eax >= 0x10000u) ? SafeRd32(c.eax + 0x280u) : 0u;
  const uint16_t ang = (ptr >= 0x10000u && Mapped(ptr + 0x4Cu, 2)) ? recomp::Rd16(ptr + 0x4Cu) : 0u;
  c.eax = (ptr & 0xFFFF0000u) | ang;
}

void hook_0094C798(::recomp::Ctx& c) {
  const uint32_t ptr = (c.esi >= 0x10000u) ? SafeRd32(c.esi + 0x280u) : 0u;
  c.ecx = ptr;
  const uint16_t ang = (ptr >= 0x10000u && Mapped(ptr + 0x4Cu, 2)) ? recomp::Rd16(ptr + 0x4Cu) : 0u;
  c.eax = (c.eax & 0xFFFF0000u) | ang;
}

void hook_0094C947(::recomp::Ctx& c) {
  const uint32_t ptr = (c.ebx >= 0x10000u) ? SafeRd32(c.ebx + 0x280u) : 0u;
  c.ecx = ptr;
  const uint16_t ang = (ptr >= 0x10000u && Mapped(ptr + 0x4Cu, 2)) ? recomp::Rd16(ptr + 0x4Cu) : 0u;
  c.eax = (c.eax & 0xFFFF0000u) | ang;
}

void hook_005F4C5F(::recomp::Ctx& c) {
  c.eax = (c.eax >= 0x10000u) ? SafeRd32(c.eax + 0x14u) : 0u;
}

void hook_00B57630(::recomp::Ctx& c) {
  if (c.ecx < 0x10000u) return;
  const uint32_t vtbl = SafeRd32(c.ecx);
  const uint32_t fn = vtbl ? SafeRd32(vtbl + 4u) : 0u;
  if (!fn) return;
  c.eax = vtbl;
  c.esp -= 4u;
  SafeWr32(c.esp, 0x00B57635u);
  ::recomp::Dispatch(c, fn, 0x00B57632u);
}

void f_005DF210(::recomp::Ctx& c) {
  // Replaces 0x005DF210 whose 31-dword stack array overflows into caller
  // locals (corrupting saved ebx in 0x005E3880) when faction id >= 31.
  const uint32_t edi = c.ecx;
  if (edi < 0x10000u) {
    c.esp += 4u;
    return;
  }
  uint32_t counts[64] = {};
  const uint32_t owner_obj = SafeRd32(edi + 0x170u);
  const uint32_t edx_fid = (owner_obj >= 0x10000u) ? SafeRd32(owner_obj + 0xB4u) : 0x1Fu;
  const uint32_t ebp = edi + 0x5B4u;
  const uint32_t item_count = SafeRd32(ebp + 0x400u);
  uint32_t total = (edx_fid < 64u) ? counts[edx_fid] : 0u;
  for (uint32_t i = 0u; i < item_count; ++i) {
    c.ecx = ebp;
    const uint32_t item = static_cast<uint32_t>(recomp::CallGuest(c, 0x005EA980u, {i}));
    if (item < 0x10000u) continue;
    c.ecx = item;
    const uint32_t w = static_cast<uint32_t>(recomp::CallGuest(c, 0x005F8B90u, {}));
    const uint32_t fid = SafeRd32(item + 0x54u);
    if (fid < 64u) {
      counts[fid] = static_cast<uint32_t>((counts[fid] + w) & 0xFFu);
    }
    total += w;
  }
  const uint32_t owner_fid = SafeRd32(edi + 0x19Cu);
  if (total != 0u) {
    for (uint32_t fid = 0u; fid < 64u; ++fid) {
      counts[fid] = (counts[fid] * 60u) / total;
    }
    if (owner_fid < 64u) {
      counts[owner_fid] += 40u;
      if (counts[owner_fid] > 100u) counts[owner_fid] = 100u;
    }
  } else if (owner_fid < 64u) {
    counts[owner_fid] = 100u;
  }
  for (uint32_t fid = 0u; fid < 31u; ++fid) {
    const uint32_t v = (counts[fid] < 100u) ? counts[fid] : 100u;
    SafeWr8(edi + 0x178u + fid, static_cast<uint8_t>(v));
  }
  c.eax = 0x1Fu;
  c.esp += 4u;
}

void f_008FDDC0(::recomp::Ctx& c) {
  const uint32_t table_va = c.ecx;
  const uint32_t tex_id = SafeRd32(c.esp + 4u);
  const uint32_t arr = (table_va >= 0x10000u) ? SafeRd32(table_va) : 0u;
  if (tex_id == 0xFFFFFFFFu || arr < 0x10000u || tex_id >= 0x10000u) {
    c.eax = 0u;
    c.esp += 8u;
    return;
  }
  const uint32_t cap = SafeRd32(table_va + 4u);
  const uint32_t cnt = SafeRd32(table_va + 8u);
  const uint32_t limit = (cnt > 0u && cnt <= cap) ? cnt : cap;
  const uint64_t entry_va64 =
      static_cast<uint64_t>(arr) + static_cast<uint64_t>(tex_id) * 0x50ull;
  if ((limit > 0u && tex_id >= limit) || entry_va64 >= 0x100000000ull ||
      !Mapped(static_cast<uint32_t>(entry_va64), 0x50u)) {
    c.eax = 0u;
    c.esp += 8u;
    return;
  }
  f_008FDDC0_lifted(c);
}

thread_local bool g_geography_db_v22 = false;

void f_00D94AC0(::recomp::Ctx& c) {
  struct Reset {
    ~Reset() { g_geography_db_v22 = false; }
  } reset;
  g_geography_db_v22 = false;
  f_00D94AC0_lifted(c);
}

void hook_00D94B13(::recomp::Ctx& c) {
  const uint32_t vtbl = c.eax;
  const uint32_t fn = vtbl ? SafeRd32(vtbl + 0x14u) : 0u;
  if (fn) {
    c.esp -= 4u;
    SafeWr32(c.esp, 0x00D94B16u);
    ::recomp::Dispatch(c, fn, 0x00D94B13u);
  }
  if (c.eax == 4u && SafeRd32(c.esp + 0x8u) == 0x22u) {
    g_geography_db_v22 = true;
    SafeWr32(c.esp + 0x8u, 0x1Eu);
    mfmtw::qol::DiagLog("extender", "loading v0x22 descr_geography_new.db");
  }
}

void hook_00D93A74(::recomp::Ctx& c) {
  const uint32_t stream = SafeRd32(c.edi + 0x4u);
  if (g_geography_db_v22 && stream >= 0x10000u) {
    const uint32_t vtbl = SafeRd32(stream);
    const uint32_t fn = vtbl ? SafeRd32(vtbl + 0x14u) : 0u;
    if (fn) {
      const uint32_t scratch = static_cast<uint32_t>(recomp::HeapAllocProcess(48u, false));
      if (scratch) {
        const auto saved = c;
        c.ecx = stream;
        recomp::CallGuest(c, fn, {scratch, 48u});
        c = saved;
        recomp::HeapFreeProcess(scratch);
      }
    }
  }
  c.ecx = stream;
}

void f_00CA2720(::recomp::Ctx& c) {
  const uint32_t preview = c.ecx;
  const uint32_t parser = SafeRd32(c.esp + 4u);
  const uint32_t mode = SafeRd32(c.esp + 8u);
  const uint32_t mask_ptr = SafeRd32(c.esp + 12u);

  if (preview < 0x10000u || parser < 0x10000u) {
    c.eax = 1u;
    c.esp += 16u;
    return;
  }

  const auto saved = c;
  c.ecx = parser;
  recomp::CallGuest(c, 0x00D48FA0u, {});

  while (true) {
    c.ecx = parser;
    const uint32_t token = static_cast<uint32_t>(recomp::CallGuest(c, 0x00D495E0u, {}));
    const uint32_t fid = static_cast<uint32_t>(recomp::CallGuest(c, 0x00D60B80u, {token}));
    if (!g_last_faction_lookup_found) break;

    const uint32_t max_fid = (preview == kCampSelVa) ? 64u : 31u;
    if (fid < max_fid && fid != 0x1Fu) {
      const uint32_t entry = preview + fid * 0x2Cu;
      uint8_t is_playable = 0u;
      if (mode == 0u) {
        is_playable = 1u;
      } else if (mode == 2u) {
        is_playable = 0u;
      } else {
        const uint32_t mask = (mask_ptr >= 0x10000u) ? SafeRd32(mask_ptr) : 0u;
        if (fid < 32u) {
          is_playable = ((mask & (1u << fid)) != 0u) ? 1u : 0u;
        } else {
          // mode 1 ("unlockable") masks are 32 bits wide.
          is_playable = 0u;
        }
      }
      SafeWr8(entry + 0x35u, is_playable);
      SafeWr8(entry + 0x34u, 1u);
      if (is_playable != 0u && fid < 32u) {
        SafeWr32(preview + 0x24u, SafeRd32(preview + 0x24u) | (1u << fid));
      }
      c.ecx = parser;
      const uint32_t has_more = static_cast<uint32_t>(recomp::CallGuest(c, 0x00D49080u, {}));
      if ((has_more & 0xFFu) != 0u) {
        c.ecx = parser;
        const uint32_t desc_tok = static_cast<uint32_t>(recomp::CallGuest(c, 0x00D495E0u, {}));
        const uint32_t tmp_str = static_cast<uint32_t>(recomp::HeapAllocProcess(0x20u, true));
        if (tmp_str) {
          c.ecx = tmp_str;
          recomp::CallGuest(c, 0x00F01EB0u, {desc_tok});
          c.ecx = entry + 0x38u;
          recomp::CallGuest(c, 0x00EFF4D0u, {tmp_str});
          c.ecx = tmp_str;
          recomp::CallGuest(c, 0x00F00400u, {});
          recomp::HeapFreeProcess(tmp_str);
        }
      }
    } else {
      c.ecx = parser;
      const uint32_t has_more = static_cast<uint32_t>(recomp::CallGuest(c, 0x00D49080u, {}));
      if ((has_more & 0xFFu) != 0u) {
        c.ecx = parser;
        (void)recomp::CallGuest(c, 0x00D495E0u, {});
      }
    }

    c.ecx = parser;
    recomp::CallGuest(c, 0x00D48FA0u, {});
  }

  c.ecx = parser;
  recomp::CallGuest(c, 0x00D48FA0u, {});
  c = saved;
  c.eax = 1u;
  c.esp += 16u;  // __thiscall ret 0x0C
}

void hook_00CA40B6(::recomp::Ctx& c) {
  const uint32_t max_fid = (c.esi == kCampSelVa) ? 64u : 31u;
  if (c.ebx != 0u && c.edi < max_fid && c.edi != 0x1Fu && c.edi != 0x3Fu) {
    const uint32_t entry = c.esi + c.edi * 0x2Cu + 0x34u;
    SafeWr32(entry + 0x8u, c.ebx);
    SafeWr32(entry + 0xCu, c.ebp);
  }
}

void f_008D8FB0(::recomp::Ctx& c) {
  static std::once_flag init_once;
  std::call_once(init_once, [&]() {
    constexpr uint32_t kRelocRegionsVa = 0x28300000u;
    constexpr uint32_t kRegionStride = 0x54u;
    const auto saved = c;
    for (uint32_t i = 200u; i < 512u; ++i) {
      c = saved;
      c.ecx = kRelocRegionsVa + i * kRegionStride;
      recomp::CallGuest(c, 0x008D8940u, {});
    }
    c = saved;
    mfmtw::qol::DiagLog("extender", "initialized 512 region slots at 0x28300000");
  });
  f_008D8FB0_lifted(c);
}

void f_0070EAA0(::recomp::Ctx& c) {
  const uint32_t battle = SafeRd32(0x02BB706Cu);
  if (c.ecx < 0x10000u || battle < 0x10000u) {
    c.eax = 0u;
    c.esp += 4u;
    return;
  }
  const uint32_t idx = SafeRd32(c.ecx + 0x130u);
  const uint32_t num_all = SafeRd32(battle + 0xCA78u);
  if (idx >= 8u || idx >= num_all) {
    c.eax = 0u;
    c.esp += 4u;
    return;
  }
  f_0070EAA0_lifted(c);
}

void f_00612960(::recomp::Ctx& c) {
  uint32_t idx = SafeRd32(c.esp + 4u);
  if (idx >= 8u) idx = 0u;
  c.eax = c.ecx + 0x9Cu + idx * 0x192Cu;
  c.esp += 8u;
}

void f_00612980(::recomp::Ctx& c) {
  uint32_t idx = SafeRd32(c.esp + 4u);
  if (idx >= 8u) idx = 0u;
  c.eax = c.ecx + 0x9Cu + idx * 0x192Cu;
  c.esp += 8u;
}

void f_00612A80(::recomp::Ctx& c) {
  const uint32_t fid = SafeRd32(c.esp + 4u);
  if (c.ecx < 0x10000u) {
    c.eax = 0u;
    c.esp += 8u;
    return;
  }
  const uint32_t num_all = SafeRd32(c.ecx + 0xCA78u);
  if (c.ecx == SafeRd32(kRelocBattlePtrVa) && fid < 64u) {
    const uint32_t all = SafeRd32(kRelocBattleAllianceVa + fid * 4u);
    c.eax = (all < num_all) ? 1u : 0u;
    c.esp += 8u;
    return;
  }
  const uint32_t bit = 1u << (fid & 0x1Fu);
  bool found = false;
  for (uint32_t i = 0; i < num_all && i < 8u; ++i) {
    if ((SafeRd32(c.ecx + 0xA0u + i * 0x192Cu) & bit) != 0u) {
      found = true;
      break;
    }
  }
  c.eax = found ? 1u : 0u;
  c.esp += 8u;
}

void f_00614940(::recomp::Ctx& c) {
  const uint32_t battle = c.ecx;
  const uint32_t army = SafeRd32(c.esp + 4u);
  if (battle >= 0x10000u && battle == SafeRd32(kRelocBattlePtrVa) && army >= 0x10000u) {
    const auto saved_fac = c;
    c.ecx = army;
    const uint32_t fac = static_cast<uint32_t>(recomp::CallGuest(c, 0x0070E8E0u, {}));
    c = saved_fac;
    if (fac >= 0x10000u) {
      const uint32_t fid = SafeRd32(fac + kFactionIndex);
      const uint32_t num_all = SafeRd32(battle + 0xCA78u);
      if (fid < 64u && num_all > 0u &&
          SafeRd32(kRelocBattleAllianceVa + fid * 4u) >= num_all) {
        const bool fallback_def =
            num_all > 1u &&
            (IsDefenderArmy(army) ||
             (SafeRd32(battle + 0x18F4u) > 0u && SafeRd32(battle + 0x192Cu + 0x18F4u) == 0u));
        const uint32_t assigned = fallback_def ? 1u : 0u;
        mfmtw::qol::DiagLog(
            "battle",
            "add_reinforcement fallback alliance=%u for fid=%u army=0x%08X num_all=%u",
            assigned, fid, army, num_all);
        SafeWr32(kRelocBattleAllianceVa + fid * 4u, assigned);
      }
    }
  }
  f_00614940_lifted(c);
}

void hook_00C37B25(::recomp::Ctx&) {}
void hook_00C380A5(::recomp::Ctx&) {}
void hook_00C3815B(::recomp::Ctx&) {}
void hook_00C3BA96(::recomp::Ctx&) {}
void hook_00C3BC10(::recomp::Ctx&) {}
void hook_00B7E238(::recomp::Ctx&) {}

namespace {
float g_standing_hi[64][64];
float g_standing_lo[64][64];
bool g_standing_inited = false;

void ResetStandingMatrices() {
  const float hi_init = RdF32(0x012EEBB0u);
  const float lo_init = RdF32(0x012E8914u);
  for (int a = 0; a < 64; ++a) {
    for (int b = 0; b < 64; ++b) {
      g_standing_hi[a][b] = hi_init;
      g_standing_lo[a][b] = lo_init;
    }
  }
  g_standing_inited = true;
}
}  // namespace

void f_005097C0(::recomp::Ctx& c) {
  ResetStandingMatrices();
  f_005097C0_lifted(c);
}

void f_00508AA0(::recomp::Ctx& c) {
  const uint32_t fac_a = SafeRd32(c.esp + 4u);
  const uint32_t fac_b = SafeRd32(c.esp + 8u);
  const float old_val = RdF32(c.esp + 0xCu);
  const float new_val = RdF32(c.esp + 0x10u);
  c.esp += 0x14u;
  if (c.ecx < 0x10000u || fac_a == 0x1Fu || fac_b == 0x1Fu || fac_a >= 64u || fac_b >= 64u) {
    c.eax = 0u;
    return;
  }
  if (!g_standing_inited) ResetStandingMatrices();
  const uint32_t begin = SafeRd32(c.ecx + 8u);
  const uint32_t end = SafeRd32(c.ecx + 0xCu);
  if (begin < 0x10000u || end <= begin) {
    c.eax = 0u;
    return;
  }
  const int32_t count = static_cast<int32_t>((end - begin) >> 2);
  for (int32_t i = count - 1; i >= 0; --i) {
    const float t = RdF32(begin + static_cast<uint32_t>(i) * 4u);
    if (t > old_val && new_val > t && g_standing_hi[fac_a][fac_b] != t) {
      g_standing_hi[fac_a][fac_b] = t;
      g_standing_lo[fac_a][fac_b] = RdF32(0x012E8914u);
      c.eax = 1u;
      return;
    }
  }
  c.eax = 0u;
}

void f_00508B70(::recomp::Ctx& c) {
  const uint32_t fac_a = SafeRd32(c.esp + 4u);
  const uint32_t fac_b = SafeRd32(c.esp + 8u);
  const float old_val = RdF32(c.esp + 0xCu);
  const float new_val = RdF32(c.esp + 0x10u);
  c.esp += 0x14u;
  if (c.ecx < 0x10000u || fac_a == 0x1Fu || fac_b == 0x1Fu || fac_a >= 64u || fac_b >= 64u) {
    c.eax = 0u;
    return;
  }
  if (!g_standing_inited) ResetStandingMatrices();
  const uint32_t begin = SafeRd32(c.ecx + 0x18u);
  const uint32_t end = SafeRd32(c.ecx + 0x1Cu);
  if (begin < 0x10000u || end <= begin) {
    c.eax = 0u;
    return;
  }
  const int32_t count = static_cast<int32_t>((end - begin) >> 2);
  for (int32_t i = 0; i < count; ++i) {
    const float t = RdF32(begin + static_cast<uint32_t>(i) * 4u);
    if (old_val > t && t > new_val && g_standing_lo[fac_a][fac_b] != t) {
      g_standing_lo[fac_a][fac_b] = t;
      g_standing_hi[fac_a][fac_b] = RdF32(0x012EEBB0u);
      c.eax = 1u;
      return;
    }
  }
  c.eax = 0u;
}

void f_00935C30(::recomp::Ctx& c) {
  const uint32_t esi = c.ecx;
  const auto saved = c;
  if (esi >= 0x10000u && Mapped(esi, 0x234u)) {
    uint32_t cnt1 = SafeRd32(esi + 0x1DCu);
    if (cnt1 > 119u) cnt1 = 119u;
    for (uint32_t i = 0; i < cnt1; ++i) SafeWr32(esi + i * 4u, 0u);
    SafeWr32(esi + 0x1DCu, 0u);

    uint32_t cnt2 = SafeRd32(esi + 0x224u);
    if (cnt2 > 16u) cnt2 = 16u;
    for (uint32_t i = 0; i < cnt2; ++i) SafeWr32(esi + 0x1E4u + i * 4u, 0u);
    SafeWr32(esi + 0x224u, 0u);

    c = saved;
    SafeWr32(esi + 0x22Cu, 0u);
    SafeWr32(esi + 0x230u, 0u);
  }
  c = saved;
  c.esp += 4u;
}

void f_004BFA00(::recomp::Ctx& c) {
  c.eax = (c.ecx >= 0x10000u && SafeRd32(c.ecx + 0x44u) != 0u) ? 1u : 0u;
  c.esp += 4u;
}

void f_004BFA10(::recomp::Ctx& c) {
  const uint32_t esi = (c.ecx >= 0x10000u) ? SafeRd32(c.ecx + 0x44u) : 0u;
  if (esi < 0x10000u) {
    c.eax = 0u;
    c.esp += 4u;
    return;
  }
  const auto saved = c;
  c.ecx = esi;
  const uint32_t a = static_cast<uint32_t>(recomp::CallGuest(c, 0x00710E10u, {}));
  c = saved;
  c.ecx = esi;
  const uint32_t b = static_cast<uint32_t>(recomp::CallGuest(c, 0x00710DA0u, {}));
  c = saved;
  c.eax = a + b;
  c.esp += 4u;
}

void f_00B4B5F0(::recomp::Ctx& c) {
  if (c.ecx < 0x10000u) {
    c.esp += 4u;
    return;
  }
  f_00B4B5F0_lifted(c);
}

void f_00B2F9B0(::recomp::Ctx& c) {
  if (c.ecx < 0x10000u) {
    c.esp += 4u;
    return;
  }
  f_00B2F9B0_lifted(c);
}

void f_00B29390(::recomp::Ctx& c) {
  if (c.ecx < 0x10000u) {
    c.esp += 4u;
    return;
  }
  f_00B29390_lifted(c);
}

void f_00A05030(::recomp::Ctx& c) {
  const uint32_t eb0 = SafeRd32(0x01B15EB0u);
  const uint32_t eb4 = SafeRd32(0x01B15EB4u);
  const uint32_t eb8 = SafeRd32(0x01B15EB8u);
  const uint32_t ebc = SafeRd32(0x01B15EBCu);
  mfmtw::qol::DiagLog("exit", "00A05030 counts eb0=%u eb4=%u eb8=%u ebc=%u", eb0, eb4, eb8, ebc);
  if (eb0 > 255u) SafeWr32(0x01B15EB0u, 255u);
  f_00A05030_lifted(c);
}

void f_00435460(::recomp::Ctx& c) {
  const uint32_t cfg = c.ecx;
  f_00435460_lifted(c);
  if (cfg >= 0x10000u && SafeRd8(cfg + 0x44u) == 0u) {
    mfmtw::qol::DiagLog("campaign", "00435460 returned valid=0 (cfg=0x%08X)", cfg);
  }
}

void f_0044F750(::recomp::Ctx& c) {
  const auto saved = c;
  constexpr uint32_t kBase = 0x02C2BEDCu;
  constexpr uint32_t kSlots = 63u;
  uint32_t snap[kSlots];
  for (uint32_t i = 0; i < kSlots; ++i) {
    snap[i] = SafeRd32(kBase + i * 4u);
  }
  const uint32_t p6fc_init = SafeRd32(0x016A76FCu);
  const uint32_t vt6fc_init = (p6fc_init >= 0x10000u) ? SafeRd32(p6fc_init) : 0u;
  mfmtw::qol::DiagLog("exit",
                      "0044F750 entry bfcc=0x%08X bfd0=0x%08X bfd4=0x%08X p6fc=0x%08X vt6fc=0x%08X",
                      SafeRd32(0x02C2BFCCu), SafeRd32(0x02C2BFD0u), SafeRd32(0x02C2BFD4u),
                      p6fc_init, vt6fc_init);

  auto check_corrupt = [&](const char* after_tag) {
    for (uint32_t i = 0; i < kSlots; ++i) {
      const uint32_t va = kBase + i * 4u;
      const uint32_t cur = SafeRd32(va);
      if (snap[i] != 0u && cur == 0u) {
        mfmtw::qol::DiagLog("exit", "%s zeroed 0x%08X (was 0x%08X)", after_tag, va, snap[i]);
        SafeWr32(va, snap[i]);
      }
    }
    if (vt6fc_init != 0u && SafeRd32(0x016A76FCu) == p6fc_init) {
      const uint32_t cur_vt = SafeRd32(p6fc_init);
      if (cur_vt != vt6fc_init) {
        mfmtw::qol::DiagLog("exit", "%s overwrote [0x016A76FC] vtable 0x%08X -> 0x%08X",
                            after_tag, vt6fc_init, cur_vt);
      }
    }
  };

  auto call_this = [&](const char* tag, uint32_t fn, uint32_t ecx_val,
                       std::initializer_list<uint64_t> args = {}) {
    c = saved;
    c.ecx = ecx_val;
    recomp::CallGuest(c, fn, args);
    check_corrupt(tag);
  };

  auto safe_vdel = [&](const char* tag, uint32_t ptr_va) {
    const uint32_t p = SafeRd32(ptr_va);
    if (p >= 0x10000u) {
      const uint32_t vt = SafeRd32(p);
      const uint32_t fn0 = (vt >= 0x012C0000u && vt < 0x01600000u) ? SafeRd32(vt) : 0u;
      if (fn0 >= 0x00401000u && fn0 < 0x012D0000u) {
        call_this(tag, fn0, p, {1u});
      } else {
        mfmtw::qol::DiagLog("exit", "%s skipped stale obj=0x%08X vt=0x%08X", tag, p, vt);
      }
    }
    SafeWr32(ptr_va, 0u);
  };

  call_this("00A18C30", 0x00A18C30u, 0x01B5F058u);
  call_this("00C44780", 0x00C44780u, 0x02C6D270u);
  call_this("009E2910", 0x009E2910u, 0x01982130u);
  call_this("004DA380", 0x004DA380u, SafeRd32(0x02C2BF8Cu));
  call_this("004B7570", 0x004B7570u, 0u);
  call_this("009BE390", 0x009BE390u, 0x0197DAD8u);
  call_this("009D2130", 0x009D2130u, 0x01980DA0u);
  call_this("00977C30", 0x00977C30u, 0x01960428u);
  call_this("00974B90", 0x00974B90u, SafeRd32(0x016A76F8u));
  call_this("0096E7A0", 0x0096E7A0u, 0x0194B750u);
  call_this("00914440", 0x00914440u, 0x01620A08u);
  safe_vdel("del_16A76F4", 0x016A76F4u);
  call_this("008B3F70", 0x008B3F70u, 0u);
  call_this("00A05030", 0x00A05030u, 0u);
  if (const uint32_t ui = SafeRd32(0x02C2BFD4u); ui >= 0x10000u) {
    call_this("00B29390", 0x00B29390u, ui);
  }
  safe_vdel("del_16A76FC", 0x016A76FCu);
  call_this("008F64E0", 0x008F64E0u, 0x0161F9C8u);
  call_this("008FAED0", 0x008FAED0u, 0x0193D940u);
  call_this("008FF590", 0x008FF590u, 0x0193E498u, {1u});
  call_this("00D772B0", 0x00D772B0u, 0u);
  call_this("0096EC10", 0x0096EC10u, 0x0194B7F4u);
  call_this("00D764A0", 0x00D764A0u, 0x02C7AA84u);
  call_this("00D3AD50", 0x00D3AD50u, 0x02C749CCu);

  mfmtw::qol::DiagLog("exit", "0044F750 completed cleanly");
  c = saved;
  c.esp += 4u;
}


// ---------------------------------------------------------------------------
// Faction 31 vs "not found". 00D60B80 (faction name -> id) returns 0x1F both
// when the name is unknown and for the faction at index 31, and 98 call sites
// test `cmp reg, 0x1F` right after it (followed by je/jne). With more than 31
// factions (TE eldercouncil is 31) every one of them rejected faction 31:
// playable lists in descr_strat (the whole campaign became invalid, so Play
// bounced back to the menu), faction standings, trait and script conditions.
// The lookup records whether it found a faction; a found faction 31 compares
// as a real faction here. With 31 or fewer factions nothing changes.
void FactionFoundCmp(::recomp::Ctx& c, uint32_t v) {
  if (v == 0x1Fu && g_last_faction_lookup_found) v = 0u;
  SetCmpFlags(c, v, 0x1Fu);
}
#define FAC_FOUND_CMP(addr, reg) \
  void hook_##addr(::recomp::Ctx& c) { FactionFoundCmp(c, static_cast<uint32_t>(c.reg)); }
FAC_FOUND_CMP(00463BF7, eax)
FAC_FOUND_CMP(0046647D, eax)
FAC_FOUND_CMP(00469D40, eax)
FAC_FOUND_CMP(0046A195, eax)
FAC_FOUND_CMP(0046A29B, eax)
FAC_FOUND_CMP(0046A396, edi)
FAC_FOUND_CMP(0046A4F7, edi)
FAC_FOUND_CMP(0046EFA8, ebx)
FAC_FOUND_CMP(0046F119, edi)
FAC_FOUND_CMP(0047118F, edi)
FAC_FOUND_CMP(004712A6, eax)
FAC_FOUND_CMP(0047153C, eax)
FAC_FOUND_CMP(00471715, eax)
FAC_FOUND_CMP(00471746, eax)
FAC_FOUND_CMP(0047D9CA, ebx)
FAC_FOUND_CMP(0047DD7D, eax)
FAC_FOUND_CMP(0047F7F0, eax)
FAC_FOUND_CMP(00488D92, eax)
FAC_FOUND_CMP(00567A72, eax)
FAC_FOUND_CMP(0056A3BB, eax)
FAC_FOUND_CMP(0056E5D6, eax)
FAC_FOUND_CMP(00577036, eax)
FAC_FOUND_CMP(005770EB, eax)
FAC_FOUND_CMP(00579DEB, eax)
FAC_FOUND_CMP(0083CB40, edi)
FAC_FOUND_CMP(0083E2F0, edi)
FAC_FOUND_CMP(0085B800, edi)
FAC_FOUND_CMP(0085B960, edi)
FAC_FOUND_CMP(0085C1FE, eax)
FAC_FOUND_CMP(0085C3E8, edi)
FAC_FOUND_CMP(0085C65E, eax)
FAC_FOUND_CMP(0085F291, ebp)
FAC_FOUND_CMP(0085F661, ebp)
FAC_FOUND_CMP(00866E50, edi)
FAC_FOUND_CMP(00866FB0, edi)
FAC_FOUND_CMP(00867BE1, ebp)
FAC_FOUND_CMP(00867FD0, edi)
FAC_FOUND_CMP(00868311, ebp)
FAC_FOUND_CMP(00868541, ebp)
FAC_FOUND_CMP(00868BB4, edi)
FAC_FOUND_CMP(00869400, edi)
FAC_FOUND_CMP(00869930, edi)
FAC_FOUND_CMP(00869AD0, edi)
FAC_FOUND_CMP(00869D30, edi)
FAC_FOUND_CMP(0086A050, edi)
FAC_FOUND_CMP(0086A3E1, ebx)
FAC_FOUND_CMP(0086C840, edi)
FAC_FOUND_CMP(0086CB00, edi)
FAC_FOUND_CMP(0086D030, edi)
FAC_FOUND_CMP(008744D0, edi)
FAC_FOUND_CMP(0087975D, edi)
FAC_FOUND_CMP(0087FB50, edi)
FAC_FOUND_CMP(008933D0, eax)
FAC_FOUND_CMP(0089C88A, eax)
FAC_FOUND_CMP(008A4288, eax)
FAC_FOUND_CMP(008A55AD, eax)
FAC_FOUND_CMP(008A87A5, eax)
FAC_FOUND_CMP(008B57A2, eax)
FAC_FOUND_CMP(008BB435, edi)
FAC_FOUND_CMP(00A04166, eax)
FAC_FOUND_CMP(00A4D948, eax)
FAC_FOUND_CMP(00A51BB8, ebx)
FAC_FOUND_CMP(00A84254, eax)
FAC_FOUND_CMP(00A85D7B, ebp)
FAC_FOUND_CMP(00A89428, ebp)
FAC_FOUND_CMP(00CDEE5B, ebx)
FAC_FOUND_CMP(00CE4183, eax)
FAC_FOUND_CMP(00CE4286, edi)
FAC_FOUND_CMP(00CF2CA8, ebp)
FAC_FOUND_CMP(00CF2EFB, eax)
FAC_FOUND_CMP(00CF61BA, eax)
FAC_FOUND_CMP(00D00D5B, ebx)
FAC_FOUND_CMP(00D05A59, edi)
FAC_FOUND_CMP(00D05AA2, eax)
FAC_FOUND_CMP(00D05C4A, edi)
FAC_FOUND_CMP(00D05C90, eax)
FAC_FOUND_CMP(00D05CF0, eax)
FAC_FOUND_CMP(00D2710D, eax)
FAC_FOUND_CMP(00D29C16, eax)
FAC_FOUND_CMP(00D2AAA7, esi)
FAC_FOUND_CMP(00D2AADF, edi)
FAC_FOUND_CMP(00D2B974, eax)
FAC_FOUND_CMP(00D2BD3A, eax)
FAC_FOUND_CMP(00D2C8AD, eax)
FAC_FOUND_CMP(00D2C99A, ebp)
FAC_FOUND_CMP(00D2C9D5, esi)
FAC_FOUND_CMP(00D2CA58, edi)
FAC_FOUND_CMP(00D2CD40, edi)
FAC_FOUND_CMP(00D2D5AC, eax)
FAC_FOUND_CMP(00D2DD9A, ebp)
FAC_FOUND_CMP(00D2DDD2, eax)
FAC_FOUND_CMP(00D2DE23, eax)
FAC_FOUND_CMP(00D2E644, eax)
FAC_FOUND_CMP(00D2ED16, esi)
FAC_FOUND_CMP(00D2EE1B, esi)
FAC_FOUND_CMP(00D2F087, esi)
FAC_FOUND_CMP(00D2F207, esi)
FAC_FOUND_CMP(00D619E6, eax)
#undef FAC_FOUND_CMP

// descr_strat faction lists (00469CF0): `[out] |= 1 << fid` wrapped factions
// 32..63 onto 0..31 (TE volkiharclan 34 marked skyrim, slave 37 marked sharn).
// The low word keeps stock bits only; factions 32..63 are listed by the
// descriptor-based masks (008D36C0) the front end uses.
void hook_00469D45(::recomp::Ctx& c) {
  const uint32_t fid = static_cast<uint32_t>(c.eax);
  const uint32_t out = static_cast<uint32_t>(c.edi);
  c.edx = 1u << (fid & 31u);
  if (fid < 32u) SafeWr32(out, SafeRd32(out) | (1u << fid));
  c.ecx = c.esi;
}

// ---------------------------------------------------------------------------
// Unit ownership. Stock code tests `1 << fid` against the 32-bit ownership
// word at EDU entry +0x380, so factions 32..63 read the bit of fid - 32 (TE's
// rebel faction slave, 37, "did not own" its pirate ship; descr_rebel_factions
// stopped there and every later rebel type was missing). Factions below 32
// keep the stock test exactly; 32..63 use the 64-bit ownership table.
void OwnershipTest(::recomp::Ctx& c, uint32_t mask, uint32_t entry, uint32_t fid) {
  bool on;
  if (fid >= 32u && fid < 64u) {
    on = EduEntryHasFaction(entry, fid);
  } else {
    on = (mask & SafeRd32(entry + 0x380u)) != 0u;
  }
  SetCmpFlags(c, on ? 1u : 0u, 0u);
}
void hook_004F4B3D(::recomp::Ctx& c) { OwnershipTest(c, c.ebp, c.edx, c.ecx); }
void hook_005BCB50(::recomp::Ctx& c) { OwnershipTest(c, c.eax, c.edx, c.ecx); }
void hook_005CA5F5(::recomp::Ctx& c) { OwnershipTest(c, c.ebx, c.eax, SafeRd32(c.esp + 0x28u)); }
void hook_005E625B(::recomp::Ctx& c) { OwnershipTest(c, c.edx, c.esi, c.ecx); }
void hook_008A9FD1(::recomp::Ctx& c) { OwnershipTest(c, c.edx, c.ebp, c.edi); }
void hook_008E2699(::recomp::Ctx& c) { OwnershipTest(c, c.eax, c.edi, c.ecx); }
// 008ED1E0 overwrites its faction argument with the mask, so keep the id.
thread_local uint32_t g_own_loop_fid = 0x1Fu;
void hook_008ED1FA(::recomp::Ctx& c) {
  c.ecx = SafeRd32(c.esp + 0x14u);
  g_own_loop_fid = static_cast<uint32_t>(c.ecx);
}
void hook_008ED210(::recomp::Ctx& c) { OwnershipTest(c, c.eax, c.esi, g_own_loop_fid); }
void hook_008F2D89(::recomp::Ctx& c) { OwnershipTest(c, c.eax, c.edi, c.esi); }

// ---------------------------------------------------------------------------
// Campaign path-finder (004D8390 on the pathfinder at [016A7CC8]). While a
// campaign loads, every settlement links roads to the neighbouring regions
// (004AFE30 -> 004AEB30 -> 004ACB60), and each link runs an unrestricted
// whole-map A* (mode 1). A target that cannot be reached (other island,
// blocked terrain) makes A* close every reachable tile of the map, and maps
// with many such links stalled loading for minutes (TE New Drake). After a
// mode-1 search fails, the tiles it closed are exactly the area reachable from
// its start; later searches that start inside that area and target a tile
// neither in it nor next to it fail at once. The cache lives only across
// back-to-back road-link passes (one load, or one turn's settlement updates).
void f_004D8390_lifted(::recomp::Ctx& c);
void f_004AEB30_lifted(::recomp::Ctx& c);

struct PfFailCache {
  uint32_t pf = 0, nodes = 0, w = 0, h = 0, map = 0, ctx = 0;
  std::vector<std::vector<uint8_t>> areas;
  std::chrono::steady_clock::time_point last_end{};
};
PfFailCache g_pf_fail;
int g_road_depth = 0;
struct RoadStats {
  uint32_t searches = 0, failed = 0, skipped = 0;
  double ms = 0.0, max_ms = 0.0;
};
RoadStats g_road_stats;
RoadStats g_road_total;

bool PfAreaHas(const std::vector<uint8_t>& a, uint32_t w, uint32_t h, int32_t x, int32_t y) {
  if (x < 0 || y < 0 || uint32_t(x) >= w || uint32_t(y) >= h) return false;
  return a[uint32_t(y) * w + uint32_t(x)] != 0u;
}

void f_004D8390(::recomp::Ctx& c) {
  const uint32_t esp = static_cast<uint32_t>(c.esp);
  const uint32_t pf = static_cast<uint32_t>(c.ecx);
  const uint32_t mode = SafeRd32(esp + 4u);
  if (g_road_depth <= 0 || mode != 1u || pf < 0x10000u) {
    f_004D8390_lifted(c);
    return;
  }
  const uint32_t from = SafeRd32(esp + 8u);
  const uint32_t to = SafeRd32(esp + 12u);
  const uint32_t nodes = SafeRd32(pf + 4u);
  const uint32_t w = SafeRd32(pf + 8u);
  const uint32_t h = SafeRd32(pf + 12u);
  const uint32_t map = SafeRd32(0x02C2BF0Cu);
  // Whose path this is (passability can depend on it).
  const uint32_t ctx = SafeRd32(SafeRd32(0x02C2BF3Cu) + 8u);
  const int32_t fx = int32_t(SafeRd32(from)), fy = int32_t(SafeRd32(from + 4u));
  const int32_t tx = int32_t(SafeRd32(to)), ty = int32_t(SafeRd32(to + 4u));
  if (g_pf_fail.pf != pf || g_pf_fail.nodes != nodes || g_pf_fail.w != w ||
      g_pf_fail.h != h || g_pf_fail.map != map || g_pf_fail.ctx != ctx) {
    g_pf_fail.areas.clear();
    g_pf_fail.pf = pf; g_pf_fail.nodes = nodes; g_pf_fail.w = w; g_pf_fail.h = h; g_pf_fail.map = map; g_pf_fail.ctx = ctx;
  }
  ++g_road_stats.searches;
  for (const auto& a : g_pf_fail.areas) {
    if (!PfAreaHas(a, w, h, fx, fy)) continue;
    bool near = false;
    for (int dy = -1; dy <= 1 && !near; ++dy)
      for (int dx = -1; dx <= 1 && !near; ++dx) near = PfAreaHas(a, w, h, tx + dx, ty + dy);
    if (near) break;
    ++g_road_stats.skipped;
    c.eax = 0u;
    c.esp = esp + 4u + 16u;  // __thiscall, ret 0x10
    return;
  }
  const auto t0 = std::chrono::steady_clock::now();
  f_004D8390_lifted(c);
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  g_road_stats.ms += ms;
  g_road_stats.max_ms = std::max(g_road_stats.max_ms, ms);
  if (static_cast<uint32_t>(c.eax) != 0u) return;
  ++g_road_stats.failed;
  const uint64_t n = uint64_t(w) * uint64_t(h);
  if (!n || n > (1u << 22) || !Mapped(nodes, uint32_t(n * 8u))) return;
  const uint8_t stamp = static_cast<uint8_t>(SafeRd32(pf) & 0x7Fu);
  std::vector<uint8_t> area(static_cast<size_t>(n), 0u);
  uint32_t count = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t s = recomp::Rd8(nodes + i * 8u + 4u);
    if ((s & 0x7Fu) == stamp) { area[i] = 1u; ++count; }
  }
  if (!count || !PfAreaHas(area, w, h, fx, fy)) return;
  if (g_pf_fail.areas.size() >= 24u) g_pf_fail.areas.erase(g_pf_fail.areas.begin());
  g_pf_fail.areas.push_back(std::move(area));
}

void f_004AEB30(::recomp::Ctx& c) {
  const uint32_t settlement = static_cast<uint32_t>(c.ecx);
  const auto start = std::chrono::steady_clock::now();
  if (g_road_depth == 0) {
    if (start - g_pf_fail.last_end > std::chrono::milliseconds(1500)) g_pf_fail.areas.clear();
    g_road_stats = RoadStats{};
  }
  ++g_road_depth;
  f_004AEB30_lifted(c);
  --g_road_depth;
  if (g_road_depth != 0) return;
  g_pf_fail.last_end = std::chrono::steady_clock::now();
  const double total = std::chrono::duration<double, std::milli>(g_pf_fail.last_end - start).count();
  g_road_total.searches += g_road_stats.searches;
  g_road_total.failed += g_road_stats.failed;
  g_road_total.skipped += g_road_stats.skipped;
  g_road_total.ms += total;
  if (total >= 250.0) {
    mfmtw::qol::DiagLog("pathfind",
                        "road links of settlement %08X (region %u): %.0f ms, %u searches, %u failed, "
                        "%u skipped as unreachable, slowest %.0f ms; load total %.1f s, %u searches, %u skipped",
                        settlement, SafeRd32(settlement + 0x1Cu), total, g_road_stats.searches,
                        g_road_stats.failed, g_road_stats.skipped, g_road_stats.max_ms,
                        g_road_total.ms / 1000.0, g_road_total.searches, g_road_total.skipped);
  }
}


// ---------------------------------------------------------------------------
// Campaign data with mistakes. The stock loader abandons a whole campaign for
// one bad entry in its text files; Windows players of such mods often never
// hit it because the mod authors test other campaigns. The fixes below keep
// loading for every mod and say in the log what was substituted or skipped.

// Unit by type name (008EEA40, __thiscall(edu db, 7 args; the second points
// at {char* name, ...}), ret 0x1C). An unknown name made descr_strat drop the army
// and the campaign (TE 4Crisis lists "Elite Knights", which no EDU defines).
// Retry with the EDU entry whose name matches ignoring case, spaces and
// punctuation; failing that, the entry sharing the most words with it.
void f_008EEA40_lifted(::recomp::Ctx& c);
std::string NormUnitName(const std::string& s) {
  std::string o;
  for (char ch : s)
    if (std::isalnum(static_cast<unsigned char>(ch))) o += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return o;
}
std::vector<std::string> UnitNameWords(const std::string& s) {
  std::vector<std::string> w;
  std::string cur;
  for (char ch : s) {
    if (std::isalnum(static_cast<unsigned char>(ch))) {
      cur += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    } else if (!cur.empty()) {
      w.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) w.push_back(cur);
  return w;
}
void f_008EEA40(::recomp::Ctx& c) {
  const uint32_t esp = static_cast<uint32_t>(c.esp);
  const uint32_t arg0 = SafeRd32(esp + 8u);  // second argument -> {char* name, ...}
  uint32_t args[7];
  for (uint32_t i = 0; i < 7u; ++i) args[i] = SafeRd32(esp + 4u + 4u * i);
  const uint32_t name_ptr = SafeRd32(arg0);
  const auto saved = c;
  f_008EEA40_lifted(c);
  if (static_cast<uint32_t>(c.eax) != 0u || static_cast<uint32_t>(saved.ecx) != kEduDb || !name_ptr) return;
  const std::string want = ReadGuestCString(name_ptr);
  if (want.empty()) return;
  const std::string norm = NormUnitName(want);
  const auto want_words = UnitNameWords(want);
  const uint32_t count = std::min(SafeRd32(kEduCount), kMaxEduEntries);
  uint32_t best = 0u;
  int best_score = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t entry = EduEntryAddr(kEduDb, i);
    if (!entry) continue;
    const std::string name = UnitTypeName(entry);
    if (name.empty()) continue;
    if (NormUnitName(name) == norm) { best = entry; best_score = 1000; break; }
    int score = 0;
    const auto words = UnitNameWords(name);
    for (const auto& a : want_words)
      for (const auto& b : words)
        if (a == b) score += 10 + int(a.size());
    if (score > best_score) { best_score = score; best = entry; }
  }
  if (!best) {
    mfmtw::qol::DiagLog("datafix", "unit type '%s' does not exist and nothing resembles it", want.c_str());
    return;
  }
  const uint32_t sub_name = SafeRd32(best);
  mfmtw::qol::DiagLog("datafix", "unit type '%s' does not exist; using '%s' instead", want.c_str(),
                      ReadGuestCString(sub_name).c_str());
  const auto after = c;
  c = saved;
  for (uint32_t i = 0; i < 7u; ++i) SafeWr32(esp + 4u + 4u * i, args[i]);
  SafeWr32(arg0, sub_name);
  f_008EEA40_lifted(c);
  SafeWr32(arg0, name_ptr);
  if (static_cast<uint32_t>(c.eax) == 0u) c = after;
}

// descr_mercenaries pool regions (0060D975: `test eax, eax` on the region the
// name resolved to). An unknown region failed the whole file and with it the
// campaign (TE Crisis lists Weye_Province, which that map does not have). The
// name is skipped by standing in the pool's previous region, which is already
// in the pool, so nothing else changes.
thread_local uint32_t g_merc_last_region = 0u;
void hook_0060D975(::recomp::Ctx& c) {
  uint32_t r = static_cast<uint32_t>(c.eax);
  const uint32_t pool = static_cast<uint32_t>(c.ebp);
  if (r) {
    g_merc_last_region = r;
  } else if (g_merc_last_region && SafeRd32(g_merc_last_region + 0x8Cu) == pool) {
    mfmtw::qol::DiagLog("datafix", "mercenary pool %08X lists a region this map does not have; skipped it", pool);
    r = g_merc_last_region;
    c.eax = r;
  }
  SafeWr32(static_cast<uint32_t>(c.esp) + 0x3Cu, r);  // mov [esp+0x3C], eax
  SetCmpFlags(c, r, 0u);
}

// Settlement core building check (008BBC24 `cmp byte [ebp+0x10], 0` gates
// it). A non-village settlement without a core building made descr_strat
// fail the settlement and the campaign (TE New Drake: Druadach). It is loaded
// without one, as a village would be.
void hook_008BBC24(::recomp::Ctx& c) {
  const uint32_t opts = static_cast<uint32_t>(c.ebp);
  const uint32_t sett = static_cast<uint32_t>(c.edi);
  uint8_t check = SafeRd8(opts + 0x10u);
  if (check && static_cast<int32_t>(SafeRd32(sett + 0x198u)) > 0) {
    const uint32_t n = std::min(SafeRd32(sett + 0x9B4u), 256u);
    bool has_core = false;
    const auto saved = c;
    for (uint32_t i = 0; i < n && !has_core; ++i) {
      c.ecx = sett + 0x5B4u;
      const uint32_t b = static_cast<uint32_t>(recomp::CallGuest(c, 0x005EA970u, {i}));
      const uint32_t t = b ? SafeRd32(b + 0x38u) : 0u;
      if (t && SafeRd8(t + 0x62u)) has_core = true;
    }
    c = saved;
    if (!has_core) {
      mfmtw::qol::DiagLog("datafix", "settlement %08X (level %d) has no core building; loading it anyway",
                          sett, static_cast<int32_t>(SafeRd32(sett + 0x198u)));
      check = 0u;
    }
  }
  SetCmpFlags(c, check, 0u);
}

// End-of-round AI pass (004D2600): `mov esi, [esp+0x38]; cmp [esi+0x988],
// ebx` read through a missing object (crash at 0x988 after the last faction's
// turn, TE Septim). The stock "nothing to do" branch is taken instead.
void hook_004D29F2(::recomp::Ctx& c) {
  const uint32_t obj = SafeRd32(static_cast<uint32_t>(c.esp) + 0x38u);
  c.esi = obj;
  if (obj < 0x10000u) {
    static std::atomic<uint32_t> logs{0};
    if (logs.fetch_add(1) < 8u) mfmtw::qol::DiagLog("datafix", "end-of-round AI step had no object; skipped");
    SetCmpFlags(c, 0u, 0u);
    return;
  }
  SetCmpFlags(c, SafeRd32(obj + 0x988u), static_cast<uint32_t>(c.ebx));
}

// ---------------------------------------------------------------------------
// Campaign AI personality table. The campaign-AI manager (global 0x16A355C)
// keeps one personality pointer per faction in a vector it pre-sizes to 31
// slots (`mov edi, 0x1F` loop at 0x565391). The setter at 0x564870 stores
// vec[fid] and the lookup at 0x564980 reads vec[fid] with no bounds check, so
// mods with faction ids >= 31 (TE 4Crisis) wrote past the vector, corrupted the
// heap and crashed in the AI turn (0x5639F0 on a garbage pointer). Size it for
// every faction id the engine supports.
void hook_00565391(::recomp::Ctx& c) { c.edi = 64u; }

// Personality lookup (thiscall, arg fid, ret 4). The setter leaves a faction's
// slot empty when its ai_label is not in descr_campaign_ai_db.xml and the
// "default" fallback is missing too, and every caller dereferences the result.
// Fall back to the first assigned personality instead of handing out null.
void f_00564980(::recomp::Ctx& c) {
  const uint32_t esp = static_cast<uint32_t>(c.esp);
  const uint32_t self = static_cast<uint32_t>(c.ecx);
  const uint32_t fid = SafeRd32(esp + 4u);
  const uint32_t begin = SafeRd32(self + 0x14u);
  const uint32_t end = SafeRd32(self + 0x18u);
  const uint32_t n = (end > begin) ? (end - begin) / 4u : 0u;
  uint32_t v = (fid < n) ? SafeRd32(begin + fid * 4u) : 0u;
  if (v == 0u) {
    for (uint32_t i = 0; i < n && v == 0u; ++i) v = SafeRd32(begin + i * 4u);
    static uint64_t logged = 0;
    const uint64_t bit = fid < 64u ? (uint64_t(1) << fid) : 0u;
    if (!(logged & bit) || !bit) {
      logged |= bit;
      mfmtw::qol::DiagLog("datafix", "faction %u has no campaign AI personality (slots=%u); using 0x%08X",
                          fid, n, v);
    }
  }
  c.eax = v;
  c.esp = esp + 4u + 4u;
}


// ---------------------------------------------------------------------------
// Per-faction message flags. The game keeps 8 flag bytes per faction in a
// static table at 0x2C6D300 sized for 31 factions; the advisor/event list head
// 0x2C6D3F8 sits right after it, so faction 31 (TE Elder Council) overwrote that
// pointer and crashed its turn, and 32+ trampled further globals. All 32
// accesses index by fid*8; ids below 31 keep the stock table, 31..63 use a
// host-side extension.
uint8_t g_fac_msg_flags_ext[64][8];
uint32_t FacMsgFlagAddr(uint32_t fid, uint32_t slot) { return 0x02C6D300u + fid * 8u + slot; }
uint8_t FacMsgFlagRd(uint32_t fid, uint32_t slot) {
  if (fid < 31u) return recomp::Rd8(FacMsgFlagAddr(fid, slot));
  return fid < 64u ? g_fac_msg_flags_ext[fid][slot & 7u] : 0u;
}
void FacMsgFlagWr(uint32_t fid, uint32_t slot, uint8_t v) {
  if (fid < 31u) recomp::Wr8(FacMsgFlagAddr(fid, slot), v);
  else if (fid < 64u) g_fac_msg_flags_ext[fid][slot & 7u] = v;
}
void hook_00C45B62(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.ebp), 1u), 0u); }
void hook_00C45E8B(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 2u), 0u); }
void hook_00C4618B(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 2u), 0u); }
void hook_00C46499(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.ebx), 2u), 0u); }
void hook_00C472FD(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 3u), 0u); }
void hook_00C4742D(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 3u), 0u); }
void hook_00C4757D(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 3u), 0u); }
void hook_00C476AD(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 3u), 0u); }
void hook_00C477DD(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 3u), 0u); }
void hook_00C4790D(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 3u), 0u); }
void hook_00C47A94(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 3u), 0u); }
void hook_00C47CC0(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 3u), 0u); }
void hook_00C4DC40(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 0u), 0u); }
void hook_00C4DEEC(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 0u), 0u); }
void hook_00C4E1AA(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 0u), 0u); }
void hook_00C4E43A(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 0u), 0u); }
void hook_00C4E601(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 0u), (static_cast<uint32_t>(c.ebx) & 0xFFu)); }
void hook_00C4E74A(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 0u), 0u); }
void hook_00C4E8D1(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 0u), 0u); }
void hook_00C4EA98(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 0u), 0u); }
void hook_00C4ED38(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 0u), (static_cast<uint32_t>(c.ebx) & 0xFFu)); }
void hook_00C4EF65(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 0u), (static_cast<uint32_t>(c.ebx) & 0xFFu)); }
void hook_00C4F402(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.ebx), 0u), 0u); }
void hook_00C4F582(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.ebx), 0u), 0u); }
void hook_00C4F786(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 5u), 0u); }
void hook_00C4FA09(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.esi), 5u), 0u); }
void hook_00C4FC20(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.ebp), 6u), 0u); }
void hook_00C4FEC0(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.ebp), 6u), 0u); }
void hook_00C505B7(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.ebx), 7u), 0u); }
void hook_00C53914(::recomp::Ctx& c) { SetCmpFlags(c, FacMsgFlagRd(static_cast<uint32_t>(c.edi), 4u), 0u); }
void hook_00C5459F(::recomp::Ctx& c) { FacMsgFlagWr(static_cast<uint32_t>(c.esi), static_cast<uint32_t>(c.ecx) + 0u, static_cast<uint8_t>(c.eax)); }
void hook_00C57929(::recomp::Ctx& c) { FacMsgFlagWr(static_cast<uint32_t>(c.edi), static_cast<uint32_t>(c.esi) + 0u, static_cast<uint8_t>(c.ebx)); }


// Pending-event pass after a faction's turn (0x5D59F0): each entry is
// {object, faction, character}; `mov eax, [ebp]` reads the character with no
// null check. A character that died or was removed while the entry was pending
// (TE 4Crisis, a few turns in) crashed the end turn. Such entries now take the
// stock "not applicable" branch (je 0x5D5F43 after `test al, al`).
void hook_005D5F14(::recomp::Ctx& c) {
  const uint32_t ch = static_cast<uint32_t>(c.ebp);
  uint32_t al = static_cast<uint32_t>(c.eax) & 0xFFu;
  if (al != 0u && ch < 0x10000u) {
    al = 0u;
    static std::atomic<uint32_t> logs{0};
    if (logs.fetch_add(1) < 8u) mfmtw::qol::DiagLog("datafix", "pending event entry had no character; skipped");
  }
  SetCmpFlags(c, al, 0u);
}

static inline float UnitLodScaleForDetail(uint32_t ud) {
  float scale = 1.0f;
  switch (ud) {
    case 1: scale = 4.0f; break;
    case 2: scale = 2.0f; break;
    case 4: scale = 0.7f; break;
    default: scale = 1.0f; break;
  }
  // Extend 3D soldier LOD2->sprite transition distance by 2.5x (distance^2 scale * 0.16)
  // so soldiers remain rendered in 3D when zoomed out up to height 150 without excess CPU load.
  return scale * 0.16f;
}

// Replaces 0x007468B0 (ShouldUseSprite(dist, radius), stdcall 2 args, ecx=model entry).
void f_007468B0(::recomp::Ctx& c) {
  const uint32_t ud = SafeRd32(0x01639F40u);
  uint8_t res = 0;
  if (ud == 0u) {
    res = 1;
  } else if (ud != 5u) {
    const float dist = RdF32(c.esp + 4u);
    const float radius = RdF32(c.esp + 8u);
    if (radius <= dist) {
      const uint32_t obj = SafeRd32(c.ecx + 0x18u);
      const uint32_t end_ptr = obj ? SafeRd32(obj + 0x28u) : 0u;
      if (end_ptr) {
        const int32_t last_lod_sq = static_cast<int32_t>(SafeRd32(end_ptr - 4u));
        const float delta = dist - radius;
        const float scale = UnitLodScaleForDetail(ud);
        if (scale * delta * delta > static_cast<float>(last_lod_sq)) res = 1;
      }
    }
  }
  c.eax = (c.eax & ~0xFFu) | res;
  c.esp += 12u;
}

// Replaces 0x00746910 (ShouldUseSpriteSq(dist_sq), stdcall 1 arg, ecx=model entry).
void f_00746910(::recomp::Ctx& c) {
  const uint32_t ud = SafeRd32(0x01639F40u);
  uint8_t res = 0;
  if (ud == 0u) {
    res = 1;
  } else if (ud != 5u) {
    const uint32_t obj = SafeRd32(c.ecx + 0x18u);
    const uint32_t end_ptr = obj ? SafeRd32(obj + 0x28u) : 0u;
    if (end_ptr) {
      const float dist_sq = RdF32(c.esp + 4u);
      const int32_t last_lod_sq = static_cast<int32_t>(SafeRd32(end_ptr - 4u));
      const float scale = UnitLodScaleForDetail(ud);
      if (scale * dist_sq > static_cast<float>(last_lod_sq)) res = 1;
    }
  }
  c.eax = (c.eax & ~0xFFu) | res;
  c.esp += 8u;
}

// Replaces 0x006136E0 (Battle::SetPlayerPaused(uint32_t player_id, uint8_t pause),
// __thiscall(battle), ret 8). In single-player / <=1 active slot, stock code can
// toggle [battle + 0x54] on every SetBattlePaused(0) call when active==0, causing
// battle speed +/- to pause the game. Set [battle + 0x54] directly unless >=2
// active multiplayer slots exist.
void f_006136E0(::recomp::Ctx& c) {
  const uint32_t battle = c.ecx;
  const uint32_t player_id = SafeRd32(c.esp + 4u);
  const uint8_t pause = (Mapped(c.esp + 8u) && Rd8(c.esp + 8u) != 0) ? 1u : 0u;
  if (!battle || !Mapped(battle + 0x54u)) {
    c.esp += 12u;
    return;
  }
  const uint32_t num_players = SafeRd32(battle + 0xCD7Cu);
  if (num_players == 0u) {
    Wr8(battle + 0x54u, pause);
    c.esp += 12u;
    return;
  }
  const uint32_t limit = std::min<uint32_t>(num_players, 32u);
  uint32_t active_count = 0u;
  bool all_paused = true;
  bool all_unpaused = true;
  for (uint32_t i = 0; i < limit; ++i) {
    const uint32_t slot = battle + 0xCAA0u + i * 0x18u;
    if (!Mapped(slot) || !Mapped(slot + 8u)) break;
    if (SafeRd32(slot + 8u) == player_id) {
      Wr8(slot, pause);
    }
    const bool active = Mapped(slot - 0xCu) && (Rd8(slot - 0xCu) != 0);
    if (active) {
      ++active_count;
      const bool slot_paused = (Rd8(slot) != 0);
      if (!slot_paused) all_paused = false;
      if (slot_paused) all_unpaused = false;
    }
  }
  if (SafeRd32(0x02C6D828u) == 1u || active_count <= 1u) {
    Wr8(battle + 0x54u, pause);
  } else {
    const bool currently_paused = (Rd8(battle + 0x54u) != 0);
    Wr8(battle + 0x54u, currently_paused ? (all_unpaused ? 0u : 1u) : (all_paused ? 1u : 0u));
  }
  c.esp += 12u;
}

// ---- Solid Bright Formation Markers (MFMTW_CLEAR_FORMATION_MARKERS) --------
//
// Holding Space in battle shows, at each moving unit's destination, the
// formation it will take there: a ghost drawn by 0x009DFC80 (it only draws
// while Space is held). Stock, that ghost is hard to see and flickers: its
// quads are lit by the scene (render flag bit 8, D3D lighting) so their colour
// follows terrain light and comes out dark, and they are depth-tested against
// the ground they lie on (bit 3, D3DRS_ZENABLE), so they z-fight with it.
//
// With the option on and Space held, that ghost (and only that) is drawn
// unlit, without depth testing, opaque vivid magenta and 1.4x larger, and held
// steady between the frames the game supplies it (see below). The
// markers under units (0x009E0270 and its callers) are never touched.

thread_local bool g_in_space_preview = false;

struct ScopedSpacePreview {
  bool prev;
  ScopedSpacePreview() : prev(g_in_space_preview) { g_in_space_preview = true; }
  ~ScopedSpacePreview() { g_in_space_preview = prev; }
};

bool SpacePreviewActive() {
  return mfmtw::qol::GetConfig().clear_formation_markers && mfmtw::qol::IsSpaceHeld();
}

// Space preview diagnostics (MFMTW_DIAGNOSTIC_LOG=1): one "markers" line per
// second while Space is held. Render thread only.
struct SpacePreviewDiag {
  uint64_t window_ms = 0;
  uint32_t frames = 0, empty_frames = 0, quads = 0;
  uint32_t quads_min = UINT32_MAX, quads_max = 0, draws = 0, cur = 0, held = 0;
};
SpacePreviewDiag g_spd;

void SpacePreviewDiagFrame(uint32_t frame_quads) {
  if (!mfmtw::qol::GetConfig().diagnostic_log) return;
  ++g_spd.frames;
  if (frame_quads == 0) ++g_spd.empty_frames;
  g_spd.quads += frame_quads;
  g_spd.quads_min = std::min(g_spd.quads_min, frame_quads);
  g_spd.quads_max = std::max(g_spd.quads_max, frame_quads);
  const uint64_t now = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
  if (g_spd.window_ms == 0) g_spd.window_ms = now;
  if (now - g_spd.window_ms < 1000u) return;
  mfmtw::qol::DiagLog("markers",
                      "space preview: frames=%u frames_without_ghost=%u held_frames=%u quads=%u "
                      "per_frame=%u..%u unlit_no_depth_draws=%u",
                      g_spd.frames, g_spd.empty_frames, g_spd.held, g_spd.quads,
                      g_spd.quads_min == UINT32_MAX ? 0u : g_spd.quads_min, g_spd.quads_max,
                      g_spd.draws);
  g_spd = SpacePreviewDiag{};
  g_spd.window_ms = now;
}

// ---- Holding the ghost steady ------------------------------------------------
// The game fills a ghost's soldier arrays only on some frames (about 12 a
// second at 100+ fps) and leaves them empty in between, so the preview blinks.
// When it does supply ghosts, their headers and soldier arrays are copied into
// guest memory owned by this mod; on the frames in between (for up to
// kGhostHoldMs) those copies are appended to the drawer's list for that one
// call, so it draws the last ghost every frame. Nothing of the game's own
// objects is kept or written but the list count, which is restored at once.
//
// Ghost list (read by 0x0075D640 for 0x009DFC80): object 0x01839A98, direct
// entries at +0 (count +0x1400, room for 0x500), pools at +0x1404 (count
// +0x142C), each pool's entries at [pool+0x60] (count [pool+0x64], stride 0x1E0).
// Ghost: +0x8 non-zero = drawn; soldier arrays (16 bytes a soldier) at +0x190
// (count +0x184), +0x194 (count +0x188) and +0x198 (count +0x18C, siege
// engines and other large units). For that third array the drawer also reads a
// size at [[+0x38]+0x18]+0x130/+0x134; a copy points +0x38 at a small stand-in
// holding those two values, so held copies never reference game objects.

constexpr uint32_t kGhostListVa = 0x01839A98u;
constexpr uint32_t kGhostListRoom = 0x500u;
constexpr uint32_t kGhostStride = 0x1E0u;
constexpr uint32_t kGhostMaxSoldiers = 4096u;
constexpr uint32_t kGhostMaxCopies = 64u;
constexpr uint64_t kGhostHoldMs = 700u;

struct GhostCopy {
  uint32_t src = 0;       // the game's ghost this copies
  uint32_t va = 0;        // guest copy: header (kGhostStride) + arrays
  uint32_t capacity = 0;  // bytes allocated at va
  uint64_t ms = 0;        // when the game last supplied it; 0: slot free
  bool supplied = false;  // supplied this frame
};
std::vector<GhostCopy> g_ghost_copies;

uint64_t NowMs() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool CopyGuest(uint32_t dst, uint32_t src, uint32_t bytes) {
  if (!bytes) return true;
  if (!Mapped(src, bytes) || !Mapped(dst, bytes)) return false;
  std::memmove(recomp::GPtr(dst), recomp::GPtr(src), bytes);
  return true;
}

// Calls fn(ghost_va) for every ghost in the list, direct entries first.
template <typename Fn>
void ForEachGhost(Fn&& fn) {
  const uint32_t direct = std::min(SafeRd32(kGhostListVa + 0x1400u), kGhostListRoom);
  for (uint32_t i = 0; i < direct; ++i) fn(SafeRd32(kGhostListVa + i * 4u));
  const uint32_t pools = std::min(SafeRd32(kGhostListVa + 0x142Cu), 10u);
  for (uint32_t j = 0; j < pools; ++j) {
    const uint32_t pool = SafeRd32(kGhostListVa + 0x1404u + j * 4u);
    if (!pool) continue;
    const uint32_t base = SafeRd32(pool + 0x60u);
    const uint32_t n = std::min(SafeRd32(pool + 0x64u), 1024u);
    for (uint32_t k = 0; k < n && base; ++k) fn(base + k * kGhostStride);
  }
}

bool GhostHasSoldiers(uint32_t g) {
  return g && Mapped(g, kGhostStride) && SafeRd32(g + 0x8u) != 0 &&
         (SafeRd32(g + 0x184u) != 0 || SafeRd32(g + 0x188u) != 0 || SafeRd32(g + 0x18Cu) != 0);
}

// Refreshes the copy of every ghost the game supplies this frame (one slot per
// game ghost, so each unit is held on its own) and frees copies older than
// kGhostHoldMs.
void SnapshotGhosts(uint64_t now) {
  for (GhostCopy& cp : g_ghost_copies) {
    cp.supplied = false;
    if (cp.ms && now - cp.ms > kGhostHoldMs) cp.ms = 0;
  }
  ForEachGhost([&](uint32_t g) {
    if (!GhostHasSoldiers(g)) return;
    GhostCopy* slot = nullptr;
    for (GhostCopy& cp : g_ghost_copies)
      if (cp.ms && cp.src == g) { slot = &cp; break; }
    if (!slot)
      for (GhostCopy& cp : g_ghost_copies)
        if (!cp.ms) { slot = &cp; break; }
    if (!slot) {
      if (g_ghost_copies.size() >= kGhostMaxCopies) return;
      slot = &g_ghost_copies.emplace_back();
    }
    const uint32_t c1 = std::min(SafeRd32(g + 0x184u), kGhostMaxSoldiers);
    const uint32_t c2 = std::min(SafeRd32(g + 0x188u), kGhostMaxSoldiers);
    uint32_t c3 = std::min(SafeRd32(g + 0x18Cu), kGhostMaxSoldiers);
    const uint32_t a1 = SafeRd32(g + 0x190u), a2 = SafeRd32(g + 0x194u),
                   a3 = SafeRd32(g + 0x198u);
    // Third-array size source: [[g+0x38]+0x18]+0x130/+0x134.
    const uint32_t size_obj = SafeRd32(SafeRd32(g + 0x38u) + 0x18u);
    if (c3 && !Mapped(size_obj + 0x130u, 8u)) c3 = 0;
    constexpr uint32_t kStandInA = 0x20u, kStandInB = 0x140u;
    const uint32_t need = kGhostStride + (c1 + c2 + c3) * 16u + kStandInA + kStandInB;
    GhostCopy& cp = *slot;
    if (cp.capacity < need) {
      const uint32_t cap = std::max(need, 0x4000u);
      cp.va = static_cast<uint32_t>(recomp::HeapAllocProcess(cap, true));
      cp.capacity = cp.va ? cap : 0u;
    }
    if (!cp.va) {
      cp.ms = 0;
      return;
    }
    const uint32_t arr1 = cp.va + kGhostStride, arr2 = arr1 + c1 * 16u, arr3 = arr2 + c2 * 16u;
    const uint32_t stand_a = arr3 + c3 * 16u, stand_b = stand_a + kStandInA;
    if (!CopyGuest(cp.va, g, kGhostStride) || !CopyGuest(arr1, a1, c1 * 16u) ||
        !CopyGuest(arr2, a2, c2 * 16u) || !CopyGuest(arr3, a3, c3 * 16u)) {
      cp.ms = 0;
      return;
    }
    recomp::Wr32(cp.va + 0x184u, c1);
    recomp::Wr32(cp.va + 0x188u, c2);
    recomp::Wr32(cp.va + 0x18Cu, c3);
    recomp::Wr32(cp.va + 0x190u, arr1);
    recomp::Wr32(cp.va + 0x194u, arr2);
    recomp::Wr32(cp.va + 0x198u, arr3);
    recomp::Wr32(stand_a + 0x18u, stand_b);
    recomp::Wr32(stand_b + 0x130u, c3 ? SafeRd32(size_obj + 0x130u) : 0u);
    recomp::Wr32(stand_b + 0x134u, c3 ? SafeRd32(size_obj + 0x134u) : 0u);
    recomp::Wr32(cp.va + 0x38u, stand_a);
    cp.src = g;
    cp.ms = now;
    cp.supplied = true;
  });
}

// Replaces 0x009DFC80 (destination formation ghosts, __thiscall, no args).
void f_009DFC80(::recomp::Ctx& c) {
  if (!SpacePreviewActive()) {
    for (GhostCopy& cp : g_ghost_copies) cp.ms = 0;
    f_009DFC80_lifted(c);
    return;
  }
  g_spd.cur = 0;
  const uint64_t now = NowMs();
  SnapshotGhosts(now);
  // Hold every recent ghost the game did not supply this frame: append its
  // copy to the direct list for this one call.
  const uint32_t count_va = kGhostListVa + 0x1400u;
  const uint32_t orig_count = SafeRd32(count_va);
  uint32_t added = 0;
  uint32_t saved_slots[kGhostMaxCopies] = {};
  if (Mapped(count_va) && orig_count <= kGhostListRoom) {
    for (const GhostCopy& cp : g_ghost_copies) {
      if (!cp.ms || cp.supplied || added >= kGhostMaxCopies ||
          orig_count + added >= kGhostListRoom)
        continue;
      const uint32_t slot = kGhostListVa + (orig_count + added) * 4u;
      saved_slots[added] = recomp::Rd32(slot);
      recomp::Wr32(slot, cp.va);
      ++added;
    }
    if (added) {
      recomp::Wr32(count_va, orig_count + added);
      ++g_spd.held;
    }
  }
  {
    ScopedSpacePreview scope;
    f_009DFC80_lifted(c);
  }
  if (added) {
    recomp::Wr32(count_va, orig_count);
    for (uint32_t i = 0; i < added; ++i)
      recomp::Wr32(kGhostListVa + (orig_count + i) * 4u, saved_slots[i]);
  }
  SpacePreviewDiagFrame(g_spd.cur);
}

// Replaces 0x009E1A50 (marker flash, __thiscall): stock.
void f_009E1A50(::recomp::Ctx& c) { f_009E1A50_lifted(c); }

// Replaces 0x009E0270 (one unit's soldier markers, __thiscall, ret 0x10): stock.
void f_009E0270(::recomp::Ctx& c) { f_009E0270_lifted(c); }

// Replaces 0x009E1CF0 (battle marker renderer, __thiscall): stock.
void f_009E1CF0(::recomp::Ctx& c) { f_009E1CF0_lifted(c); }

// Replaces 0x00F07DA0 (SetRenderStateFlags(const uint32_t* flags), cdecl).
// For the ghost's own draws (call sites inside 0x009DF000..0x009E2000) while
// the Space preview is drawn: bit 3 (D3DRS_ZENABLE) and bit 8 (lighting) off.
void f_00F07DA0(::recomp::Ctx& c) {
  if (g_in_space_preview) {
    const uint32_t ret_va = SafeRd32(c.esp);
    const uint32_t flags_ptr = SafeRd32(c.esp + 4u);
    if (ret_va >= 0x009DF000u && ret_va < 0x009E2000u && flags_ptr && Mapped(flags_ptr)) {
      const uint32_t orig_flags = Rd32(flags_ptr);
      Wr32(flags_ptr, orig_flags & ~(0x08u | 0x100u));
      ++g_spd.draws;
      f_00F07DA0_lifted(c);
      Wr32(flags_ptr, orig_flags);
      return;
    }
  }
  f_00F07DA0_lifted(c);
}

// Space preview colour (0xAARRGGBB): opaque vivid magenta, which stands out on
// snow, grass, sand and mud alike and matches no faction or UI colour.
constexpr uint32_t kSpacePreviewColour = 0xFFFF1EE6u;

// Replaces 0x009DF4F0 (emit one marker quad, __thiscall, ret 0x20):
//   [esp+0xC] const uint32_t* colour, [esp+0x18] float size.
// Ghost quads of the Space preview are opaque magenta and 1.4x larger;
// the caller's colour is restored afterwards.
void f_009DF4F0(::recomp::Ctx& c) {
  if (!g_in_space_preview) {
    f_009DF4F0_lifted(c);
    return;
  }
  ++g_spd.cur;
  const uint32_t color_ptr = SafeRd32(c.esp + 0x0Cu);
  const bool has_color = color_ptr && Mapped(color_ptr);
  const uint32_t orig_color = has_color ? Rd32(color_ptr) : 0u;
  if (has_color) Wr32(color_ptr, kSpacePreviewColour);
  if (Mapped(c.esp + 0x18u)) WrF32(c.esp + 0x18u, RdF32(c.esp + 0x18u) * 1.40f);
  f_009DF4F0_lifted(c);
  if (has_color) Wr32(color_ptr, orig_color);
}

// Replaces 0x008D21A0 (GetFactionLocalizedName(uint32_t faction_id), cdecl).
// Guards out-of-range faction IDs and NULL returns from the string table so
// callers like Custom Battle UI (0x00CB3D00) never pass a NULL UnicodeString*
// into UnicodeString::operator+ (0x00F018B0).
void f_008D21A0(::recomp::Ctx& c) {
  const uint32_t saved_esp = c.esp;
  const uint32_t fid = SafeRd32(saved_esp + 4u);
  const uint32_t lim = std::max<uint32_t>(FacLim64(), 31u);

  if (fid < lim) {
    f_008D21A0_lifted(c);
    if (c.eax != 0u) return;
  }

  constexpr uint32_t kRelocFallbackFacNameVa = 0x28214400u;  // 65 * 4 bytes
  const uint32_t slot = (fid < 64u) ? fid : 64u;
  const uint32_t slot_va = kRelocFallbackFacNameVa + slot * 4u;
  if (SafeRd32(slot_va) == 0u) {
    uint32_t cstr_va = 0x012E93E0u;  // "" in .rdata
    if (fid < lim) {
      const uint32_t db_base = SafeRd32(0x0161F3B0u);
      if (db_base != 0u) {
        const uint32_t cand = SafeRd32(db_base + fid * 0xE0u + 4u);
        if (cand != 0u && Mapped(cand, 1u)) {
          cstr_va = cand;
        }
      }
    }
    mfmtw::qol::DiagLog("extender",
                        "f_008D21A0(fid=%u, lim=%u) returned NULL — using fallback slot %08X",
                        fid, lim, slot_va);
    const auto saved = c;
    c.ecx = slot_va;
    recomp::CallGuest(c, 0x00F01EB0u, {cstr_va});
    c = saved;
  }
  c.eax = slot_va;
  c.esp = saved_esp + 4u;
}

// Replaces 0x00F018B0 (UnicodeString::operator+(UnicodeString* out, const UnicodeString* rhs),
// __thiscall, ret 8). Guards against NULL lhs or rhs pointers so UI string
// concatenation never dereferences 0x00000000.
void f_00F018B0(::recomp::Ctx& c) {
  const uint32_t lhs = c.ecx;
  const uint32_t out = SafeRd32(c.esp + 4u);
  const uint32_t rhs = SafeRd32(c.esp + 8u);
  if (lhs != 0u && rhs != 0u) {
    f_00F018B0_lifted(c);
    return;
  }

  static std::atomic<uint32_t> logs{0};
  if (logs.fetch_add(1) < 32u) {
    mfmtw::qol::DiagLog("qol",
                        "f_00F018B0 null operand lhs=%08X rhs=%08X out=%08X ret=%08X",
                        lhs, rhs, out, SafeRd32(c.esp));
  }
  const uint32_t saved_esp = c.esp;
  const auto saved = c;
  if (out != 0u) {
    c.ecx = out;
    if (lhs != 0u) {
      recomp::CallGuest(c, 0x00F013A0u, {lhs});
    } else if (rhs != 0u) {
      recomp::CallGuest(c, 0x00F013A0u, {rhs});
    } else {
      recomp::CallGuest(c, 0x00F01EB0u, {0x012E93E0u});
    }
  }
  c = saved;
  c.eax = out;
  c.esp = saved_esp + 12u;
}

}  // namespace recomp::gen

namespace mfmtw::qol {

bool IsBattleActive() {
  // The battle menu runs its update (f_00B77D70) every battle frame.
  const int64_t last = recomp::gen::g_battle_menu_frame_ms.load(std::memory_order_relaxed);
  return last != 0 && recomp::gen::SteadyMs() - last < 500;
}

bool CanStartBattleFormationDrag() {
  const uint32_t menu = recomp::gen::g_battle_menu_ptr.load(std::memory_order_relaxed);
  if (!menu || !recomp::gen::Mapped(menu + 0x26Cu, 1)) return false;
  if (recomp::Rd8(menu + 0x26Cu) == 0) return false;
  const uint32_t sel_mgr = recomp::gen::SafeRd32(recomp::gen::kBattleSelMgrVa);
  if (!sel_mgr) return false;
  const uint32_t cards = recomp::gen::SafeRd32(sel_mgr + 0x10u);
  const uint32_t count = recomp::gen::SafeRd32(sel_mgr + 0x18u);
  if (!cards || count == 0 || count > 128u) return false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t card = recomp::gen::SafeRd32(cards + i * 4u);
    if (card && recomp::gen::SafeRd32(card + 0xC4u) == 0) return true;
  }
  return false;
}

}  // namespace mfmtw::qol
