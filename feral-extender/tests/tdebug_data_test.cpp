// tdebug's readers for the mod's text files. No game and no mod required.
#include "tdebug_data.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>

using namespace mfmtw::tdebug;

namespace {

bool Has(const std::vector<std::string>& lines, const std::string& want) {
  for (const auto& l : lines)
    if (l == want) return true;
  return false;
}

}  // namespace

int main() {
  ModelData data;
  data.units = ParseUnits(
      "; comment\r\ntype             Nord Riders\r\ncategory         cavalry\r\nclass  heavy ; x\r\n"
      "soldier          nord_rider, 32, 0, 1\r\nofficer  nord_flag\r\nofficer  nord_flag\r\n"
      "mount            heavy horse\r\narmour_ug_levels 0, 1\r\n"
      "armour_ug_models nord_rider, nord_rider_ug1\r\n\r\ntype  Plain\r\nsoldier plain_man, 60\r\n");
  assert(data.units.size() == 2);
  const UnitDef* riders = FindUnit(data, "NORD riders");
  assert(riders && riders->category == "cavalry" && riders->unit_class == "heavy");
  assert(UnitModelName(*riders, 0) == "nord_rider" && UnitModelName(*riders, 1) == "nord_rider_ug1");
  assert(UnitModelName(*riders, 9) == "nord_rider_ug1" && UnitModelName(*riders, -1) == "nord_rider");
  assert(UnitModelName(*FindUnit(data, "plain"), 2) == "plain_man");
  assert(!FindUnit(data, "nobody"));

  // The first entry of the real file carries extra zeros; names are length-prefixed.
  data.battle_models = ParseBattleModels(
      "22 serialization::archive 3 0 0 0 0 2 0 0 \r\n10 mount_pony \r\n1.12 0 0 1 0 0 \r\n"
      "11 a/pony.mesh 121 \r\n0 0 1 0 0 \r\n7 england \r\n14 a/pony.texture \r\n16 a/pony_n.texture \r\n"
      "10 e_pony.spr \r\n0 \r\n1 \r\n4 None \r\n9 MTW2_Pony 0 \r\n16 -0.090000004 0 0 \r\n"
      "14 nord_rider_ug1 \r\n1 2 \r\n8 r0.mesh  \r\n7 r0.mesh 121 \r\n7 r1.mesh 900 \r\n1 \r\n"
      "6 skyrim \r\n12 body.texture \r\n12 norm.texture \r\n5 s.spr \r\n1 \r\n"
      "6 skyrim \r\n14 shield.texture \r\n12 norm.texture 0 \r\n");
  assert(data.battle_models.size() == 2);
  assert(data.battle_models.at("mount_pony").textures.at(0).diffuse == "a/pony.texture");
  const ModelDef& rider = data.battle_models.at("nord_rider_ug1");
  assert(rider.meshes.back() == "r1.mesh");
  assert(rider.textures.size() == 1 && rider.textures[0].diffuse == "body.texture");  // not the shield

  data.mount_models = ParseMounts("type  heavy horse\nclass horse\nmodel Mount_Pony\n");
  const auto lines = UnitModelLines(data, "Nord Riders", "Skyrim", 1);
  assert(Has(lines, "model: nord_rider_ug1") && Has(lines, "  mesh lod0: r0.mesh"));
  assert(Has(lines, "  texture: body.texture") && Has(lines, "mount model: Mount_Pony"));
  assert(Has(lines, "  texture: none listed for Skyrim"));  // the pony has an england skin only
  assert(Has(UnitModelLines(data, "Plain", "", 0), "  not found in the model list"));
  assert(UnitModelLines(data, "nobody", "", 0).size() == 1);

  data.strat_models = ParseStratModels(
      "ignore_registry\ntype  jarl\ntexture skyrim, t/jarl.tga\nmodel_flexi_m  m/jarl.cas, max\n"
      "shadow_model_flexi  m/shadow.cas, max\n");
  assert(data.strat_models.at("jarl").meshes.size() == 1);
  data.characters = ParseCharacters(
      "starting_action_points 250\ntype named character\nfaction skyrim, england\n"
      "strat_model jarl ; 0\nstrat_model jarl\nstrat_model king\n");
  const auto who = CharacterModelLines(data, "Named Character", "skyrim");
  assert(Has(who, "map model (first rank): jarl") && Has(who, "  mesh lod0: m/jarl.cas"));
  assert(Has(who, "  other ranks: king"));
  assert(CharacterModelLines(data, "spy", "skyrim").empty());

  const auto cultures = ParseCultures("faction\tengland, shadowing colovia ; Empire\nculture\tnordic\n");
  assert(cultures.at("england") == "nordic");

  assert(JoinPanel({"abcdefgh", "b", "c"}, 2, 6) == "abc...\n... 2 more lines");
  assert(JoinPanel({"a", "b"}, 2, 6) == "a\nb");

  // Damaged or empty files give empty results, never a crash.
  assert(ParseBattleModels("").empty() && ParseBattleModels("9999 x").empty());
  assert(ParseBattleModels("5 abc").empty() && ParseUnits("soldier x\ntype\n").empty());
  std::printf("tdebug_data_test: ok\n");
}
