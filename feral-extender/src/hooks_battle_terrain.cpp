// Battle terrain / geography guard (engine-wide, all mods).
//
// Crash this fixes (TESTWUP custom battle, 2026-12-17 20:46 and 2026-12-18 09:42, same site):
//   SIGSEGV 0x10081711b in the bilinear lookup 0x1008170f0 (11x15 float table per climate),
//   called from 0x100171690 (per battle-terrain cell) with a column index of 0x5002000b.
//   That index came from the climate's 6x6 ground-type grid (via 0x10081f440). The grid, as
//   loaded from TESTWUP's descr_geography_new.db, holds ground-record KEYS (not 0..14 indices)
//   in cells [4][0] and [5][1] of every climate (seen in the load-time log 2026-12-18 18:53).
//
// Geography object (descr_geography_new.db), allocated once in GameMain (0x1009f4270,
// new(0x1cbc0)), global ptr via GOT 0x101dcb0b0:
//   +0x8 + i*0x25d8  climate i (i < 12; count at +0x1c628 must be 12)
//     +0x1df0  6x6 int grid  -> index 0..14 into the 15 ground records / table columns
//     +0x1e80  15 x 28-byte ground records (key = climate | col<<16 | row<<28)
//     +0x2328  11 x 15 float bilinear table (0x294 bytes)
// The battlefield object (GOT 0x101dcb080) holds the battle climate at +0x8 and season at
// +0xc; the climate comes from the strat-map tile byte (0x100887b1d) and is used unchecked by
// ~20 sites (imul 0x25d8) and written into every battle cell's key byte (0x100271a7f).
//
// Fix (class-wide, every user of these tables):
//  1. Right after the geography loads (0x100820e10), every grid cell that is not a 0..14
//     record index is mapped to the record whose key it holds (else record 0).
//  2. (GuardClimate - compare/restore against a load-time copy - is kept for diagnosis but no
//     longer called per cell: the data was never overwritten at runtime and it cost load time.)
//  3. Validate every climate index (pointer / key byte / battle climate) to 0..11 and clamp
//     the 6x6 outputs and the bilinear row/column indices, so a bad value can't index out of
//     bounds again.
#include "hooks_modules.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <mutex>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "qol_features.h"
#include "stability.h"

namespace mfmtw::feral {
namespace {

constexpr uint64_t kGotGeography = 0x101dcb0b0ULL;
constexpr uint64_t kGotBattlefield = 0x101dcb080ULL;

constexpr int kNumClimates = 12;
constexpr size_t kClimateBase = 0x8;
constexpr size_t kClimateStride = 0x25d8;
constexpr size_t kClimateCountOff = 0x1c628;
constexpr size_t kGridOff = 0x1df0;      // 6x6 int32
constexpr size_t kGridBytes = 0x90;
constexpr size_t kRecordsOff = 0x1e80;   // 15 x 28 bytes
constexpr size_t kRecordsBytes = 0x1a4;
constexpr size_t kBilinearOff = 0x2328;  // 11 x 15 float
constexpr size_t kBilinearBytes = 0x294;
constexpr int32_t kMaxColumn = 14;       // 15 ground records / columns
constexpr uint32_t kMaxBilinearRow = 10; // 11 rows

struct ClimateSnapshot {
  uint8_t grid[kGridBytes];
  uint8_t records[kRecordsBytes];
  uint8_t bilinear[kBilinearBytes];
};

ClimateSnapshot g_snap[kNumClimates];
bool g_snap_ok = false;
uint8_t* g_snap_geo = nullptr;
std::mutex g_restore_mu;
int g_log_budget = 40;

using GeoLoadFn = uint8_t (*)(void*, uint32_t);
using GeoCellIndicesFn = int32_t (*)(uint8_t*, const uint32_t*, int32_t*, int32_t*, int32_t*,
                                     int32_t*, int32_t*, int32_t*, uint8_t);
using GeoCellBlendFn = void* (*)(void*, void*, const uint32_t*, uint32_t);
using CellIlluminationFn = void (*)(uint8_t*);
using ClimateBilinearFn = float (*)(const float*, uint32_t, uint32_t, uint32_t, uint32_t,
                                    uint32_t, float, float);

GeoLoadFn g_orig_geo_load = nullptr;
GeoCellIndicesFn g_orig_cell_indices = nullptr;
GeoCellBlendFn g_orig_cell_blend = nullptr;
CellIlluminationFn g_orig_cell_illum = nullptr;
ClimateBilinearFn g_orig_bilinear = nullptr;

bool TakeLogBudget() {
  if (g_log_budget <= 0) return false;
  --g_log_budget;
  return true;
}

uint8_t* LiveGeography() {
  auto** var = *reinterpret_cast<uint8_t***>(GameAddr(kGotGeography));
  return var ? *var : nullptr;
}

uint8_t* LiveBattlefield() {
  auto** var = *reinterpret_cast<uint8_t***>(GameAddr(kGotBattlefield));
  return var ? *var : nullptr;
}

uint8_t* ClimatePtr(uint8_t* geo, int idx) {
  return geo + kClimateBase + static_cast<size_t>(idx) * kClimateStride;
}

// Climate used when an index is invalid: the battle's own climate if that is valid, else 0.
int FallbackClimate() {
  if (uint8_t* bf = LiveBattlefield()) {
    const uint32_t c = *reinterpret_cast<const uint32_t*>(bf + 0x8);
    if (c < static_cast<uint32_t>(kNumClimates)) return static_cast<int>(c);
  }
  return 0;
}

void TakeSnapshot(uint8_t* geo) {
  if (!geo) return;
  const int32_t count = *reinterpret_cast<const int32_t*>(geo + kClimateCountOff);
  if (count != kNumClimates) {
    std::fprintf(stderr, "[ironcrown-feral][terrain] geography climate count %d (expected 12) - "
                         "guard snapshot skipped\n", count);
    return;
  }
  int clamped = 0;
  for (int i = 0; i < kNumClimates; ++i) {
    uint8_t* c = ClimatePtr(geo, i);
    auto* grid = reinterpret_cast<int32_t*>(c + kGridOff);
    for (int k = 0; k < 36; ++k) {
      if (grid[k] < 0 || grid[k] > kMaxColumn) {
        // Some descr_geography_new.db files (TESTWUP: every climate, cells [4][0] and [5][1])
        // store a ground-record KEY here instead of the record index. Map the key to the
        // record that carries it; unknown values fall back to record 0.
        int32_t mapped = 0;
        for (int r = 0; r <= kMaxColumn; ++r) {
          const int32_t rec_key = *reinterpret_cast<const int32_t*>(
              c + kRecordsOff + static_cast<size_t>(r) * 28u);
          if (rec_key == grid[k]) {
            mapped = r;
            break;
          }
        }
        std::fprintf(stderr, "[ironcrown-feral][terrain] climate %d grid[%d][%d]=0x%08x is not a "
                             "record index -> record %d\n", i, k / 6, k % 6,
                     static_cast<uint32_t>(grid[k]), mapped);
        grid[k] = mapped;
        ++clamped;
      }
    }
    std::memcpy(g_snap[i].grid, c + kGridOff, kGridBytes);
    std::memcpy(g_snap[i].records, c + kRecordsOff, kRecordsBytes);
    std::memcpy(g_snap[i].bilinear, c + kBilinearOff, kBilinearBytes);
  }
  if (clamped > 0) ironstats::Record(ironstats::BoundsGuard, static_cast<uint64_t>(clamped));
  g_snap_geo = geo;
  g_snap_ok = true;
  std::fprintf(stderr, "[ironcrown-feral][terrain] geography guard armed (12 climates, %d bad "
                       "grid entries fixed, geo=%p)\n", clamped, static_cast<void*>(geo));
}

void LogCorruption(int idx, const char* block, const uint8_t* live, const uint8_t* good,
                   size_t len, uint8_t* geo) {
  size_t first = 0;
  while (first < len && live[first] == good[first]) ++first;
  size_t last = len;
  while (last > first && live[last - 1] == good[last - 1]) --last;
  char hex[3 * 32 + 1];
  size_t n = 0;
  for (size_t i = first; i < len && i < first + 32 && n + 1 < sizeof(hex); ++i) {
    int wrote = std::snprintf(hex + n, sizeof(hex) - n, "%02x ", live[i]);
    if (wrote <= 0) break;
    size_t step = static_cast<size_t>(wrote);
    n = (step >= sizeof(hex) - n) ? sizeof(hex) - 1 : n + step;
  }
  hex[n] = '\0';
  std::fprintf(stderr,
               "[ironcrown-feral][terrain] climate %d %s overwritten at runtime (bytes +0x%zx..+0x%zx,"
               " addr %p): %s- restored from load-time copy\n",
               idx, block, first, last, static_cast<const void*>(live + first), hex);
  (void)geo;
}

// Verifies (and repairs) climate idx's tables. full=false checks only the 6x6 index grid.
[[maybe_unused]] void GuardClimate(int idx, bool full) {
  if (!g_snap_ok || idx < 0 || idx >= kNumClimates) return;
  uint8_t* geo = LiveGeography();
  if (geo != g_snap_geo) {
    if (geo && TakeLogBudget()) {
      std::fprintf(stderr, "[ironcrown-feral][terrain] geography object moved %p -> %p\n",
                   static_cast<void*>(g_snap_geo), static_cast<void*>(geo));
    }
    return;
  }
  uint8_t* c = ClimatePtr(geo, idx);
  const ClimateSnapshot& s = g_snap[idx];
  const bool grid_bad = std::memcmp(c + kGridOff, s.grid, kGridBytes) != 0;
  if (!grid_bad && !full) return;
  const bool rec_bad = std::memcmp(c + kRecordsOff, s.records, kRecordsBytes) != 0;
  const bool bil_bad = std::memcmp(c + kBilinearOff, s.bilinear, kBilinearBytes) != 0;
  if (!grid_bad && !rec_bad && !bil_bad) return;
  std::lock_guard<std::mutex> lock(g_restore_mu);
  if (grid_bad) {
    if (TakeLogBudget()) LogCorruption(idx, "ground grid", c + kGridOff, s.grid, kGridBytes, geo);
    std::memcpy(c + kGridOff, s.grid, kGridBytes);
  }
  if (rec_bad) {
    if (TakeLogBudget()) {
      LogCorruption(idx, "ground records", c + kRecordsOff, s.records, kRecordsBytes, geo);
    }
    std::memcpy(c + kRecordsOff, s.records, kRecordsBytes);
  }
  if (bil_bad) {
    if (TakeLogBudget()) {
      LogCorruption(idx, "lighting table", c + kBilinearOff, s.bilinear, kBilinearBytes, geo);
    }
    std::memcpy(c + kBilinearOff, s.bilinear, kBilinearBytes);
  }
}

int ClimateIndexFromPtr(uint8_t* geo, const uint8_t* clim) {
  if (!geo || !clim) return -1;
  const uint8_t* base = geo + kClimateBase;
  if (clim < base) return -1;
  const size_t off = static_cast<size_t>(clim - base);
  if (off % kClimateStride != 0) return -1;
  const size_t idx = off / kClimateStride;
  return idx < static_cast<size_t>(kNumClimates) ? static_cast<int>(idx) : -1;
}

void ClampColumn(int32_t* v, const char* what) {
  if (!v) return;
  if (*v < 0 || *v > kMaxColumn) {
    ironstats::Record(ironstats::BoundsGuard);
    if (TakeLogBudget()) {
      std::fprintf(stderr, "[ironcrown-feral][terrain] %s index %d out of range -> 0\n", what, *v);
    }
    *v = 0;
  }
}

uint8_t HookedGeoLoad(void* geo, uint32_t flag) {
  const uint8_t ok = g_orig_geo_load(geo, flag);
  TakeSnapshot(static_cast<uint8_t*>(geo));
  return ok;
}

int32_t HookedGeoCellIndices(uint8_t* clim, const uint32_t* key, int32_t* a, int32_t* b,
                             int32_t* c, int32_t* d, int32_t* e, int32_t* f, uint8_t flag) {
  uint8_t* geo = LiveGeography();
  int idx = ClimateIndexFromPtr(geo, clim);
  if (geo && idx < 0) {
    ironstats::Record(ironstats::BoundsGuard);
    const int fb = FallbackClimate();
    if (TakeLogBudget()) {
      std::fprintf(stderr, "[ironcrown-feral][terrain] cell lookup with invalid climate ptr %p "
                           "(geo %p, key 0x%08x) -> climate %d\n",
                   static_cast<void*>(clim), static_cast<void*>(geo), key ? *key : 0u, fb);
    }
    idx = fb;
    clim = ClimatePtr(geo, idx);
  }
  const int32_t r = g_orig_cell_indices(clim, key, a, b, c, d, e, f, flag);
  ClampColumn(a, "ground grid");
  ClampColumn(b, "ground grid");
  ClampColumn(c, "ground grid");
  ClampColumn(d, "ground grid");
  return r;
}

void* HookedGeoCellBlend(void* out, void* p2, const uint32_t* key, uint32_t season) {
  uint32_t local_key = key ? *key : 0u;
  const uint32_t* use_key = key;
  int idx = static_cast<int>(local_key & 0xffu);
  if (key && idx >= kNumClimates) {
    ironstats::Record(ironstats::BoundsGuard);
    const int fb = FallbackClimate();
    if (TakeLogBudget()) {
      std::fprintf(stderr, "[ironcrown-feral][terrain] blend key 0x%08x has climate %d -> %d\n",
                   local_key, idx, fb);
    }
    idx = fb;
    local_key = (local_key & ~0xffu) | static_cast<uint32_t>(fb);
    use_key = &local_key;
  }
  if (season > 1u) {
    ironstats::Record(ironstats::BoundsGuard);
    season = 1u;
  }
  return g_orig_cell_blend(out, p2, use_key, season);
}

void HookedCellIllumination(uint8_t* cell) {
  if (!cell) return;
  const uint8_t orig = cell[0];
  int idx = orig;
  if (idx >= kNumClimates) {
    ironstats::Record(ironstats::BoundsGuard);
    idx = FallbackClimate();
    if (TakeLogBudget()) {
      std::fprintf(stderr, "[ironcrown-feral][terrain] cell %p key 0x%08x has climate %u -> %d\n",
                   static_cast<void*>(cell), *reinterpret_cast<const uint32_t*>(cell), orig, idx);
    }
    cell[0] = static_cast<uint8_t>(idx);
  }
  g_orig_cell_illum(cell);
}

float HookedClimateBilinear(const float* tbl, uint32_t row, uint32_t c0, uint32_t c1, uint32_t c2,
                            uint32_t c3, float fx, float fy) {
  const uint32_t max_c = static_cast<uint32_t>(kMaxColumn);
  if (row > kMaxBilinearRow || c0 > max_c || c1 > max_c || c2 > max_c || c3 > max_c) {
    ironstats::Record(ironstats::BoundsGuard);
    if (TakeLogBudget()) {
      std::fprintf(stderr, "[ironcrown-feral][terrain] lighting lookup row %u cols %u/%u/%u/%u "
                           "out of range -> clamped\n", row, c0, c1, c2, c3);
    }
    if (row > kMaxBilinearRow) row = kMaxBilinearRow;
    if (c0 > max_c) c0 = 0;
    if (c1 > max_c) c1 = 0;
    if (c2 > max_c) c2 = 0;
    if (c3 > max_c) c3 = 0;
  }
  return g_orig_bilinear(tbl, row, c0, c1, c2, c3, fx, fy);
}

// UNISTRING c_str (0x101a06ae0): `return (*(*s)) + 6` with no NULL check. Every UI text path
// (tooltips, info panels, messages) runs through it, and any missing localized text is NULL
// (Whiterun crash 2026-12-18 19:01). Return an empty string instead of crashing.
const uint16_t kEmptyUniText[2] = {0, 0};
std::atomic<int> g_null_text_logs{0};

const uint16_t* HookedUniCStr(void* const* s) {
  void* obj = s ? *s : nullptr;
  void* buf = obj ? *static_cast<void* const*>(obj) : nullptr;
  if (!buf) {
    if (g_null_text_logs.fetch_add(1, std::memory_order_relaxed) < 10) {
      std::fprintf(stderr, "[ironcrown-feral][text] missing localized text (caller %p) -> empty\n",
                   __builtin_return_address(0));
    }
    return kEmptyUniText;
  }
  return reinterpret_cast<const uint16_t*>(static_cast<const char*>(buf) + 6);
}

// The other UNISTRING primitives that read a source handle without a NULL check. Missing
// localized text (text-DB lookup returns NULL) reaches them from any of ~1200 call sites;
// crash 2026-12-18 19:33 was the copy-ctor (0x101a06790) fed by the faction-name lookup at
// 0x100a04414. A missing source is replaced by an empty string.
using UniCopyFn = void (*)(void**, void* const*);
using UniAssignFn = void* (*)(void**, void* const*);
using UniToAsciiFn = void* (*)(void*, void* const*);
using FactionNameFn = void* const* (*)(uint32_t);
UniCopyFn g_orig_uni_copy = nullptr;
UniAssignFn g_orig_uni_assign = nullptr;
UniToAsciiFn g_orig_uni_to_ascii = nullptr;
FactionNameFn g_orig_faction_name = nullptr;

bool UniHandleValid(void* const* s) {
  if (!s) return false;
  void* obj = *s;
  return obj && *static_cast<void* const*>(obj);
}

void* const* EmptyUniHandle() {
  alignas(16) static void* s_empty[2]{};
  static std::once_flag s_once;
  std::call_once(s_once, []() {
    GameFn<void (*)(void*, const char*)>(addr::kFnUiStringCtorFromAscii)(s_empty, "");
  });
  return s_empty;
}

void LogNullText(const char* what, void* caller) {
  if (g_null_text_logs.fetch_add(1, std::memory_order_relaxed) < 20) {
    std::fprintf(stderr, "[ironcrown-feral][text] missing localized text in %s (caller %p) -> empty\n",
                 what, caller);
  }
}

uint16_t HookedUniLength(void* const* s) {
  if (!UniHandleValid(s)) {
    LogNullText("length", __builtin_return_address(0));
    return 0;
  }
  return *reinterpret_cast<const uint16_t*>(static_cast<const char*>(**reinterpret_cast<void* const* const*>(s)) + 2);
}

void HookedUniCopy(void** dst, void* const* src) {
  if (!UniHandleValid(src)) {
    LogNullText("copy", __builtin_return_address(0));
    src = EmptyUniHandle();
  }
  g_orig_uni_copy(dst, src);
}

void* HookedUniAssign(void** dst, void* const* src) {
  if (!UniHandleValid(src)) {
    LogNullText("assign", __builtin_return_address(0));
    src = EmptyUniHandle();
  }
  return g_orig_uni_assign(dst, src);
}

// Append (~700 callers), concat (~320) and the two ends-with compares read both handles unchecked.
using UniAppendFn = void* (*)(void**, void* const*);
using UniConcatFn = void* (*)(void**, void* const*, void* const*);
using UniEndsWithFn = uint8_t (*)(void* const*, void* const*);
UniAppendFn g_orig_uni_append = nullptr;
UniConcatFn g_orig_uni_concat = nullptr;
UniEndsWithFn g_orig_uni_ends_with = nullptr;
UniEndsWithFn g_orig_uni_ends_with_nocase = nullptr;

void* HookedUniAppend(void** dst, void* const* src) {
  // Nothing to add, or no string to add it to: the target stays as it is.
  if (!UniHandleValid(src) || !UniHandleValid(dst)) {
    LogNullText("append", __builtin_return_address(0));
    return dst;
  }
  return g_orig_uni_append(dst, src);
}

void* HookedUniConcat(void** out, void* const* a, void* const* b) {
  if (!UniHandleValid(a) || !UniHandleValid(b)) {
    LogNullText("concat", __builtin_return_address(0));
    if (!UniHandleValid(a)) a = EmptyUniHandle();
    if (!UniHandleValid(b)) b = EmptyUniHandle();
  }
  return g_orig_uni_concat(out, a, b);
}

uint8_t HookedUniEndsWith(void* const* s, void* const* suffix) {
  return g_orig_uni_ends_with(UniHandleValid(s) ? s : EmptyUniHandle(),
                              UniHandleValid(suffix) ? suffix : EmptyUniHandle());
}

uint8_t HookedUniEndsWithNoCase(void* const* s, void* const* suffix) {
  return g_orig_uni_ends_with_nocase(UniHandleValid(s) ? s : EmptyUniHandle(),
                                     UniHandleValid(suffix) ? suffix : EmptyUniHandle());
}

void* HookedUniToAscii(void* out, void* const* src) {
  if (!UniHandleValid(src)) {
    LogNullText("to_ascii", __builtin_return_address(0));
    src = EmptyUniHandle();
  }
  return g_orig_uni_to_ascii(out, src);
}

// Faction display name (0x1007399b0, 20 callers): text-DB lookup of FACTION_DB[fid].name. Mods
// with extra factions often lack the text entry -> NULL. Fall back to the faction's internal name.
void* const* HookedFactionLocalizedName(uint32_t fid) {
  void* const* r = g_orig_faction_name(fid);
  if (UniHandleValid(r)) return r;
  static std::mutex s_mu;
  alignas(16) static void* s_names[64][2]{};
  static const char* s_keys[64]{};
  const auto* db = GamePtr<const uint8_t>(addr::kGlobFactionDbEntries);
  const uint8_t* entries = *reinterpret_cast<const uint8_t* const*>(db);
  const uint32_t count = *reinterpret_cast<const uint32_t*>(db + 0xc);
  const char* key = (entries && fid < count)
                        ? *reinterpret_cast<const char* const*>(entries + fid * 0x170u + 8u)
                        : nullptr;
  if (!key || fid >= 64u) return EmptyUniHandle();
  std::lock_guard<std::mutex> lock(s_mu);
  if (s_keys[fid] != key) {
    // Old buffer (if any) is intentionally leaked: copies made from it hold their own reference.
    GameFn<void (*)(void*, const char*)>(addr::kFnUiStringCtorFromAscii)(s_names[fid], key);
    s_keys[fid] = key;
    std::fprintf(stderr, "[ironcrown-feral][text] faction %u has no localized name -> '%s'\n", fid, key);
  }
  return s_names[fid];
}


// ---------------------------------------------------------------------------------------------
// Building chain level-index guards. Crash 2026-12-18 20:46 (console build_all -> process_cq):
// 0x100900a60 read levels[1] of a 1-level chain (queued item level @+0x20 out of range) and
// called a vtable from garbage. The engine bounds-checks the level index against the chain's
// level count (+0xF8) in 0x100900800/870/ad0/b00 but not here; ChainLevelAt (hooks_limits.cpp)
// covers the six pic/name accessors.
using ChainLevelAvailFn = uint8_t (*)(void*, void*, uint32_t);
ChainLevelAvailFn g_orig_chain_level_avail = nullptr;
std::atomic<int> g_chain_level_logs{0};

uint32_t ChainLevelCount(const void* chain) {
  return chain ? *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8u) : 0u;
}

void LogBadLevel(const char* where, const void* chain, uint32_t lvl, uint32_t count, void* caller) {
  ironstats::Record(ironstats::BoundsGuard);
  if (g_chain_level_logs.fetch_add(1, std::memory_order_relaxed) < 20) {
    std::fprintf(stderr, "[ironcrown-feral][buildings] %s: level %u of chain %p (has %u levels) "
                         "-> guarded (caller %p)\n",
                 where, lvl, chain, count, caller);
  }
}

uint8_t HookedChainLevelAvailable(void* chain, void* ctx, uint32_t lvl) {
  const uint32_t count = ChainLevelCount(chain);
  if (!chain || lvl >= count) {
    LogBadLevel("level-available", chain, lvl, count, __builtin_return_address(0));
    return 0;
  }
  return g_orig_chain_level_avail(chain, ctx, lvl);
}

const char* ChainLevelPtr(void* chain, uint32_t lvl, void* caller) {
  const uint32_t count = ChainLevelCount(chain);
  const auto* levels = chain ? *reinterpret_cast<const char* const*>(static_cast<const char*>(chain) + 0xE8u)
                             : nullptr;
  if (!levels || count == 0u) return nullptr;
  if (lvl >= count) {
    LogBadLevel("level-field", chain, lvl, count, caller);
    lvl = count - 1u;
  }
  return levels + static_cast<size_t>(lvl) * 0x4C8u;
}

uint16_t HookedChainLevelField480(void* chain, uint32_t lvl) {
  const char* l = ChainLevelPtr(chain, lvl, __builtin_return_address(0));
  return l ? *reinterpret_cast<const uint16_t*>(l + 0x480u) : 0u;
}

uint8_t HookedChainLevelField482(void* chain, uint32_t lvl) {
  const char* l = ChainLevelPtr(chain, lvl, __builtin_return_address(0));
  return l ? *reinterpret_cast<const uint8_t*>(l + 0x482u) : 0u;
}

}  // namespace
}  // namespace mfmtw::feral

extern "C" {

uintptr_t g_mfmtw_battle_climate_resume_va = 0;

// Queued-item level reads (level @item+0x20 indexes chain levels directly; crash 2026-12-18 20:46).
// Same code as the original, with the level clamped to the chain's level count (+0xF8) - 1.
uintptr_t g_mfmtw_qlvl1_resume = 0;
__attribute__((naked)) void MfmtwQLvl1Stub() {
  __asm__ volatile(
      "movl 0x20(%%r12,%%r15), %%ecx\n\t"
      "movl 0xf8(%%rax), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%ecx\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%ecx\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rcx, %%rdi\n\t"
      "addq 0xe8(%%rax), %%rdi\n\t"
      "jmpq *_g_mfmtw_qlvl1_resume(%%rip)\n\t"
      ::: "memory");
}
uintptr_t g_mfmtw_qlvl2_resume = 0;
__attribute__((naked)) void MfmtwQLvl2Stub() {
  __asm__ volatile(
      "movl 0x20(%%r12,%%r15), %%ecx\n\t"
      "movl 0xf8(%%rax), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%ecx\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%ecx\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rcx, %%rdi\n\t"
      "addq 0xe8(%%rax), %%rdi\n\t"
      "jmpq *_g_mfmtw_qlvl2_resume(%%rip)\n\t"
      ::: "memory");
}
uintptr_t g_mfmtw_qlvl3_resume = 0;
__attribute__((naked)) void MfmtwQLvl3Stub() {
  __asm__ volatile(
      "movl 0x20(%%r14), %%ecx\n\t"
      "movl 0xf8(%%rax), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%ecx\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%ecx\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rcx, %%rdi\n\t"
      "addq 0xe8(%%rax), %%rdi\n\t"
      "jmpq *_g_mfmtw_qlvl3_resume(%%rip)\n\t"
      ::: "memory");
}
uintptr_t g_mfmtw_qlvl4_resume = 0;
__attribute__((naked)) void MfmtwQLvl4Stub() {
  __asm__ volatile(
      "movl 0x20(%%rax), %%eax\n\t"
      "movl 0xf8(%%r15), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%eax\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%eax\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rax, %%rdi\n\t"
      "addq 0xe8(%%r15), %%rdi\n\t"
      "jmpq *_g_mfmtw_qlvl4_resume(%%rip)\n\t"
      ::: "memory");
}
uintptr_t g_mfmtw_qlvl5_resume = 0;
__attribute__((naked)) void MfmtwQLvl5Stub() {
  __asm__ volatile(
      "movl 0x20(%%rax), %%eax\n\t"
      "movl 0xf8(%%r14), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%eax\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%eax\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rax, %%rdi\n\t"
      "addq 0xe8(%%r14), %%rdi\n\t"
      "jmpq *_g_mfmtw_qlvl5_resume(%%rip)\n\t"
      ::: "memory");
}
uintptr_t g_mfmtw_qlvl6_resume = 0;
__attribute__((naked)) void MfmtwQLvl6Stub() {
  __asm__ volatile(
      "movl 0x20(%%rcx), %%ecx\n\t"
      "movl 0xf8(%%rax), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%ecx\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%ecx\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rcx, %%rdi\n\t"
      "addq 0xe8(%%rax), %%rdi\n\t"
      "jmpq *_g_mfmtw_qlvl6_resume(%%rip)\n\t"
      ::: "memory");
}
uintptr_t g_mfmtw_qlvl7_resume = 0;
__attribute__((naked)) void MfmtwQLvl7Stub() {
  __asm__ volatile(
      "movl 0x20(%%rcx), %%ecx\n\t"
      "movl 0xf8(%%rax), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%ecx\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%ecx\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rcx, %%rdi\n\t"
      "addq 0xe8(%%rax), %%rdi\n\t"
      "jmpq *_g_mfmtw_qlvl7_resume(%%rip)\n\t"
      ::: "memory");
}
uintptr_t g_mfmtw_qlvl8_resume = 0;
__attribute__((naked)) void MfmtwQLvl8Stub() {
  __asm__ volatile(
      "movl 0x20(%%rcx), %%ecx\n\t"
      "movl 0xf8(%%rax), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%ecx\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%ecx\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rcx, %%rdi\n\t"
      "addq 0xe8(%%rax), %%rdi\n\t"
      "jmpq *_g_mfmtw_qlvl8_resume(%%rip)\n\t"
      ::: "memory");
}

uintptr_t g_mfmtw_level_text1_resume = 0;
uintptr_t g_mfmtw_level_text2_resume = 0;

// 0x100194cfb / 0x100194f53 (17 B each): movl 0x24(%rax),%eax; imulq $0x4c8,%rax,%rdi;
// addq 0xe8(<chain>),%rdi - same code with the level clamped to the chain's count (+0xF8) - 1.
__attribute__((naked)) void MfmtwLevelText1Stub() {
  __asm__ volatile(
      "movl 0x24(%%rax), %%eax\n\t"
      "movl 0xf8(%%rbx), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%eax\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%eax\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rax, %%rdi\n\t"
      "addq 0xe8(%%rbx), %%rdi\n\t"
      "jmpq *_g_mfmtw_level_text1_resume(%%rip)\n\t"
      ::: "memory");
}

__attribute__((naked)) void MfmtwLevelText2Stub() {
  __asm__ volatile(
      "movl 0x24(%%rax), %%eax\n\t"
      "movl 0xf8(%%r13), %%edi\n\t"
      "testl %%edi, %%edi\n\t"
      "jz 1f\n\t"
      "cmpl %%edi, %%eax\n\t"
      "jb 1f\n\t"
      "leal -1(%%rdi), %%eax\n\t"
      "1:\n\t"
      "imulq $0x4c8, %%rax, %%rdi\n\t"
      "addq 0xe8(%%r13), %%rdi\n\t"
      "jmpq *_g_mfmtw_level_text2_resume(%%rip)\n\t"
      ::: "memory");
}

// Replaces at 0x100887b1d (17 bytes):
//   movzbl 0x4(%rax,%rsi,8),%eax ; movl %eax,0x8(%rbx) ; movl $0x918,%edi ; addq 0x40(%r8),%rdi
// with the same code plus "climate >= 12 -> 0" before the store.
__attribute__((naked)) void MfmtwBattleClimateStoreStub() {
  __asm__ volatile(
      "movzbl 0x4(%%rax,%%rsi,8), %%eax\n\t"
      "cmpl $12, %%eax\n\t"
      "jb 1f\n\t"
      "xorl %%eax, %%eax\n\t"
      "1:\n\t"
      "movl %%eax, 0x8(%%rbx)\n\t"
      "movl $0x918, %%edi\n\t"
      "addq 0x40(%%r8), %%rdi\n\t"
      "jmpq *_g_mfmtw_battle_climate_resume_va(%%rip)\n\t"
      :
      :
      : "memory");
}

}  // extern "C"

namespace mfmtw::feral {

HookStats InstallBattleTerrainGuardHooks() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  // push rbp; mov rsp,rbp; push r14; push rbx; mov esi,r14d; mov rdi,rbx; mov (rdi),rax
  static constexpr uint8_t kPreGeoLoad[16] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x41,
                                              0x89, 0xf6, 0x48, 0x89, 0xfb, 0x48, 0x8b, 0x07};
  record(InstallDetour(addr::kFnGeoLoad, 16, kPreGeoLoad, sizeof(kPreGeoLoad),
                       reinterpret_cast<void*>(&HookedGeoLoad),
                       reinterpret_cast<void**>(&g_orig_geo_load), "GeographyLoadSnapshot"));

  // push rbp; mov rsp,rbp; push r15; push r14; push r12; push rbx; mov 0x18(rbp),r12
  static constexpr uint8_t kPreCellIdx[15] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
                                              0x41, 0x54, 0x53, 0x4c, 0x8b, 0x65, 0x18};
  record(InstallDetour(addr::kFnGeoCellIndices, 15, kPreCellIdx, sizeof(kPreCellIdx),
                       reinterpret_cast<void*>(&HookedGeoCellIndices),
                       reinterpret_cast<void**>(&g_orig_cell_indices), "GeographyCellIndicesGuard"));

  // push rbp; mov rsp,rbp; push r15; push r14; push r12; push rbx; mov rdi,rax
  static constexpr uint8_t kPreCellBlend[14] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
                                                0x56, 0x41, 0x54, 0x53, 0x48, 0x89, 0xf8};
  record(InstallDetour(addr::kFnGeoCellBlend, 14, kPreCellBlend, sizeof(kPreCellBlend),
                       reinterpret_cast<void*>(&HookedGeoCellBlend),
                       reinterpret_cast<void**>(&g_orig_cell_blend), "GeographyCellBlendGuard"));

  // push rbp; mov rsp,rbp; push r14; push rbx; sub $0x20,rsp; mov rdi,rbx
  static constexpr uint8_t kPreCellIllum[14] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
                                                0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xfb};
  record(InstallDetour(addr::kFnCellIllumination, 14, kPreCellIllum, sizeof(kPreCellIllum),
                       reinterpret_cast<void*>(&HookedCellIllumination),
                       reinterpret_cast<void**>(&g_orig_cell_illum), "BattleCellLightingGuard"));

  // push rbp; mov rsp,rbp; movss disp32(%rip),%xmm2; movaps %xmm2,%xmm3
  static constexpr uint8_t kPreBilinear[8] = {0x55, 0x48, 0x89, 0xe5, 0xf3, 0x0f, 0x10, 0x15};
  static constexpr RipRelFixup kBilinearFixup{8, 12};
  record(InstallDetourRelocated(addr::kFnClimateBilinear, 15, kPreBilinear, sizeof(kPreBilinear),
                                &kBilinearFixup, 1,
                                reinterpret_cast<void*>(&HookedClimateBilinear),
                                reinterpret_cast<void**>(&g_orig_bilinear),
                                "ClimateBilinearBounds"));

  // push rbp; mov rsp,rbp; mov (rdi),rax; mov (rax),rax; add $6,rax  (pop rbp; ret follow)
  static constexpr uint8_t kPreUniCStr[14] = {0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x07,
                                              0x48, 0x8b, 0x00, 0x48, 0x83, 0xc0, 0x06};
  record(InstallDetour(addr::kFnUniStringCStr, 14, kPreUniCStr, sizeof(kPreUniCStr),
                       reinterpret_cast<void*>(&HookedUniCStr), nullptr, "UniStringCStrNullSafe"));

  // push rbp; mov rsp,rbp; mov (rdi),rax; mov (rax),rax; movzwl 2(rax),eax  (pop rbp; ret follow)
  static constexpr uint8_t kPreUniLen[14] = {0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x07,
                                             0x48, 0x8b, 0x00, 0x0f, 0xb7, 0x40, 0x02};
  record(InstallDetour(addr::kFnUniStringLength, 14, kPreUniLen, sizeof(kPreUniLen),
                       reinterpret_cast<void*>(&HookedUniLength), nullptr, "UniStringLengthNullSafe"));

  // push rbp; mov rsp,rbp; mov (rsi),rax; mov (rax),rcx; incw (rcx); mov rdi,rax
  static constexpr uint8_t kPreUniAssign[16] = {0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x06, 0x48,
                                                0x8b, 0x08, 0x66, 0xff, 0x01, 0x48, 0x89, 0xf8};
  record(InstallDetour(addr::kFnUniStringAssign, 16, kPreUniAssign, sizeof(kPreUniAssign),
                       reinterpret_cast<void*>(&HookedUniAssign),
                       reinterpret_cast<void**>(&g_orig_uni_assign), "UniStringAssignNullSafe"));

  // push rbp; mov rsp,rbp; push r14; push rbx; mov rsi,rbx; mov rdi,r14; call rel32 (alloc)
  static constexpr uint8_t kPreUniCopy[14] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
                                              0x48, 0x89, 0xf3, 0x49, 0x89, 0xfe, 0xe8};
  static constexpr RipRelFixup kUniCopyFixup{14, 18};
  record(InstallDetourRelocated(addr::kFnUniStringCopyCtor, 18, kPreUniCopy, sizeof(kPreUniCopy),
                                &kUniCopyFixup, 1, reinterpret_cast<void*>(&HookedUniCopy),
                                reinterpret_cast<void**>(&g_orig_uni_copy), "UniStringCopyNullSafe"));

  // push rbp; mov rsp,rbp; push r15; push r14; push r13; push r12; push rbx; push rax; mov rdi,rbx
  static constexpr uint8_t kPreUniAscii[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
                                               0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xfb};
  record(InstallDetour(addr::kFnUniStringToAscii, 17, kPreUniAscii, sizeof(kPreUniAscii),
                       reinterpret_cast<void*>(&HookedUniToAscii),
                       reinterpret_cast<void**>(&g_orig_uni_to_ascii), "UniStringToAsciiNullSafe"));

  // push rbp; mov rsp,rbp; push rbx; push rax; mov rsi,rdx; mov rdi,rbx; mov (rdi),rax
  static constexpr uint8_t kPreUniAppend[15] = {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89,
                                                0xf2, 0x48, 0x89, 0xfb, 0x48, 0x8b, 0x07};
  record(InstallDetour(addr::kFnUniStringAppend, 15, kPreUniAppend, sizeof(kPreUniAppend),
                       reinterpret_cast<void*>(&HookedUniAppend),
                       reinterpret_cast<void**>(&g_orig_uni_append), "UniStringAppendNullSafe"));

  // push rbp; mov rsp,rbp; push r15; push r14; push r13; push r12; push rbx; push rax; mov rdx,r14
  static constexpr uint8_t kPreUniConcat[17] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
                                                0x55, 0x41, 0x54, 0x53, 0x50, 0x49, 0x89, 0xd6};
  record(InstallDetour(addr::kFnUniStringConcat, 17, kPreUniConcat, sizeof(kPreUniConcat),
                       reinterpret_cast<void*>(&HookedUniConcat),
                       reinterpret_cast<void**>(&g_orig_uni_concat), "UniStringConcatNullSafe"));

  // push rbp; mov rsp,rbp; mov (rdi),rax; mov (rax),rdx; movzwl 2(rdx),edi
  static constexpr uint8_t kPreUniEndsWith[14] = {0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x07,
                                                  0x48, 0x8b, 0x10, 0x0f, 0xb7, 0x7a, 0x02};
  record(InstallDetour(addr::kFnUniStringEndsWith, 14, kPreUniEndsWith, sizeof(kPreUniEndsWith),
                       reinterpret_cast<void*>(&HookedUniEndsWith),
                       reinterpret_cast<void**>(&g_orig_uni_ends_with), "UniStringEndsWithNullSafe"));
  record(InstallDetour(addr::kFnUniStringEndsWithNoCase, 14, kPreUniEndsWith, sizeof(kPreUniEndsWith),
                       reinterpret_cast<void*>(&HookedUniEndsWithNoCase),
                       reinterpret_cast<void**>(&g_orig_uni_ends_with_nocase),
                       "UniStringEndsWithNoCaseNullSafe"));

  // push rbp; mov rsp,rbp; push rbx; sub $0x18,rsp; movq disp32(%rip),rax
  static constexpr uint8_t kPreFacName[12] = {0x55, 0x48, 0x89, 0xe5, 0x53, 0x48,
                                              0x83, 0xec, 0x18, 0x48, 0x8b, 0x05};
  static constexpr RipRelFixup kFacNameFixup{12, 16};
  record(InstallDetourRelocated(addr::kFnFactionLocalizedName, 16, kPreFacName, sizeof(kPreFacName),
                                &kFacNameFixup, 1, reinterpret_cast<void*>(&HookedFactionLocalizedName),
                                reinterpret_cast<void**>(&g_orig_faction_name), "FactionNameFallback"));

  g_mfmtw_battle_climate_resume_va = GameAddr(addr::kInsnBattleClimateResume);
  static constexpr uint8_t kBattleClimateStore[17] = {0x0f, 0xb6, 0x44, 0xf0, 0x04, 0x89,
                                                      0x43, 0x08, 0xbf, 0x18, 0x09, 0x00,
                                                      0x00, 0x49, 0x03, 0x78, 0x40};
  record(InstallMidFunctionJump(addr::kMidBattleClimateStore, 17, kBattleClimateStore,
                                reinterpret_cast<void*>(&MfmtwBattleClimateStoreStub),
                                "BattleClimateIndexClamp"));

  // Building chain level-index guards (see HookedChainLevelAvailable).
  // push rbp; mov rsp,rbp; push r15; push r14; push rbx; push rax; mov edx,r14d; mov rsi,rbx
  static constexpr uint8_t kPreLvlAvail[16] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
                                               0x53, 0x50, 0x41, 0x89, 0xd6, 0x48, 0x89, 0xf3};
  record(InstallDetour(addr::kFnChainLevelAvailable, 16, kPreLvlAvail, sizeof(kPreLvlAvail),
                       reinterpret_cast<void*>(&HookedChainLevelAvailable),
                       reinterpret_cast<void**>(&g_orig_chain_level_avail), "ChainLevelAvailableBounds"));
  // push rbp; mov rsp,rbp; mov 0xe8(rdi),rax; mov esi,ecx; imul $0x4c8,rcx,rcx
  static constexpr uint8_t kPreLvlField[20] = {0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x87,
                                               0xe8, 0x00, 0x00, 0x00, 0x89, 0xf1, 0x48,
                                               0x69, 0xc9, 0xc8, 0x04, 0x00, 0x00};
  record(InstallDetour(addr::kFnChainLevelField480, 20, kPreLvlField, sizeof(kPreLvlField),
                       reinterpret_cast<void*>(&HookedChainLevelField480), nullptr, "ChainLevelField480Bounds"));
  record(InstallDetour(addr::kFnChainLevelField482, 20, kPreLvlField, sizeof(kPreLvlField),
                       reinterpret_cast<void*>(&HookedChainLevelField482), nullptr, "ChainLevelField482Bounds"));
  g_mfmtw_qlvl1_resume = GameAddr(addr::kMidQLvl1Resume);
  {
    static constexpr uint8_t kQLvl1[19] = {0x43, 0x8b, 0x4c, 0x3c, 0x20, 0x48, 0x69, 0xf9, 0xc8, 0x04, 0x00, 0x00, 0x48, 0x03, 0xb8, 0xe8, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidQLvl1, 19, kQLvl1, reinterpret_cast<void*>(&MfmtwQLvl1Stub), "QLvl1Bounds"));
  }
  g_mfmtw_qlvl2_resume = GameAddr(addr::kMidQLvl2Resume);
  {
    static constexpr uint8_t kQLvl2[19] = {0x43, 0x8b, 0x4c, 0x3c, 0x20, 0x48, 0x69, 0xf9, 0xc8, 0x04, 0x00, 0x00, 0x48, 0x03, 0xb8, 0xe8, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidQLvl2, 19, kQLvl2, reinterpret_cast<void*>(&MfmtwQLvl2Stub), "QLvl2Bounds"));
  }
  g_mfmtw_qlvl3_resume = GameAddr(addr::kMidQLvl3Resume);
  {
    static constexpr uint8_t kQLvl3[18] = {0x41, 0x8b, 0x4e, 0x20, 0x48, 0x69, 0xf9, 0xc8, 0x04, 0x00, 0x00, 0x48, 0x03, 0xb8, 0xe8, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidQLvl3, 18, kQLvl3, reinterpret_cast<void*>(&MfmtwQLvl3Stub), "QLvl3Bounds"));
  }
  g_mfmtw_qlvl4_resume = GameAddr(addr::kMidQLvl4Resume);
  {
    static constexpr uint8_t kQLvl4[17] = {0x8b, 0x40, 0x20, 0x48, 0x69, 0xf8, 0xc8, 0x04, 0x00, 0x00, 0x49, 0x03, 0xbf, 0xe8, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidQLvl4, 17, kQLvl4, reinterpret_cast<void*>(&MfmtwQLvl4Stub), "QLvl4Bounds"));
  }
  g_mfmtw_qlvl5_resume = GameAddr(addr::kMidQLvl5Resume);
  {
    static constexpr uint8_t kQLvl5[17] = {0x8b, 0x40, 0x20, 0x48, 0x69, 0xf8, 0xc8, 0x04, 0x00, 0x00, 0x49, 0x03, 0xbe, 0xe8, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidQLvl5, 17, kQLvl5, reinterpret_cast<void*>(&MfmtwQLvl5Stub), "QLvl5Bounds"));
  }
  g_mfmtw_qlvl6_resume = GameAddr(addr::kMidQLvl6Resume);
  {
    static constexpr uint8_t kQLvl6[17] = {0x8b, 0x49, 0x20, 0x48, 0x69, 0xf9, 0xc8, 0x04, 0x00, 0x00, 0x48, 0x03, 0xb8, 0xe8, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidQLvl6, 17, kQLvl6, reinterpret_cast<void*>(&MfmtwQLvl6Stub), "QLvl6Bounds"));
  }
  g_mfmtw_qlvl7_resume = GameAddr(addr::kMidQLvl7Resume);
  {
    static constexpr uint8_t kQLvl7[17] = {0x8b, 0x49, 0x20, 0x48, 0x69, 0xf9, 0xc8, 0x04, 0x00, 0x00, 0x48, 0x03, 0xb8, 0xe8, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidQLvl7, 17, kQLvl7, reinterpret_cast<void*>(&MfmtwQLvl7Stub), "QLvl7Bounds"));
  }
  g_mfmtw_qlvl8_resume = GameAddr(addr::kMidQLvl8Resume);
  {
    static constexpr uint8_t kQLvl8[17] = {0x8b, 0x49, 0x20, 0x48, 0x69, 0xf9, 0xc8, 0x04, 0x00, 0x00, 0x48, 0x03, 0xb8, 0xe8, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidQLvl8, 17, kQLvl8, reinterpret_cast<void*>(&MfmtwQLvl8Stub), "QLvl8Bounds"));
  }

  g_mfmtw_level_text1_resume = GameAddr(addr::kMidLevelText1Resume);
  g_mfmtw_level_text2_resume = GameAddr(addr::kMidLevelText2Resume);
  static constexpr uint8_t kLevelText1[17] = {0x8b, 0x40, 0x24, 0x48, 0x69, 0xf8, 0xc8, 0x04, 0x00,
                                              0x00, 0x48, 0x03, 0xbb, 0xe8, 0x00, 0x00, 0x00};
  record(InstallMidFunctionJump(addr::kMidLevelText1, 17, kLevelText1,
                                reinterpret_cast<void*>(&MfmtwLevelText1Stub), "LevelText1Bounds"));
  static constexpr uint8_t kLevelText2[17] = {0x8b, 0x40, 0x24, 0x48, 0x69, 0xf8, 0xc8, 0x04, 0x00,
                                              0x00, 0x49, 0x03, 0xbd, 0xe8, 0x00, 0x00, 0x00};
  record(InstallMidFunctionJump(addr::kMidLevelText2, 17, kLevelText2,
                                reinterpret_cast<void*>(&MfmtwLevelText2Stub), "LevelText2Bounds"));

  std::fprintf(stderr, "[ironcrown-feral] battle terrain guard: installed=%d failed=%d\n",
               stats.installed, stats.failed);
  return stats;
}

}  // namespace mfmtw::feral
