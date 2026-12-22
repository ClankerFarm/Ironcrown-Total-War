#include "garrison.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace mfmtw::garrison {

namespace {

std::string Lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string Trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
  return s.substr(a, b - a);
}

std::string StripComment(std::string line) {
  const size_t semi = line.find(';');
  if (semi != std::string::npos) line.resize(semi);
  return line;
}

// "key   rest of line" -> key, rest (trimmed).
bool SplitKey(const std::string& line, std::string* key, std::string* rest) {
  const std::string t = Trim(line);
  if (t.empty()) return false;
  size_t i = 0;
  while (i < t.size() && !std::isspace(static_cast<unsigned char>(t[i]))) i++;
  *key = t.substr(0, i);
  *rest = Trim(t.substr(i));
  return true;
}

std::vector<std::string> Lines(const std::string& text) {
  std::vector<std::string> out;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    out.push_back(line);
  }
  return out;
}

// stat_pri: attack, charge, projectile, range, ammo, weapon type, tech type, damage type,
// sound type, ... Groups units that carry the same kind of weapon.
std::string WeaponFamily(const std::string& stat_pri, const std::string& unit_class) {
  std::vector<std::string> fields;
  std::istringstream in(stat_pri);
  for (std::string f; fields.size() < 9 && std::getline(in, f, ',');) fields.push_back(Trim(f));
  fields.resize(9);
  const std::string& projectile = fields[2];
  const std::string& tech = fields[6];
  const std::string& sound = fields[8];

  if (!projectile.empty() && projectile != "no") {
    for (const char* family : {"bolt", "arrow", "javelin", "bullet"}) {
      if (projectile.find(family) != std::string::npos) return family;
    }
    return projectile;
  }
  if (unit_class == "spearmen") return "spear";
  if (sound == "axe" || sound == "mace" || sound == "knife") return sound;
  if (tech == "melee_blade" || sound == "sword") return "sword";
  return (sound.empty() || sound == "none") ? tech : sound;
}

}  // namespace

std::map<std::string, UnitInfo> ParseUnits(const std::string& edu) {
  std::map<std::string, UnitInfo> units;
  std::string current;
  std::string category, cls;
  UnitInfo info;
  auto flush = [&] {
    if (current.empty()) return;
    if (category == "siege" || category == "ship" || category == "handler" ||
        category == "non_combatant")
      info.role = Role::Skip;
    else if (info.role != Role::Skip)
      info.role = category == "cavalry" ? Role::Cavalry
                  : cls == "missile"    ? Role::Missile
                                        : Role::Melee;
    info.card_class = category == "cavalry" ? CardClass::Cavalry
                      : (category == "siege" || category == "ship" || category == "handler" ||
                         category == "non_combatant")
                          ? CardClass::Other
                      : cls == "missile" ? CardClass::RangedInfantry
                                         : CardClass::MeleeInfantry;
    if (info.card_group.empty()) info.card_group = cls;
    units[Lower(current)] = info;
  };
  for (const std::string& raw : Lines(edu)) {
    std::string key, rest;
    if (!SplitKey(StripComment(raw), &key, &rest)) continue;
    if (key == "type") {
      flush();
      current = rest;
      category.clear();
      cls.clear();
      info = UnitInfo{};
    } else if (key == "category") {
      category = Lower(rest);
    } else if (key == "class") {
      cls = Lower(rest);
    } else if (key == "stat_cost") {
      // turns, cost, upkeep, ...
      const size_t comma = rest.find(',');
      if (comma != std::string::npos) {
        info.cost = std::atoi(rest.c_str() + comma + 1);
        const size_t comma2 = rest.find(',', comma + 1);
        if (comma2 != std::string::npos) info.upkeep = std::atoi(rest.c_str() + comma2 + 1);
      }
    } else if (key == "stat_pri") {
      info.card_group = WeaponFamily(Lower(rest), cls);
    } else if (key == "attributes") {
      const std::string a = Lower(rest);
      if (a.find("general_unit") != std::string::npos ||
          a.find("mercenary_unit") != std::string::npos)
        info.role = Role::Skip;
    }
  }
  flush();
  return units;
}

std::vector<std::string> ParseBuildingLevels(const std::string& edb, const std::string& chain) {
  bool in_chain = false;
  for (const std::string& raw : Lines(edb)) {
    std::string key, rest;
    if (!SplitKey(StripComment(raw), &key, &rest)) continue;
    if (key == "building") {
      in_chain = rest == chain;
    } else if (in_chain && key == "levels") {
      std::vector<std::string> levels;
      std::istringstream ls(rest);
      std::string l;
      while (ls >> l) levels.push_back(l);
      return levels;
    }
  }
  return {};
}

std::map<std::string, std::vector<BuildingRecruit>> ParseBuildingRecruits(const std::string& edb) {
  std::map<std::string, std::vector<BuildingRecruit>> out;
  int depth = 0;
  bool in_building = false;
  bool in_levels = false;
  std::string current_level;

  for (const std::string& raw : Lines(edb)) {
    const std::string line = Trim(StripComment(raw));
    if (line.empty()) continue;

    const int d0 = depth;
    std::string key, rest;
    if (SplitKey(line, &key, &rest)) {
      const std::string lkey = Lower(key);
      if (d0 == 0 && lkey == "building") {
        in_building = true;
        in_levels = false;
        current_level.clear();
      } else if (d0 == 1 && in_building && lkey == "levels") {
        in_levels = true;
        current_level.clear();
      } else if (d0 == 2 && in_levels && lkey != "{" && lkey != "}") {
        const size_t brace = lkey.find('{');
        current_level = brace == std::string::npos ? lkey : lkey.substr(0, brace);
      } else if (d0 >= 3 && in_levels && !current_level.empty() && lkey == "recruit_pool") {
        const size_t q1 = rest.find('"');
        const size_t q2 = q1 == std::string::npos ? std::string::npos : rest.find('"', q1 + 1);
        if (q1 != std::string::npos && q2 != std::string::npos && q2 > q1 + 1) {
          BuildingRecruit rec;
          rec.unit = Lower(rest.substr(q1 + 1, q2 - q1 - 1));
          const std::string lrest = Lower(rest);
          const size_t fpos = lrest.find("factions", q2 + 1);
          if (fpos != std::string::npos) {
            const size_t ob = lrest.find('{', fpos);
            const size_t cb = ob == std::string::npos ? std::string::npos : lrest.find('}', ob + 1);
            if (ob != std::string::npos && cb != std::string::npos && cb > ob + 1) {
              std::string fac_list = lrest.substr(ob + 1, cb - ob - 1);
              for (char& ch : fac_list)
                if (ch == ',') ch = ' ';
              std::istringstream fs(fac_list);
              std::string f;
              while (fs >> f) rec.factions.push_back(f);
            }
          }
          out[current_level].push_back(std::move(rec));
        }
      }
    }

    for (char ch : line) {
      if (ch == '{')
        depth++;
      else if (ch == '}')
        depth = std::max(0, depth - 1);
    }
    if (d0 >= 2 && depth < 2) {
      in_levels = false;
      current_level.clear();
    }
    if (d0 >= 1 && depth == 0) in_building = false;
  }
  return out;
}

int GarrisonSize(int tier, bool castle) {
  // Warhammer III: a minor settlement's garrison is a few units, a fully
  // built major one about half an army. A Medieval II army holds 20.
  static const int kCity[6] = {1, 2, 3, 4, 6, 8};
  static const int kCastle[6] = {2, 3, 4, 6, 8, 10};
  tier = std::clamp(tier, 0, 5);
  return castle ? kCastle[tier] : kCity[tier];
}

int PlanUpkeep(const std::vector<std::pair<std::string, int>>& plan,
               const std::map<std::string, UnitInfo>& units) {
  int total = 0;
  for (const auto& [name, count] : plan)
    if (auto it = units.find(Lower(name)); it != units.end()) total += it->second.upkeep * count;
  return total;
}

std::vector<std::pair<std::string, int>> PlanGarrison(
    int tier, bool castle, const std::vector<std::string>& available,
    const std::map<std::string, UnitInfo>& units) {
  const int total = GarrisonSize(tier, castle);
  struct Pick {
    std::string name;
    int cost;
  };
  std::vector<Pick> by_role[3];
  for (const std::string& name : available) {
    UnitInfo info;
    if (auto it = units.find(Lower(name)); it != units.end()) info = it->second;
    if (info.role == Role::Skip) continue;
    by_role[static_cast<int>(info.role)].push_back({name, info.cost});
  }
  for (auto& v : by_role)
    std::stable_sort(v.begin(), v.end(), [](const Pick& a, const Pick& b) { return a.cost > b.cost; });

  int want[3];
  want[static_cast<int>(Role::Missile)] = (total * 3 + 5) / 10;  // ~30 %
  want[static_cast<int>(Role::Cavalry)] = total >= 10 ? 2 : total >= 6 ? 1 : 0;
  want[static_cast<int>(Role::Melee)] =
      total - want[static_cast<int>(Role::Missile)] - want[static_cast<int>(Role::Cavalry)];
  // A role the settlement cannot field goes to melee, else to whatever it has.
  for (int r : {static_cast<int>(Role::Missile), static_cast<int>(Role::Cavalry)}) {
    if (by_role[r].empty()) {
      want[static_cast<int>(Role::Melee)] += want[r];
      want[r] = 0;
    }
  }
  if (by_role[static_cast<int>(Role::Melee)].empty()) {
    const int spare = want[static_cast<int>(Role::Melee)];
    want[static_cast<int>(Role::Melee)] = 0;
    for (int r : {static_cast<int>(Role::Missile), static_cast<int>(Role::Cavalry)})
      if (!by_role[r].empty()) {
        want[r] += spare;
        break;
      }
  }

  std::vector<std::pair<std::string, int>> plan;
  auto add = [&](const std::string& name) {
    for (auto& p : plan)
      if (p.first == name) {
        p.second++;
        return;
      }
    plan.push_back({name, 1});
  };
  for (int r : {static_cast<int>(Role::Melee), static_cast<int>(Role::Missile),
                static_cast<int>(Role::Cavalry)}) {
    const auto& v = by_role[r];
    if (v.empty()) continue;
    const size_t top = std::min<size_t>(2, v.size());
    for (int i = 0; i < want[r]; i++) add(v[size_t(i) % top].name);
  }
  return plan;
}

ReplenishRates RatesForLevel(int level) {
  ReplenishRates r;  // normal: Warhammer III-like own-territory replenishment
  const double k = level <= 0 ? 0.0 : level == 1 ? 0.5 : level == 2 ? 1.0 : 1.5;
  r.field *= k;
  r.camp *= k;
  r.city *= k;
  return r;
}

int SoldiersToAdd(int current, int full, double rate) {
  if (current <= 0 || full <= 0 || current >= full || rate <= 0) return 0;
  int add = static_cast<int>(full * rate + 0.999);
  if (add < 1) add = 1;
  return std::min(add, full - current);
}

void GroupArmyCards(std::vector<ArmyCard>* cards) {
  if (!cards) return;
  std::stable_sort(cards->begin(), cards->end(), [](const ArmyCard& a, const ArmyCard& b) {
    if (a.rank != b.rank) return a.rank < b.rank;
    if (a.rank == CardRank::Troops && a.card_class != b.card_class) {
      return a.card_class < b.card_class;
    }
    return a.strength > b.strength;
  });

  // The strongest unit leads its weapon family and pulls the rest of it forward, then each unit
  // type does the same inside the family.
  auto it = std::find_if(cards->begin(), cards->end(),
                         [](const ArmyCard& c) { return c.rank == CardRank::Troops; });
  while (it != cards->end()) {
    const auto family_end =
        std::stable_partition(it + 1, cards->end(), [lead = *it](const ArmyCard& c) {
          return c.card_class == lead.card_class && c.group == lead.group;
        });
    while (it != family_end) {
      it = std::stable_partition(it + 1, family_end,
                                 [name = it->name](const ArmyCard& c) { return c.name == name; });
    }
  }
}

}  // namespace mfmtw::garrison
