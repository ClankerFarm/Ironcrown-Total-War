#include "qol_features.h"
#include "garrison_runtime.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cctype>
#include <cstdio>
#include <cstdlib>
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
uint32_t SafeRd32(uint32_t va) { return Mapped(va) ? recomp::Rd32(va) : 0; }
float RdF32(uint32_t va) { return std::bit_cast<float>(SafeRd32(va)); }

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
  if (!plan.units.empty()) return plan;

  // A settlement can lack a recruitment building, especially after
  // capture. In that case use the owner's cheapest available infantry.
  const uint32_t owner = SafeRd32(sett + kSettlementOwner);
  const uint32_t faction_index = SafeRd32(owner + kFactionIndex);
  if (!owner || faction_index >= 31u) return plan;
  const uint32_t faction_mask = 1u << faction_index;
  std::string militia;
  uint32_t militia_index = 0;
  int militia_cost = 0;
  for (uint32_t i = 0; i < edu_count; ++i) {
    const uint32_t entry = kEduDb + 4u + i * kEduEntrySize;
    if (!(SafeRd32(entry + kEduOwnership) & faction_mask)) continue;
    const auto type = types.find(UnitTypeName(entry));
    if (type == types.end() || type->second.role != mfmtw::garrison::Role::Melee) continue;
    if (!militia.empty() && type->second.cost >= militia_cost) continue;
    militia = type->first;
    militia_index = i;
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
  if (!cfg.garrisons && cfg.replenish == 0) return;
  const uint32_t vt = SafeRd32(event);
  if (vt != kEvFactionTurnStart && vt != kEvFactionTurnEnd) return;
  const uint32_t faction = SafeRd32(event + 4u);
  if (!faction || !mfmtw::garrison::Data().loaded) return;

  // Our work calls back into the game: keep what the caller sees.
  const uint32_t eax = c.eax, ebx = c.ebx, ecx = c.ecx, edx = c.edx;
  const uint32_t esi = c.esi, edi = c.edi, ebp = c.ebp, esp = c.esp;
  const bool is_player = faction == PlayerFaction(c);
  if (vt == kEvFactionTurnStart && cfg.garrisons && (cfg.garrison_all || is_player))
    MaintainGarrisons(c, faction);
  if (vt == kEvFactionTurnEnd && cfg.replenish > 0 && (cfg.replenish_all || is_player))
    ReplenishFaction(c, faction);
  c.eax = eax; c.ebx = ebx; c.ecx = ecx; c.edx = edx;
  c.esi = esi; c.edi = edi; c.ebp = ebp; c.esp = esp;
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

void ShowGarrisonRoster(::recomp::Ctx& c, uint32_t hud, uint32_t settlement) {
  const uint32_t owner = SafeRd32(settlement + kSettlementOwner);
  if (owner == PlayerFaction(c)) MusterGarrison(c, settlement, owner, true);
  const auto defenders = GarrisonUnits(settlement);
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
    recomp::Wr8(card + 0x28u, recomp::Rd8(card + 0x28u) & ~0x1u);
    recomp::Wr8(card + 0xC8u, 0);
    recomp::Wr8(card + 0xC9u, 0);
    c.ecx = list;
    recomp::CallGuest(c, SafeRd32(SafeRd32(list) + 0x50u), {card});
  }
  c.esp = saved_stack;
  recomp::Wr32(hud + kHudCurrentTab, 3);
  c.ecx = hud;
  recomp::CallGuest(c, kFnHudLayout, {});
  std::fprintf(stderr, "garrison: settlement roster %zu defenders, %u cards\n",
               defenders.size(), SafeRd32(list + 0x54u));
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

}  // namespace

void f_00B56E70(::recomp::Ctx& c) {
  const uint32_t card = c.ecx;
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
      }
      c = entry;
      c.esp += 44u;
      return;
    }
    c = entry;
  }
  f_00C3A850_lifted(c);
}

// The native click can dispatch via a character, settlement, or army
// depending on which selection takes precedence.
void f_00C3AC70(::recomp::Ctx& c) {
  if (!BuildSelectedGarrison(c, 0x14u, 0x14u)) f_00C3AC70_lifted(c);
}

void f_00C3D290(::recomp::Ctx& c) {
  if (!BuildSelectedGarrison(c, 0x8u, 0x8u)) f_00C3D290_lifted(c);
}

void f_00C3CE50(::recomp::Ctx& c) {
  if (BuildSelectedGarrison(c, 0x14u, 0x14u)) return;
  const uint32_t hud = c.ecx;
  const uint32_t tab = recomp::Rd32(c.esp + 0x14u);
  if (!mfmtw::qol::GetConfig().garrisons || tab != 0) {
    f_00C3CE50_lifted(c);
    return;
  }
  const auto entry = c;
  const uint32_t settlement = SettlementFromRef(c, c.esp + 4u);
  const auto defenders = UsesGarrison(c, settlement) ? GarrisonUnits(settlement)
                                                     : std::set<uint32_t>{};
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
    f_00C357C0_lifted(c);
    return;
  }
  const auto entry = c;
  const uint32_t settlement = SelectedHudSettlement(c, hud);
  if (!UsesGarrison(c, settlement)) {
    c = entry;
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
  f_00614840_lifted(c);
  if (!reserve || !ensure_captain(reserve)) return;
  const auto saved = c;
  c.ecx = battle;
  recomp::CallGuest(c, 0x00614840u, {reserve});
  c = saved;
}

void f_00718380(::recomp::Ctx& c) {
  const uint32_t target = c.ecx;
  const uint32_t residence = SafeRd32(target + kArmyResidence);
  const bool target_is_reserve = residence && SafeRd32(residence + kSettlementArmy) != target &&
                                 IsDefenderArmy(target);
  if (IsDefenderArmy(SafeRd32(c.esp + 4u)) || target_is_reserve) {
    c.eax &= ~0xFFu;
    c.esp += 12u;
    return;
  }
  f_00718380_lifted(c);
}

void f_00717E00(::recomp::Ctx& c) {
  if (IsDefenderArmy(c.ecx)) {
    c.eax &= ~0xFFu;
    c.esp += 12u;
    return;
  }
  f_00717E00_lifted(c);
}

void f_00717F70(::recomp::Ctx& c) {
  if (IsDefenderArmy(c.ecx)) {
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

}  // namespace recomp::gen
