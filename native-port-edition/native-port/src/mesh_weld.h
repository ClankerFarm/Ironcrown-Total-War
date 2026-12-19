#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <span>
#include <vector>

namespace mfmtw {

using MeshPosition = std::array<float, 3>;

// The original weld keeps the earlier vertex, removes matching later
// vertices, and skips the vertex shifted into the removed slot. Keep those
// rules while searching only candidates within the X tolerance.
inline bool BuildMeshWeldRemap(std::span<const MeshPosition> positions, float tolerance,
                                std::vector<uint32_t>& remap, std::vector<uint32_t>& kept) {
  if (!std::isnormal(tolerance) || tolerance <= 0) return false;
  for (const auto& position : positions)
    for (float coordinate : position)
      if (coordinate != 0 && !std::isnormal(coordinate)) return false;

  const uint32_t count = static_cast<uint32_t>(positions.size());
  std::vector<uint32_t> by_x(count), next(count + 1);
  remap.resize(count);
  std::iota(by_x.begin(), by_x.end(), 0u);
  std::iota(remap.begin(), remap.end(), 0u);
  std::iota(next.begin(), next.end() - 1, 1u);
  next[count] = count;
  std::sort(by_x.begin(), by_x.end(),
            [&](uint32_t a, uint32_t b) { return positions[a][0] < positions[b][0]; });

  kept.clear();
  std::vector<uint32_t> candidates;
  for (uint32_t i = 0; i < count; ++i) {
    if (remap[i] != i) continue;
    kept.push_back(i);
    const auto& vertex = positions[i];
    const double x = vertex[0];
    auto first = std::lower_bound(by_x.begin(), by_x.end(), x - tolerance,
                                  [&](uint32_t j, double v) { return positions[j][0] < v; });
    auto last = std::upper_bound(first, by_x.end(), x + tolerance,
                                 [&](double v, uint32_t j) { return v < positions[j][0]; });
    candidates.clear();
    for (auto it = first; it != last; ++it) {
      const uint32_t j = *it;
      const auto& other = positions[j];
      if (j > i && remap[j] == j &&
          std::abs(vertex[0] - other[0]) < tolerance &&
          std::abs(vertex[1] - other[1]) < tolerance &&
          std::abs(vertex[2] - other[2]) < tolerance)
        candidates.push_back(j);
    }
    std::sort(candidates.begin(), candidates.end());
    // There is no need to unlink earlier removals from every vertex's
    // chain. Chase links until the immediate surviving neighbor is found.
    uint32_t resume = i + 1;
    for (uint32_t j : candidates) {
      if (j < resume) continue;
      remap[j] = i;
      uint32_t neighbor = next[j];
      while (neighbor < count && remap[neighbor] != neighbor)
        neighbor = next[neighbor];
      next[j] = neighbor;
      resume = neighbor + 1;
    }
  }

  // Each removal maps directly to the original ID of a surviving vertex.
  std::vector<uint32_t> compact(count);
  for (uint32_t i = 0; i < kept.size(); ++i) compact[kept[i]] = i;
  for (uint32_t& index : remap) index = compact[index];
  return true;
}

}  // namespace mfmtw
