#pragma once

// Pure decisions for the markers shown while Space is held. No engine access here, so that
// feral-extender/tests/formation_markers_test.cpp can exercise them.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mfmtw::markers {

// What the engine builds one unit's Space marker from. Raw bit patterns, only ever compared.
// Only units that get a marker are listed, so an order that ends removes its entry.
struct OrderState {
  const void* unit = nullptr;
  uint32_t dest_x = 0;
  uint32_t dest_z = 0;
  uint32_t facing = 0;
  uint32_t param_64 = 0;
  uint32_t param_68 = 0;
  uint32_t param_6c = 0;
  uint32_t param_70 = 0;

  friend bool operator==(const OrderState&, const OrderState&) = default;
};

// Higher value wins when one unit has markers from several sources.
enum class MarkerSource : uint8_t {
  Feedback = 0,  // the engine's short-lived "order given" marker
  Preview = 1,   // built when Space goes down
  Placing = 2,   // being dragged out right now (and every other engine marker)
};

struct Marker {
  const void* unit = nullptr;  // identity only, never dereferenced
  MarkerSource source = MarkerSource::Placing;
  bool live = false;        // the engine supplies it, with soldiers, this frame
  bool registered = false;  // still in the engine's marker list
};

// Which markers to draw: at most one source per unit. A marker the engine is not supplying this
// frame (our held copy) is used only if the unit has nothing live. Only a Space preview may be held
// after the engine dropped it from its list; anything else is gone the moment the engine removes it.
inline std::vector<bool> SelectMarkers(const std::vector<Marker>& markers) {
  const auto usable = [](const Marker& m) {
    return m.live || m.registered || m.source == MarkerSource::Preview;
  };
  std::vector<bool> draw(markers.size(), false);
  for (size_t i = 0; i < markers.size(); ++i) {
    const Marker& m = markers[i];
    if (!usable(m)) continue;
    bool beaten = false;
    for (size_t j = 0; j < markers.size() && m.unit && !beaten; ++j) {
      const Marker& other = markers[j];
      if (j == i || other.unit != m.unit || !usable(other)) continue;
      beaten = other.live != m.live ? other.live : other.source > m.source;
    }
    draw[i] = !beaten;
  }
  return draw;
}

}  // namespace mfmtw::markers
