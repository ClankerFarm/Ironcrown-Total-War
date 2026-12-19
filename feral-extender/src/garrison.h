#pragma once
// Automatic settlement garrisons (Extra -> Automatic Garrisons).
//
// Modelled on later Total War games: a settlement keeps defenders it never
// had to recruit or pay for. Their number follows the settlement's
// core building tier (its level and walls; castles field more), and their
// quality follows its military buildings, read from the game's own
// `capabilities <settlement>` list, so any mod and faction gets fitting units.
//
// The engine side (qol_console_hook.cpp) runs at every faction's turn start,
// so it works in existing saves. Everything here is SDL- and runtime-free so
// it is unit tested (tests/qol_features_test.cpp).

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace mfmtw::garrison {

enum class Role : uint8_t { Melee, Missile, Cavalry, Skip };

struct UnitInfo {
  Role role = Role::Melee;
  int cost = 0;    // recruitment cost (stat_cost), the quality measure
  int upkeep = 0;  // per turn (stat_cost)
};

// export_descr_unit.txt -> unit type (lower case) -> role and cost.
std::map<std::string, UnitInfo> ParseUnits(const std::string& edu);

// The `levels ...` of a building chain in export_descr_buildings.txt.
std::vector<std::string> ParseBuildingLevels(const std::string& edb, const std::string& chain);

struct BuildingRecruit {
  std::string unit;                  // lower-case EDU type name
  std::vector<std::string> factions; // lower-case faction names from `requires factions { ... }` (empty = any)
};
std::map<std::string, std::vector<BuildingRecruit>> ParseBuildingRecruits(const std::string& edb);

// Defenders for a settlement of this core building tier (0: none yet,
// 1-5: the chain's levels).
int GarrisonSize(int tier, bool castle);

// Upkeep per turn of a planned garrison (units the mod does not describe: 0).
int PlanUpkeep(const std::vector<std::pair<std::string, int>>& plan,
               const std::map<std::string, UnitInfo>& units);

// Which units, how many of each: about 30 % missile, cavalry in larger
// garrisons, the rest melee; within a role the best two (by cost) alternate.
std::vector<std::pair<std::string, int>> PlanGarrison(
    int tier, bool castle, const std::vector<std::string>& available,
    const std::map<std::string, UnitInfo>& units);

// Share of a unit's full strength regained in one turn (0 = none).
struct ReplenishRates {
  double field = 0.08;  // friendly territory, on the move
  double camp = 0.15;   // friendly territory, (almost) no movement this turn
  double city = 0.20;   // inside a settlement or fort, and settlement garrisons
};
ReplenishRates RatesForLevel(int level);  // 0 off, 1 slow, 2 normal, 3 fast

// Soldiers to add to a unit of `current` / `full` at `rate`: at least one,
// never past full, none for an empty (destroyed) unit.
int SoldiersToAdd(int current, int full, double rate);


}  // namespace mfmtw::garrison
