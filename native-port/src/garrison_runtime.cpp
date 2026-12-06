// Automatic garrisons and replenishment: the mod data they need, read from
// the mod folder (MFMTW_MOD_DIR). The engine-side logic is in
// qol_console_hook.cpp; the pure logic in garrison.cpp.
#include "garrison_runtime.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace mfmtw::garrison {

namespace fs = std::filesystem;

namespace {

std::string ReadFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return {};
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

}  // namespace

const ModData& Data() {
  static std::once_flag once;
  static ModData data;
  std::call_once(once, [] {
    const char* mod = std::getenv("MFMTW_MOD_DIR");
    if (!mod || !*mod) {
      std::fprintf(stderr, "garrison: MFMTW_MOD_DIR not set; garrisons and replenishment off\n");
      return;
    }
    const fs::path dir = fs::path(mod) / "data";
    const std::string edb = ReadFile(dir / "export_descr_buildings.txt");
    data.city_levels = ParseBuildingLevels(edb, "core_building");
    data.castle_levels = ParseBuildingLevels(edb, "core_castle_building");
    data.building_recruits = ParseBuildingRecruits(edb);
    data.units = ParseUnits(ReadFile(dir / "export_descr_unit.txt"));
    data.loaded = !data.units.empty() && !data.city_levels.empty();
    std::fprintf(stderr,
                 "garrison: %zu+%zu core levels, %zu unit types, %zu building recruit rules, loaded=%s from %s\n",
                 data.city_levels.size(), data.castle_levels.size(),
                 data.units.size(), data.building_recruits.size(),
                 data.loaded ? "yes" : "no", dir.c_str());
  });
  return data;
}

}  // namespace mfmtw::garrison
