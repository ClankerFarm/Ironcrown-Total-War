#include "mesh_weld.h"

#include <cassert>
#include <iostream>
#include <limits>
#include <random>

using mfmtw::MeshPosition;

int main() {
  std::mt19937 random(42);
  for (uint32_t size = 1; size <= 128; ++size) {
    for (float tolerance : {0.5f, 1.0f, 1.5f, 5.0f}) {
      std::vector<MeshPosition> positions(size);
      for (auto& position : positions)
        for (float& coordinate : position)
          coordinate = float(int(random() % 25) - 12) * 0.5f;

      std::vector<uint32_t> reference_kept(size), reference_remap(size);
      std::iota(reference_kept.begin(), reference_kept.end(), 0u);
      std::iota(reference_remap.begin(), reference_remap.end(), 0u);
      // Reference follows the original game: erase in place and remap
      // every original index after each removal.
      for (uint32_t i = 0; i < reference_kept.size(); ++i) {
        const auto& a = positions[reference_kept[i]];
        for (uint32_t j = i + 1; j < reference_kept.size(); ++j) {
          const auto& b = positions[reference_kept[j]];
          if (std::abs(a[0] - b[0]) >= tolerance || std::abs(a[1] - b[1]) >= tolerance ||
              std::abs(a[2] - b[2]) >= tolerance)
            continue;
          reference_kept.erase(reference_kept.begin() + j);
          for (uint32_t& index : reference_remap) {
            if (index == j) index = i;
            else if (index > j) --index;
          }
        }
      }
      std::vector<uint32_t> remap, kept;
      assert(mfmtw::BuildMeshWeldRemap(positions, tolerance, remap, kept));
      assert(kept == reference_kept);
      assert(remap == reference_remap);
    }
  }

  std::vector<uint32_t> remap, kept;
  const std::vector<MeshPosition> nonfinite{{0, std::numeric_limits<float>::quiet_NaN(), 0}};
  assert(!mfmtw::BuildMeshWeldRemap(nonfinite, 1, remap, kept));
  assert(!mfmtw::BuildMeshWeldRemap({}, 0, remap, kept));
  std::cout << "Mesh weld matches the original delete-and-remap order\n";
}
