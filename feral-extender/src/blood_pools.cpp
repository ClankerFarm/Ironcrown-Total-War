#include "blood_pools.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

namespace mfmtw::blood {
namespace {

struct PoolRecord {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
  float anim_start_radius = 0.25f;
  float target_radius = 1.0f;
  float spawn_time = 0.0f;
  float anim_start_time = 0.0f;
  float anim_duration = 2.6f;
  float density = 1.0f;
  float seed = 0.0f;
  float shade = 1.0f;
};

struct BloodState {
  PoolRecord pools[kMaxBloodPools];
  size_t count = 0u;
  size_t write_cursor = 0u;
  uint32_t rng_state = 0x9e3779b9u;

  BloodCameraFrame cam{};
  float last_view[16] = {};
  bool has_last_view = false;
};

std::mutex g_blood_mutex;
BloodState g_state;

inline float Smoothstep(float edge0, float edge1, float x) {
  if (edge1 <= edge0) return x >= edge1 ? 1.0f : 0.0f;
  const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

inline uint32_t NextRng(uint32_t& s) {
  s ^= s << 13u;
  s ^= s >> 17u;
  s ^= s << 5u;
  return s;
}

inline float Rand01(uint32_t& s) {
  return static_cast<float>(NextRng(s) & 0x00ffffffu) * (1.0f / 16777216.0f);
}

inline bool ViewsNearlyEqual(const float a[16], const float b[16]) {
  for (int i = 0; i < 16; ++i) {
    if (std::fabs(a[i] - b[i]) > 1e-4f) return false;
  }
  return true;
}

inline float ComputeCurrentRadius(const PoolRecord& p, float now_sec) {
  const float anim_age = std::max(0.0f, now_sec - p.anim_start_time);
  const float t = Smoothstep(0.0f, p.anim_duration, anim_age);
  return p.anim_start_radius + (p.target_radius - p.anim_start_radius) * t;
}

void AppendPoolLocked(float x, float y, float z, float target_radius, float density, float shade,
                      float now_sec) {
  PoolRecord rec{};
  rec.x = x;
  rec.y = y;
  rec.z = z;
  rec.anim_start_radius = target_radius * 0.22f;
  rec.target_radius = target_radius;
  rec.spawn_time = now_sec;
  rec.anim_start_time = now_sec;
  rec.anim_duration = 2.6f;
  rec.density = density;
  rec.seed = Rand01(g_state.rng_state) * 628.3185f;
  rec.shade = shade;

  g_state.pools[g_state.write_cursor] = rec;
  g_state.write_cursor = (g_state.write_cursor + 1u) % kMaxBloodPools;
  if (g_state.count < kMaxBloodPools) {
    ++g_state.count;
  }
}

}  // namespace

void MulRowMajor4x4(const float a[16], const float b[16], float out[16]) {
  float tmp[16];
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      tmp[r * 4 + c] = a[r * 4 + 0] * b[0 * 4 + c] + a[r * 4 + 1] * b[1 * 4 + c] +
                       a[r * 4 + 2] * b[2 * 4 + c] + a[r * 4 + 3] * b[3 * 4 + c];
    }
  }
  std::memcpy(out, tmp, sizeof(tmp));
}

bool Invert4x4(const float m[16], float out[16]) {
  double inv[16];
  double d[16];
  for (int i = 0; i < 16; ++i) d[i] = static_cast<double>(m[i]);

  inv[0] = d[5] * d[10] * d[15] - d[5] * d[11] * d[14] - d[9] * d[6] * d[15] +
           d[9] * d[7] * d[14] + d[13] * d[6] * d[11] - d[13] * d[7] * d[10];
  inv[4] = -d[4] * d[10] * d[15] + d[4] * d[11] * d[14] + d[8] * d[6] * d[15] -
           d[8] * d[7] * d[14] - d[12] * d[6] * d[11] + d[12] * d[7] * d[10];
  inv[8] = d[4] * d[9] * d[15] - d[4] * d[11] * d[13] - d[8] * d[5] * d[15] +
           d[8] * d[7] * d[13] + d[12] * d[5] * d[11] - d[12] * d[7] * d[9];
  inv[12] = -d[4] * d[9] * d[14] + d[4] * d[10] * d[13] + d[8] * d[5] * d[14] -
            d[8] * d[6] * d[13] - d[12] * d[5] * d[10] + d[12] * d[6] * d[9];

  inv[1] = -d[1] * d[10] * d[15] + d[1] * d[11] * d[14] + d[9] * d[2] * d[15] -
           d[9] * d[3] * d[14] - d[13] * d[2] * d[11] + d[13] * d[3] * d[10];
  inv[5] = d[0] * d[10] * d[15] - d[0] * d[11] * d[14] - d[8] * d[2] * d[15] +
           d[8] * d[3] * d[14] + d[12] * d[2] * d[11] - d[12] * d[3] * d[10];
  inv[9] = -d[0] * d[9] * d[15] + d[0] * d[11] * d[13] + d[8] * d[1] * d[15] -
           d[8] * d[3] * d[13] - d[12] * d[1] * d[11] + d[12] * d[3] * d[9];
  inv[13] = d[0] * d[9] * d[14] - d[0] * d[10] * d[13] - d[8] * d[1] * d[14] +
            d[8] * d[2] * d[13] + d[12] * d[1] * d[10] - d[12] * d[2] * d[9];

  inv[2] = d[1] * d[6] * d[15] - d[1] * d[7] * d[14] - d[5] * d[2] * d[15] +
           d[5] * d[3] * d[14] + d[13] * d[2] * d[7] - d[13] * d[3] * d[6];
  inv[6] = -d[0] * d[6] * d[15] + d[0] * d[7] * d[14] + d[4] * d[2] * d[15] -
           d[4] * d[3] * d[14] - d[12] * d[2] * d[7] + d[12] * d[3] * d[6];
  inv[10] = d[0] * d[5] * d[15] - d[0] * d[7] * d[13] - d[4] * d[1] * d[15] +
            d[4] * d[3] * d[13] + d[12] * d[1] * d[7] - d[12] * d[3] * d[5];
  inv[14] = -d[0] * d[5] * d[14] + d[0] * d[6] * d[13] + d[4] * d[1] * d[14] -
            d[4] * d[2] * d[13] - d[12] * d[1] * d[6] + d[12] * d[2] * d[5];

  inv[3] = -d[1] * d[6] * d[11] + d[1] * d[7] * d[10] + d[5] * d[2] * d[11] -
           d[5] * d[3] * d[10] - d[9] * d[2] * d[7] + d[9] * d[3] * d[6];
  inv[7] = d[0] * d[6] * d[11] - d[0] * d[7] * d[10] - d[4] * d[2] * d[11] +
           d[4] * d[3] * d[10] + d[8] * d[2] * d[7] - d[8] * d[3] * d[6];
  inv[11] = -d[0] * d[5] * d[11] + d[0] * d[7] * d[9] + d[4] * d[1] * d[11] -
            d[4] * d[3] * d[9] - d[8] * d[1] * d[7] + d[8] * d[3] * d[5];
  inv[15] = d[0] * d[5] * d[10] - d[0] * d[6] * d[9] - d[4] * d[1] * d[10] +
            d[4] * d[2] * d[9] + d[8] * d[1] * d[6] - d[8] * d[2] * d[5];

  const double det = d[0] * inv[0] + d[1] * inv[4] + d[2] * inv[8] + d[3] * inv[12];
  if (!std::isfinite(det) || std::fabs(det) < 1e-12) {
    return false;
  }
  const double inv_det = 1.0 / det;
  for (int i = 0; i < 16; ++i) {
    const double v = inv[i] * inv_det;
    if (!std::isfinite(v)) return false;
    out[i] = static_cast<float>(v);
  }
  return true;
}

void ExtractEyeFromLookAtLH(const float v[16], float out_eye[3]) {
  // For an orthonormal LookAtLH row-major view matrix:
  //   V[0,4,8] = right, V[1,5,9] = up, V[2,6,10] = fwd,
  //   V[12] = -dot(eye, right), V[13] = -dot(eye, up), V[14] = -dot(eye, fwd).
  // Therefore eye = -(V[12]*right + V[13]*up + V[14]*fwd).
  out_eye[0] = -(v[0] * v[12] + v[1] * v[13] + v[2] * v[14]);
  out_eye[1] = -(v[4] * v[12] + v[5] * v[13] + v[6] * v[14]);
  out_eye[2] = -(v[8] * v[12] + v[9] * v[13] + v[10] * v[14]);
}

bool BuildCameraSlice(const float view[16], const float proj[16], const float vp_norm[4],
                      float min_z, float max_z, float z_near, float z_far,
                      BloodCameraSlice* out_slice) {
  if (!view || !proj || !vp_norm || !out_slice) return false;
  if (!std::isfinite(min_z) || !std::isfinite(max_z) || max_z <= min_z + 1e-5f) return false;
  if (!std::isfinite(z_near) || !std::isfinite(z_far) || z_near <= 0.0f || z_far <= z_near) {
    return false;
  }
  if (!std::isfinite(vp_norm[0]) || !std::isfinite(vp_norm[1]) || !std::isfinite(vp_norm[2]) ||
      !std::isfinite(vp_norm[3]) || vp_norm[2] <= 0.01f || vp_norm[3] <= 0.01f) {
    return false;
  }
  for (int i = 0; i < 16; ++i) {
    if (!std::isfinite(view[i]) || !std::isfinite(proj[i])) return false;
  }

  float vp[16];
  float inv_vp[16];
  MulRowMajor4x4(view, proj, vp);
  if (!Invert4x4(vp, inv_vp)) return false;

  std::memcpy(out_slice->view_proj, vp, sizeof(vp));
  std::memcpy(out_slice->inv_view_proj, inv_vp, sizeof(inv_vp));
  out_slice->vp_norm[0] = std::clamp(vp_norm[0], 0.0f, 1.0f);
  out_slice->vp_norm[1] = std::clamp(vp_norm[1], 0.0f, 1.0f);
  out_slice->vp_norm[2] = std::clamp(vp_norm[2], 0.01f, 1.0f - out_slice->vp_norm[0]);
  out_slice->vp_norm[3] = std::clamp(vp_norm[3], 0.01f, 1.0f - out_slice->vp_norm[1]);
  out_slice->min_z = std::clamp(min_z, 0.0f, 1.0f);
  out_slice->max_z = std::clamp(max_z, out_slice->min_z + 1e-4f, 1.0f);
  out_slice->z_near = z_near;
  out_slice->z_far = z_far;
  return true;
}

float MonotonicSeconds() {
  static const auto kStart = std::chrono::steady_clock::now();
  const auto now = std::chrono::steady_clock::now();
  return std::chrono::duration<float>(now - kStart).count();
}

void RecordSoldierDeath(float x, float y, float z, bool is_mount, float now_sec,
                        float heading_rad) {
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(now_sec)) {
    return;
  }
  if (!std::isfinite(heading_rad)) heading_rad = 0.0f;
  if (std::fabs(x) > 10000.0f || std::fabs(y) > 5000.0f || std::fabs(z) > 10000.0f) {
    return;
  }

  std::lock_guard<std::mutex> lock(g_blood_mutex);

  // Subtle jitter around the corpse center so corpses in tight formations form organic puddles.
  // For horses, offset slightly outward from the torso center so ground blood peeks out around
  // the horse's body instead of hiding completely beneath its wide flank.
  const float j_angle = Rand01(g_state.rng_state) * 6.2831853f;
  const float j_dist = is_mount ? (0.34f + Rand01(g_state.rng_state) * 0.28f)
                                : (Rand01(g_state.rng_state) * 0.24f);
  const float px = x + std::cos(j_angle) * j_dist;
  const float pz = z + std::sin(j_angle) * j_dist;

  // Ditch / chokepoint pile-up merging: if bodies are already stacked right here, expand and
  // deepen the existing pool instead of burning ring-buffer slots on identical coordinates.
  constexpr float kMergeRadiusSq = 0.52f * 0.52f;
  constexpr float kMergeHeight = 0.60f;
  size_t merge_idx = g_state.count;
  float best_dist_sq = kMergeRadiusSq;
  for (size_t i = 0; i < g_state.count; ++i) {
    const PoolRecord& p = g_state.pools[i];
    if (std::fabs(p.y - y) > kMergeHeight) continue;
    const float dx = p.x - px;
    const float dz = p.z - pz;
    const float d2 = dx * dx + dz * dz;
    if (d2 < best_dist_sq) {
      best_dist_sq = d2;
      merge_idx = i;
    }
  }

  // Percentage-based bleed amount & subtle per-body shade variation:
  // Not every casualty bleeds heavily — some leave a small light stain while others form a full
  // pool. Horses use the same percentages and sizes as men.
  const float bleed_roll = Rand01(g_state.rng_state);
  const float r_var = Rand01(g_state.rng_state);
  const float d_var = Rand01(g_state.rng_state);
  const float pool_shade = 0.78f + Rand01(g_state.rng_state) * 0.38f;  // 0.78..1.16

  float base_r = 0.85f;
  float init_density = 0.90f;
  float bleed_scale = 0.75f;
  if (bleed_roll < 0.20f) {
    base_r = 0.36f + r_var * 0.20f;
    init_density = 0.55f + d_var * 0.17f;
    bleed_scale = 0.30f;
  } else if (bleed_roll < 0.50f) {
    base_r = 0.60f + r_var * 0.28f;
    init_density = 0.80f + d_var * 0.16f;
    bleed_scale = 0.58f;
  } else if (bleed_roll < 0.78f) {
    base_r = 0.90f + r_var * 0.30f;
    init_density = 0.98f + d_var * 0.16f;
    bleed_scale = 0.85f;
  } else {
    base_r = 1.18f + r_var * 0.24f;
    init_density = 1.15f + d_var * 0.20f;
    bleed_scale = 1.00f;
  }

  if (merge_idx < g_state.count) {
    PoolRecord& p = g_state.pools[merge_idx];
    const float cur_r = ComputeCurrentRadius(p, now_sec);
    p.anim_start_radius = cur_r;
    p.anim_start_time = now_sec;
    p.anim_duration = 1.5f;
    const float grow_step = 0.24f * bleed_scale;
    const float dens_step = 0.45f * bleed_scale;
    p.target_radius = std::min(p.target_radius + grow_step, 2.45f);
    p.density = std::min(p.density + dens_step, 3.0f);
    p.shade = p.shade * 0.75f + pool_shade * 0.25f;

    // For early pile-ups from meaningful bleeders, also spawn a smaller irregular satellite puddle
    // nearby so heaped ditches flow organically instead of looking like one single circle.
    if (p.density <= 2.15f && bleed_scale >= 0.50f) {
      const float sat_angle = Rand01(g_state.rng_state) * 6.2831853f;
      const float sat_dist = 0.48f + Rand01(g_state.rng_state) * 0.42f;
      const float sat_r = (0.58f + Rand01(g_state.rng_state) * 0.42f) * bleed_scale;
      const float sat_shade = 0.78f + Rand01(g_state.rng_state) * 0.38f;
      AppendPoolLocked(px + std::cos(sat_angle) * sat_dist, y, pz + std::sin(sat_angle) * sat_dist,
                       sat_r, 0.90f + 0.25f * bleed_scale, sat_shade, now_sec);
    }
    return;
  }

  AppendPoolLocked(px, y, pz, base_r, init_density, pool_shade, now_sec);

  // For ~35% of dead horses, also place a small subtle pool near the horse's head/neck
  // (~1.05m forward along engine heading: fwd.x = sin(yaw), fwd.z = cos(yaw)).
  if (is_mount && Rand01(g_state.rng_state) < 0.35f) {
    const float head_dist = 0.95f + Rand01(g_state.rng_state) * 0.30f;
    const float side_jitter = (Rand01(g_state.rng_state) - 0.5f) * 0.36f;
    const float fwd_x = std::sin(heading_rad);
    const float fwd_z = std::cos(heading_rad);
    const float hx = x + fwd_x * head_dist + fwd_z * side_jitter;
    const float hz = z + fwd_z * head_dist - fwd_x * side_jitter;
    const float head_r = 0.34f + Rand01(g_state.rng_state) * 0.22f;
    const float head_d = 0.72f + Rand01(g_state.rng_state) * 0.22f;
    const float head_shade = 0.78f + Rand01(g_state.rng_state) * 0.38f;
    AppendPoolLocked(hx, y, hz, head_r, head_d, head_shade, now_sec);
  }
}

void RecordCameraSlice(const float view[16], const float proj[16], const float vp_norm[4],
                       float min_z, float max_z, float z_near, float z_far, float now_sec) {
  BloodCameraSlice slice{};
  if (!BuildCameraSlice(view, proj, vp_norm, min_z, max_z, z_near, z_far, &slice)) {
    return;
  }

  std::lock_guard<std::mutex> lock(g_blood_mutex);

  // Start a fresh frame slice list if the camera moved or > 250ms elapsed since the previous slice
  // (heavy battles / meteor explosions can hitch > 60ms between layer 0 and layer 7 of one frame).
  const bool same_frame = g_state.has_last_view && ViewsNearlyEqual(view, g_state.last_view) &&
                          (now_sec - g_state.cam.timestamp_sec) < 0.250f;
  if (!same_frame) {
    g_state.cam.slice_count = 0u;
    std::memcpy(g_state.last_view, view, sizeof(g_state.last_view));
    g_state.has_last_view = true;
    ExtractEyeFromLookAtLH(view, g_state.cam.eye_xyz);
  }

  // Deduplicate slices with matching [min_z, max_z] within the same frame.
  // Keep the primary terrain/unit slice (smaller z_near, e.g. 1.0) instead of letting Feral's
  // Layer 7 Z-biased overlay pass (z_near = 1.05) overwrite it and shift unprojected depth by +5%.
  for (uint32_t i = 0; i < g_state.cam.slice_count; ++i) {
    BloodCameraSlice& existing = g_state.cam.slices[i];
    if (std::fabs(existing.min_z - slice.min_z) < 1e-3f &&
        std::fabs(existing.max_z - slice.max_z) < 1e-3f) {
      const bool same_vp = std::fabs(existing.vp_norm[0] - slice.vp_norm[0]) < 1e-3f &&
                           std::fabs(existing.vp_norm[1] - slice.vp_norm[1]) < 1e-3f &&
                           std::fabs(existing.vp_norm[2] - slice.vp_norm[2]) < 1e-3f &&
                           std::fabs(existing.vp_norm[3] - slice.vp_norm[3]) < 1e-3f;
      if (!same_vp || slice.z_near <= existing.z_near + 1e-3f) {
        existing = slice;
      }
      g_state.cam.timestamp_sec = now_sec;
      g_state.cam.valid = true;
      return;
    }
  }

  if (g_state.cam.slice_count < kMaxCameraSlices) {
    g_state.cam.slices[g_state.cam.slice_count++] = slice;
  } else {
    g_state.cam.slices[kMaxCameraSlices - 1u] = slice;
  }
  g_state.cam.timestamp_sec = now_sec;
  g_state.cam.valid = true;
}

void InvalidateCamera() {
  std::lock_guard<std::mutex> lock(g_blood_mutex);
  g_state.cam.valid = false;
  g_state.cam.slice_count = 0u;
  g_state.has_last_view = false;
}

void ClearBloodPools() {
  std::lock_guard<std::mutex> lock(g_blood_mutex);
  g_state.count = 0u;
  g_state.write_cursor = 0u;
  g_state.cam.valid = false;
  g_state.cam.slice_count = 0u;
  g_state.has_last_view = false;
}

size_t SnapshotForRender(BloodCameraFrame* out_cam, BloodPoolInstance* out_instances,
                         size_t max_instances, float now_sec) {
  if (!out_cam || !out_instances || max_instances == 0u) return 0u;

  std::lock_guard<std::mutex> lock(g_blood_mutex);
  if (!g_state.cam.valid || g_state.cam.slice_count == 0u || g_state.count == 0u) {
    out_cam->valid = false;
    return 0u;
  }
  // Never project blood pools with a stale camera (e.g. loading screen / post-battle summary),
  // while tolerating brief heavy-mod frame spikes without blinking off.
  if ((now_sec - g_state.cam.timestamp_sec) > 1.0f) {
    out_cam->valid = false;
    return 0u;
  }

  *out_cam = g_state.cam;
  const size_t n = std::min(g_state.count, max_instances);
  for (size_t i = 0; i < n; ++i) {
    const PoolRecord& p = g_state.pools[i];
    BloodPoolInstance& dst = out_instances[i];
    dst.x = p.x;
    dst.y = p.y;
    dst.z = p.z;
    dst.radius = ComputeCurrentRadius(p, now_sec);
    dst.age_sec = std::max(0.0f, now_sec - p.spawn_time);
    dst.density = p.density;
    dst.seed = p.seed;
    dst.shade = p.shade;
  }
  return n;
}

size_t ActiveBloodPoolCount() {
  std::lock_guard<std::mutex> lock(g_blood_mutex);
  return g_state.count;
}

}  // namespace mfmtw::blood
