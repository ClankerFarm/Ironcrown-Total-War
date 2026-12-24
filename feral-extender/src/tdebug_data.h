#pragma once
// Text-file side of the `tdebug` console command: which models, meshes and textures belong to a
// unit, mount or campaign character. No engine access, so it is unit tested without the game.

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace mfmtw::tdebug {

struct UnitDef {
  std::string category, unit_class, soldier, mount, engine;
  std::vector<std::string> officers;
  std::vector<std::string> armour_models;  // armour_ug_models: index = armour upgrade
};

struct Texture {
  std::string faction, diffuse;
};

struct ModelDef {
  std::vector<std::string> meshes;  // one per level of detail, nearest first
  std::vector<Texture> textures;    // battle: main texture per faction; map: skin per faction
};

// All keys are lower case.
struct ModelData {
  std::map<std::string, UnitDef> units;           // export_descr_unit.txt
  std::map<std::string, ModelDef> battle_models;  // unit_models/battle_models.modeldb
  std::map<std::string, ModelDef> strat_models;   // descr_model_strat.txt
  std::map<std::string, std::string> mount_models;  // descr_mount.txt: mount type -> battle model
  std::map<std::string, std::string> cultures;      // descr_sm_factions.txt: faction -> culture
  // descr_character.txt: {character type, faction} -> strat_model per rank.
  std::map<std::pair<std::string, std::string>, std::vector<std::string>> characters;
};

std::map<std::string, UnitDef> ParseUnits(const std::string& text);
std::map<std::string, ModelDef> ParseBattleModels(const std::string& text);
std::map<std::string, ModelDef> ParseStratModels(const std::string& text);
std::map<std::string, std::string> ParseMounts(const std::string& text);
std::map<std::string, std::string> ParseCultures(const std::string& text);
std::map<std::pair<std::string, std::string>, std::vector<std::string>> ParseCharacters(
    const std::string& text);

const UnitDef* FindUnit(const ModelData& data, const std::string& unit_type);

// The battle model a unit shows at this armour upgrade.
std::string UnitModelName(const UnitDef& unit, int armour);

// Panel lines: model name, meshes and the texture this faction uses.
std::vector<std::string> UnitModelLines(const ModelData& data, const std::string& unit_type,
                                        const std::string& faction, int armour);
std::vector<std::string> CharacterModelLines(const ModelData& data, const std::string& char_type,
                                             const std::string& faction);

// Joins lines for the panel: at most max_lines lines of max_cols characters.
std::string JoinPanel(const std::vector<std::string>& lines, size_t max_lines, size_t max_cols);

}  // namespace mfmtw::tdebug
