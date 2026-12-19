#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace mfmtw::qol {

struct M2exConfig {
  bool easy_nightfight = false;
  bool easy_nightfight_set = false;
  bool armour_upgrade_gating_universal = true;
  bool armour_upgrade_gating_set = false;
  bool population_on_disband = false;
  bool population_on_disband_set = false;
  bool population_on_recruit = false;
  bool population_normalise = false;
  float camera_min_height = 0.1f;
  float camera_max_height = 100.0f;
  float min_rightclick_drag = 25.0f;
  int unit_replenish_rate = 0;
  float unit_replenish_cost = 0.0f;
  bool siege_surrender = false;
  float siege_surrender_odds = 4.0f;
  float siege_surrender_odds_certain = 10.0f;
  float siege_surrender_max_chance = 0.8f;
  int siege_surrender_relief_radius = 10;
  float siege_surrender_wall_bonus = 0.5f;
  float battle_time_multiplier = 1.0f;
  float rolloff_factor = 0.25f;
  float stratmap_rolloff_factor = 0.4f;
  float doppler_factor = 0.3f;
  bool loaded_from_data = false;
  bool difficulty_loaded = false;
};

struct DifficultyModifiers {
  float fatigue = 1.0f;
  int morale = 0;
};

const M2exConfig& GetM2exConfig();
void SetM2exConfigForTest(const M2exConfig& cfg);

void ParseDescrEx(const std::string& text, M2exConfig* out);
void ParseDescrCapsEx(const std::string& text, M2exConfig* out);
void ParseDescrDifficulty(
    const std::string& text,
    std::vector<std::pair<std::string, DifficultyModifiers>>* out);

void LoadM2exConfig(const std::function<bool(const char*, std::string*)>& read_text);

// ---------------------------------------------------------------------------
// FeralEx caps/config: descr_difficulty + pure helpers used by hooks_feralex_caps.cpp
// and hooks_garrison.cpp. Everything here is free of binary/engine headers so the
// host unit test (qol_features_test) can exercise it.
// ---------------------------------------------------------------------------

// Parsed descr_difficulty.txt entries (empty when the file is absent).
const std::vector<std::pair<std::string, DifficultyModifiers>>& GetDifficultyModifiers();
void SetDifficultyModifiersForTest(std::vector<std::pair<std::string, DifficultyModifiers>> mods);

// Feral 1.1.2 has four battle difficulties (index 0..3 = easy, medium, hard, very_hard,
// the [0.75, 0.90, 1.00, 1.30] fatigue table at 0x101b83b80). M2EX's names are easy,
// normal, hard and very_hard ("medium" accepted as an alias of "normal"). Returns the
// M2EX entry for that index, or false when descr_difficulty has no such entry.
bool LookupBattleDifficulty(int feral_index, DifficultyModifiers* out);

// Vanilla Feral player fatigue scale for a battle difficulty index (1.0 outside 0..3).
float VanillaBattleFatigue(int feral_index);

// Effective player fatigue scale: descr_difficulty fatigue_modifier when present,
// otherwise vanilla. Always finite and within [0, 10].
float EffectiveBattleFatigue(int feral_index);

// Effective player morale bonus for Feral battle difficulty tier 0..3
// (easy=10, normal=6, hard=2, very_hard=0 by default, overridden by descr_difficulty.txt).
// Returns 0 for diff_idx < 0 || diff_idx > 3.
int32_t EffectiveBattleMorale(int32_t diff_idx);

// Live runtime override for battle_time_multiplier (clamped to [0.0f, 10.0f]).
void SetRuntimeBattleTimeMultiplier(float v);
float EffectiveBattleTimeMultiplier();

// Called (if set) at the end of LoadM2exConfig so engine modules can re-apply
// data-driven tables (fatigue table, etc.).
void SetM2exConfigLoadedHook(void (*fn)());

// unit_replenish_cost: price of `men` replacement soldiers for a unit whose EDU recruit
// cost is `recruit_cost` and full strength `full_soldiers` (a settlement charges
// recruit_cost / full_soldiers per man to retrain). cost_factor 0 = free. When `money`
// cannot pay for all of them, only the affordable men are granted. Returns the men
// granted and writes the (ceil-rounded) price to *out_cost.
int M2exAffordableReplenish(int men, int full_soldiers, int recruit_cost, float cost_factor,
                            int64_t money, int64_t* out_cost);

// battle_time_multiplier: advances the battle clock (milliseconds) by one 100 ms engine
// tick scaled by `multiplier`, carrying the fractional remainder in *frac_ms.
uint32_t AdvanceBattleClockMs(uint32_t current_ms, float multiplier, double* frac_ms);

}  // namespace mfmtw::qol
