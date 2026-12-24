#include "hooks_modules.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "feralex_config.h"
#include "qol_features.h"

namespace mfmtw::feral {

thread_local int g_treasury_guard_bypass = 0;

namespace {

using UiUnitCardDrawFn = void (*)(void* card);
using GetTileVisXYFn = uint8_t (*)(void* fow_grid, int32_t x, int32_t y);
using GetTileVisCoordFn = uint8_t (*)(void* fow_grid, uint64_t xy_packed);
using ParseEduEntryFn = uint8_t (*)(void* edu, void* parser);
using UiDisbandUnitFn = void (*)(void* unit_ref);
using DevconExecuteFn = uint8_t (*)(void* devcon, const char* cmdline, char* out_buf);
using CharacterDebitMpFn = void (*)(void* ch, uint8_t sync_army, float cost);
using WeatherSelectPatternFn = void* (*)(void* db, uint32_t season, uint32_t climate, void* rng);
using FeralPrefsGetBoolFn = uint8_t (*)(void* prefs, void* key_nstring);

UiUnitCardDrawFn g_orig_ui_unit_card_draw = nullptr;
GetTileVisXYFn g_orig_get_tile_vis_xy = nullptr;
GetTileVisCoordFn g_orig_get_tile_vis_coord = nullptr;
ParseEduEntryFn g_orig_parse_edu_entry = nullptr;
UiDisbandUnitFn g_orig_ui_disband_unit = nullptr;
DevconExecuteFn g_orig_devcon_execute = nullptr;
CharacterDebitMpFn g_orig_character_debit_mp = nullptr;
WeatherSelectPatternFn g_orig_weather_select_pattern = nullptr;
FeralPrefsGetBoolFn g_orig_feral_prefs_get_bool = nullptr;
uint32_t g_weather_reroll_state = 0x5a17c391u;

// Faction number whose moves are free, or -1. A number, not the FACTION pointer: that one changes
// when a save is loaded, and could then belong to another faction.
int32_t g_unlimited_movement_id = -1;
bool g_faction_names_loaded = false;

void WriteConsoleOut(char* out_buf, const std::string& text) {
  if (!out_buf) return;
  std::snprintf(out_buf, 4096, "%s", text.c_str());
}

void RefreshSettlementUi(void* sett) {
  if (!sett) return;
  void* strat_ui = *GamePtr<void*>(addr::kStratUiPtr);
  if (!strat_ui) return;
  GameFn<void (*)(void*, void*, int32_t)>(addr::kFnRefreshSettlementUiRq)(strat_ui, sett, 0);
}

void ApplyTreasuryDelta(void* faction, int64_t delta) {
  if (!faction) return;
  void* treasury = static_cast<char*>(faction) + 0xC60;
  constexpr int64_t kStep = 2000000000LL;
  auto add_money = GameFn<void (*)(void*, int32_t, uint32_t)>(addr::kFnTreasuryAddMoney);
  ++g_treasury_guard_bypass;
  while (delta != 0) {
    const int64_t chunk = std::clamp(delta, -kStep, kStep);
    add_money(treasury, static_cast<int32_t>(chunk), 9u);
    delta -= chunk;
  }
  --g_treasury_guard_bypass;
}

void EnsureFactionNamesLoaded() {
  if (g_faction_names_loaded && !mfmtw::qol::FactionNames().empty()) return;
  std::string text;
  if (ReadGameDataText("descr_sm_factions.txt", &text)) {
    auto names = mfmtw::qol::ParseFactionNames(text);
    if (!names.empty()) {
      mfmtw::qol::SetFactionNames(std::move(names));
    }
  }
  g_faction_names_loaded = !mfmtw::qol::FactionNames().empty();
}

int32_t LookupFactionIndexByName(const std::string& name) {
  if (name.empty()) return -1;
  return LookupFactionIdxExact(name.c_str());
}

bool IsFactionInCampaign(int32_t idx) {
  if (idx < 0 || idx >= 64) return false;
  if (FactionCountLive() <= 31u && idx == 0x1F) return false;
  void* campaign = *GamePtr<void*>(addr::kCampaignPtr);
  if (!campaign) return false;
  return GameFn<void* (*)(void*, uint32_t)>(addr::kFnGetFactionByIdx)(
             campaign, static_cast<uint32_t>(idx)) != nullptr;
}

std::string LookupPlayerFactionName() {
  void* pmgr = *GamePtr<void*>(addr::kPlayerFactionMgrPtr);
  if (!pmgr) return {};
  const uint32_t player_idx =
      GameFn<uint32_t (*)(void*)>(addr::kFnGetPlayerFactionIdx)(pmgr);
  for (const std::string& n : mfmtw::qol::FactionNames()) {
    if (LookupFactionIndexByName(n) == static_cast<int32_t>(player_idx)) {
      return n;
    }
  }
  return {};
}

// ============================================================================
// 1. Unit Health Bars & Live Battle Kill/Prisoner Counts (UI_UNIT_CARD::Draw)
// ============================================================================

bool LookupBattleUnitKillsAndPrisoners(const void* unit, int32_t* out_kills,
                                       int32_t* out_prisoners) {
  if (!unit || !out_kills || !out_prisoners) return false;
  const auto* battle = *GamePtr<const uint8_t*>(addr::kBattleStatePtr);
  if (!battle) return false;
  const auto* army = *reinterpret_cast<const uint8_t* const*>(
      static_cast<const uint8_t*>(unit) + 0x460u);
  if (!army) return false;

  const uint32_t num_alliances = *reinterpret_cast<const uint32_t*>(battle + 0x1101cu);
  const int32_t alliance_idx = *reinterpret_cast<const int32_t*>(army + 0x1b0u);
  if (alliance_idx < 0 || alliance_idx >= 8 ||
      (num_alliances > 0u && num_alliances <= 8u &&
       static_cast<uint32_t>(alliance_idx) >= num_alliances)) {
    return false;
  }

  const uint8_t* alliance_stats =
      battle + 0xd8u + static_cast<size_t>(alliance_idx) * 0x21e0u;
  const uint32_t army_count = *reinterpret_cast<const uint32_t*>(alliance_stats + 0x1cu);
  const auto* army_entries = *reinterpret_cast<const uint8_t* const*>(alliance_stats + 0x10u);
  if (!army_entries || army_count == 0u || army_count > 64u) return false;

  const uint8_t* army_stat = nullptr;
  for (uint32_t i = 0; i < army_count; ++i) {
    const uint8_t* entry = army_entries + static_cast<size_t>(i) * 0xf8u;
    if (*reinterpret_cast<const void* const*>(entry) == army) {
      army_stat = entry;
      break;
    }
  }
  if (!army_stat) return false;

  const uint32_t unit_count = *reinterpret_cast<const uint32_t*>(army_stat + 0xd4u);
  const auto* unit_entries = *reinterpret_cast<const uint8_t* const*>(army_stat + 0xc8u);
  if (!unit_entries || unit_count == 0u || unit_count > 128u) return false;

  for (uint32_t i = 0; i < unit_count; ++i) {
    const uint8_t* entry = unit_entries + static_cast<size_t>(i) * 0x50u;
    if (*reinterpret_cast<const void* const*>(entry) == unit) {
      const int32_t kills = *reinterpret_cast<const int32_t*>(entry + 0x1cu);
      const int32_t prisoners = *reinterpret_cast<const int32_t*>(entry + 0x20u);
      if (kills < 0 || kills > 100000 || prisoners < 0 || prisoners > 100000) return false;
      *out_kills = kills;
      *out_prisoners = prisoners;
      return true;
    }
  }
  return false;
}

void DrawUnitCardOverlays(void* card) {
  if (!card) return;
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.health_bars && !cfg.unit_kill_counts) return;
  if ((*reinterpret_cast<const uint8_t*>(static_cast<const char*>(card) + 0x3B) & 0x08u) == 0) {
    return;
  }

  void* unit_ref = static_cast<char*>(card) + 0x458;
  if (!GameFn<uint8_t (*)(void*)>(addr::kFnUnitRefValid)(unit_ref)) return;
  void* unit = GameFn<void* (*)(void*)>(addr::kFnUnitRefGet)(unit_ref);
  if (!unit) return;

  void* ui_mgr = *GamePtr<void*>(addr::kUiManagerPtr);
  const bool in_battle =
      ui_mgr != nullptr &&
      (*reinterpret_cast<const int32_t*>(static_cast<const char*>(ui_mgr) + 0x2B0) == 0);

  const int32_t x = *reinterpret_cast<const int32_t*>(static_cast<const char*>(card) + 0x54);
  const int32_t y = *reinterpret_cast<const int32_t*>(static_cast<const char*>(card) + 0x58);
  const int32_t w = *reinterpret_cast<const int32_t*>(static_cast<const char*>(card) + 0x14);
  const int32_t h = *reinterpret_cast<const int32_t*>(static_cast<const char*>(card) + 0x18);
  if (w < 16 || w > 256 || h < 16 || h > 320) return;

  bool draw_bars = false;
  int32_t full = 0;
  int32_t cur = 0;
  if (cfg.health_bars) {
    void* edu = *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x480);
    if (edu) {
      full = GameFn<int32_t (*)(void*)>(addr::kFnEduGetFullSoldiers)(edu);
      cur = *reinterpret_cast<const int32_t*>(
          static_cast<const char*>(unit) + (in_battle ? 0x72C : 0x724));
      draw_bars = (full > 0 && cur >= 0);
    }
  }

  int32_t kills = 0;
  int32_t prisoners = 0;
  bool draw_counts = false;
  if (cfg.unit_kill_counts && in_battle) {
    if (LookupBattleUnitKillsAndPrisoners(unit, &kills, &prisoners)) {
      draw_counts = (kills > 0 || prisoners > 0);
    }
  }
  if (!draw_bars && !draw_counts) return;

  auto flush_quads = GameFn<void (*)()>(addr::kFnFlushUiQuads);
  auto set_blend = GameFn<uint8_t (*)(int32_t, int32_t, int32_t)>(addr::kFnUiSetBlendMode);
  auto set_texture = GameFn<uint8_t (*)(void*, int32_t)>(addr::kFnUiSetTexture);
  auto draw_quad = GameFn<uint8_t (*)(int32_t, int32_t, int32_t, int32_t,
                                      float, float, float, float)>(addr::kFnDrawUiQuad);

  flush_quads();
  set_blend(1, 1, 1);
  set_texture(nullptr, 1);

  void* dev = *GamePtr<void*>(addr::kD3dDevicePtr);
  if (!dev) return;
  void** vt = *reinterpret_cast<void***>(dev);
  if (!vt) return;

  using GetTssFn = int32_t (*)(void*, uint32_t, uint32_t, uint32_t*);
  using SetTssFn = int32_t (*)(void*, uint32_t, uint32_t, uint32_t);
  auto get_tss = reinterpret_cast<GetTssFn>(vt[0x210 / 8]);
  auto set_tss = reinterpret_cast<SetTssFn>(vt[0x218 / 8]);
  if (!get_tss || !set_tss) return;

  constexpr std::array<uint32_t, 4> kStates{1u, 2u, 4u, 5u};   // COLOROP, COLORARG1, ALPHAOP, ALPHAARG1
  constexpr std::array<uint32_t, 4> kDiffuse{2u, 0u, 2u, 0u};  // SELECTARG1, DIFFUSE
  std::array<uint32_t, 4> previous{};
  for (size_t i = 0; i < kStates.size(); ++i) {
    if (get_tss(dev, 0u, kStates[i], &previous[i]) != 0) {
      return;
    }
  }
  for (size_t i = 0; i < kStates.size(); ++i) {
    set_tss(dev, 0u, kStates[i], kDiffuse[i]);
  }

  auto* diffuse_ptr = GamePtr<uint32_t>(addr::kUiDiffuseColor);
  const uint32_t prev_color = *diffuse_ptr;
  auto emit = [&](int32_t qx, int32_t qy, int32_t qw, int32_t qh, uint32_t argb) {
    *diffuse_ptr = argb;
    draw_quad(qx, qy, qx + qw, qy + qh, 0.0f, 0.0f, 0.0f, 0.0f);
  };

  if (draw_bars) {
    const int32_t bw = w - 6;
    const int32_t bh = 4;
    const int32_t bx = x + 3;
    const int32_t by = y + h - bh - 3;
    const int32_t strength = std::min(cur, full);
    uint32_t colour = 0xFFD8322Au;
    if (3LL * strength >= 2LL * full) {
      colour = 0xFF2EC23Au;
    } else if (3LL * strength >= full) {
      colour = 0xFFE6C220u;
    }

    emit(bx - 1, by - 1, bw + 2, bh + 2, 0xC0000000u);
    const int32_t fill = static_cast<int32_t>((int64_t(strength) * bw + full / 2) / full);
    if (fill > 0) {
      emit(bx, by, fill, bh, colour);
    }

    // Missile units in battle: draw a half-thickness (2px) blue ammo bar flush above the health bar.
    if (in_battle) {
      // Use the unit virtuals, not the raw +0x3B38/+0x3B3C fields: artillery keeps its ammo on the
      // siege engine (+0x7A0/+0x79C). These return that, or the troop fields when there is no engine.
      using UnitAmmoFn = int32_t (*)(void*);
      void** unit_vt = *reinterpret_cast<void***>(unit);
      const int32_t max_ammo = reinterpret_cast<UnitAmmoFn>(unit_vt[0x598 / 8])(unit);
      int32_t cur_ammo = reinterpret_cast<UnitAmmoFn>(unit_vt[0x590 / 8])(unit);
      if (max_ammo > 0 && max_ammo < 1000000 && cur_ammo >= 0) {
        if (cur_ammo > max_ammo) cur_ammo = max_ammo;
        constexpr int32_t ah = 2;
        const int32_t ay = by - ah - 2;
        emit(bx - 1, ay - 1, bw + 2, ah + 2, 0xC0000000u);
        const int32_t afill =
            static_cast<int32_t>((int64_t(cur_ammo) * bw + max_ammo / 2) / max_ammo);
        if (afill > 0) {
          emit(bx, ay, afill, ah, 0xFF3898FFu);
        }
      }
    }
  }

  if (draw_counts) {
    // 3x5 bitmap glyphs (3 bits per row, MSB = left pixel).
    static constexpr uint8_t kDigits[10][5] = {
        {7, 5, 5, 5, 7},  // 0
        {2, 6, 2, 2, 7},  // 1
        {7, 1, 7, 4, 7},  // 2
        {7, 1, 7, 1, 7},  // 3
        {5, 5, 7, 1, 1},  // 4
        {7, 4, 7, 1, 7},  // 5
        {7, 4, 7, 5, 7},  // 6
        {7, 1, 1, 2, 2},  // 7
        {7, 5, 7, 5, 7},  // 8
        {7, 5, 7, 1, 7},  // 9
    };
    static constexpr uint8_t kKillGlyph[5] = {5, 2, 7, 2, 5};      // crossed-swords mark
    static constexpr uint8_t kPrisonerGlyph[5] = {6, 5, 6, 4, 4};  // 'P' mark

    auto draw_glyph = [&](int32_t gx, int32_t gy, const uint8_t rows[5], uint32_t argb) {
      for (int32_t r = 0; r < 5; ++r) {
        const uint8_t bits = rows[r];
        for (int32_t c = 0; c < 3; ++c) {
          if ((bits & (4u >> c)) != 0u) {
            emit(gx + c, gy + r, 1, 1, argb);
          }
        }
      }
    };

    auto draw_badge = [&](int32_t row_y, const uint8_t icon[5], uint32_t icon_color,
                          int32_t value, uint32_t text_color) {
      char buf[16];
      const int n = std::snprintf(buf, sizeof(buf), "%d", value);
      if (n <= 0) return;
      const int32_t content_w = 3 + 2 + n * 4 - 1;  // 3px icon + 2px gap + digits (3px + 1px gap)
      const int32_t pill_w = content_w + 4;
      const int32_t pill_h = 7;
      const int32_t pill_x = std::max(x + 2, x + w - pill_w - 2);
      emit(pill_x, row_y, pill_w, pill_h, 0xC8000000u);
      int32_t cx = pill_x + 2;
      draw_glyph(cx, row_y + 1, icon, icon_color);
      cx += 5;
      for (int i = 0; i < n; ++i) {
        if (buf[i] >= '0' && buf[i] <= '9') {
          draw_glyph(cx, row_y + 1, kDigits[buf[i] - '0'], text_color);
          cx += 4;
        }
      }
    };

    // Battle unit cards include a 16px status-icon strip at the top; place badges at the
    // top-right of the portrait below that strip so they stay clear of status icons and bars.
    int32_t row_y = y + (h >= 48 ? 17 : 2);
    if (kills > 0) {
      draw_badge(row_y, kKillGlyph, 0xFFE84838u, kills, 0xFFF7F0DCu);
      row_y += 8;
    }
    if (prisoners > 0) {
      draw_badge(row_y, kPrisonerGlyph, 0xFFF0B830u, prisoners, 0xFFFFE598u);
    }
  }

  *diffuse_ptr = prev_color;

  flush_quads();
  for (size_t i = 0; i < kStates.size(); ++i) {
    set_tss(dev, 0u, kStates[i], previous[i]);
  }
}

void HookedUiUnitCardDraw(void* card) {
  SyncGarrisonCardLock(card);
  g_orig_ui_unit_card_draw(card);
  DrawUnitCardOverlays(card);
}

// ============================================================================
// 2. No Fog in Owned Territory
// ============================================================================

bool IsPlayerOwnedTile(int32_t x, int32_t y) {
  void* pmgr = *GamePtr<void*>(addr::kPlayerFactionMgrPtr);
  if (!pmgr) return false;
  if (*reinterpret_cast<const uint8_t*>(static_cast<const char*>(pmgr) + 0x08) == 0) return false;
  const uint32_t player_idx = *reinterpret_cast<const uint32_t*>(pmgr);

  void* map = *GamePtr<void*>(addr::kStratMapPtr);
  if (!map) return false;
  const auto* m = static_cast<const char*>(map);
  const int32_t w = *reinterpret_cast<const int32_t*>(m + 0x40);
  const int32_t h = *reinterpret_cast<const int32_t*>(m + 0x44);
  const auto* tiles = *reinterpret_cast<const uint8_t* const*>(m + 0x68);
  if (!tiles || x < 0 || y < 0 || w <= 0 || h <= 0 || x >= w || y >= h) return false;

  const uint8_t* tile =
      tiles + (static_cast<uint64_t>(y) * static_cast<uint64_t>(w) + static_cast<uint64_t>(x)) * 0x40ULL;
  const uint32_t max_regions = mfmtw::qol::GetConfig().extended_regions ? 512u : 256u;
  const uint32_t region_id = *reinterpret_cast<const uint32_t*>(tile + 0x20);
  if (region_id >= max_regions) return false;

  void* owner = *reinterpret_cast<void* const*>(m + static_cast<uint64_t>(region_id) * 0x318ULL + 0x380ULL);
  if (!owner) return false;
  return *reinterpret_cast<const uint32_t*>(static_cast<const char*>(owner) + 0x168) == player_idx;
}

uint8_t HookedGetTileVisibilityXY(void* fow_grid, int32_t x, int32_t y) {
  if (mfmtw::qol::GetConfig().owned_territory_vision && fow_grid &&
      *reinterpret_cast<const uint8_t*>(static_cast<const char*>(fow_grid) + 0xAC) == 0 &&
      IsPlayerOwnedTile(x, y)) {
    return 3u;
  }
  return g_orig_get_tile_vis_xy(fow_grid, x, y);
}

uint8_t HookedGetTileVisibilityCoord(void* fow_grid, uint64_t xy_packed) {
  const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(xy_packed & 0xFFFFFFFFULL));
  const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(xy_packed >> 32));
  if (mfmtw::qol::GetConfig().owned_territory_vision && fow_grid &&
      *reinterpret_cast<const uint8_t*>(static_cast<const char*>(fow_grid) + 0xAC) == 0 &&
      IsPlayerOwnedTile(x, y)) {
    return 3u;
  }
  return g_orig_get_tile_vis_coord(fow_grid, xy_packed);
}

// ============================================================================
// 3. Universal Armour Upgrades (UNIT_DESCRIPTION::Parse)
// ============================================================================

uint8_t HookedParseEduEntry(void* edu, void* parser) {
  const auto& cfg = mfmtw::qol::GetConfig();
  const bool ext = cfg.m2ex_mode && cfg.extended_limits;
  if (ext) OnParseEduEntryBegin(edu);
  const uint8_t ok = g_orig_parse_edu_entry(edu, parser);
  if (ext) OnParseEduEntryEnd(edu, ok);
  const auto& m2 = mfmtw::qol::GetM2exConfig();
  const bool universal_armour =
      m2.armour_upgrade_gating_set ? m2.armour_upgrade_gating_universal : cfg.universal_armour;
  if (!ok || !edu || !cfg.m2ex_mode || !universal_armour) return ok;

  auto* e = static_cast<char*>(edu);

  // Pad armour_ug_levels (std::vector<uint8_t> at +0x2D0) up to 4 entries.
  void* levels_vec = e + 0x2D0;
  auto vec_push_u8 = GameFn<void (*)(void*, const uint8_t*)>(addr::kFnVecPushU8);
  for (int guard = 0; guard < 4; ++guard) {
    auto* begin = *reinterpret_cast<const uint8_t* const*>(e + 0x2D0);
    auto* end = *reinterpret_cast<const uint8_t* const*>(e + 0x2D8);
    if (!begin || end <= begin || (end - begin) >= 4) break;
    const uint8_t next = static_cast<uint8_t>(*(end - 1) + 1u);
    vec_push_u8(levels_vec, &next);
  }

  // Pad armour_ug_models (std::vector<HashedString> at +0x2E8, 16-byte stride) up to 4 entries.
  void* models_vec = e + 0x2E8;
  auto hs_copy = GameFn<void (*)(void*, const void*)>(addr::kFnHashedStrCopy);
  auto hs_dtor = GameFn<void (*)(void*)>(addr::kFnHashedStrDtor);
  auto vec_push_hs = GameFn<void (*)(void*, const void*)>(addr::kFnVecPushHashedStr);
  for (int guard = 0; guard < 4; ++guard) {
    auto* begin = *reinterpret_cast<const uint8_t* const*>(e + 0x2E8);
    auto* end = *reinterpret_cast<const uint8_t* const*>(e + 0x2F0);
    if (!begin || end <= begin || (static_cast<size_t>(end - begin) / 0x10u) >= 4u) break;
    alignas(8) uint8_t tmp[0x10]{};
    hs_copy(tmp, end - 0x10);
    vec_push_hs(models_vec, tmp);
    hs_dtor(tmp);
  }

  return ok;
}

// ============================================================================
// 4. Population on Disband (UI_DisbandUnit)
// ============================================================================

void HookedUiDisbandUnit(void* unit_ref) {
  void* refund_sett = nullptr;
  int32_t refund_soldiers = 0;

  const auto& cfg_disband = mfmtw::qol::GetConfig();
  const auto& m2_disband = mfmtw::qol::GetM2exConfig();
  const bool pop_on_disband = m2_disband.population_on_disband_set
                                  ? m2_disband.population_on_disband
                                  : cfg_disband.pop_on_disband;
  if (cfg_disband.m2ex_mode && pop_on_disband && unit_ref &&
      GameFn<uint8_t (*)(void*)>(addr::kFnUnitRefValid)(unit_ref)) {
    void* unit = *reinterpret_cast<void* const*>(unit_ref);
    void* army = unit ? *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x460)
                      : nullptr;
    void* army_fac = army ? *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x70)
                          : nullptr;
    void* res = army ? *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x168)
                     : nullptr;
    const int32_t soldiers =
        unit ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(unit) + 0x724) : 0;

    void* sett = nullptr;
    if (res) {
      void** vt = *reinterpret_cast<void***>(res);
      if (vt) {
        sett = reinterpret_cast<void* (*)(void*)>(vt[0x40 / 8])(res);
      }
    }
    if (sett && army_fac && soldiers > 0 &&
        *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270) == army_fac) {
      refund_sett = sett;
      refund_soldiers = soldiers;
      if (m2_disband.population_normalise) {
        void* edu = unit ? *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x480)
                         : nullptr;
        const int32_t base =
            edu ? static_cast<int32_t>(
                      *reinterpret_cast<const uint16_t*>(static_cast<const char*>(edu) + 0x198))
                : 0;
        const int32_t full =
            edu ? GameFn<int32_t (*)(void*)>(addr::kFnEduGetFullSoldiers)(edu) : 0;
        if (base > 0 && full > 0) {
          refund_soldiers = std::max<int32_t>(
              1, static_cast<int32_t>((static_cast<int64_t>(soldiers) * base + full / 2) / full));
        }
      }
    }
  }

  g_orig_ui_disband_unit(unit_ref);

  if (refund_sett && refund_soldiers > 0) {
    void** vt = *reinterpret_cast<void***>(refund_sett);
    if (vt) {
      const int32_t cur_pop = reinterpret_cast<int32_t (*)(void*)>(vt[0x118 / 8])(refund_sett);
      const int64_t updated = std::min<int64_t>(
          2000000000LL, static_cast<int64_t>(cur_pop) + static_cast<int64_t>(refund_soldiers));
      GameFn<void (*)(void*, int32_t)>(addr::kFnSetPopulation)(
          static_cast<char*>(refund_sett) + 0x2130, static_cast<int32_t>(updated));
      RefreshSettlementUi(refund_sett);
      mfmtw::qol::DiagLog("pop_disband", "refunded %d soldiers -> pop=%lld",
                          refund_soldiers, static_cast<long long>(updated));
    }
  }
}

// ============================================================================
// 5. Expanded Console Commands & Unlimited Movement
// ============================================================================

int32_t FactionNumber(const void* faction) {
  return faction ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(faction) + 0x168) : -1;
}

void HookedCharacterDebitMp(void* ch, uint8_t sync_army, float cost) {
  if (g_unlimited_movement_id >= 0 && ch && cost > 0.0f) {
    void* fac = GameFn<void* (*)(void*)>(addr::kFnCharacterGetFaction)(ch);
    // Human players only (+0x1a0 == 1): the number may be an AI faction in the next campaign.
    if (FactionNumber(fac) == g_unlimited_movement_id &&
        *reinterpret_cast<const int32_t*>(static_cast<const char*>(fac) + 0x1A0) == 1) {
      cost = 0.0f;
    }
  }
  g_orig_character_debit_mp(ch, sync_army, cost);
}

uint32_t RefillFactionMovement(void* faction) {
  if (!faction) return 0;
  auto** chars = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x1E8);
  const uint32_t count = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x1F4), 4096u);
  auto get_max_mp = GameFn<float (*)(void*)>(addr::kFnCharacterGetMaxMp);
  auto set_mp = GameFn<void (*)(void*, float)>(addr::kFnCharacterSetMp);

  uint32_t done = 0;
  for (uint32_t i = 0; i < count && chars; ++i) {
    void* ch = chars[i];
    if (!ch) continue;
    float max_mp = get_max_mp(ch);
    if (!(max_mp > 0.0f && max_mp < 100000.0f)) max_mp = 150.0f;
    set_mp(ch, max_mp);
    ++done;
  }
  return done;
}

bool HandleMoneyCommand(const mfmtw::qol::ParsedExtraCommand& cmd, char* out_buf) {
  char err[128]{};
  void* faction = FindFactionByNameOrPlayer(cmd.target, err, sizeof(err));
  if (!faction) {
    WriteConsoleOut(out_buf, err);
    return false;
  }

  const int32_t current = *reinterpret_cast<const int32_t*>(static_cast<const char*>(faction) + 0xC68);
  if (cmd.kind == mfmtw::qol::ParsedExtraCommand::Kind::SetMoney) {
    const int64_t target = std::clamp<int64_t>(cmd.amount, -2000000000LL, 2000000000LL);
    ApplyTreasuryDelta(faction, target - static_cast<int64_t>(current));
  } else {
    const int64_t delta = std::clamp<int64_t>(cmd.amount, -2000000000LL, 2000000000LL);
    ApplyTreasuryDelta(faction, delta);
  }

  const int32_t updated = *reinterpret_cast<const int32_t*>(static_cast<const char*>(faction) + 0xC68);
  std::snprintf(out_buf, 4096, "Treasury updated: %d", updated);
  return true;
}

bool HandlePopulationCommand(const mfmtw::qol::ParsedExtraCommand& cmd, char* out_buf) {
  if (!*GamePtr<void*>(addr::kCampaignPtr)) {
    WriteConsoleOut(out_buf, "err: campaign not active");
    return false;
  }
  void* sett = GameFn<void* (*)(const char*)>(addr::kFnLookupSettlement)(cmd.target.c_str());
  if (!sett) {
    WriteConsoleOut(out_buf, "err: settlement not found");
    return false;
  }
  void** vt = *reinterpret_cast<void***>(sett);
  if (!vt) return false;
  const int32_t current = reinterpret_cast<int32_t (*)(void*)>(vt[0x118 / 8])(sett);
  const int32_t new_pop = static_cast<int32_t>(
      std::clamp<int64_t>(static_cast<int64_t>(current) + cmd.amount, 400LL, 2000000000LL));
  GameFn<void (*)(void*, int32_t)>(addr::kFnSetPopulation)(static_cast<char*>(sett) + 0x2130, new_pop);
  RefreshSettlementUi(sett);
  std::snprintf(out_buf, 4096, "Population updated: %d", new_pop);
  return true;
}

bool HandleMaxPopulation(const mfmtw::qol::ParsedExtraCommand& cmd, char* out_buf) {
  char err[128]{};
  void* faction = FindFactionByNameOrPlayer(cmd.target, err, sizeof(err));
  if (!faction) {
    WriteConsoleOut(out_buf, err);
    return false;
  }
  auto** setts = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x218);
  const uint32_t cnt = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x224), 2048u);
  auto set_pop = GameFn<void (*)(void*, int32_t)>(addr::kFnSetPopulation);
  uint32_t boosted = 0;
  for (uint32_t i = 0; i < cnt && setts; ++i) {
    void* sett = setts[i];
    if (!sett) continue;
    void** vt = *reinterpret_cast<void***>(sett);
    if (!vt) continue;
    const int32_t cur = reinterpret_cast<int32_t (*)(void*)>(vt[0x118 / 8])(sett);
    if (cur < 50000) {
      set_pop(static_cast<char*>(sett) + 0x2130, 50000);
      RefreshSettlementUi(sett);
      ++boosted;
    }
  }
  std::snprintf(out_buf, 4096, "Set population to >= 50,000 in %u settlements", boosted);
  return true;
}

bool HandleRemoveUnitCaps(const mfmtw::qol::ParsedExtraCommand& cmd, char* out_buf) {
  char err[128]{};
  void* faction = FindFactionByNameOrPlayer(cmd.target, err, sizeof(err));
  if (!faction) {
    WriteConsoleOut(out_buf, err);
    return false;
  }
  auto** setts = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x218);
  const uint32_t cnt = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x224), 2048u);
  uint32_t touched_setts = 0;
  uint32_t touched_entries = 0;
  for (uint32_t i = 0; i < cnt && setts; ++i) {
    void* sett = setts[i];
    if (!sett) continue;
    auto* pool = static_cast<char*>(sett) + 0x20A8;
    auto* entries = *reinterpret_cast<char* const*>(pool + 0x08);
    const uint32_t n = std::min<uint32_t>(*reinterpret_cast<const uint32_t*>(pool + 0x14), 4096u);
    if (!entries) continue;
    for (uint32_t j = 0; j < n; ++j) {
      *reinterpret_cast<float*>(entries + j * 8u + 4u) = 99.0f;
      ++touched_entries;
    }
    RefreshSettlementUi(sett);
    ++touched_setts;
  }
  std::snprintf(out_buf, 4096,
                "Refilled recruitment pools (99) across %u settlements (%u entries)",
                touched_setts, touched_entries);
  return true;
}

// Completes a settlement's whole queue; returns how many items are left because they cannot be
// completed. The game finishes one item per call, and finishing one can make the next possible.
// Item counts: construction queue +0x480 (count +0x2F0), recruitment queue +0x2D0 (count +0x190).
uint32_t DrainQueue(void* sett, bool recruitment) {
  auto process = GameFn<void (*)(void*)>(recruitment ? addr::kFnSettlementProcessRq
                                                     : addr::kFnSettlementProcessCq);
  const auto* count = reinterpret_cast<const uint32_t*>(static_cast<const char*>(sett) +
                                                        (recruitment ? 0x460u : 0x770u));
  uint32_t last = *count;
  for (int i = 0, stuck = 0; i < 64 && last != 0u && stuck < 3; ++i) {
    process(sett);
    stuck = *count >= last ? stuck + 1 : 0;
    last = *count;
  }
  return last;
}

bool HandleFinishAllQueue(const mfmtw::qol::ParsedExtraCommand& cmd, char* out_buf, bool recruitment) {
  char err[128]{};
  void* faction = FindFactionByNameOrPlayer(cmd.target, err, sizeof(err));
  if (!faction) {
    WriteConsoleOut(out_buf, err);
    return false;
  }
  auto** setts = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x218);
  const uint32_t cnt = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x224), 2048u);
  uint32_t done = 0;
  uint32_t left = 0;
  for (uint32_t i = 0; i < cnt && setts; ++i) {
    void* sett = setts[i];
    if (!sett) continue;
    left += DrainQueue(sett, recruitment);
    RefreshSettlementUi(sett);
    ++done;
  }
  const int n = std::snprintf(out_buf, 4096, "Completed %s queues in %u settlements",
                              recruitment ? "recruitment" : "construction", done);
  if (left > 0 && n > 0) {
    std::snprintf(out_buf + n, 4096u - static_cast<size_t>(n),
                  "; %u queued item(s) cannot be completed (requirements not met)", left);
  }
  return true;
}

// Console history (DEVCON, see 0x1004c22ea): 10-slot ring of malloc'd strings at +0x10, total
// count at +0x60; the stock executor strdup()s every line it is given into slot count%10 before
// running it. Ironcrown commands never reach it with their own text, and the vanilla commands
// they run internally (process_cq ...) would land there instead, so Up-arrow recalled those.
constexpr size_t kDevconHistSlots = 0x10u;
constexpr size_t kDevconHistCount = 0x60u;
constexpr uint32_t kDevconHistLen = 10u;
constexpr size_t kDevconTyped = 0x68u;  // u8: the running line was typed in the console window

void DevconPushHistory(void* devcon, const char* line) {
  if (!devcon || !line || !line[0]) return;
  auto* base = static_cast<uint8_t*>(devcon);
  auto* count = reinterpret_cast<uint32_t*>(base + kDevconHistCount);
  auto** slots = reinterpret_cast<char**>(base + kDevconHistSlots);
  const uint32_t slot = *count % kDevconHistLen;
  std::free(slots[slot]);
  slots[slot] = ::strdup(line);
  ++*count;
}

bool RunVanilla(void* devcon, char* out_buf, const std::string& line) {
  if (out_buf) out_buf[0] = '\0';
  // Run the stock command without leaving it in the history (undo its own push).
  auto* base = static_cast<uint8_t*>(devcon);
  auto* count = devcon ? reinterpret_cast<uint32_t*>(base + kDevconHistCount) : nullptr;
  auto** slots = devcon ? reinterpret_cast<char**>(base + kDevconHistSlots) : nullptr;
  const uint32_t before = count ? *count : 0u;
  const uint32_t slot = before % kDevconHistLen;
  char* saved = (slots && slots[slot]) ? ::strdup(slots[slot]) : nullptr;
  // While the console window runs a typed line it sets +0x68, and the game then refuses every
  // command not meant for players ("command not recognised"): diplomatic_stance, force_diplomacy,
  // capture_settlement, process_rq, toggle_perfect_spy and ai_turn_speed among them. Campaign
  // scripts run with it clear, so our own calls do too.
  const uint8_t typed = devcon ? base[kDevconTyped] : 0u;
  if (devcon) base[kDevconTyped] = 0u;
  const bool ok = g_orig_devcon_execute(devcon, line.c_str(), out_buf) != 0;
  if (devcon) base[kDevconTyped] = typed;
  if (!ok && out_buf && std::strstr(out_buf, "not recognised (use ?")) {
    WriteConsoleOut(out_buf, "err: only available on the campaign map");
  }
  if (count && *count == before + 1u) {
    std::free(slots[slot]);
    slots[slot] = saved;
    *count = before;
  } else {
    std::free(saved);
  }
  return ok;
}

bool HandleSettlementQueues(char* out_buf, const mfmtw::qol::ParsedExtraCommand& cmd) {
  using K = mfmtw::qol::ParsedExtraCommand::Kind;
  if (!*GamePtr<void*>(addr::kCampaignPtr)) {
    WriteConsoleOut(out_buf, "err: campaign not active");
    return false;
  }
  void* sett = GameFn<void* (*)(const char*)>(addr::kFnLookupSettlement)(cmd.target.c_str());
  if (!sett) {
    WriteConsoleOut(out_buf, "err: settlement not found");
    return false;
  }
  uint32_t left = 0;
  if (cmd.kind != K::FinishRecruitment) left += DrainQueue(sett, false);
  if (cmd.kind != K::FinishBuildings) left += DrainQueue(sett, true);
  RefreshSettlementUi(sett);
  const char* verb = cmd.kind == K::FinishRecruitment ? "Recruited"
                     : cmd.kind == K::FinishBuildings ? "Built"
                                                      : "Built and recruited";
  if (left > 0) {
    WriteConsoleOut(out_buf, std::string(verb) + " what was possible in " + cmd.target + "; " +
                                 std::to_string(left) +
                                 " queued item(s) cannot be completed (requirements not met)");
  } else {
    WriteConsoleOut(out_buf, std::string(verb) + " everything queued in " + cmd.target);
  }
  return true;
}

const char* StanceText(const std::string& stance) {
  return stance == "neutral" ? "at peace" : stance == "war" ? "at war" : "allied";
}

// Sets the stance through the game's diplomatic_stance, then reads it back, so the answer says
// what really happened. Both factions must be in this campaign: the game's war code does not check.
bool SetStance(void* devcon, char* out_buf, const std::string& a, const std::string& b,
               const std::string& stance) {
  if (!RunVanilla(devcon, out_buf, "diplomatic_stance " + a + " " + b + " " + stance)) return false;
  void* campaign = *GamePtr<void*>(addr::kCampaignPtr);
  void* fac = GameFn<void* (*)(void*, uint32_t)>(addr::kFnGetFactionByIdx)(
      campaign, static_cast<uint32_t>(LookupFactionIndexByName(a)));
  const int32_t now = GameFn<int32_t (*)(void*, uint32_t)>(addr::kFnFactionGetStance)(
      fac, static_cast<uint32_t>(LookupFactionIndexByName(b)));
  const bool changed = stance == "allied" ? now == 0 : stance == "war" ? now == 600
                                                                       : now > 0 && now < 600;
  if (!changed) {
    WriteConsoleOut(out_buf, "err: the game refused; " + a + " and " + b + " are not " +
                                 StanceText(stance));
  }
  return changed;
}

bool HandleDiplomacy(void* devcon, char* out_buf, const mfmtw::qol::ParsedExtraCommand& cmd) {
  if (!*GamePtr<void*>(addr::kCampaignPtr)) {
    WriteConsoleOut(out_buf, "err: campaign not active");
    return false;
  }
  const std::string other = cmd.target2.empty() ? LookupPlayerFactionName() : cmd.target2;
  for (const std::string& name : {cmd.target, other}) {
    if (!IsFactionInCampaign(LookupFactionIndexByName(name))) {
      WriteConsoleOut(out_buf, "err: faction '" + name + "' is not in this campaign (see list_factions)");
      return false;
    }
  }
  if (LookupFactionIndexByName(cmd.target) == LookupFactionIndexByName(other)) {
    WriteConsoleOut(out_buf, "err: name two different factions");
    return false;
  }
  if (!SetStance(devcon, out_buf, cmd.target, other, cmd.stance)) return false;
  WriteConsoleOut(out_buf, cmd.target + " and " + other + " are now " + StanceText(cmd.stance));
  return true;
}

bool HandleStanceAll(void* devcon, char* out_buf, const mfmtw::qol::ParsedExtraCommand& cmd) {
  if (!*GamePtr<void*>(addr::kCampaignPtr) || mfmtw::qol::FactionNames().empty()) {
    WriteConsoleOut(out_buf, "err: campaign not active or factions unknown");
    return false;
  }
  const std::string self = cmd.target.empty() ? LookupPlayerFactionName() : cmd.target;
  const int32_t self_idx = LookupFactionIndexByName(self);
  if (!IsFactionInCampaign(self_idx)) {
    WriteConsoleOut(out_buf, "err: faction '" + self + "' is not in this campaign (see list_factions)");
    return false;
  }
  uint32_t done = 0;
  std::string failed;
  for (const std::string& n : mfmtw::qol::FactionNames()) {
    const int32_t idx = LookupFactionIndexByName(n);
    if (idx == self_idx || !IsFactionInCampaign(idx)) continue;
    if (SetStance(devcon, out_buf, self, n, cmd.stance)) ++done;
    else failed += " " + n;
  }
  WriteConsoleOut(out_buf, self + " is now " + StanceText(cmd.stance) + " with " +
                               std::to_string(done) + " factions" +
                               (failed.empty() ? "" : "; refused by the game:" + failed));
  return done > 0;
}

// What a forwarded stock command did. The game itself says nothing when these succeed.
std::string ForwardedReply(const std::string& vanilla) {
  if (vanilla == "toggle_fow") {
    return *GamePtr<uint8_t>(addr::kFogOfWarOn) ? "Fog of war is on" : "Fog of war is off: the whole map is visible";
  }
  if (vanilla == "toggle_perfect_spy") {
    return *GamePtr<uint8_t>(addr::kPerfectSpyOn) ? "Perfect spying is on for everyone" : "Perfect spying is off";
  }
  const size_t arg = vanilla.find(' ');
  const std::string rest = arg == std::string::npos ? std::string() : vanilla.substr(arg + 1);
  if (vanilla.rfind("ai_turn_speed", 0) == 0) return "AI turns run up to " + rest + "x faster";
  if (vanilla.rfind("capture_settlement", 0) == 0) return rest + " is now yours";
  return {};
}

bool HandleListFactions(char* out_buf) {
  if (mfmtw::qol::FactionNames().empty()) {
    WriteConsoleOut(out_buf, "err: factions unknown (no descr_sm_factions.txt)");
    return false;
  }
  const std::string player = LookupPlayerFactionName();
  const bool campaign_active = *GamePtr<void*>(addr::kCampaignPtr) != nullptr;
  std::string line = "Factions:";
  for (const std::string& n : mfmtw::qol::FactionNames()) {
    if (campaign_active && !IsFactionInCampaign(LookupFactionIndexByName(n))) continue;
    line += " " + n + (n == player ? " (you)" : "");
  }
  WriteConsoleOut(out_buf, line);
  return true;
}

uint8_t HookedDevconExecuteCommand(void* devcon, const char* cmdline, char* out_buf) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode && !cfg.expanded_console && !cfg.garrisons) {
    return g_orig_devcon_execute(devcon, cmdline, out_buf);
  }

  const std::string line = cmdline ? cmdline : "";

  if (cfg.m2ex_mode) {
    std::string m2ex_msg;
    if (TryHandleM2exConsoleCommand(line, &m2ex_msg)) {
      if (out_buf) out_buf[0] = '\0';
      DevconPushHistory(devcon, cmdline);
      WriteConsoleOut(out_buf, m2ex_msg);
      mfmtw::qol::DiagLog("console", "m2ex cmd='%s' out='%s'", line.c_str(),
                          out_buf ? out_buf : "");
      const bool interactive =
          devcon != nullptr &&
          (*reinterpret_cast<const uint8_t*>(static_cast<const char*>(devcon) + 0x68) != 0);
      if (interactive && out_buf && out_buf[0] != '\0') {
        return 0u;
      }
      return 1u;
    }
  }

  if (!cfg.expanded_console && !cfg.garrisons) {
    return g_orig_devcon_execute(devcon, cmdline, out_buf);
  }

  EnsureFactionNamesLoaded();

  const auto parsed = mfmtw::qol::ParseExtraConsoleCommand(line);
  using K = mfmtw::qol::ParsedExtraCommand::Kind;
  const bool garrison_cmd = (parsed.kind == K::GarrisonInfo) && cfg.garrisons;
  if (parsed.kind == K::None || (!garrison_cmd && !cfg.expanded_console)) {
    return g_orig_devcon_execute(devcon, cmdline, out_buf);
  }

  if (!garrison_cmd && *GamePtr<int32_t>(addr::kHotseatActive) != 0 &&
      *GamePtr<uint8_t>(addr::kHotseatRestrict) != 0) {
    return g_orig_devcon_execute(devcon, cmdline, out_buf);
  }

  if (out_buf) out_buf[0] = '\0';
  DevconPushHistory(devcon, cmdline);
  bool ok = false;
  if (!parsed.valid) {
    WriteConsoleOut(out_buf, parsed.error);
  } else {
    switch (parsed.kind) {
      case K::Help: {
        std::string text;
        for (const std::string& l : mfmtw::qol::ExtraHelpLines()) {
          if (!text.empty()) text.push_back('\n');
          text += l;
        }
        WriteConsoleOut(out_buf, text);
        ok = true;
        break;
      }
      case K::AddMoney:
      case K::SetMoney:
        ok = HandleMoneyCommand(parsed, out_buf);
        break;
      case K::AddPopulation:
        ok = HandlePopulationCommand(parsed, out_buf);
        break;
      case K::RemoveUnitCaps:
        ok = HandleRemoveUnitCaps(parsed, out_buf);
        break;
      case K::FinishAllBuildings:
        ok = HandleFinishAllQueue(parsed, out_buf, false);
        break;
      case K::FinishAllRecruitment:
        ok = HandleFinishAllQueue(parsed, out_buf, true);
        break;
      case K::RefillMp: {
        char err[128]{};
        if (void* fac = FindFactionByNameOrPlayer(parsed.target, err, sizeof(err))) {
          const uint32_t done = RefillFactionMovement(fac);
          std::snprintf(out_buf, 4096, "Refilled movement points for %u characters", done);
          ok = true;
        } else {
          WriteConsoleOut(out_buf, err);
        }
        break;
      }
      case K::UnlimitedMovement:
        if (parsed.target == "off") {
          g_unlimited_movement_id = -1;
          WriteConsoleOut(out_buf, "Unlimited movement is off.");
          ok = true;
        } else {
          char err[128]{};
          if (void* fac = FindFactionByNameOrPlayer({}, err, sizeof(err))) {
            RefillFactionMovement(fac);
            g_unlimited_movement_id = FactionNumber(fac);
            WriteConsoleOut(out_buf, "Unlimited movement is on for your faction.");
            ok = true;
          } else {
            WriteConsoleOut(out_buf, err);
          }
        }
        break;
      case K::MovementStatus: {
        void* player = LookupPlayerFaction();
        WriteConsoleOut(out_buf,
                        (player && FactionNumber(player) == g_unlimited_movement_id)
                            ? "Unlimited movement is on."
                            : "Unlimited movement is off.");
        ok = true;
        break;
      }
      case K::MaxPopulation:
        ok = HandleMaxPopulation(parsed, out_buf);
        break;
      case K::FinishBuildings:
      case K::FinishRecruitment:
      case K::FinishQueues:
        ok = HandleSettlementQueues(out_buf, parsed);
        break;
      case K::Diplomacy:
        ok = HandleDiplomacy(devcon, out_buf, parsed);
        break;
      case K::StanceAll:
        ok = HandleStanceAll(devcon, out_buf, parsed);
        break;
      case K::Yesman:
        ok = RunVanilla(devcon, out_buf, parsed.vanilla);
        if (ok) {
          WriteConsoleOut(out_buf, parsed.vanilla == "force_diplomacy off"
                                       ? "Yesman off: the AI judges your offers again"
                                       : "Yesman on: the AI accepts every offer you make");
        }
        break;
      case K::ForwardVanilla:
        ok = RunVanilla(devcon, out_buf, parsed.vanilla);
        if (ok) WriteConsoleOut(out_buf, ForwardedReply(parsed.vanilla));
        break;
      case K::Tdebug:
        WriteConsoleOut(out_buf, SetTdebug(parsed.target));
        ok = true;
        break;
      case K::ListFactions:
        ok = HandleListFactions(out_buf);
        break;
      case K::GarrisonInfo: {
        const std::string info = HandleGarrisonInfo(parsed.target);
        WriteConsoleOut(out_buf, info);
        ok = info.rfind("err:", 0) != 0;
        break;
      }
      case K::None:
        break;
    }
  }

  mfmtw::qol::DiagLog("console", "cmd='%s' ok=%d out='%s'", line.c_str(), int(ok),
                      out_buf ? out_buf : "");

  const bool interactive =
      devcon != nullptr &&
      (*reinterpret_cast<const uint8_t*>(static_cast<const char*>(devcon) + 0x68) != 0);
  if (interactive && out_buf && out_buf[0] != '\0') {
    return 0u;  // UI_CONSOLE displays out_buf only when execute_command returns false.
  }
  return ok ? 1u : 0u;
}

}  // namespace

void* LookupPlayerFaction() {
  void* pmgr = *GamePtr<void*>(addr::kPlayerFactionMgrPtr);
  if (!pmgr) return nullptr;
  return GameFn<void* (*)(void*)>(addr::kFnGetPlayerFaction)(pmgr);
}

void* FindFactionByNameOrPlayer(const std::string& faction_name, char* err_out, size_t err_cap) {
  auto set_err = [&](const char* msg) {
    if (err_out && err_cap > 0) std::snprintf(err_out, err_cap, "%s", msg);
  };
  void* pmgr = *GamePtr<void*>(addr::kPlayerFactionMgrPtr);
  void* campaign = *GamePtr<void*>(addr::kCampaignPtr);
  if (!pmgr || !campaign) {
    set_err("err: campaign not active");
    return nullptr;
  }

  int32_t fidx = -1;
  if (faction_name.empty()) {
    fidx = static_cast<int32_t>(
        GameFn<uint32_t (*)(void*)>(addr::kFnGetPlayerFactionIdx)(pmgr));
  } else {
    fidx = LookupFactionIndexByName(faction_name);
    if (fidx < 0) {
      set_err("err: faction not found");
      return nullptr;
    }
  }

  void* fac = GameFn<void* (*)(void*, uint32_t)>(addr::kFnGetFactionByIdx)(
      campaign, static_cast<uint32_t>(fidx));
  if (!fac) {
    set_err("err: faction not found");
    return nullptr;
  }
  return fac;
}

// ============================================================================
// 5. No Heavy Fog in Battles (WEATHER_DB::SelectPattern) & Base Game Unlock All Factions
// ============================================================================

const char* ReadLibcxxSmallString(const uint8_t* str_obj) {
  if (!str_obj) return nullptr;
  if ((str_obj[0] & 1u) == 0u) {
    return reinterpret_cast<const char*>(str_obj + 1);
  }
  return *reinterpret_cast<const char* const*>(str_obj + 0x10);
}

const char* LookupWeatherPatternName(const void* db, const void* pat) {
  if (!db || !pat) return nullptr;
  const auto* base = static_cast<const uint8_t*>(db);
  const uint32_t num_buckets = *reinterpret_cast<const uint32_t*>(base + 0x18);
  const auto* buckets = *reinterpret_cast<const uint8_t* const*>(base + 0x20);
  if (!buckets || num_buckets == 0u || num_buckets > 4096u) return nullptr;
  for (uint32_t b = 0; b < num_buckets; ++b) {
    const uint8_t* bucket = buckets + static_cast<size_t>(b) * 24u;
    const auto* begin = *reinterpret_cast<const uint8_t* const*>(bucket + 0);
    const auto* end = *reinterpret_cast<const uint8_t* const*>(bucket + 8);
    if (!begin || !end || end < begin) continue;
    const size_t bytes = static_cast<size_t>(end - begin);
    if (bytes % 0x20u != 0u || bytes > 0x20u * 4096u) continue;
    for (const uint8_t* e = begin; e < end; e += 0x20u) {
      if (*reinterpret_cast<const void* const*>(e + 0x18) == pat) {
        return ReadLibcxxSmallString(e);
      }
    }
  }
  return nullptr;
}

void* FindFallbackClearWeather(const void* db) {
  if (!db) return nullptr;
  const auto* base = static_cast<const uint8_t*>(db);
  const uint32_t num_buckets = *reinterpret_cast<const uint32_t*>(base + 0x18);
  const auto* buckets = *reinterpret_cast<const uint8_t* const*>(base + 0x20);
  if (!buckets || num_buckets == 0u || num_buckets > 4096u) return nullptr;
  void* any_non_heavy = nullptr;
  for (uint32_t b = 0; b < num_buckets; ++b) {
    const uint8_t* bucket = buckets + static_cast<size_t>(b) * 24u;
    const auto* begin = *reinterpret_cast<const uint8_t* const*>(bucket + 0);
    const auto* end = *reinterpret_cast<const uint8_t* const*>(bucket + 8);
    if (!begin || !end || end < begin) continue;
    const size_t bytes = static_cast<size_t>(end - begin);
    if (bytes % 0x20u != 0u || bytes > 0x20u * 4096u) continue;
    for (const uint8_t* e = begin; e < end; e += 0x20u) {
      const char* name = ReadLibcxxSmallString(e);
      void* pat = *reinterpret_cast<void* const*>(e + 0x18);
      if (!pat || !name) continue;
      if (std::strcmp(name, "clear") == 0) return pat;
      if (!any_non_heavy && !mfmtw::qol::IsHeavyFogWeatherName(name)) {
        any_non_heavy = pat;
      }
    }
  }
  return any_non_heavy;
}

void* HookedWeatherSelectPattern(void* db, uint32_t season, uint32_t climate, void* rng) {
  void* picked = g_orig_weather_select_pattern(db, season, climate, rng);
  if (!mfmtw::qol::GetConfig().no_heavy_fog || !db || !picked) return picked;

  const char* picked_name = LookupWeatherPatternName(db, picked);
  if (!mfmtw::qol::IsHeavyFogWeatherName(picked_name)) return picked;

  // Re-roll proportionally among all non-heavy-fog patterns in the same (season, climate) bucket.
  const auto* base = static_cast<const uint8_t*>(db);
  if (season < 8u && climate < 64u) {
    const auto* season_table =
        *reinterpret_cast<const uint8_t* const*>(base + 0x30u + static_cast<size_t>(season) * 0x10u);
    if (season_table) {
      const uint8_t* bucket = season_table + static_cast<size_t>(climate) * 0x10u;
      const auto* entries = *reinterpret_cast<const uint8_t* const*>(bucket + 0);
      const uint32_t count = *reinterpret_cast<const uint32_t*>(bucket + 0x0cu);
      if (entries && count > 0u && count <= 256u) {
        float total_w = 0.0f;
        void* first_valid = nullptr;
        for (uint32_t i = 0; i < count; ++i) {
          void* cand = *reinterpret_cast<void* const*>(entries + static_cast<size_t>(i) * 0x10u);
          const float w =
              *reinterpret_cast<const float*>(entries + static_cast<size_t>(i) * 0x10u + 8u);
          if (!cand) continue;
          const char* cname = LookupWeatherPatternName(db, cand);
          if (mfmtw::qol::IsHeavyFogWeatherName(cname)) continue;
          if (!first_valid) first_valid = cand;
          if (w > 0.0f) total_w += w;
        }
        if (total_w > 0.0f) {
          g_weather_reroll_state = g_weather_reroll_state * 1664525u + 1013904223u +
                                   season * 31u + climate * 17u;
          const float u = static_cast<float>(g_weather_reroll_state >> 8) *
                          (1.0f / 16777216.0f);
          const float target = u * total_w;
          float acc = 0.0f;
          for (uint32_t i = 0; i < count; ++i) {
            void* cand = *reinterpret_cast<void* const*>(entries + static_cast<size_t>(i) * 0x10u);
            const float w =
                *reinterpret_cast<const float*>(entries + static_cast<size_t>(i) * 0x10u + 8u);
            if (!cand || !(w > 0.0f)) continue;
            const char* cname = LookupWeatherPatternName(db, cand);
            if (mfmtw::qol::IsHeavyFogWeatherName(cname)) continue;
            acc += w;
            if (target <= acc) {
              mfmtw::qol::DiagLog("weather", "no_heavy_fog: replaced '%s' with '%s' (s=%u c=%u)",
                                  picked_name ? picked_name : "?", cname ? cname : "?",
                                  season, climate);
              return cand;
            }
          }
        }
        if (first_valid) {
          const char* cname = LookupWeatherPatternName(db, first_valid);
          mfmtw::qol::DiagLog("weather", "no_heavy_fog: replaced '%s' with '%s' (s=%u c=%u)",
                              picked_name ? picked_name : "?", cname ? cname : "?",
                              season, climate);
          return first_valid;
        }
      }
    }
  }

  if (void* fallback = FindFallbackClearWeather(db)) {
    const char* fname = LookupWeatherPatternName(db, fallback);
    mfmtw::qol::DiagLog("weather", "no_heavy_fog: replaced '%s' with fallback '%s'",
                        picked_name ? picked_name : "?", fname ? fname : "?");
    return fallback;
  }
  return picked;
}

uint8_t HookedFeralPrefsGetBool(void* prefs, void* key_nstring) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (cfg.m2ex_mode && cfg.unlock_all_factions) {
    const uint64_t ret_va = static_cast<uint64_t>(
        reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide());
    if (ret_va == addr::kRetWorldInfoUnlockAllFactions ||
        ret_va == addr::kRetCampaignPreviewUnlockAllFactions) {
      return 1u;
    }
  }
  return g_orig_feral_prefs_get_bool(prefs, key_nstring);
}

HookStats InstallCampaignUiHooks() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  const auto& cfg = mfmtw::qol::GetConfig();

  if (cfg.health_bars || cfg.unit_kill_counts || cfg.garrisons) {
    static constexpr uint8_t kPreUnitCardDraw[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x28};
    record(InstallDetour(addr::kFnUiUnitCardDraw, 17, kPreUnitCardDraw, sizeof(kPreUnitCardDraw),
                         reinterpret_cast<void*>(&HookedUiUnitCardDraw),
                         reinterpret_cast<void**>(&g_orig_ui_unit_card_draw),
                         "UI_UNIT_CARD::Draw"));
  }

  if (cfg.owned_territory_vision) {
    static constexpr uint8_t kPreVisXY[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53,
        0x50, 0x89, 0xd3, 0x41, 0x89, 0xf6, 0x49, 0x89, 0xff};
    record(InstallDetour(addr::kFnGetTileVisibilityXY, 18, kPreVisXY, sizeof(kPreVisXY),
                         reinterpret_cast<void*>(&HookedGetTileVisibilityXY),
                         reinterpret_cast<void**>(&g_orig_get_tile_vis_xy),
                         "FOW_GRID::GetTileVisibility_XY"));

    static constexpr uint8_t kPreVisCoord[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x50, 0x48, 0x89, 0xf3, 0x49, 0x89, 0xff};
    record(InstallDetour(addr::kFnGetTileVisibilityCoord, 16, kPreVisCoord, sizeof(kPreVisCoord),
                         reinterpret_cast<void*>(&HookedGetTileVisibilityCoord),
                         reinterpret_cast<void**>(&g_orig_get_tile_vis_coord),
                         "FOW_GRID::GetTileVisibility_Coord"));
  }

  if ((cfg.m2ex_mode && cfg.extended_limits) || (cfg.m2ex_mode && cfg.universal_armour)) {
    static constexpr uint8_t kPreParseEdu[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xc8, 0x02, 0x00, 0x00};
    record(InstallDetour(addr::kFnParseEduEntry, 20, kPreParseEdu, sizeof(kPreParseEdu),
                         reinterpret_cast<void*>(&HookedParseEduEntry),
                         reinterpret_cast<void**>(&g_orig_parse_edu_entry),
                         "UNIT_DESCRIPTION::Parse"));
  }

  if (cfg.m2ex_mode && cfg.pop_on_disband) {
    static constexpr uint8_t kPreDisband[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89, 0xfb, 0x48, 0x8b, 0x3f, 0x48, 0x85, 0xff};
    record(InstallDetour(addr::kFnUiDisbandUnit, 15, kPreDisband, sizeof(kPreDisband),
                         reinterpret_cast<void*>(&HookedUiDisbandUnit),
                         reinterpret_cast<void**>(&g_orig_ui_disband_unit),
                         "UI_DisbandUnit"));
  }

  if (cfg.m2ex_mode || cfg.expanded_console || cfg.garrisons) {
    static constexpr uint8_t kPreDevconExec[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x49, 0x89, 0xd5};
    record(InstallDetour(addr::kFnDevconExecuteCommand, 17, kPreDevconExec, sizeof(kPreDevconExec),
                         reinterpret_cast<void*>(&HookedDevconExecuteCommand),
                         reinterpret_cast<void**>(&g_orig_devcon_execute),
                         "DEVCON::execute_command"));
  }

  if (cfg.expanded_console) {
    static constexpr uint8_t kPreDebitMp[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53,
        0x50, 0x80, 0xbf, 0x29, 0x01, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnCharacterDebitMp, 17, kPreDebitMp, sizeof(kPreDebitMp),
                         reinterpret_cast<void*>(&HookedCharacterDebitMp),
                         reinterpret_cast<void**>(&g_orig_character_debit_mp),
                         "CHARACTER::DebitMp"));
  }

  if (cfg.no_adoption_offers) {
    // Both sites are reached only for the human player's faction (faction+0x1a0 == 1), so AI
    // factions still adopt. Nothing is created, so there is no pending offer to answer or save.
    // Turn start (0x100203620): the marriage half runs as usual, then `je 0x1002036c3` would
    // enter the adoption half (event 0x4e); falling through instead reaches the epilogue.
    static constexpr uint8_t kOldAdoptGate[7] = {0x48, 0x83, 0x7b, 0x08, 0x00, 0x74, 0x57};
    static constexpr uint8_t kNewAdoptGate[7] = {0x48, 0x83, 0x7b, 0x08, 0x00, 0x90, 0x90};
    record(PatchBytes(0x100203665ULL, kOldAdoptGate, kNewAdoptGate, 7u, "FamilyOffers_no_adoption"));
    // Man of the Hour (0x10020a2d0, event 0x4d): return at once, the captain stays a captain.
    // Both callers ignore the result.
    static constexpr uint8_t kOldManOfHour[4] = {0x55, 0x48, 0x89, 0xe5};
    static constexpr uint8_t kNewManOfHour[4] = {0xc3, 0x90, 0x90, 0x90};
    record(PatchBytes(0x10020a2d0ULL, kOldManOfHour, kNewManOfHour, 4u, "ManOfTheHour_no_offer"));
  }

  if (cfg.no_heavy_fog) {
    static constexpr uint8_t kPreWeatherSelect[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48,
        0x83, 0xec, 0x10, 0x89, 0xf0, 0x48, 0xc1, 0xe0, 0x04};
    record(InstallDetour(addr::kFnWeatherSelectPattern, 17, kPreWeatherSelect,
                         sizeof(kPreWeatherSelect),
                         reinterpret_cast<void*>(&HookedWeatherSelectPattern),
                         reinterpret_cast<void**>(&g_orig_weather_select_pattern),
                         "WEATHER_DB::SelectPattern_no_heavy_fog"));
  }

  if (cfg.m2ex_mode && cfg.unlock_all_factions) {
    static constexpr uint8_t kPreFeralPrefsGetBool[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48,
        0x83, 0xec, 0x40, 0x48, 0x89, 0xf3, 0x49, 0x89, 0xfe};
    record(InstallDetour(addr::kFnFeralPrefsGetBool, 17, kPreFeralPrefsGetBool,
                         sizeof(kPreFeralPrefsGetBool),
                         reinterpret_cast<void*>(&HookedFeralPrefsGetBool),
                         reinterpret_cast<void**>(&g_orig_feral_prefs_get_bool),
                         "FeralPrefs::GetBool_unlock_all_factions"));

    // Campaign loader unlock loop (0x100bef7fe): load unlockable mask (-0x118(%rbp)) into %edx
    // instead of unlocked mask (-0x90(%rbp)) so every unlockable base-game faction is playable
    // while nonplayable factions (Rebels, Papal States, Mongols, Timurids) stay locked.
    static constexpr uint8_t kOldUnlockMask[6] = {0x8b, 0x95, 0x70, 0xff, 0xff, 0xff};
    static constexpr uint8_t kNewUnlockMask[6] = {0x8b, 0x95, 0xe8, 0xfe, 0xff, 0xff};
    record(PatchBytes(addr::kPatchCampaignLoaderUnlockMask, kOldUnlockMask, kNewUnlockMask,
                      sizeof(kOldUnlockMask), "CampaignLoader_unlock_all_factions"));
  }

  return stats;
}

}  // namespace mfmtw::feral
