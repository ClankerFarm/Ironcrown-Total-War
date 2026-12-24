#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <strings.h>

namespace mfmtw::feral::safety {

// Maximum LOD slots stored in the engine's rigid-model LOD set (0x08..0x88 names,
// 0x88..0xc8 model pointers, 0xc8..0xe8 squared distances).
inline constexpr uint32_t kMaxRigidLods = 8u;

struct RigidLodSet {
  uint32_t count;             // +0x00
  uint32_t pad;               // +0x04
  uint8_t names[8][0x10];     // +0x08..+0x87
  void* models[8];            // +0x88..+0xc7
  float dist_sq[8];           // +0xc8..+0xe7
};
static_assert(offsetof(RigidLodSet, models) == 0x88u);
static_assert(offsetof(RigidLodSet, dist_sq) == 0xc8u);

// Rewrites a bare "data/..." (or "data\..." / "./data/...") asset path into
// "<mod_dir>/data/..." with forward slashes. Returns false if no mod is active
// or if the path is not data-prefixed (e.g. already starts with "mods/").
inline bool BuildModPrefixedDataPath(const std::string& mod_dir, const char* path,
                                     std::string* out) {
  if (!path || !out || mod_dir.empty()) return false;

  const char* p = path;
  while (p[0] == '.' && (p[1] == '/' || p[1] == '\\')) {
    p += 2;
  }
  if (strncasecmp(p, "data/", 5) != 0 && strncasecmp(p, "data\\", 5) != 0) {
    return false;
  }

  std::string base = mod_dir;
  for (char& ch : base) {
    if (ch == '\\') ch = '/';
  }
  while (!base.empty() && base.back() == '/') {
    base.pop_back();
  }
  if (base.empty()) return false;

  std::string rel(p);
  for (char& ch : rel) {
    if (ch == '\\') ch = '/';
  }

  out->clear();
  out->reserve(base.size() + 1u + rel.size());
  out->append(base);
  out->push_back('/');
  out->append(rel);
  return true;
}

inline bool HasAnyLoadedRigidLod(const RigidLodSet* set) {
  if (!set || set->count == 0u) return false;
  const uint32_t count = std::min<uint32_t>(set->count, kMaxRigidLods);
  for (uint32_t i = 0u; i < count; ++i) {
    if (set->models[i] != nullptr) return true;
  }
  return false;
}

// Bounds-safe replacement for LodSet::SelectLOD (0x1000b4950).
// Matches the stock detail-level switch (0..5), prevents count==0 underflow
// (0 - 1 = 0xffffffff OOB read), and falls back to any loaded non-null LOD
// when the selected slot is empty.
inline void* SelectRigidLodSafe(const RigidLodSet* set, float dist_sq, uint32_t detail_level) {
  if (!set || set->count == 0u) return nullptr;
  const uint32_t count = std::min<uint32_t>(set->count, kMaxRigidLods);

  uint32_t idx = 0u;
  switch (detail_level) {
    case 0u:
    case 1u:
      idx = count - 1u;
      break;
    case 2u:
    case 3u:
      idx = (count < 2u) ? (count - 1u) : 1u;
      while (idx + 1u < count && dist_sq > set->dist_sq[idx]) {
        ++idx;
      }
      break;
    case 4u:
      idx = 0u;
      while (idx + 1u < count && dist_sq > set->dist_sq[idx]) {
        ++idx;
      }
      break;
    case 5u:
    default:
      idx = 0u;
      break;
  }

  if (set->models[idx] != nullptr) return set->models[idx];
  for (uint32_t i = 0u; i < count; ++i) {
    if (set->models[i] != nullptr) return set->models[i];
  }
  return nullptr;
}

}  // namespace mfmtw::feral::safety
