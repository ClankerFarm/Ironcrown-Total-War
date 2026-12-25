// M2EX Mode: a general who speaks with his own bodyguard's campaign voice instead of his faction's.
//
// The stock game picks the campaign accent from the character's faction alone (0x1003c8d10: faction
// id -> int table 0x103a6e6b8, filled from the `factions` lines of descr_sounds_accents.txt). Here a
// named character whose bodyguard unit has the EDU accent A speaks with the accent "<A>Strat", if the
// mod defines that accent and gives it to no faction. A mod without such an accent is unchanged.
//
//   CHARACTER: +0x180 commanded army, +0x190 own bodyguard unit (0x1008afcb0), +0xD0 type record
//              (first int: 6 captain, 7 named character)
//   ARMY:      +0x80 units, +0x8C count
//   UNIT:      +0x480 EDU entry, +0x718 the general riding with this unit
//   EDU entry: +0x80 accent (char*, null without an `accent` line; battle reads it at 0x1003e2094)
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "hook_engine.h"
#include "hooks_modules.h"
#include "qol_features.h"

namespace mfmtw::feral {
namespace {

constexpr uint64_t kCallVocalLookup = 0x1003c8ec0ULL;  // in the character vocal player; rbx = CHARACTER
constexpr uint64_t kFnVocalLookup = 0x1003db570ULL;    // bank entry or null
constexpr uint64_t kFnAccentByName = 0x1003c90a0ULL;   // index in descr_sounds_accents, or -1
constexpr uint64_t kFactionAccents = 0x103a6e6b8ULL;   // std::vector<int32>: accent of each faction
constexpr uint32_t kNamedCharacter = 7;
constexpr uint32_t kMaxArmyUnits = 256;
constexpr size_t kMaxAccentName = 64;

template <typename T>
T Read(const void* base, size_t off) {
  T value;
  std::memcpy(&value, static_cast<const char*>(base) + off, sizeof(T));
  return value;
}

const void* OwnBodyguard(const void* character) {
  // CHARACTER+0x190 is the character's own bodyguard unit (CHARACTER::get_bodyguard_unit,
  // 0x1008afcb0), kept valid when garrisoned inside a settlement/fort or riding as a secondary
  // general in another army (when +0x180 is null).
  if (const void* guard = Read<const void*>(character, 0x190);
      guard && Read<const void*>(guard, 0x718) == character) {
    return guard;
  }
  const auto* army = Read<const void*>(character, 0x180);
  if (!army) return nullptr;
  const auto* units = Read<const void* const*>(army, 0x80);
  const uint32_t count = Read<uint32_t>(army, 0x8C);
  if (!units || count > kMaxArmyUnits) return nullptr;
  for (uint32_t i = 0; i < count; ++i) {
    if (units[i] && Read<const void*>(units[i], 0x718) == character) return units[i];
  }
  return nullptr;
}

// The accent this character speaks with instead of his faction's, or -1.
int32_t OwnAccent(const void* character) {
  if (!character) return -1;
  const auto* type = Read<const void*>(character, 0xD0);
  if (!type || Read<uint32_t>(type, 0) != kNamedCharacter) return -1;
  const void* unit = OwnBodyguard(character);
  const auto* edu = unit ? Read<const void*>(unit, 0x480) : nullptr;
  const auto* accent = edu ? Read<const char*>(edu, 0x80) : nullptr;
  if (!accent) return -1;
  const size_t length = strnlen(accent, kMaxAccentName);
  if (length == 0 || length == kMaxAccentName) return -1;
  char name[kMaxAccentName + 8];
  std::snprintf(name, sizeof(name), "%sStrat", accent);
  const int32_t index = GameFn<int32_t (*)(const char*)>(kFnAccentByName)(name);
  if (index < 0) return -1;
  const auto* table = GamePtr<const int32_t* const>(kFactionAccents);
  for (const int32_t* it = table[0]; it != table[1]; ++it) {
    if (*it == index) return -1;  // A faction's accent: it stays that faction's voice.
  }
  return index;
}

void* HookedVocalLookup(void* bank, int32_t vocal, int32_t type, int32_t accent, int32_t level,
                        const void* character) {
  const auto lookup =
      GameFn<void* (*)(void*, int32_t, int32_t, int32_t, int32_t)>(kFnVocalLookup);
  const int32_t own = OwnAccent(character);
  if (own >= 0) {
    if (void* entry = lookup(bank, vocal, type, own, level)) {
      mfmtw::qol::DiagLog("voice", "general's own accent %d, vocal %d", own, vocal);
      return entry;
    }
  }
  return lookup(bank, vocal, type, accent, level);  // nothing recorded for it: the faction's voice
}

}  // namespace

HookStats InstallCharacterVoiceHooks() {
  static constexpr uint8_t kCall[5] = {0xE8, 0xAB, 0x26, 0x01, 0x00};  // callq the bank lookup
  // mov %rbx,%r9 (the character, as sixth argument); movabs HookedVocalLookup,%rax; jmp *%rax
  uint8_t stub[15] = {0x49, 0x89, 0xD9, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
  const auto target = reinterpret_cast<uint64_t>(&HookedVocalLookup);
  std::memcpy(stub + 5, &target, sizeof(target));
  HookStats stats{};
  if (InstallCallPatch(kCallVocalLookup, sizeof(kCall), kCall, stub, sizeof(stub),
                       "CharacterVoice_lookup")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }
  return stats;
}

}  // namespace mfmtw::feral
