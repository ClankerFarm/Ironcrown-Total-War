#include "blood_pools.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int g_failures = 0;

void Check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

bool Near(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}

// Build exact D3DXMatrixLookAtLH matching Feral's 0x101a37d90 layout.
void MakeLookAtLH(const float eye[3], const float at[3], const float up_in[3], float out[16]) {
  float f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
  const float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
  f[0] /= fl; f[1] /= fl; f[2] /= fl;

  // right = normalize(cross(up, f))
  float r[3] = {
      up_in[1] * f[2] - up_in[2] * f[1],
      up_in[2] * f[0] - up_in[0] * f[2],
      up_in[0] * f[1] - up_in[1] * f[0],
  };
  const float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
  r[0] /= rl; r[1] /= rl; r[2] /= rl;

  // up = cross(f, r)
  float u[3] = {
      f[1] * r[2] - f[2] * r[1],
      f[2] * r[0] - f[0] * r[2],
      f[0] * r[1] - f[1] * r[0],
  };

  out[0] = r[0];  out[1] = u[0];  out[2] = f[0];  out[3] = 0.0f;
  out[4] = r[1];  out[5] = u[1];  out[6] = f[1];  out[7] = 0.0f;
  out[8] = r[2];  out[9] = u[2];  out[10] = f[2]; out[11] = 0.0f;
  out[12] = -(eye[0] * r[0] + eye[1] * r[1] + eye[2] * r[2]);
  out[13] = -(eye[0] * u[0] + eye[1] * u[1] + eye[2] * u[2]);
  out[14] = -(eye[0] * f[0] + eye[1] * f[1] + eye[2] * f[2]);
  out[15] = 1.0f;
}

// Build exact D3DXMatrixPerspectiveOffCenterLH matching Feral's 0x101460390 layout.
void MakePerspOffCenterLH(float l, float r, float b, float t, float n, float f, float out[16]) {
  for (int i = 0; i < 16; ++i) out[i] = 0.0f;
  out[0] = 2.0f * n / (r - l);
  out[5] = 2.0f * n / (t - b);
  out[8] = (l + r) / (l - r);
  out[9] = (t + b) / (b - t);
  out[10] = f / (f - n);
  out[11] = 1.0f;
  out[14] = (n * f) / (n - f);
}

// Simulate Metal's column-major float4x4 * float4 when loaded directly from D3D row-major float[16].
void MetalMatMulVec4(const float m[16], const float v[4], float out[4]) {
  for (int i = 0; i < 4; ++i) {
    out[i] = v[0] * m[0 * 4 + i] + v[1] * m[1 * 4 + i] +
             v[2] * m[2 * 4 + i] + v[3] * m[3 * 4 + i];
  }
}

void TestCameraMatrixRoundTrip() {
  const float eye[3] = {120.0f, 38.5f, -75.0f};
  const float at[3] = {145.0f, 4.0f, -20.0f};
  const float up[3] = {0.0f, 1.0f, 0.0f};

  float view[16];
  float proj[16];
  MakeLookAtLH(eye, at, up, view);
  // Asymmetric frustum (simulating Feral's bottom-HUD crop).
  MakePerspOffCenterLH(-0.95f, 0.95f, -0.35f, 0.72f, 1.2f, 1800.0f, proj);

  float extracted_eye[3] = {};
  mfmtw::blood::ExtractEyeFromLookAtLH(view, extracted_eye);
  Check(Near(extracted_eye[0], eye[0], 1e-2f) && Near(extracted_eye[1], eye[1], 1e-2f) &&
            Near(extracted_eye[2], eye[2], 1e-2f),
        "ExtractEyeFromLookAtLH must recover camera world eye");

  const float vp_norm[4] = {0.0f, 0.0f, 1.0f, 0.78f};
  mfmtw::blood::BloodCameraSlice slice{};
  Check(mfmtw::blood::BuildCameraSlice(view, proj, vp_norm, 0.0f, 0.95f, 1.2f, 1800.0f, &slice),
        "BuildCameraSlice must succeed on valid off-center battle frustum");

  // Project a fallen soldier in a ditch using Metal's column-major multiply, convert depth
  // into slice [min_z, max_z], then unproject back to world space and verify exact recovery.
  const float world[4] = {142.3f, 3.75f, -24.8f, 1.0f};
  float clip[4];
  MetalMatMulVec4(slice.view_proj, world, clip);
  Check(clip[3] > 1.0f, "Soldier in front of camera must have positive clip.w");

  const float ndc_x = clip[0] / clip[3];
  const float ndc_y = clip[1] / clip[3];
  const float ndc_z = clip[2] / clip[3];
  Check(ndc_z > 0.0f && ndc_z < 1.0f, "Clip depth must fall in Metal [0, 1] range");

  const float depth_buf = slice.min_z + ndc_z * (slice.max_z - slice.min_z);
  const float rec_ndc[4] = {ndc_x, ndc_y, (depth_buf - slice.min_z) / (slice.max_z - slice.min_z),
                            1.0f};
  float rec_w[4];
  MetalMatMulVec4(slice.inv_view_proj, rec_ndc, rec_w);
  const float wx = rec_w[0] / rec_w[3];
  const float wy = rec_w[1] / rec_w[3];
  const float wz = rec_w[2] / rec_w[3];

  Check(Near(wx, world[0], 2e-2f) && Near(wy, world[1], 2e-2f) && Near(wz, world[2], 2e-2f),
        "Unprojecting depth buffer pixel via inv_view_proj must recover exact world position");
}

void TestPoolAccumulationAndLifecycle() {
  mfmtw::blood::ClearBloodPools();
  Check(mfmtw::blood::ActiveBloodPoolCount() == 0u, "ClearBloodPools resets count to 0");

  // Record a valid camera slice at t=10.0s.
  const float eye[3] = {0.0f, 25.0f, -30.0f};
  const float at[3] = {0.0f, 0.0f, 0.0f};
  const float up[3] = {0.0f, 1.0f, 0.0f};
  float view[16], proj[16];
  MakeLookAtLH(eye, at, up, view);
  MakePerspOffCenterLH(-0.8f, 0.8f, -0.5f, 0.5f, 1.0f, 1000.0f, proj);
  const float vp_norm[4] = {0.0f, 0.0f, 1.0f, 1.0f};

  // Duplicate slices with same minZ/maxZ deduplicate; Layer 7 Z-biased overlay (z_near=1.05) must
  // NOT overwrite Layer 0 terrain slice (z_near=1.0) even across a 20ms frame span.
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 0.0f, 0.90f, 1.0f, 30000.0f, 10.0f);
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 0.0f, 0.90f, 1.05f, 30000.0f, 10.020f);
  // Degenerate skybox slice [1.0, 1.0] must be rejected cleanly.
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 1.0f, 1.0f, 1.0f, 30000.0f, 10.021f);
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 0.90f, 1.0f, 400.0f, 2000.0f, 10.022f);

  // Reject NaN/out-of-bounds deaths.
  mfmtw::blood::RecordSoldierDeath(NAN, 0.0f, 0.0f, false, 10.0f);
  mfmtw::blood::RecordSoldierDeath(50000.0f, 0.0f, 0.0f, false, 10.0f);
  Check(mfmtw::blood::ActiveBloodPoolCount() == 0u, "Invalid death coordinates must be ignored");

  // Single soldier death in a ditch.
  mfmtw::blood::RecordSoldierDeath(10.0f, 1.0f, 5.0f, false, 10.0f);
  Check(mfmtw::blood::ActiveBloodPoolCount() == 1u, "Single death creates 1 pool");

  mfmtw::blood::BloodCameraFrame cam{};
  mfmtw::blood::BloodPoolInstance inst[16];
  const size_t n0 = mfmtw::blood::SnapshotForRender(&cam, inst, 16, 10.025f);
  Check(n0 == 1u && cam.valid && cam.slice_count == 2u && Near(cam.slices[0].z_near, 1.0f, 1e-3f),
        "Snapshot returns 1 pool, 2 deduplicated Z-slices, and preserves z_near=1.0 over 1.05");
  const float r_start = inst[0].radius;

  // Mid-growth merge monotonicity check: merging a second corpse at t=10.5s must NEVER shrink.
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 0.0f, 1.0f, 1.0f, 1500.0f, 10.50f);
  mfmtw::blood::SnapshotForRender(&cam, inst, 16, 10.50f);
  const float r_before_merge = inst[0].radius;
  mfmtw::blood::RecordSoldierDeath(10.0f, 1.0f, 5.0f, false, 10.50f);
  mfmtw::blood::SnapshotForRender(&cam, inst, 16, 10.52f);
  Check(inst[0].radius >= r_before_merge - 1e-4f,
        "Merging a second death during initial growth must not shrink the pool radius");

  // After 3 seconds, pool has organically expanded to full target radius.
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 0.0f, 1.0f, 1.0f, 1500.0f, 13.0f);
  const size_t n1 = mfmtw::blood::SnapshotForRender(&cam, inst, 16, 13.0f);
  Check(n1 >= 1u && inst[0].radius > r_start * 3.0f,
        "Pool radius expands smoothly over initial seconds");
  const float r_single = inst[0].radius;
  const float d_single = inst[0].density;

  // Multiple soldiers dying in the same ditch spot merge, grow wider, and deepen density.
  for (int i = 0; i < 8; ++i) {
    mfmtw::blood::RecordSoldierDeath(10.0f, 1.0f, 5.0f, false, 13.1f + 0.05f * i);
  }
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 0.0f, 1.0f, 1.0f, 1500.0f, 16.0f);
  const size_t n2 = mfmtw::blood::SnapshotForRender(&cam, inst, 16, 16.0f);
  Check(n2 >= 2u && n2 <= 6u, "Ditch pile-up merges core pool and adds irregular satellites");
  Check(inst[0].radius > r_single + 0.30f && inst[0].density > d_single + 0.8f,
        "Ditch pile-up expands pool radius and increases blood density");
  Check(inst[0].shade >= 0.77f && inst[0].shade <= 1.17f,
        "Per-pool shade variation must stay within expected range");

  // Percentage-based bleed distribution: across 60 separate soldier deaths and 400 mount deaths,
  // verify we get natural size & shade variety for both.
  mfmtw::blood::ClearBloodPools();
  for (int i = 0; i < 60; ++i) {
    mfmtw::blood::RecordSoldierDeath(static_cast<float>(i * 10), 0.0f, 0.0f, false, 10.0f);
  }
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 0.0f, 1.0f, 1.0f, 1500.0f, 14.0f);
  mfmtw::blood::BloodPoolInstance dist_inst[64];
  const size_t nd = mfmtw::blood::SnapshotForRender(&cam, dist_inst, 64, 14.0f);
  float min_sr = 99.0f, max_sr = 0.0f, min_sh = 99.0f, max_sh = 0.0f;
  for (size_t i = 0; i < nd; ++i) {
    if (dist_inst[i].radius < min_sr) min_sr = dist_inst[i].radius;
    if (dist_inst[i].radius > max_sr) max_sr = dist_inst[i].radius;
    if (dist_inst[i].shade < min_sh) min_sh = dist_inst[i].shade;
    if (dist_inst[i].shade > max_sh) max_sh = dist_inst[i].shade;
  }
  Check(nd == 60u && min_sr < 0.56f && max_sr > 1.10f,
        "Soldier deaths must vary naturally from light stains to full blood pools");
  Check(max_sh - min_sh > 0.20f, "Pools must have noticeable per-body color shade variation");

  mfmtw::blood::ClearBloodPools();
  constexpr int kHorses = 400;
  for (int i = 0; i < kHorses; ++i) {
    mfmtw::blood::RecordSoldierDeath(static_cast<float>(i * 10), 0.0f, 0.0f, true, 10.0f, 0.5f);
  }
  mfmtw::blood::RecordCameraSlice(view, proj, vp_norm, 0.0f, 1.0f, 1.0f, 1500.0f, 14.0f);
  mfmtw::blood::BloodPoolInstance mount_inst[800];
  const size_t nm = mfmtw::blood::SnapshotForRender(&cam, mount_inst, 800, 14.0f);
  float max_mr = 0.0f;
  for (size_t i = 0; i < nm; ++i) {
    if (mount_inst[i].radius > max_mr) max_mr = mount_inst[i].radius;
  }
  // Every horse bleeds, with the sizes men have; about a third also get a small pool at the head.
  Check(nm >= 480u && nm <= 600u && max_mr > 1.18f && max_mr <= 1.43f,
        "Horses must bleed as often and as much as men");

  // Stale camera suppresses rendering (>1.0s old).
  const size_t n_stale = mfmtw::blood::SnapshotForRender(&cam, inst, 16, 17.5f);
  Check(n_stale == 0u && !cam.valid, "Stale camera frame must suppress blood rendering");

  // Ring buffer wraps cleanly without exceeding kMaxBloodPools.
  for (size_t i = 0; i < mfmtw::blood::kMaxBloodPools + 100u; ++i) {
    mfmtw::blood::RecordSoldierDeath(static_cast<float>(i * 3u), 0.0f, 0.0f, false, 20.0f);
  }
  Check(mfmtw::blood::ActiveBloodPoolCount() == mfmtw::blood::kMaxBloodPools,
        "Ring buffer caps active pool count at kMaxBloodPools");

  mfmtw::blood::ClearBloodPools();
  Check(mfmtw::blood::ActiveBloodPoolCount() == 0u, "Battle exit clears all blood pools");
}

}  // namespace

int main() {
  TestCameraMatrixRoundTrip();
  TestPoolAccumulationAndLifecycle();
  if (g_failures != 0) {
    std::fprintf(stderr, "blood_pools_test: %d failure(s)\n", g_failures);
    return EXIT_FAILURE;
  }
  std::fprintf(stderr, "blood_pools_test: ALL PASSED\n");
  return EXIT_SUCCESS;
}
