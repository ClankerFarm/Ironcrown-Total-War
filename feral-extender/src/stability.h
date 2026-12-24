#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

// Process-lifetime counters. No allocation, locks or logging on the render path.
namespace ironstats {
enum Event {
  Timer, Pool, Dispatch, InvalidObject, InvalidTable, BadCall, BadWrapped,
  ResizeSuppressed, ViewportRestored, FrameRelease, RenderBlocked, ModelLoadFailed,
  LodGuard, AssetResolved, BoundsGuard, FormationGuard, TextureRecovered, TextureSkipped,
  Stalls, Resumed, Fatal, Exceptions, Count
};
inline constexpr const char* labels[] = {
    "timer", "pool", "dispatch", "invalid_object", "invalid_table", "bad_call", "bad_wrapped",
    "window_shrink_blocked", "viewport_restored", "stuck_frame_release", "render_blocked",
    "model_load_failed", "lod_guard", "asset_resolved", "bounds_guard", "formation_guard", "texture_recovered",
    "texture_skipped", "watchdog_stalls", "heartbeat_resumed", "fatal_signals", "exceptions"};
static_assert(sizeof(labels) / sizeof(*labels) == Count);
using Counter = std::atomic<uint64_t>;
static_assert(Counter::is_always_lock_free);
inline constinit Counter events[Count]{};
inline uint64_t Record(Event event, uint64_t amount = 1) {
  return events[event].fetch_add(amount, std::memory_order_relaxed) + amount;
}

struct Site {
  uintptr_t address;
  const char* name;
  Counter blocks;
};
inline constexpr size_t capacity = 64;
inline constinit Site sites[capacity]{};
inline constinit size_t site_count = 0;

// Register before enabling the wall. A match only means the wall rejected
// that destination. It says nothing about executions of the return instruction.
inline void Wall(Event door, Event reason, uintptr_t target = 0) {
  Record(door);
  Record(reason);
  if (!target) return;
  for (size_t i = 0; i < site_count; ++i) {
    if (sites[i].address == target) {
      sites[i].blocks.fetch_add(1, std::memory_order_relaxed);
      return;
    }
  }
}

struct Snapshot {
  uint64_t values[Count];
  uint64_t blocks[capacity];
  bool operator==(const Snapshot&) const = default;
  uint64_t Firewall() const { return values[Timer] + values[Pool] + values[Dispatch]; }
};
inline Snapshot Read() {
  Snapshot s{};
  for (size_t i = 0; i < Count; ++i) s.values[i] = events[i].load(std::memory_order_relaxed);
  for (size_t i = 0; i < site_count; ++i) s.blocks[i] = sites[i].blocks.load(std::memory_order_relaxed);
  return s;
}
}  // namespace ironstats
