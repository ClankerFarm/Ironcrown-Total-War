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
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/hle/hle.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/runtime.h"
#include "runtime/x87.h"

namespace recomp::gen {

void f_00D42360_lifted(::recomp::Ctx& c);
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

namespace {

constexpr uint32_t kHotseatActiveVa = 0x02C6D828u;
constexpr uint32_t kHotseatRestrictVa = 0x01639F38u;
constexpr uint32_t kPlayerFactionMgrVa = 0x02C2BF34u;
constexpr uint32_t kFactionTableMgrVa = 0x02C2BF1Cu;
constexpr uint32_t kUiMgrVa = 0x02C2BF48u;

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
  const uint32_t edu_count = std::min(SafeRd32(kEduCount), 500u);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t index = SafeRd32(capabilities + 0x328u + i * 20u);
    if (index >= edu_count) continue;
    const std::string type = UnitTypeName(kEduDb + 4u + index * kEduEntrySize);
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
  if (!owner || faction_index >= 31u) return plan;
  const uint32_t faction_mask = 1u << faction_index;

  std::map<std::string, uint32_t> edu_by_name;
  for (uint32_t i = 0; i < edu_count; ++i) {
    const uint32_t entry = kEduDb + 4u + i * kEduEntrySize;
    if (!(SafeRd32(entry + kEduOwnership) & faction_mask)) continue;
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
    const uint32_t entry = kEduDb + 4u + i * kEduEntrySize;
    const uint32_t ownership = SafeRd32(entry + kEduOwnership);
    if (!(ownership & faction_mask)) continue;
    const auto type = types.find(UnitTypeName(entry));
    if (type == types.end() || type->second.role != mfmtw::garrison::Role::Melee) continue;
    const int pop = __builtin_popcount(ownership);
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

uint32_t RaiseDefender(::recomp::Ctx& c, uint32_t sett, uint32_t faction,
                       uint32_t army, uint32_t index, uint32_t nickname) {
  // Same native unit factory and region/faction arguments as the
  // settlement branch of create_unit. Add straight to the reserve.
  c.ecx = sett;
  const uint32_t region = static_cast<uint32_t>(recomp::CallGuest(c, 0x005DBBD0u, {}));
  c.ecx = kEduDb;
  const uint32_t unit = static_cast<uint32_t>(recomp::CallGuest(
      c, 0x008ECFE0u, {region, index, SafeRd32(faction + kFactionIndex), 0, UINT32_MAX}));
  if (!unit) return 0;
  NameRaisedDefender(c, unit, nickname);
  c.ecx = army;
  recomp::CallGuest(c, kFnAddArmyUnit, {unit, 0});
  if (!IsGarrisonUnit(unit))
    std::fprintf(stderr, "garrison: could not verify saved defender marker for EDU %u\n", index);
  if (SafeRd32(unit + kUnitArmy) != army) return 0;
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
  if (!army) return 0;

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
    const uint32_t run = (static_cast<uint32_t>(recomp::CallGuest(c, kFnSelMgrIsRunning, {})) & 0xFFu) != 0 ? 1u : 0u;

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
  f_00B77A40_lifted(c);
}

void f_00B77D70(::recomp::Ctx& c) {
  const uint32_t menu = c.ecx;
  g_battle_menu_ptr.store(menu, std::memory_order_relaxed);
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
  f_008EFD50_lifted(c);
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

}  // namespace recomp::gen

namespace mfmtw::qol {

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
