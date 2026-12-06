#pragma once
#include <map>
#include <string>
#include <vector>

#include "garrison.h"

namespace mfmtw::garrison {

// The mod's data the engine-side garrison and replenishment code needs,
// loaded once from MFMTW_MOD_DIR (the launcher sets it).
struct ModData {
  std::vector<std::string> city_levels;    // core_building levels
  std::vector<std::string> castle_levels;  // core_castle_building levels
  std::map<std::string, UnitInfo> units;   // export_descr_unit.txt
  std::map<std::string, std::vector<BuildingRecruit>> building_recruits;
  bool loaded = false;
};
const ModData& Data();

}  // namespace mfmtw::garrison
