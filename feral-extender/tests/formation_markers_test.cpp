#include "formation_markers.h"

#include <cstdio>
#include <cstdlib>

using mfmtw::markers::Marker;
using mfmtw::markers::MarkerSource;
using mfmtw::markers::OrderState;
using mfmtw::markers::SelectMarkers;

#define CHECK(expr)                                                       \
  do {                                                                    \
    if (!(expr)) {                                                        \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
      std::exit(1);                                                       \
    }                                                                     \
  } while (0)

int main() {
  const int a = 0, b = 0;  // two units, identity only
  constexpr auto kPreview = MarkerSource::Preview;
  constexpr auto kPlacing = MarkerSource::Placing;
  constexpr auto kFeedback = MarkerSource::Feedback;
  const auto live = [](const void* u, MarkerSource s) { return Marker{u, s, true, true}; };
  const auto held = [](const void* u, MarkerSource s, bool reg) { return Marker{u, s, false, reg}; };
  using Draw = std::vector<bool>;

  // Dragging one unit hides only that unit's old marker.
  CHECK((SelectMarkers({live(&a, kPreview), live(&b, kPreview), live(&a, kPlacing)}) ==
         Draw{false, true, true}));
  // The order-given flash never doubles a unit that already has a Space marker.
  CHECK((SelectMarkers({live(&a, kFeedback), live(&a, kPreview), live(&b, kFeedback)}) ==
         Draw{false, true, true}));
  // A held copy never doubles something live, whatever its source.
  CHECK((SelectMarkers({live(&a, kPreview), held(&a, kPlacing, true)}) == Draw{true, false}));
  // A Space marker that blinks out of the engine's list is bridged.
  CHECK((SelectMarkers({held(&a, kPreview, false)}) == Draw{true}));
  // A drag or flash marker the engine removed is gone at once; one still listed is bridged.
  CHECK((SelectMarkers({held(&a, kPlacing, false), held(&b, kFeedback, false)}) ==
         Draw{false, false}));
  CHECK((SelectMarkers({held(&a, kPlacing, true)}) == Draw{true}));
  // Markers with no unit are left alone.
  CHECK((SelectMarkers({live(nullptr, kPlacing), live(nullptr, kFeedback)}) == Draw{true, true}));

  // Order changes: moved, ended and new orders all differ; an identical walk does not.
  OrderState first;
  first.unit = &a;
  first.dest_x = 100;
  OrderState second = first;
  second.unit = &b;
  const std::vector<OrderState> built{first, second};
  CHECK((built == std::vector<OrderState>{first, second}));
  auto moved = built;
  moved[0].dest_x = 101;
  CHECK(moved != built);
  auto turned = built;
  turned[1].facing = 7;
  CHECK(turned != built);
  CHECK((std::vector<OrderState>{first} != built));
  CHECK(std::vector<OrderState>{} != built);

  std::puts("formation_markers_test: OK");
  return 0;
}
