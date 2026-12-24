#include "tdebug_data.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>

namespace mfmtw::tdebug {

namespace {

std::string Lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string Trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::vector<std::string> SplitCommas(const std::string& s) {
  std::vector<std::string> out;
  std::istringstream in(s);
  for (std::string part; std::getline(in, part, ',');) {
    part = Trim(part);
    if (!part.empty()) out.push_back(part);
  }
  return out;
}

// Calls fn(key, value) for every `key value` line, comments (;) removed, key in lower case.
template <typename Fn>
void ForEachKey(const std::string& text, Fn fn) {
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    line = Trim(line.substr(0, line.find(';')));
    if (line.empty()) continue;
    const size_t end = line.find_first_of(" \t");
    fn(Lower(line.substr(0, end)),
       end == std::string::npos ? std::string() : Trim(line.substr(end)));
  }
}

bool EndsWith(const std::string& s, const char* suffix) {
  const std::string e = suffix;
  return s.size() >= e.size() && Lower(s.substr(s.size() - e.size())) == e;
}

const std::string* TextureFor(const ModelDef& model, const std::string& faction) {
  const std::string want = Lower(faction);
  const std::string* fallback = nullptr;
  for (const Texture& t : model.textures) {
    if (t.faction == want) return &t.diffuse;
    if (t.faction == "merc" || t.faction.empty()) fallback = &t.diffuse;
  }
  return fallback;
}

void AddModel(std::vector<std::string>* out, const std::map<std::string, ModelDef>& models,
              const char* label, const std::string& name, const std::string& faction) {
  if (name.empty()) return;
  out->push_back(std::string(label) + ": " + name);
  const auto it = models.find(Lower(name));
  if (it == models.end()) {
    out->push_back("  not found in the model list");
    return;
  }
  // Mods often reuse one mesh for several levels of detail; list each file once.
  std::set<std::string> seen;
  for (size_t i = 0; i < it->second.meshes.size(); ++i) {
    const std::string& mesh = it->second.meshes[i];
    if (seen.insert(Lower(mesh)).second)
      out->push_back("  mesh lod" + std::to_string(i) + ": " + mesh);
  }
  if (const std::string* tex = TextureFor(it->second, faction))
    out->push_back("  texture: " + *tex);
  else if (!faction.empty() && !it->second.textures.empty())
    out->push_back("  texture: none listed for " + faction);
}

}  // namespace

std::map<std::string, UnitDef> ParseUnits(const std::string& text) {
  std::map<std::string, UnitDef> out;
  UnitDef* unit = nullptr;
  ForEachKey(text, [&](const std::string& key, const std::string& value) {
    if (key == "type") {
      unit = value.empty() ? nullptr : &(out[Lower(value)] = UnitDef{});
    } else if (!unit) {
      return;
    } else if (key == "category") {
      unit->category = value;
    } else if (key == "class") {
      unit->unit_class = value;
    } else if (key == "soldier") {
      const auto parts = SplitCommas(value);
      if (!parts.empty()) unit->soldier = parts[0];
    } else if (key == "mount") {
      unit->mount = value;
    } else if (key == "engine") {
      unit->engine = value;
    } else if (key == "officer") {
      unit->officers.push_back(value);
    } else if (key == "armour_ug_models") {
      unit->armour_models = SplitCommas(value);
    }
  });
  return out;
}

// The model list is a stream of numbers and strings written as "<length> <characters>". Its exact
// number layout differs between entries, so only the strings are read: a name directly followed by
// a .mesh path starts a model, and a name directly followed by a .texture path is a faction skin.
std::map<std::string, ModelDef> ParseBattleModels(const std::string& text) {
  std::vector<std::string> strings;
  size_t i = 0;
  while (i < text.size()) {
    if (std::isspace(static_cast<unsigned char>(text[i]))) {
      ++i;
      continue;
    }
    size_t end = i;
    size_t len = 0;
    while (end < text.size() && end - i < 4 && std::isdigit(static_cast<unsigned char>(text[end])))
      len = len * 10 + static_cast<size_t>(text[end++] - '0');
    const bool number = end > i && end < text.size() && text[end] == ' ';
    if (number && len > 0 && end + 1 + len <= text.size()) {
      const std::string s = text.substr(end + 1, len);
      const bool closed = end + 1 + len == text.size() ||
                          std::isspace(static_cast<unsigned char>(text[end + 1 + len]));
      const bool word = std::any_of(s.begin(), s.end(), [](unsigned char c) { return std::isalpha(c); });
      if (closed && word && s.find_first_of("\r\n") == std::string::npos && s.front() != ' ' &&
          s.back() != ' ') {
        strings.push_back(s);
        i = end + 1 + len;
        continue;
      }
    }
    while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))) ++i;
  }

  std::map<std::string, ModelDef> out;
  ModelDef* model = nullptr;
  for (size_t n = 0; n < strings.size(); ++n) {
    const std::string& s = strings[n];
    if (EndsWith(s, ".mesh")) {
      if (model) model->meshes.push_back(s);
      continue;
    }
    if (n + 1 >= strings.size() || EndsWith(s, ".texture")) continue;
    if (EndsWith(strings[n + 1], ".mesh")) {
      model = &(out[Lower(s)] = ModelDef{});
    } else if (model && EndsWith(strings[n + 1], ".texture")) {
      const std::string faction = Lower(s);
      // The second group in an entry holds the weapons and shields; the body skin comes first.
      const bool known = std::any_of(model->textures.begin(), model->textures.end(),
                                     [&](const Texture& t) { return t.faction == faction; });
      if (!known) model->textures.push_back({faction, strings[n + 1]});
    }
  }
  return out;
}

std::map<std::string, ModelDef> ParseStratModels(const std::string& text) {
  std::map<std::string, ModelDef> out;
  ModelDef* model = nullptr;
  ForEachKey(text, [&](const std::string& key, const std::string& value) {
    if (key == "type") {
      model = value.empty() ? nullptr : &(out[Lower(value)] = ModelDef{});
      return;
    }
    if (!model) return;
    const auto parts = SplitCommas(value);
    if (parts.empty()) return;
    if (key.rfind("model_", 0) == 0) {
      model->meshes.push_back(parts[0]);
    } else if (key == "texture") {
      if (parts.size() > 1) model->textures.push_back({Lower(parts[0]), parts[1]});
      else model->textures.push_back({{}, parts[0]});
    }
  });
  return out;
}

std::map<std::string, std::string> ParseMounts(const std::string& text) {
  std::map<std::string, std::string> out;
  std::string type;
  ForEachKey(text, [&](const std::string& key, const std::string& value) {
    if (key == "type") type = Lower(value);
    else if (key == "model" && !type.empty()) out.emplace(type, value);
  });
  return out;
}

std::map<std::string, std::string> ParseCultures(const std::string& text) {
  std::map<std::string, std::string> out;
  std::string faction;
  ForEachKey(text, [&](const std::string& key, const std::string& value) {
    if (key == "faction") {
      faction = Lower(value.substr(0, value.find_first_of(", \t")));
    } else if (key == "culture" && !faction.empty()) {
      out.emplace(faction, value);
    }
  });
  return out;
}

std::map<std::pair<std::string, std::string>, std::vector<std::string>> ParseCharacters(
    const std::string& text) {
  std::map<std::pair<std::string, std::string>, std::vector<std::string>> out;
  std::string type;
  std::vector<std::string> factions;
  ForEachKey(text, [&](const std::string& key, const std::string& value) {
    if (key == "type") {
      type = Lower(value);
      factions.clear();
    } else if (key == "faction") {
      factions = SplitCommas(Lower(value));
    } else if (key == "strat_model") {
      for (const std::string& f : factions) out[{type, f}].push_back(value);
    }
  });
  return out;
}

const UnitDef* FindUnit(const ModelData& data, const std::string& unit_type) {
  const auto it = data.units.find(Lower(unit_type));
  return it == data.units.end() ? nullptr : &it->second;
}

std::string UnitModelName(const UnitDef& unit, int armour) {
  if (unit.armour_models.empty()) return unit.soldier;
  const int last = static_cast<int>(unit.armour_models.size()) - 1;
  return unit.armour_models[static_cast<size_t>(std::clamp(armour, 0, last))];
}

std::vector<std::string> UnitModelLines(const ModelData& data, const std::string& unit_type,
                                        const std::string& faction, int armour) {
  std::vector<std::string> out;
  const UnitDef* found = FindUnit(data, unit_type);
  if (!found) {
    out.push_back("model: unit not found in export_descr_unit.txt");
    return out;
  }
  const UnitDef& unit = *found;
  out.push_back("class: " + unit.category + " / " + unit.unit_class);
  AddModel(&out, data.battle_models, "model", UnitModelName(unit, armour), faction);
  if (!unit.mount.empty()) {
    const auto mount = data.mount_models.find(Lower(unit.mount));
    out.push_back("mount type: " + unit.mount);
    if (mount != data.mount_models.end())
      AddModel(&out, data.battle_models, "mount model", mount->second, faction);
  }
  if (!unit.engine.empty()) out.push_back("engine: " + unit.engine);
  std::set<std::string> officers;
  for (const std::string& o : unit.officers) {
    if (officers.insert(Lower(o)).second) out.push_back("officer model: " + o);
  }
  return out;
}

std::vector<std::string> CharacterModelLines(const ModelData& data, const std::string& char_type,
                                             const std::string& faction) {
  std::vector<std::string> out;
  const auto it = data.characters.find({Lower(char_type), Lower(faction)});
  if (it == data.characters.end()) return out;
  std::vector<std::string> names;
  std::set<std::string> seen;
  for (const std::string& n : it->second) {
    if (seen.insert(Lower(n)).second) names.push_back(n);
  }
  AddModel(&out, data.strat_models, names.size() > 1 ? "map model (first rank)" : "map model",
           names.front(), faction);
  if (names.size() > 1) {
    std::string other = "  other ranks:";
    for (size_t i = 1; i < names.size(); ++i) other += (i > 1 ? ", " : " ") + names[i];
    out.push_back(other);
  }
  return out;
}

std::string JoinPanel(const std::vector<std::string>& lines, size_t max_lines, size_t max_cols) {
  std::string out;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i > 0) out += '\n';
    if (i + 1 == max_lines && lines.size() > max_lines) {
      out += "... " + std::to_string(lines.size() - i) + " more lines";
      break;
    }
    out += lines[i].size() > max_cols ? lines[i].substr(0, max_cols - 3) + "..." : lines[i];
  }
  return out;
}

}  // namespace mfmtw::tdebug
