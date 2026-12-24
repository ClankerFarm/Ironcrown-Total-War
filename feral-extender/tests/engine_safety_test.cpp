#include "engine_safety_helpers.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

using mfmtw::feral::safety::BuildModPrefixedDataPath;
using mfmtw::feral::safety::HasAnyLoadedRigidLod;
using mfmtw::feral::safety::RigidLodSet;
using mfmtw::feral::safety::SelectRigidLodSafe;

namespace {

void TestBuildModPrefixedDataPath() {
  std::string out;

  // Standard forward-slash data/ path.
  assert(BuildModPrefixedDataPath("mods/BOTETv3",
                                  "data/models_missile/botet_ballista_bolt_vanilla.cas", &out));
  assert(out == "mods/BOTETv3/data/models_missile/botet_ballista_bolt_vanilla.cas");

  // Windows backslashes, uppercase DATA\, trailing slash on mod_dir, leading ./
  assert(BuildModPrefixedDataPath("mods\\BOTETv3\\",
                                  ".\\DATA\\models_missile\\botet_slingstone.cas", &out));
  assert(out == "mods/BOTETv3/DATA/models_missile/botet_slingstone.cas");

  // Already mod-prefixed or non-data paths must not be rewritten.
  assert(!BuildModPrefixedDataPath("mods/BOTETv3", "mods/BOTETv3/data/foo.cas", &out));
  assert(!BuildModPrefixedDataPath("mods/BOTETv3", "packs/data_0.pack", &out));
  assert(!BuildModPrefixedDataPath("mods/BOTETv3", "data_extra/foo.cas", &out));
  assert(!BuildModPrefixedDataPath("", "data/models_missile/foo.cas", &out));
  assert(!BuildModPrefixedDataPath("mods/BOTETv3", nullptr, &out));
}

void TestSelectRigidLodSafe() {
  // Null or empty set must never underflow or crash at any detail level.
  assert(SelectRigidLodSafe(nullptr, 10.0f, 0u) == nullptr);

  RigidLodSet empty{};
  assert(!HasAnyLoadedRigidLod(&empty));
  for (uint32_t d = 0u; d <= 7u; ++d) {
    assert(SelectRigidLodSafe(&empty, 0.0f, d) == nullptr);
    assert(SelectRigidLodSafe(&empty, 1e9f, d) == nullptr);
  }

  // Normal 3-LOD set.
  int m0 = 0, m1 = 1, m2 = 2;
  RigidLodSet set{};
  set.count = 3u;
  set.models[0] = &m0;
  set.models[1] = &m1;
  set.models[2] = &m2;
  set.dist_sq[0] = 100.0f;
  set.dist_sq[1] = 400.0f;
  set.dist_sq[2] = 1e9f;
  assert(HasAnyLoadedRigidLod(&set));

  // Detail 0/1 -> lowest detail (count-1).
  assert(SelectRigidLodSafe(&set, 0.0f, 0u) == &m2);
  assert(SelectRigidLodSafe(&set, 0.0f, 1u) == &m2);
  // Detail 2/3 -> starts at 1, advances if dist_sq > dist_sq[1].
  assert(SelectRigidLodSafe(&set, 50.0f, 2u) == &m1);
  assert(SelectRigidLodSafe(&set, 400.0f, 3u) == &m1);
  assert(SelectRigidLodSafe(&set, 500.0f, 3u) == &m2);
  // Detail 4 -> starts at 0, advances by dist_sq.
  assert(SelectRigidLodSafe(&set, 50.0f, 4u) == &m0);
  assert(SelectRigidLodSafe(&set, 150.0f, 4u) == &m1);
  assert(SelectRigidLodSafe(&set, 500.0f, 4u) == &m2);
  // Detail 5 -> always highest detail (0).
  assert(SelectRigidLodSafe(&set, 999999.0f, 5u) == &m0);
  // NaN distance must stay on starting LOD.
  const float nan = std::numeric_limits<float>::quiet_NaN();
  assert(SelectRigidLodSafe(&set, nan, 4u) == &m0);

  // Partial failure: LOD 1 & 2 failed to load -> must fall back to loaded LOD 0.
  RigidLodSet partial{};
  partial.count = 3u;
  partial.models[0] = &m0;
  partial.models[1] = nullptr;
  partial.models[2] = nullptr;
  partial.dist_sq[0] = 100.0f;
  partial.dist_sq[1] = 400.0f;
  partial.dist_sq[2] = 1e9f;
  assert(HasAnyLoadedRigidLod(&partial));
  for (uint32_t d = 0u; d <= 5u; ++d) {
    assert(SelectRigidLodSafe(&partial, 500.0f, d) == &m0);
  }

  // All LOD pointers null -> returns nullptr cleanly.
  RigidLodSet all_null{};
  all_null.count = 2u;
  assert(!HasAnyLoadedRigidLod(&all_null));
  for (uint32_t d = 0u; d <= 5u; ++d) {
    assert(SelectRigidLodSafe(&all_null, 50.0f, d) == nullptr);
  }

  // Out-of-bounds count clamped to kMaxRigidLods (8).
  RigidLodSet huge{};
  huge.count = 999u;
  huge.models[7] = &m2;
  assert(SelectRigidLodSafe(&huge, 0.0f, 0u) == &m2);
}

}  // namespace

int main() {
  TestBuildModPrefixedDataPath();
  TestSelectRigidLodSafe();
  std::printf("engine_safety_test: ok\n");
  return 0;
}
