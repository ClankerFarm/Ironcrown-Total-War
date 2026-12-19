#include "feralex_config.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace mfmtw::qol {

namespace {

M2exConfig g_m2ex_cfg{};
std::vector<std::pair<std::string, DifficultyModifiers>> g_difficulty_mods;
void (*g_config_loaded_hook)() = nullptr;
std::atomic<float> g_runtime_battle_time_multiplier{-1.0f};

std::string ToLowerCopy(std::string s) {
  for (char& ch : s) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return s;
}

std::string TrimCopy(const std::string& s) {
  size_t begin = 0;
  size_t end = s.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(s[begin]))) {
    ++begin;
  }
  while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
    --end;
  }
  return s.substr(begin, end - begin);
}

std::string StripLineComment(const std::string& line) {
  const size_t semi = line.find(';');
  std::string out = (semi == std::string::npos) ? line : line.substr(0, semi);
  while (!out.empty() && out.back() == '\r') {
    out.pop_back();
  }
  return TrimCopy(out);
}

bool ParseBoolValue(const std::string& raw, bool* out) {
  if (!out) return false;
  const std::string v = ToLowerCopy(TrimCopy(raw));
  if (v == "1" || v == "true" || v == "yes" || v == "on") {
    *out = true;
    return true;
  }
  if (v == "0" || v == "false" || v == "no" || v == "off") {
    *out = false;
    return true;
  }
  return false;
}

bool ParseFloatValue(const std::string& raw, float* out) {
  if (!out) return false;
  const std::string trimmed = TrimCopy(raw);
  if (trimmed.empty()) return false;
  char* end = nullptr;
  const float v = std::strtof(trimmed.c_str(), &end);
  if (!end || *end != '\0' || !std::isfinite(v)) return false;
  *out = v;
  return true;
}

bool ParseIntValue(const std::string& raw, int* out) {
  if (!out) return false;
  const std::string trimmed = TrimCopy(raw);
  if (trimmed.empty()) return false;
  char* end = nullptr;
  const long v = std::strtol(trimmed.c_str(), &end, 10);
  if (!end || *end != '\0') return false;
  *out = static_cast<int>(v);
  return true;
}

bool SplitKeyValue(const std::string& line, std::string* key, std::string* val) {
  if (!key || !val) return false;
  size_t sep = line.find('=');
  if (sep != std::string::npos) {
    *key = ToLowerCopy(TrimCopy(line.substr(0, sep)));
    *val = TrimCopy(line.substr(sep + 1));
    return !key->empty();
  }
  // Support whitespace-separated "key value" directives common in M2TW descr files.
  size_t i = 0;
  while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i]))) {
    ++i;
  }
  if (i == 0) return false;
  *key = ToLowerCopy(line.substr(0, i));
  *val = (i < line.size()) ? TrimCopy(line.substr(i)) : std::string{};
  return !key->empty();
}

void ApplyConfigKeyValue(const std::string& key, const std::string& val, M2exConfig* out) {
  if (!out) return;

  bool b = false;
  float f = 0.0f;
  int n = 0;

  if (key == "easy_nightfight" || key == "night_fight_any_general") {
    if (ParseBoolValue(val, &b)) {
      out->easy_nightfight = b;
      out->easy_nightfight_set = true;
    }
  } else if (key == "armour_upgrade_gating_universal" || key == "universal_armour_upgrades") {
    if (ParseBoolValue(val, &b)) {
      out->armour_upgrade_gating_universal = b;
      out->armour_upgrade_gating_set = true;
    }
  } else if (key == "armour_upgrade_gating") {
    const std::string lv = ToLowerCopy(TrimCopy(val));
    if (lv == "universal" || lv == "all" || lv == "1" || lv == "true") {
      out->armour_upgrade_gating_universal = true;
      out->armour_upgrade_gating_set = true;
    } else if (lv == "per_unit" || lv == "restricted" || lv == "vanilla" || lv == "0" || lv == "false") {
      out->armour_upgrade_gating_universal = false;
      out->armour_upgrade_gating_set = true;
    }
  } else if (key == "population_on_disband" || key == "disband_population_refund") {
    if (ParseBoolValue(val, &b)) {
      out->population_on_disband = b;
      out->population_on_disband_set = true;
    }
  } else if (key == "population_on_recruit") {
    if (ParseBoolValue(val, &b)) out->population_on_recruit = b;
  } else if (key == "population_normalise" || key == "population_normalize") {
    if (ParseBoolValue(val, &b)) out->population_normalise = b;
  } else if (key == "camera_min_height") {
    if (ParseFloatValue(val, &f)) {
      out->camera_min_height = std::max(0.1f, std::min(f, out->camera_max_height));
    }
  } else if (key == "camera_max_height") {
    if (ParseFloatValue(val, &f)) {
      out->camera_max_height = std::clamp(f, 1.0f, 500.0f);
      if (out->camera_min_height > out->camera_max_height) {
        out->camera_min_height = std::max(0.1f, out->camera_max_height);
      }
    }
  } else if (key == "min_rightclick_drag") {
    if (ParseFloatValue(val, &f)) {
      out->min_rightclick_drag = std::clamp(f, 0.0f, 200.0f);
    }
  } else if (key == "unit_replenish_rate") {
    if (ParseIntValue(val, &n)) {
      out->unit_replenish_rate = std::clamp(n, 0, 100);
    }
  } else if (key == "unit_replenish_cost") {
    if (ParseFloatValue(val, &f)) {
      out->unit_replenish_cost = std::max(0.0f, f);
    }
  } else if (key == "siege_surrender") {
    if (ParseBoolValue(val, &b)) out->siege_surrender = b;
  } else if (key == "siege_surrender_odds") {
    if (ParseFloatValue(val, &f) && f >= 0.0f) out->siege_surrender_odds = f;
  } else if (key == "siege_surrender_odds_certain") {
    if (ParseFloatValue(val, &f) && f >= 0.0f) out->siege_surrender_odds_certain = f;
  } else if (key == "siege_surrender_max_chance") {
    if (ParseFloatValue(val, &f)) out->siege_surrender_max_chance = std::clamp(f, 0.0f, 1.0f);
  } else if (key == "siege_surrender_relief_radius") {
    if (ParseIntValue(val, &n)) out->siege_surrender_relief_radius = std::max(0, n);
  } else if (key == "siege_surrender_wall_bonus") {
    if (ParseFloatValue(val, &f) && f >= 0.0f) out->siege_surrender_wall_bonus = f;
  } else if (key == "battle_time_multiplier") {
    if (ParseFloatValue(val, &f) && f >= 0.0f) {
      out->battle_time_multiplier = std::clamp(f, 0.0f, 10.0f);
    }
  } else if (key == "rolloff_factor") {
    if (ParseFloatValue(val, &f) && f >= 0.0f) {
      out->rolloff_factor = std::clamp(f, 0.0f, 10.0f);
    }
  } else if (key == "stratmap_rolloff_factor") {
    if (ParseFloatValue(val, &f) && f >= 0.0f) {
      out->stratmap_rolloff_factor = std::clamp(f, 0.0f, 10.0f);
    }
  } else if (key == "doppler_factor") {
    if (ParseFloatValue(val, &f) && f >= 0.0f) {
      out->doppler_factor = std::clamp(f, 0.0f, 10.0f);
    }
  }
}

void ParseKeyValueFile(const std::string& text, M2exConfig* out) {
  if (!out) return;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    const std::string clean = StripLineComment(line);
    if (clean.empty()) continue;
    // Ignore section headers like [general]
    if (clean.front() == '[' && clean.back() == ']') continue;
    std::string key;
    std::string val;
    if (!SplitKeyValue(clean, &key, &val)) continue;
    ApplyConfigKeyValue(key, val, out);
  }
}

}  // namespace

const M2exConfig& GetM2exConfig() { return g_m2ex_cfg; }

void SetM2exConfigForTest(const M2exConfig& cfg) {
  g_runtime_battle_time_multiplier.store(-1.0f, std::memory_order_relaxed);
  g_m2ex_cfg = cfg;
}

void ParseDescrEx(const std::string& text, M2exConfig* out) {
  ParseKeyValueFile(text, out);
}

void ParseDescrCapsEx(const std::string& text, M2exConfig* out) {
  ParseKeyValueFile(text, out);
}

void ParseDescrDifficulty(
    const std::string& text,
    std::vector<std::pair<std::string, DifficultyModifiers>>* out) {
  if (!out) return;
  out->clear();

  // Accepts the shipped M2EX brace format
  //   battle_difficulty { very_easy { fatigue_modifier 0.65 morale_modifier 12 } ... }
  // plus the flat "[name]" / "difficulty name" forms used by older notes and tests.
  std::vector<std::string> tokens;
  {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
      const std::string clean = StripLineComment(line);
      std::string cur;
      for (char ch : clean) {
        if (ch == '{' || ch == '}') {
          if (!cur.empty()) tokens.push_back(cur);
          cur.clear();
          tokens.emplace_back(1, ch);
        } else if (std::isspace(static_cast<unsigned char>(ch)) || ch == '=') {
          if (!cur.empty()) tokens.push_back(cur);
          cur.clear();
        } else {
          cur.push_back(ch);
        }
      }
      if (!cur.empty()) tokens.push_back(cur);
      tokens.emplace_back("\n");
    }
  }

  std::string current_name;
  DifficultyModifiers current{};
  bool in_section = false;
  auto flush = [&]() {
    if (in_section && !current_name.empty()) {
      bool replaced = false;
      for (auto& entry : *out) {
        if (entry.first == current_name) {
          entry.second = current;
          replaced = true;
          break;
        }
      }
      if (!replaced) out->emplace_back(current_name, current);
    }
    current_name.clear();
    current = DifficultyModifiers{};
    in_section = false;
  };

  std::vector<std::string> stack;  // brace-opened block names
  size_t i = 0;
  auto next_non_newline = [&](size_t from) {
    while (from < tokens.size() && tokens[from] == "\n") ++from;
    return from;
  };
  while (i < tokens.size()) {
    const std::string& tok = tokens[i];
    if (tok == "\n") {
      ++i;
      continue;
    }
    if (tok == "}") {
      if (!stack.empty()) {
        if (in_section && stack.size() >= 1 && stack.back() == current_name) flush();
        stack.pop_back();
      }
      ++i;
      continue;
    }
    if (tok == "{") {  // stray brace without a name
      stack.emplace_back();
      ++i;
      continue;
    }
    const std::string key = ToLowerCopy(tok);
    const size_t j = next_non_newline(i + 1);
    if (j < tokens.size() && tokens[j] == "{") {
      // "name {": a block. battle_difficulty is the container; anything inside it
      // (or any other named block) is a difficulty level.
      if (key != "battle_difficulty") {
        flush();
        current_name = key;
        in_section = true;
      }
      stack.push_back(key);
      i = j + 1;
      continue;
    }
    if (key.size() > 2 && key.front() == '[' && key.back() == ']') {
      flush();
      current_name = ToLowerCopy(key.substr(1, key.size() - 2));
      in_section = !current_name.empty();
      ++i;
      continue;
    }
    // key value on the same line
    const bool has_value = (i + 1 < tokens.size() && tokens[i + 1] != "\n" &&
                            tokens[i + 1] != "{" && tokens[i + 1] != "}");
    const std::string val = has_value ? tokens[i + 1] : std::string{};
    if (key == "difficulty" && has_value) {
      flush();
      current_name = ToLowerCopy(val);
      in_section = !current_name.empty();
    } else if (in_section && has_value) {
      if (key == "fatigue" || key == "fatigue_modifier") {
        float f = 1.0f;
        if (ParseFloatValue(val, &f) && f >= 0.0f) current.fatigue = std::clamp(f, 0.0f, 10.0f);
      } else if (key == "morale" || key == "morale_modifier") {
        int n = 0;
        if (ParseIntValue(val, &n)) current.morale = std::clamp(n, -100, 100);
      }
    }
    i += has_value ? 2 : 1;
  }
  flush();
}

const std::vector<std::pair<std::string, DifficultyModifiers>>& GetDifficultyModifiers() {
  return g_difficulty_mods;
}

void SetDifficultyModifiersForTest(std::vector<std::pair<std::string, DifficultyModifiers>> mods) {
  g_difficulty_mods = std::move(mods);
}

bool LookupBattleDifficulty(int feral_index, DifficultyModifiers* out) {
  static const char* const kNames[4][2] = {
      {"easy", "easy"}, {"normal", "medium"}, {"hard", "hard"}, {"very_hard", "veryhard"}};
  if (feral_index < 0 || feral_index > 3) return false;
  for (const char* name : kNames[feral_index]) {
    for (const auto& entry : g_difficulty_mods) {
      if (entry.first == name) {
        if (out) *out = entry.second;
        return true;
      }
    }
  }
  return false;
}

float VanillaBattleFatigue(int feral_index) {
  static constexpr float kVanilla[4] = {0.75f, 0.90f, 1.00f, 1.30f};
  return (feral_index >= 0 && feral_index <= 3) ? kVanilla[feral_index] : 1.0f;
}

float EffectiveBattleFatigue(int feral_index) {
  DifficultyModifiers mods{};
  if (LookupBattleDifficulty(feral_index, &mods) && std::isfinite(mods.fatigue)) {
    return std::clamp(mods.fatigue, 0.0f, 10.0f);
  }
  return VanillaBattleFatigue(feral_index);
}

int32_t EffectiveBattleMorale(int32_t diff_idx) {
  if (diff_idx < 0 || diff_idx > 3) return 0;
  DifficultyModifiers mods{};
  if (LookupBattleDifficulty(diff_idx, &mods)) {
    return static_cast<int32_t>(std::clamp(mods.morale, -100, 100));
  }
  static constexpr int32_t kDefaultMorale[4] = {10, 6, 2, 0};
  return kDefaultMorale[diff_idx];
}

void SetRuntimeBattleTimeMultiplier(float v) {
  if (!std::isfinite(v) || v < 0.0f) {
    g_runtime_battle_time_multiplier.store(-1.0f, std::memory_order_relaxed);
    return;
  }
  g_runtime_battle_time_multiplier.store(std::clamp(v, 0.0f, 10.0f), std::memory_order_relaxed);
}

float EffectiveBattleTimeMultiplier() {
  const float override_val = g_runtime_battle_time_multiplier.load(std::memory_order_relaxed);
  if (override_val >= 0.0f && std::isfinite(override_val)) {
    return override_val;
  }
  return GetM2exConfig().battle_time_multiplier;
}

void SetM2exConfigLoadedHook(void (*fn)()) { g_config_loaded_hook = fn; }

int M2exAffordableReplenish(int men, int full_soldiers, int recruit_cost, float cost_factor,
                            int64_t money, int64_t* out_cost) {
  if (out_cost) *out_cost = 0;
  if (men <= 0) return 0;
  if (!(cost_factor > 0.0f) || !std::isfinite(cost_factor) || recruit_cost <= 0 ||
      full_soldiers <= 0) {
    return men;  // free
  }
  const double per_man = static_cast<double>(recruit_cost) / static_cast<double>(full_soldiers) *
                         static_cast<double>(cost_factor);
  if (!(per_man > 0.0)) return men;
  int granted = men;
  const double avail = static_cast<double>(std::max<int64_t>(money, 0));
  if (per_man * granted > avail + 1e-9) {
    granted = static_cast<int>(std::floor(avail / per_man + 1e-9));
    granted = std::clamp(granted, 0, men);
  }
  int64_t cost = static_cast<int64_t>(std::ceil(per_man * granted - 1e-9));
  // Rounding up may exceed what the faction holds by < 1; never charge more than it has.
  while (granted > 0 && cost > std::max<int64_t>(money, 0)) {
    --granted;
    cost = static_cast<int64_t>(std::ceil(per_man * granted - 1e-9));
  }
  if (granted <= 0) cost = 0;
  if (out_cost) *out_cost = cost;
  return granted;
}

uint32_t AdvanceBattleClockMs(uint32_t current_ms, float multiplier, double* frac_ms) {
  double carry = frac_ms ? *frac_ms : 0.0;
  if (!std::isfinite(multiplier) || multiplier < 0.0f) multiplier = 1.0f;
  if (!std::isfinite(carry) || carry < 0.0 || carry >= 1.0) carry = 0.0;
  const double step = 100.0 * static_cast<double>(std::min(multiplier, 100.0f)) + carry;
  const double whole = std::floor(step);
  if (frac_ms) *frac_ms = step - whole;
  const uint64_t next = static_cast<uint64_t>(current_ms) + static_cast<uint64_t>(whole);
  return next > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<uint32_t>(next);
}

void LoadM2exConfig(const std::function<bool(const char*, std::string*)>& read_text) {
  g_runtime_battle_time_multiplier.store(-1.0f, std::memory_order_relaxed);
  M2exConfig cfg{};
  if (!read_text) {
    g_m2ex_cfg = cfg;
    g_difficulty_mods.clear();
    if (g_config_loaded_hook) g_config_loaded_hook();
    return;
  }

  std::string text;
  bool any_loaded = false;
  if (read_text("descr_ex.txt", &text)) {
    ParseDescrEx(text, &cfg);
    any_loaded = true;
  }
  text.clear();
  if (read_text("descr_caps_ex.txt", &text)) {
    ParseDescrCapsEx(text, &cfg);
    any_loaded = true;
  }
  cfg.loaded_from_data = any_loaded;

  text.clear();
  std::vector<std::pair<std::string, DifficultyModifiers>> diffs;
  if (read_text("descr_difficulty.txt", &text)) {
    ParseDescrDifficulty(text, &diffs);
  }
  if (diffs.empty()) {
    const char* env_path = std::getenv("MFMTW_DESCR_DIFFICULTY_TXT");
    if (env_path && env_path[0] != '\0') {
      std::ifstream ifs(env_path, std::ios::binary);
      if (ifs) {
        std::ostringstream oss;
        oss << ifs.rdbuf();
        const std::string env_text = oss.str();
        if (!env_text.empty()) {
          ParseDescrDifficulty(env_text, &diffs);
        }
      }
    }
  }
  cfg.difficulty_loaded = !diffs.empty();
  g_difficulty_mods = std::move(diffs);
  g_m2ex_cfg = cfg;

  std::fprintf(stderr,
               "[ironcrown-feral][m2ex] config loaded=%d nightfight=%d universal_armour=%d "
               "pop_disband=%d pop_recruit=%d cam=[%.2f..%.2f] rmb_drag=%.1f "
               "replenish_rate=%d replenish_cost=%.2f siege_surrender=%d\n",
               cfg.loaded_from_data ? 1 : 0,
               cfg.easy_nightfight ? 1 : 0,
               cfg.armour_upgrade_gating_universal ? 1 : 0,
               cfg.population_on_disband ? 1 : 0,
               cfg.population_on_recruit ? 1 : 0,
               cfg.camera_min_height,
               cfg.camera_max_height,
               cfg.min_rightclick_drag,
               cfg.unit_replenish_rate,
               cfg.unit_replenish_cost,
               cfg.siege_surrender ? 1 : 0);
  std::fprintf(stderr,
               "[ironcrown-feral][m2ex] caps: pop_normalise=%d battle_time_multiplier=%.2f "
               "difficulty_entries=%zu fatigue[e/n/h/vh]=%.2f/%.2f/%.2f/%.2f\n",
               cfg.population_normalise ? 1 : 0, static_cast<double>(cfg.battle_time_multiplier),
               g_difficulty_mods.size(), static_cast<double>(EffectiveBattleFatigue(0)),
               static_cast<double>(EffectiveBattleFatigue(1)),
               static_cast<double>(EffectiveBattleFatigue(2)),
               static_cast<double>(EffectiveBattleFatigue(3)));
  if (g_config_loaded_hook) g_config_loaded_hook();
}

}  // namespace mfmtw::qol
