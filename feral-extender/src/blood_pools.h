#pragma once

#include <cstddef>
#include <cstdint>

namespace mfmtw::blood {

inline constexpr size_t kMaxBloodPools = 1280u;
inline constexpr size_t kMaxCameraSlices = 4u;

// GPU-ready per-instance blood pool descriptor (32 bytes, 16-byte aligned).
struct alignas(16) BloodPoolInstance {
  float x;        // World X (meters)
  float y;        // World Y (ground/feet height, meters)
  float z;        // World Z (meters)
  float radius;   // Current eased decal radius (meters)
  float age_sec;  // Seconds since pool spawned (drives drying & specular decay)
  float density;  // ~0.35 (light bleed) to 1.3 (heavy) up to 3.0 (heaped ditch/chokepoint)
  float seed;     // Unique random phase/rotation per pool
  float shade;    // Per-pool color variation (0.78 = darker venous .. 1.16 = fresher crimson)
};
static_assert(sizeof(BloodPoolInstance) == 32u, "BloodPoolInstance must be 32 bytes");

// One depth-range slice of the 3D battle camera (Medieval II renders with 1..N Z-slices).
// Matrices are stored in D3D9 row-major layout, which maps directly to Metal column-major
// float4x4 multiplication: `M_metal * v == rowvec(v) * M_d3d` with zero transpose needed.
struct BloodCameraSlice {
  float view_proj[16];
  float inv_view_proj[16];
  float vp_norm[4];  // Normalized viewport rect in [0, 1]: {x, y, w, h}
  float min_z;       // Depth buffer range start (e.g. 0.0f)
  float max_z;       // Depth buffer range end (e.g. 1.0f)
  float z_near;
  float z_far;
};

struct BloodCameraFrame {
  BloodCameraSlice slices[kMaxCameraSlices];
  uint32_t slice_count = 0u;
  float eye_xyz[3] = {0.0f, 0.0f, 0.0f};
  float timestamp_sec = 0.0f;
  bool valid = false;
};

// Pure 4x4 row-major matrix utilities (unit-tested for exact round-trip unprojection).
void MulRowMajor4x4(const float a[16], const float b[16], float out[16]);
bool Invert4x4(const float m[16], float out[16]);
void ExtractEyeFromLookAtLH(const float view[16], float out_eye[3]);
bool BuildCameraSlice(const float view[16], const float proj[16], const float vp_norm[4],
                      float min_z, float max_z, float z_near, float z_far,
                      BloodCameraSlice* out_slice);

// Monotonic clock helper (seconds since first call).
float MonotonicSeconds();

// Thread-safe runtime blood-pool collector & camera snapshot API.
void RecordSoldierDeath(float x, float y, float z, bool is_mount, float now_sec,
                        float heading_rad = 0.0f);
void RecordCameraSlice(const float view[16], const float proj[16], const float vp_norm[4],
                       float min_z, float max_z, float z_near, float z_far, float now_sec);
void InvalidateCamera();
void ClearBloodPools();

// Snapshots the latest valid battle camera and active blood pool instances for Metal rendering.
// Returns the number of instances written into out_instances (0 if outside battle or empty).
size_t SnapshotForRender(BloodCameraFrame* out_cam, BloodPoolInstance* out_instances,
                         size_t max_instances, float now_sec);

// Query active pool count (for tests & diagnostics).
size_t ActiveBloodPoolCount();

}  // namespace mfmtw::blood
