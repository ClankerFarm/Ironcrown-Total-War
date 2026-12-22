#include "hooks_modules.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>

#include "feral_addresses.h"

// Records when the game's sound is muted and by what. A battle went silent on 2026-12-22 with the
// "Mute" setting switched on and no known cause. This only reads and logs; it never changes sound.

namespace mfmtw::feral {
namespace {

using SetSoundEnabledFn = void (*)(uint32_t on);
SetSoundEnabledFn g_orig_set_sound_enabled = nullptr;

bool g_installed = false;
std::chrono::steady_clock::time_point g_start;
std::atomic<int> g_last_enabled{-1};   // -1 until the first frame.
std::atomic<int> g_last_disabled{-1};
std::atomic<int> g_in_setter{0};

int SoundEnabled() { return *GamePtr<volatile uint8_t>(addr::kSoundEnabled) != 0 ? 1 : 0; }
int SoundDisabled() { return *GamePtr<volatile uint8_t>(addr::kSoundSystemDisabled) != 0 ? 1 : 0; }

void LogSound(const char* what, uint64_t caller) {
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now() - g_start).count();
  // Battle phase and pause flag, or -1 outside a battle.
  int phase = -1;
  int paused = -1;
  if (const auto* battle = *GamePtr<const uint8_t*>(addr::kBattleStatePtr)) {
    phase = *reinterpret_cast<const int32_t*>(battle);
    paused = battle[0x50];
  }
  std::fprintf(stderr,
               "[ironcrown-feral][sound] +%lld.%03llds %s (sound=%s system=%s battle_phase=%d "
               "battle_paused=%d caller=0x%llx)\n",
               static_cast<long long>(ms / 1000), static_cast<long long>(ms % 1000), what,
               SoundEnabled() ? "on" : "MUTED", SoundDisabled() ? "OFF" : "on", phase, paused,
               static_cast<unsigned long long>(caller));
  std::fflush(stderr);
}

void HookedSetSoundEnabled(uint32_t on) {
  const auto ret = reinterpret_cast<uint64_t>(__builtin_return_address(0));
  const uint64_t caller = ret - GameAddr(0x100000000ULL) + 0x100000000ULL;
  g_in_setter.fetch_add(1);
  const int before = SoundEnabled();
  g_orig_set_sound_enabled(on);
  const int after = SoundEnabled();
  g_last_enabled.store(after);
  g_in_setter.fetch_sub(1);
  if (before != after) LogSound("mute setting changed by the game's own mute function", caller);
}

}  // namespace

void TickSoundWatch() {
  if (!g_installed || g_in_setter.load() != 0) return;
  const int enabled = SoundEnabled();
  const int disabled = SoundDisabled();
  const int previous = g_last_enabled.exchange(enabled);
  const int previous_disabled = g_last_disabled.exchange(disabled);
  if (previous_disabled < 0) {  // First frame; the setter may already have run.
    LogSound("watching the mute setting", 0);
    return;
  }
  if (previous >= 0 && previous != enabled) LogSound("mute setting changed WITHOUT the game's mute function", 0);
  if (previous_disabled != disabled) LogSound("sound system switch changed", 0);
}

HookStats InstallSoundWatchHooks() {
  HookStats stats{};
  static constexpr uint8_t kPreSetSoundEnabled[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
      0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
  g_start = std::chrono::steady_clock::now();
  g_installed = InstallDetour(addr::kFnSetSoundEnabled, 17, kPreSetSoundEnabled,
                              sizeof(kPreSetSoundEnabled),
                              reinterpret_cast<void*>(&HookedSetSoundEnabled),
                              reinterpret_cast<void**>(&g_orig_set_sound_enabled),
                              "Sound::SetEnabled_watch");
  if (g_installed) ++stats.installed;
  else ++stats.failed;
  return stats;
}

}  // namespace mfmtw::feral
