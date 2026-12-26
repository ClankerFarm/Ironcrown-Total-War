#include "stability.h"

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <objc/message.h>
#import <objc/runtime.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "blood_pools.h"
#include "hooks_modules.h"
#include "qol_features.h"

// Metal graphics upgrades:
//  - MFMTW_ENHANCED_GRAPHICS:
//      * Upgrades Feral's translated Metal soldier shaders (OffsetMappingPP / BumpMappingPP)
//        at newLibraryWithSource time, with automatic compile-error fallback.
//      * Metal ACES filmic tonemapping + contrast pass before present.
//      * Metal AMD FidelityFX Contrast-Adaptive Sharpening (pure math, non-AI).
//      * Metal screen-space ambient occlusion from the 3D scene depth buffer.
//  - MFMTW_BLOOD_POOLS:
//      * Native Metal deferred 3D terrain blood-pool decals projected from the live 3D depth
//        buffer and battle camera matrices, spreading organically when soldiers fall and
//        accumulating darkly in ditches and chokepoints.

namespace mfmtw::feral {
namespace {

struct PostFxUniforms {
  uint32_t flags;     // bit 0 = CAS, bit 1 = SSAO, bit 2 = Filmic Tonemap
  uint32_t isSRGB;    // 1 if hardware sRGB format (skip manual pow 2.2)
  float texelW;
  float texelH;
  float hasDepth;     // 1.0f when valid 3D scene depth buffer is bound
  float casStrength;  // 0.0..1.0
  float ssaoStrength; // 0.0..1.0
  float pad0;
};

struct BloodSliceUniforms {
  float viewProj[16];
  float invViewProj[16];
  float vpPixels[4];       // (vpX, vpY, vpW, vpH) in backbuffer pixels
  float screenInvSize[4];  // (1.0/bbW, 1.0/bbH, minZ, maxZ)
  float eyeAndFlags[4];    // (eyeX, eyeY, eyeZ, isSRGB)
};

constexpr uint32_t kPostFxCas = 1u << 0;
constexpr uint32_t kPostFxTonemap = 1u << 2;
constexpr size_t kScratchRingSize = 4u;
constexpr size_t kMaxIdleBloodBuffers = 8u;
constexpr size_t kSwapchainRingSize = 8u;

thread_local bool t_in_ironcrown_metal = false;

struct ScopedReentrancyGuard {
  bool prev;
  ScopedReentrancyGuard() : prev(t_in_ironcrown_metal) { t_in_ironcrown_metal = true; }
  ~ScopedReentrancyGuard() { t_in_ironcrown_metal = prev; }
};

struct DevicePostFxCache {
  id<MTLLibrary> lib = nil;
  std::unordered_map<uint64_t, id<MTLRenderPipelineState>> pipelines;
  id<MTLTexture> scratch_ring[kScratchRingSize] = {nil, nil, nil, nil};
  NSUInteger scratch_w = 0;
  NSUInteger scratch_h = 0;
  MTLPixelFormat scratch_fmt = MTLPixelFormatInvalid;
  size_t scratch_cursor = 0;
  id<MTLTexture> dummy_depth = nil;
  bool init_failed = false;

  // Deferred 3D blood pool decal resources (device-keyed; idle-pooled so in-flight GPU buffers
  // are never overwritten by CPU memcpy even with >3 frames queued).
  id<MTLLibrary> blood_lib = nil;
  std::unordered_map<uint64_t, id<MTLRenderPipelineState>> blood_pipelines;
  std::vector<id<MTLBuffer>> blood_idle_buffers;
  bool blood_init_failed = false;
};

// A 3D scene color target and the depth buffer it was last drawn with.
struct SceneColorState {
  __weak id<MTLTexture> color = nil;
  __weak id<MTLTexture> depth = nil;
  // Last depthless resolve out of this target, and the targets known to be mid-scene copies
  // (3D drawing continued in the same frame after the resolve, so it was not the end of the scene).
  __weak id<MTLTexture> last_resolve = nil;
  uint64_t last_resolve_frame = 0;
  __weak id<MTLTexture> mid_scene_copy = nil;
};

// One frame's blood, captured on the game thread when that frame's 2D UI starts. Feral encodes
// frames on its own encoder thread, well after the game thread has moved on, so reading the "latest"
// camera while encoding draws the blood where the camera is one or more frames later.
struct QueuedBlood {
  uint64_t after_acquisition = 0;  // drawables acquired when the game thread reached this UI pass
  mfmtw::blood::BloodCameraFrame cam{};
  std::vector<mfmtw::blood::BloodPoolInstance> pools;
};

// A CAMetalDrawable texture. Feral presents with [drawable present] after commit instead of
// [cmdBuf presentDrawable:], so swapchain targets are identified by texture.
struct SwapchainEntry {
  __weak id<MTLTexture> tex = nil;
  uint64_t acquisition = 0;  // which nextDrawable call returned it last
  bool filtered = false;     // post-FX already applied to the picture it holds now
};

constexpr size_t kMaxQueuedBlood = 8u;

std::mutex g_metal_mutex;
std::unordered_map<uintptr_t, DevicePostFxCache> g_device_caches;
std::unordered_map<uintptr_t, SceneColorState> g_scene_color_states;
SwapchainEntry g_swapchain_ring[kSwapchainRingSize] = {};
size_t g_swapchain_cursor = 0;
uint64_t g_acquisitions = 0;    // drawables acquired so far (game thread)
uint64_t g_encoded_frame = 0;   // newest drawable the encoder has written to
std::deque<QueuedBlood> g_blood_queue;
uint64_t g_last_queued_after = ~0ull;
// Totals for the periodic log line.
uint64_t g_stat_queued = 0;
uint64_t g_stat_drawn = 0;
uint64_t g_stat_dropped = 0;
uint64_t g_stat_filtered = 0;
uint64_t g_stat_filter_skipped = 0;

std::atomic<uint64_t> g_drawable_width{0};
std::atomic<uint64_t> g_drawable_height{0};

static const void* const kCmdBufDrawableTexAssocKey = &kCmdBufDrawableTexAssocKey;
static const void* const kBlitCmdBufAssocKey = &kBlitCmdBufAssocKey;

inline bool IsCommandBufferEncodable(id<MTLCommandBuffer> cmdBuf) {
  if (!cmdBuf) return false;
  const MTLCommandBufferStatus st = cmdBuf.status;
  return st == MTLCommandBufferStatusNotEnqueued || st == MTLCommandBufferStatusEnqueued;
}

SwapchainEntry* FindSwapchainLocked(id<MTLTexture> tex) {
  if (!tex) return nullptr;
  id<MTLTexture> root = tex;
  while (root.parentTexture) root = root.parentTexture;
  for (SwapchainEntry& e : g_swapchain_ring) {
    id<MTLTexture> cur = e.tex;
    if (cur && (cur == tex || cur == root)) return &e;
  }
  return nullptr;
}

// acquired: the texture was just handed out by nextDrawable, so its old picture is gone.
void RecordSwapchainTexture(id<MTLTexture> tex, bool acquired) {
  if (!tex) return;
  std::lock_guard<std::mutex> lock(g_metal_mutex);
  SwapchainEntry* e = FindSwapchainLocked(tex);
  if (!e) {
    e = &g_swapchain_ring[g_swapchain_cursor];
    g_swapchain_cursor = (g_swapchain_cursor + 1u) % kSwapchainRingSize;
    e->tex = tex;
    e->acquisition = g_acquisitions;
    e->filtered = false;
  }
  if (acquired) {
    e->acquisition = ++g_acquisitions;
    e->filtered = false;
  }
}

// Notes that cmdBuf writes to a swapchain texture. replaces_picture: the write covers the whole
// picture (clear, resolve, full copy) rather than drawing on top of it.
void NoteSwapchainWrite(id cmdBuf, id<MTLTexture> tex, bool replaces_picture) {
  if (!cmdBuf || !tex) return;
  {
    std::lock_guard<std::mutex> lock(g_metal_mutex);
    SwapchainEntry* e = FindSwapchainLocked(tex);
    if (!e) return;
    if (replaces_picture) e->filtered = false;
    g_encoded_frame = std::max(g_encoded_frame, e->acquisition);
  }
  objc_setAssociatedObject(cmdBuf, kCmdBufDrawableTexAssocKey, tex, OBJC_ASSOCIATION_RETAIN);
}

// Takes the blood captured for the frame being encoded now. Returns false when that frame has none,
// or has already used it.
bool TakeBloodForEncodedFrameLocked(QueuedBlood* out) {
  while (!g_blood_queue.empty() && g_blood_queue.front().after_acquisition < g_encoded_frame) {
    g_blood_queue.pop_front();
    ++g_stat_dropped;
  }
  if (g_blood_queue.empty()) return false;
  if (g_blood_queue.front().after_acquisition == g_encoded_frame) {
    *out = std::move(g_blood_queue.front());
    g_blood_queue.pop_front();
    return true;
  }
  if (g_blood_queue.size() >= kMaxQueuedBlood) {
    // The encoder's drawable is not being recognized; stay close to live instead of drawing nothing.
    *out = std::move(g_blood_queue.back());
    g_stat_dropped += g_blood_queue.size() - 1u;
    g_blood_queue.clear();
    return true;
  }
  return false;
}

bool IsDepthPixelFormat(MTLPixelFormat fmt) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
  switch (fmt) {
    case MTLPixelFormatDepth16Unorm:
    case MTLPixelFormatDepth32Float:
    case MTLPixelFormatDepth24Unorm_Stencil8:
    case MTLPixelFormatDepth32Float_Stencil8:
      return true;
    default:
      return false;
  }
#pragma clang diagnostic pop
}

bool IsSupportedDepthTextureType(MTLTextureType type) {
  return type == MTLTextureType2D || type == MTLTextureType2DMultisample;
}

bool IsDepthAspectCompatible(NSUInteger dt_w, NSUInteger dt_h, uint64_t ref_w, uint64_t ref_h) {
  if (dt_w < 640 || dt_h < 480) return false;
  if (ref_w == 0 || ref_h == 0) return true;
  if (dt_w == ref_w && dt_h == ref_h) return true;
  const double dt_aspect = static_cast<double>(dt_w) / static_cast<double>(dt_h);
  const double ref_aspect = static_cast<double>(ref_w) / static_cast<double>(ref_h);
  return std::fabs(dt_aspect - ref_aspect) <= 0.05 * ref_aspect;
}

bool IsSupportedColorPixelFormat(MTLPixelFormat fmt) {
  switch (fmt) {
    case MTLPixelFormatBGRA8Unorm:
    case MTLPixelFormatBGRA8Unorm_sRGB:
    case MTLPixelFormatRGBA8Unorm:
    case MTLPixelFormatRGBA8Unorm_sRGB:
    case MTLPixelFormatRGB10A2Unorm:
    case MTLPixelFormatRGBA16Float:
      return true;
    default:
      return false;
  }
}

bool IsSRGBPixelFormat(MTLPixelFormat fmt) {
  return fmt == MTLPixelFormatBGRA8Unorm_sRGB || fmt == MTLPixelFormatRGBA8Unorm_sRGB;
}

bool FindTextureBindingRange(NSString* source, int slot, NSRange* out_range) {
  NSString* spaced = [NSString stringWithFormat:@"[[ texture(%d) ]]", slot];
  NSRange r = [source rangeOfString:spaced];
  if (r.location != NSNotFound) {
    if (out_range) *out_range = r;
    return true;
  }
  NSString* compact = [NSString stringWithFormat:@"[[texture(%d)]]", slot];
  r = [source rangeOfString:compact];
  if (r.location != NSNotFound) {
    if (out_range) *out_range = r;
    return true;
  }
  return false;
}

bool HasTextureBinding(NSString* source, int slot) {
  return FindTextureBindingRange(source, slot, nullptr);
}

// Checks that the declaration carrying [[ texture(2) ]] is specifically a cubemap / 2D-array
// texture (how Feral IndirectX binds EnvTextureSampler on soldier armor shaders).
bool IsSlot2CubemapBinding(NSString* source) {
  NSRange slot2{};
  if (!FindTextureBindingRange(source, 2, &slot2)) return false;
  NSUInteger start = (slot2.location > 96) ? (slot2.location - 96) : 0;
  NSRange window = NSMakeRange(start, slot2.location - start);
  NSString* decl = [source substringWithRange:window];
  // Restrict to the current parameter (after last comma or '(').
  NSRange last_comma = [decl rangeOfString:@"," options:NSBackwardsSearch];
  NSRange last_paren = [decl rangeOfString:@"(" options:NSBackwardsSearch];
  NSUInteger cut = 0;
  if (last_comma.location != NSNotFound && last_comma.location + 1 > cut) {
    cut = last_comma.location + 1;
  }
  if (last_paren.location != NSNotFound && last_paren.location + 1 > cut) {
    cut = last_paren.location + 1;
  }
  NSString* param = (cut < decl.length) ? [decl substringFromIndex:cut] : decl;
  return ([param rangeOfString:@"texture2d_array"].location != NSNotFound) ||
         ([param rangeOfString:@"texturecube"].location != NSNotFound);
}

// Identifies Feral's IndirectX-translated Metal soldier/armor pixel shaders
// (OffsetMappingPP and BumpMappingPP): the only shaders in Medieval II that bind
// Diffuse (0), Normal (1), Environment Cubemap (2: texture2d_array/texturecube),
// and Dirt/Blood (3) alongside IndirectX's PixelEpilog + output.o0 (and at most ShadowSampler0 at 4).
NSString* MaybeUpgradeUnitShaderSource(NSString* source, bool* matched_out) {
  if (matched_out) *matched_out = false;
  if (!source || source.length < 128) return source;
  if ([source rangeOfString:@"IRONCROWN_UNIT_SHADER"].location != NSNotFound) return source;
  if ([source rangeOfString:@"output.o0"].location == NSNotFound) return source;

  // Must have the 4-texture unit shader signature (Diffuse, Normal, EnvCubemap at slot 2, Dirt),
  // and must not bind slot 5+ (terrain/multi-layer shaders).
  if (!HasTextureBinding(source, 0) || !HasTextureBinding(source, 1) ||
      !HasTextureBinding(source, 3) || HasTextureBinding(source, 5)) {
    return source;
  }
  if (!IsSlot2CubemapBinding(source)) return source;

  // Locate the call site of PixelEpilog(...) near the end of the fragment function
  // (searching backwards skips the FERAL_FUNC void PixelEpilog(...) declaration).
  NSRange epilog = [source rangeOfString:@"PixelEpilog(" options:NSBackwardsSearch];
  if (epilog.location == NSNotFound || epilog.location < 16) return source;
  NSRange before = NSMakeRange(epilog.location - 5, 5);
  if ([[source substringWithRange:before] isEqualToString:@"void "]) return source;

  // Keep this free of dfdx/dfdy: brightness from screen derivatives sparkles on moving soldiers.
  static NSString* const kUnitShaderSnippet =
      @"\n  { // IRONCROWN_UNIT_SHADER\n"
      @"    float3 ic_rgb = max(float3(output.o0.rgb), float3(0.0f));\n"
      @"    float3 ic_lin = pow(ic_rgb, float3(2.2f));\n"
      @"    float ic_luma = dot(ic_lin, float3(0.2126f, 0.7152f, 0.0722f));\n"
      @"    float ic_shadow_curve = mix(0.84f, 1.04f, smoothstep(0.02f, 0.28f, ic_luma));\n"
      @"    ic_lin *= ic_shadow_curve;\n"
      @"    float ic_spec = smoothstep(0.28f, 0.90f, ic_luma);\n"
      @"    ic_lin += ic_lin * (ic_spec * 0.28f);\n"
      @"    ic_lin = (ic_lin * 1.10f) / (1.0f + 0.14f * ic_lin);\n"
      @"    float ic_l2 = dot(ic_lin, float3(0.2126f, 0.7152f, 0.0722f));\n"
      @"    ic_lin = max(mix(float3(ic_l2), ic_lin, 1.07f), float3(0.0f));\n"
      @"    float3 ic_out = clamp(pow(ic_lin, float3(1.0f / 2.2f)), float3(0.0f), float3(1.0f));\n"
      @"    output.o0.x = ic_out.x; output.o0.y = ic_out.y; output.o0.z = ic_out.z;\n"
      @"  }\n  ";

  NSMutableString* upgraded = [source mutableCopy];
  [upgraded insertString:kUnitShaderSnippet atIndex:epilog.location];
  if (matched_out) *matched_out = true;
  return upgraded;
}

NSString* const kPostFxMetalSource = @R"MSL(
#include <metal_stdlib>
using namespace metal;

struct PostFxUniforms {
  uint flags;
  uint isSRGB;
  float texelW;
  float texelH;
  float hasDepth;
  float casStrength;
  float ssaoStrength;
  float pad0;
};

struct VsOut {
  float4 pos [[position]];
  float2 uv;
};

vertex VsOut ironcrown_postfx_vs(uint vid [[vertex_id]]) {
  VsOut out;
  float2 p = float2((vid == 1) ? 3.0f : -1.0f, (vid == 2) ? 3.0f : -1.0f);
  out.pos = float4(p, 0.0f, 1.0f);
  out.uv = float2(p.x * 0.5f + 0.5f, 0.5f - p.y * 0.5f);
  return out;
}

static inline float3 ic_to_linear(float3 c, uint isSRGB) {
  if (isSRGB != 0u) return max(c, float3(0.0f));
  return pow(max(c, float3(0.0f)), float3(2.2f));
}

static inline float3 ic_to_output(float3 c, uint isSRGB) {
  c = max(c, float3(0.0f));
  if (isSRGB != 0u) return clamp(c, float3(0.0f), float3(1.0f));
  return clamp(pow(c, float3(1.0f / 2.2f)), float3(0.0f), float3(1.0f));
}

// AMD FidelityFX Contrast-Adaptive Sharpening (5-tap cross filter, pure math, zero AI).
static inline float3 ic_apply_cas(texture2d<float, access::sample> tex, sampler s,
                                  float2 uv, float2 texel, float strength) {
  float3 c = tex.sample(s, uv).rgb;
  float3 n = tex.sample(s, uv + float2(0.0f, -texel.y)).rgb;
  float3 so = tex.sample(s, uv + float2(0.0f, texel.y)).rgb;
  float3 w = tex.sample(s, uv + float2(-texel.x, 0.0f)).rgb;
  float3 e = tex.sample(s, uv + float2(texel.x, 0.0f)).rgb;

  float3 mn = min(c, min(min(n, so), min(w, e)));
  float3 mx = max(c, max(max(n, so), max(w, e)));
  float3 amp = clamp(min(mn, 1.0f - mx) / max(mx, float3(1e-4f)), float3(0.0f), float3(1.0f));
  amp = sqrt(amp);

  float peak = -1.0f / mix(8.0f, 5.0f, clamp(strength, 0.0f, 1.0f));
  float3 weight = amp * peak;
  float3 rcpW = 1.0f / (1.0f + 4.0f * weight);
  float3 sharpened = (c + (n + so + w + e) * weight) * rcpW;
  return clamp(sharpened, float3(0.0f), float3(1.0f));
}

// Lightweight screen-space ambient occlusion from a 1x or MSAA 3D scene depth buffer.
static inline float ic_ssao_depth_to_z(float d) {
  const float zNear = 1.0f;
  const float zFar = 2000.0f;
  return (zNear * zFar) / max(zFar - d * (zFar - zNear), 1e-4f);
}

static inline float ic_sample_depth_ms(depth2d_ms<float, access::read> depthTex, float2 uv) {
  float2 cuv = clamp(uv, float2(0.0001f), float2(0.9999f));
  uint2 dSize = uint2(depthTex.get_width(), depthTex.get_height());
  uint2 px = min(uint2(cuv * float2(dSize)), dSize - uint2(1u));
  return depthTex.read(px, 0u);
}

static inline float ic_compute_ssao(depth2d<float, access::sample> depthTex, sampler s,
                                    float2 uv, float2 texel, float2 pixelPos, float strength) {
  float d0 = depthTex.sample(s, uv);
  // Skip skybox / cleared far plane and near-clip HUD pixels.
  if (d0 >= 0.9992f || d0 <= 0.0002f) return 1.0f;

  float z0 = ic_ssao_depth_to_z(d0);

  // Interleaved gradient noise rotation per pixel to avoid banding without a noise texture.
  float angle = fract(52.9829189f * fract(dot(pixelPos, float2(0.06711056f, 0.00583715f)))) * 6.2831853f;
  float ca = cos(angle);
  float sa = sin(angle);
  float2x2 rot = float2x2(ca, -sa, sa, ca);

  // Shrink screen-space radius gently with distance so far units don't turn dark.
  float radiusPx = clamp(12.0f / (1.0f + z0 * 0.015f), 2.5f, 12.0f);
  float2 rad = texel * radiusPx;

  // 8-tap Golden-Angle spiral offsets.
  const float2 kOffsets[8] = {
    float2( 0.250f,  0.000f),
    float2(-0.277f,  0.254f),
    float2( 0.038f, -0.498f),
    float2( 0.340f,  0.506f),
    float2(-0.680f, -0.220f),
    float2( 0.654f, -0.459f),
    float2(-0.240f,  0.842f),
    float2(-0.562f, -0.785f)
  };

  float occ = 0.0f;
  float bias = max(0.03f, z0 * 0.0035f);
  float maxRange = max(1.8f, z0 * 0.08f);

  for (int i = 0; i < 8; ++i) {
    float2 off = (rot * kOffsets[i]) * rad;
    float ds = depthTex.sample(s, clamp(uv + off, float2(0.001f), float2(0.999f)));
    if (ds >= 0.9992f || ds <= 0.0002f) continue;
    float zs = ic_ssao_depth_to_z(ds);
    float dz = z0 - zs;
    if (dz > bias && dz < maxRange) {
      float falloff = 1.0f - smoothstep(bias, maxRange, dz);
      occ += falloff;
    }
  }

  float ao = 1.0f - clamp((occ / 8.0f) * strength * 1.35f, 0.0f, 0.42f);
  return ao;
}

static inline float ic_compute_ssao_ms(depth2d_ms<float, access::read> depthTex,
                                       float2 uv, float2 texel, float2 pixelPos, float strength) {
  float d0 = ic_sample_depth_ms(depthTex, uv);
  if (d0 >= 0.9992f || d0 <= 0.0002f) return 1.0f;

  float z0 = ic_ssao_depth_to_z(d0);

  float angle = fract(52.9829189f * fract(dot(pixelPos, float2(0.06711056f, 0.00583715f)))) * 6.2831853f;
  float ca = cos(angle);
  float sa = sin(angle);
  float2x2 rot = float2x2(ca, -sa, sa, ca);

  float radiusPx = clamp(12.0f / (1.0f + z0 * 0.015f), 2.5f, 12.0f);
  float2 rad = texel * radiusPx;

  const float2 kOffsets[8] = {
    float2( 0.250f,  0.000f),
    float2(-0.277f,  0.254f),
    float2( 0.038f, -0.498f),
    float2( 0.340f,  0.506f),
    float2(-0.680f, -0.220f),
    float2( 0.654f, -0.459f),
    float2(-0.240f,  0.842f),
    float2(-0.562f, -0.785f)
  };

  float occ = 0.0f;
  float bias = max(0.03f, z0 * 0.0035f);
  float maxRange = max(1.8f, z0 * 0.08f);

  for (int i = 0; i < 8; ++i) {
    float2 off = (rot * kOffsets[i]) * rad;
    float ds = ic_sample_depth_ms(depthTex, clamp(uv + off, float2(0.001f), float2(0.999f)));
    if (ds >= 0.9992f || ds <= 0.0002f) continue;
    float zs = ic_ssao_depth_to_z(ds);
    float dz = z0 - zs;
    if (dz > bias && dz < maxRange) {
      float falloff = 1.0f - smoothstep(bias, maxRange, dz);
      occ += falloff;
    }
  }

  float ao = 1.0f - clamp((occ / 8.0f) * strength * 1.35f, 0.0f, 0.42f);
  return ao;
}

// Calibrated ACES Filmic curve (Narkowicz fit) blended for natural medieval atmosphere.
static inline float3 ic_aces_filmic(float3 x) {
  const float a = 2.51f;
  const float b = 0.03f;
  const float c = 2.43f;
  const float d = 0.59f;
  const float e = 0.14f;
  return clamp((x * (a * x + b)) / (x * (c * x + d) + e), float3(0.0f), float3(1.0f));
}

static inline float4 ic_finish_postfx(float3 rgb, float alpha, float ao,
                                      constant PostFxUniforms& u) {
  // 2. Screen-Space Ambient Occlusion (SSAO)
  if ((u.flags & 2u) != 0u && u.hasDepth > 0.5f) {
    float3 lin = ic_to_linear(rgb, u.isSRGB);
    lin *= ao;
    rgb = ic_to_output(lin, u.isSRGB);
  }

  // 3. Filmic ACES Tonemapping & Contrast
  if ((u.flags & 4u) != 0u) {
    float3 lin = ic_to_linear(rgb, u.isSRGB);
    // Gentle exposure & contrast lift to shed the flat 2006 gamma haze.
    lin = pow(max(lin, float3(0.0f)), float3(1.06f)) * 1.12f;
    float3 mapped = ic_aces_filmic(lin);
    lin = mix(lin, mapped, 0.72f);
    // Subtle vibrance preservation.
    float luma = dot(lin, float3(0.2126f, 0.7152f, 0.0722f));
    lin = max(mix(float3(luma), lin, 1.08f), float3(0.0f));
    rgb = ic_to_output(lin, u.isSRGB);
  }

  return float4(rgb, alpha);
}

fragment float4 ironcrown_postfx_fs(VsOut in [[stage_in]],
                                    texture2d<float, access::sample> sceneTex [[texture(0)]],
                                    depth2d<float, access::sample> depthTex [[texture(1)]],
                                    constant PostFxUniforms& u [[buffer(0)]]) {
  constexpr sampler samp(coord::normalized, address::clamp_to_edge, filter::linear);
  constexpr sampler depthSamp(coord::normalized, address::clamp_to_edge, filter::nearest);

  float4 orig = sceneTex.sample(samp, in.uv);
  float3 rgb = orig.rgb;

  // 1. Contrast-Adaptive Sharpening (CAS)
  if ((u.flags & 1u) != 0u) {
    rgb = ic_apply_cas(sceneTex, samp, in.uv, float2(u.texelW, u.texelH), u.casStrength);
  }

  float ao = 1.0f;
  if ((u.flags & 2u) != 0u && u.hasDepth > 0.5f) {
    ao = ic_compute_ssao(depthTex, depthSamp, in.uv, float2(u.texelW, u.texelH),
                         in.pos.xy, u.ssaoStrength);
  }
  return ic_finish_postfx(rgb, orig.a, ao, u);
}

fragment float4 ironcrown_postfx_ms_fs(VsOut in [[stage_in]],
                                       texture2d<float, access::sample> sceneTex [[texture(0)]],
                                       depth2d_ms<float, access::read> depthTex [[texture(1)]],
                                       constant PostFxUniforms& u [[buffer(0)]]) {
  constexpr sampler samp(coord::normalized, address::clamp_to_edge, filter::linear);

  float4 orig = sceneTex.sample(samp, in.uv);
  float3 rgb = orig.rgb;

  // 1. Contrast-Adaptive Sharpening (CAS)
  if ((u.flags & 1u) != 0u) {
    rgb = ic_apply_cas(sceneTex, samp, in.uv, float2(u.texelW, u.texelH), u.casStrength);
  }

  float ao = 1.0f;
  if ((u.flags & 2u) != 0u && u.hasDepth > 0.5f) {
    ao = ic_compute_ssao_ms(depthTex, in.uv, float2(u.texelW, u.texelH),
                            in.pos.xy, u.ssaoStrength);
  }
  return ic_finish_postfx(rgb, orig.a, ao, u);
}
)MSL";

NSString* const kBloodPoolMetalSource = @R"MSL(
#include <metal_stdlib>
using namespace metal;

struct BloodSliceUniforms {
  float4x4 viewProj;
  float4x4 invViewProj;
  float4 vpPixels;      // (vpX, vpY, vpW, vpH) in backbuffer pixels
  float4 screenInvSize; // (1.0/bbW, 1.0/bbH, minZ, maxZ)
  float4 eyeAndFlags;   // (eyeX, eyeY, eyeZ, isSRGB)
};

struct BloodPoolInstance {
  float x;
  float y;
  float z;
  float radius;
  float ageSec;
  float density;
  float seed;
  float shade;
};

struct BloodVsOut {
  float4 pos [[position]];
  float3 center;
  float radius;
  float ageSec;
  float density;
  float seed;
  float shade;
};

// Outward-facing clockwise unit cube in left-handed coordinates; rendered with MTLCullModeFront
// so only back faces rasterize (works even when the camera is inside a decal box, zero double-shade).
constant float3 kBloodCubeVerts[36] = {
  // -Z face (outward -Z)
  float3(-1.0f, -1.0f, -1.0f), float3(-1.0f,  1.0f, -1.0f), float3( 1.0f,  1.0f, -1.0f),
  float3(-1.0f, -1.0f, -1.0f), float3( 1.0f,  1.0f, -1.0f), float3( 1.0f, -1.0f, -1.0f),
  // +Z face (outward +Z)
  float3( 1.0f, -1.0f,  1.0f), float3( 1.0f,  1.0f,  1.0f), float3(-1.0f,  1.0f,  1.0f),
  float3( 1.0f, -1.0f,  1.0f), float3(-1.0f,  1.0f,  1.0f), float3(-1.0f, -1.0f,  1.0f),
  // -X face (outward -X)
  float3(-1.0f, -1.0f,  1.0f), float3(-1.0f,  1.0f,  1.0f), float3(-1.0f,  1.0f, -1.0f),
  float3(-1.0f, -1.0f,  1.0f), float3(-1.0f,  1.0f, -1.0f), float3(-1.0f, -1.0f, -1.0f),
  // +X face (outward +X)
  float3( 1.0f, -1.0f, -1.0f), float3( 1.0f,  1.0f, -1.0f), float3( 1.0f,  1.0f,  1.0f),
  float3( 1.0f, -1.0f, -1.0f), float3( 1.0f,  1.0f,  1.0f), float3( 1.0f, -1.0f,  1.0f),
  // -Y face (outward -Y)
  float3(-1.0f, -1.0f,  1.0f), float3(-1.0f, -1.0f, -1.0f), float3( 1.0f, -1.0f, -1.0f),
  float3(-1.0f, -1.0f,  1.0f), float3( 1.0f, -1.0f, -1.0f), float3( 1.0f, -1.0f,  1.0f),
  // +Y face (outward +Y)
  float3(-1.0f,  1.0f, -1.0f), float3(-1.0f,  1.0f,  1.0f), float3( 1.0f,  1.0f,  1.0f),
  float3(-1.0f,  1.0f, -1.0f), float3( 1.0f,  1.0f,  1.0f), float3( 1.0f,  1.0f, -1.0f)
};

vertex BloodVsOut ironcrown_blood_vs(uint vid [[vertex_id]],
                                     uint iid [[instance_id]],
                                     constant BloodSliceUniforms& u [[buffer(0)]],
                                     device const BloodPoolInstance* pools [[buffer(1)]]) {
  BloodPoolInstance p = pools[iid];
  float3 v = kBloodCubeVerts[vid];
  // Asymmetric vertical bounds: extends -0.56m below ground/feet (covering ditches and slopes)
  // while capping at +0.20m above p.y so blood pools hug the terrain underneath fallen soldiers
  // instead of painting solid red over their faces, helmets, and armor.
  float3 worldPos = float3(p.x + v.x * p.radius,
                           (p.y - 0.18f) + v.y * 0.38f,
                           p.z + v.z * p.radius);

  BloodVsOut out;
  out.pos = u.viewProj * float4(worldPos, 1.0f);
  out.center = float3(p.x, p.y, p.z);
  out.radius = p.radius;
  out.ageSec = p.ageSec;
  out.density = p.density;
  out.seed = p.seed;
  out.shade = p.shade;
  return out;
}

static inline float ic_hash21(float2 p) {
  p = fract(p * float2(123.34f, 456.21f));
  p += dot(p, p + 45.32f);
  return fract(p.x * p.y);
}

static inline float ic_noise2(float2 p) {
  float2 i = floor(p);
  float2 f = fract(p);
  float2 u = f * f * (3.0f - 2.0f * f);
  float a = ic_hash21(i);
  float b = ic_hash21(i + float2(1.0f, 0.0f));
  float c = ic_hash21(i + float2(0.0f, 1.0f));
  float d = ic_hash21(i + float2(1.0f, 1.0f));
  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

static inline float ic_fbm2(float2 p) {
  float v = 0.0f;
  float a = 0.55f;
  v += a * ic_noise2(p);
  p = p * 2.07f + float2(13.7f, 29.1f);
  a *= 0.5f;
  v += a * ic_noise2(p);
  p = p * 2.03f - float2(7.3f, 19.4f);
  a *= 0.5f;
  v += a * ic_noise2(p);
  return v;
}

static inline float4 ic_shade_blood_pool(BloodVsOut in, float depth,
                                         constant BloodSliceUniforms& u) {
  float minZ = u.screenInvSize.z;
  float maxZ = u.screenInvSize.w;
  float zSpan = max(maxZ - minZ, 1e-5f);
  float ndcZ = (depth - minZ) / zSpan;

  float2 vpUV = (in.pos.xy - u.vpPixels.xy) / max(u.vpPixels.zw, float2(1.0f));
  float2 ndcXY = float2(vpUV.x * 2.0f - 1.0f, 1.0f - vpUV.y * 2.0f);

  float4 worldH = u.invViewProj * float4(ndcXY.x, ndcXY.y, clamp(ndcZ, 0.0f, 1.0f), 1.0f);
  float safeW = (abs(worldH.w) < 1e-5f) ? ((worldH.w < 0.0f) ? -1e-5f : 1e-5f) : worldH.w;
  float3 worldPos = worldH.xyz / safeW;

  // Compute screen-space surface normal BEFORE any divergent discard so 2x2 quad derivatives stay valid.
  float3 dpdx = dfdx(worldPos);
  float3 dpdy = dfdy(worldPos);
  float3 rawN = cross(dpdx, dpdy);
  float nLenSq = dot(rawN, rawN);
  float3 surfN = (nLenSq > 1e-10f) ? (rawN * rsqrt(nLenSq)) : float3(0.0f, 1.0f, 0.0f);
  if (surfN.y < 0.0f) surfN = -surfN;

  // Reject skybox, invalid depth, and pixels belonging to a different depth slice.
  if (depth <= 0.0001f || depth >= 0.99985f) discard_fragment();
  if (depth < (minZ - 1e-4f) || depth > (maxZ + 1e-4f)) discard_fragment();

  float3 delta = worldPos - in.center;
  // Keep blood hugging the terrain/ditches below feet (-0.52m) while cutting off sharply above
  // +0.13m so dead soldiers' torsos, faces, helmets, and armor stay natural instead of turning
  // into solid red glossy shells.
  if (delta.y < -0.52f || delta.y > 0.13f) discard_fragment();

  float invR = 1.0f / max(in.radius, 0.05f);
  float2 localXZ = delta.xz * invR;

  // Rotate and subtly elongate each pool deterministically from its seed so no two pools repeat.
  float ca = cos(in.seed);
  float sa = sin(in.seed);
  float2 rotP = float2(localXZ.x * ca - localXZ.y * sa,
                       localXZ.x * sa + localXZ.y * ca);
  float aspect = 0.85f + 0.30f * fract(in.seed * 0.371f);
  rotP.x *= aspect;
  rotP.y /= aspect;

  float r = length(rotP);
  if (r > 1.05f) discard_fragment();

  // Keep blood adhering to terrain, ditches, and shallow slopes, never vertically on standing soldiers.
  float slopeMask = smoothstep(0.46f, 0.78f, surfN.y);
  if (slopeMask <= 0.01f) discard_fragment();

  // Gentle distance fade beyond 220m so distant battlefield overviews stay artifact-free.
  float3 eyePos = u.eyeAndFlags.xyz;
  float camDist = length(worldPos - eyePos);
  float distFade = 1.0f - smoothstep(180.0f, 320.0f, camDist);
  if (distFade <= 0.01f) discard_fragment();

  // Organic domain-warped puddle silhouette with irregular edges and subtle splatter lobes.
  float2 seedOff = float2(in.seed * 0.73f, in.seed * 1.19f);
  float nCoarse = ic_fbm2(rotP * 2.35f + seedOff);
  float nFine = ic_fbm2(rotP * 5.60f - seedOff * 1.3f);
  float warp = (nCoarse - 0.5f) * 0.48f + (nFine - 0.5f) * 0.22f;
  float warpedR = r + warp;

  // Lighter bleeders look thinner and more soaked-in; denser pileups (ditches/chokepoints)
  // fill out more solidly and darken in the center.
  float lightNorm = clamp(in.density, 0.30f, 1.0f);
  float densNorm = clamp((in.density - 1.0f) * 0.5f, 0.0f, 1.0f);
  float edgeOuter = mix(0.76f, 0.94f, clamp((in.density - 0.35f) * 0.45f, 0.0f, 1.0f));
  float shapeMask = 1.0f - smoothstep(edgeOuter - 0.18f, edgeOuter, warpedR);
  if (shapeMask <= 0.015f) discard_fragment();

  float yFade = (delta.y >= 0.0f)
                    ? (1.0f - smoothstep(0.025f, 0.13f, delta.y))
                    : (1.0f - smoothstep(0.24f, 0.52f, -delta.y));

  // Coagulation & drying: clearly visible, natural muddied battlefield blood.
  // Balanced between v1's strong readability on dark terrain and an earthy mud-toned crimson
  // (G slightly > B so it looks muddied rather than bright fantasy/neon red).
  float dryFactor = smoothstep(25.0f, 130.0f, in.ageSec);
  float centerCore = 1.0f - smoothstep(0.05f, 0.62f, warpedR);

  // Per-body blood palette mix: blend smoothly between deep dark muddied blood (v3) and
  // brighter fresh arterial blood (v1) using each pool's random shade, so different casualties
  // naturally show a mix of darker venous/mud-soaked blood and brighter fresh arterial blood.
  float shadeT = clamp((in.shade - 0.78f) / 0.38f, 0.0f, 1.0f);
  float arterialMix = smoothstep(0.12f, 0.92f, shadeT);

  float3 darkEdge   = float3(0.068f, 0.0022f, 0.0013f);
  float3 darkCore   = float3(0.020f, 0.0008f, 0.0005f);
  float3 brightEdge = float3(0.165f, 0.0115f, 0.0090f);
  float3 brightCore = float3(0.056f, 0.0038f, 0.0032f);

  float3 edgeBlood = mix(darkEdge, brightEdge, arterialMix);
  float3 coreBlood = mix(darkCore, brightCore, arterialMix);
  float3 dryBlood  = float3(0.018f, 0.0018f, 0.0010f);
  float3 linColor = mix(edgeBlood, coreBlood, clamp(centerCore * 0.85f + densNorm * 0.35f, 0.0f, 1.0f));
  linColor = mix(linColor, dryBlood, dryFactor * 0.45f);
  // Subtle organic mud/liquid micro-variation across the pool.
  linColor *= (0.78f + 0.42f * nFine);

  // Restrained wet sheen on fresh ground pools (avoid glossy "disco ball" highlights).
  float3 toEye = eyePos - worldPos;
  float3 viewDir = toEye * rsqrt(max(dot(toEye, toEye), 1e-6f));
  float3 sunDir = normalize(float3(0.45f, 0.78f, 0.43f));
  float3 halfVec = normalize(sunDir + viewDir);
  float spec = pow(max(dot(surfN, halfVec), 0.0f), 58.0f);
  float fresnel = pow(1.0f - max(dot(surfN, viewDir), 0.0f), 4.0f);
  float wetness = (1.0f - dryFactor * 0.72f) * mix(0.55f, 1.0f, centerCore) * lightNorm;
  linColor += float3(0.085f, 0.032f, 0.028f) * (spec * 0.24f + fresnel * 0.06f) * wetness;

  // Clear, well-defined pools on dark dirt & grass while keeping light bleeders noticeably softer.
  float lightAlpha = mix(0.58f, 0.78f, (lightNorm - 0.30f) / 0.70f);
  float baseAlpha = mix(lightAlpha, 0.91f, densNorm) * mix(0.70f, 1.0f, centerCore);
  float alpha = clamp(shapeMask * slopeMask * yFade * distFade * baseAlpha, 0.0f, 0.92f);

  float3 outRgb = (u.eyeAndFlags.w > 0.5f)
                      ? clamp(linColor, float3(0.0f), float3(1.0f))
                      : clamp(pow(max(linColor, float3(0.0f)), float3(1.0f / 2.2f)),
                              float3(0.0f), float3(1.0f));
  return float4(outRgb, alpha);
}

fragment float4 ironcrown_blood_fs(BloodVsOut in [[stage_in]],
                                   depth2d<float, access::sample> depthTex [[texture(0)]],
                                   constant BloodSliceUniforms& u [[buffer(0)]]) {
  constexpr sampler depthSamp(coord::normalized, address::clamp_to_edge, filter::nearest);
  float2 fullUV = in.pos.xy * u.screenInvSize.xy;
  float depth = depthTex.sample(depthSamp, clamp(fullUV, float2(0.0001f), float2(0.9999f)));
  return ic_shade_blood_pool(in, depth, u);
}

fragment float4 ironcrown_blood_ms_fs(BloodVsOut in [[stage_in]],
                                      uint sampleId [[sample_id]],
                                      depth2d_ms<float, access::read> depthTex [[texture(0)]],
                                      constant BloodSliceUniforms& u [[buffer(0)]]) {
  float2 fullUV = clamp(in.pos.xy * u.screenInvSize.xy, float2(0.0f), float2(0.99999f));
  uint2 dSize = uint2(depthTex.get_width(), depthTex.get_height());
  uint2 px = min(uint2(fullUV * float2(dSize)), dSize - uint2(1u));
  uint sIdx = min(sampleId, max(depthTex.get_num_samples(), 1u) - 1u);
  float depth = depthTex.read(px, sIdx);
  return ic_shade_blood_pool(in, depth, u);
}
)MSL";

id<MTLRenderPipelineState> GetOrCreatePostFxPipeline(id<MTLDevice> device, MTLPixelFormat fmt,
                                                     bool depth_is_msaa) {
  std::lock_guard<std::mutex> lock(g_metal_mutex);
  const uintptr_t dev_key = reinterpret_cast<uintptr_t>((__bridge const void*)device);
  DevicePostFxCache& cache = g_device_caches[dev_key];
  if (cache.init_failed) return nil;

  const uint64_t pso_key = (static_cast<uint64_t>(fmt) << 1u) | (depth_is_msaa ? 1u : 0u);
  auto it = cache.pipelines.find(pso_key);
  if (it != cache.pipelines.end()) return it->second;

  if (!cache.lib) {
    NSError* err = nil;
    cache.lib = [device newLibraryWithSource:kPostFxMetalSource options:nil error:&err];
    if (!cache.lib) {
      cache.init_failed = true;
      std::fprintf(stderr, "[ironcrown-feral][gfx] Metal post-FX library compile failed: %s\n",
                   err ? err.localizedDescription.UTF8String : "(unknown)");
      return nil;
    }
  }

  id<MTLFunction> vs = [cache.lib newFunctionWithName:@"ironcrown_postfx_vs"];
  id<MTLFunction> fs = [cache.lib
      newFunctionWithName:depth_is_msaa ? @"ironcrown_postfx_ms_fs" : @"ironcrown_postfx_fs"];
  if (!vs || !fs) {
    cache.init_failed = true;
    std::fprintf(stderr, "[ironcrown-feral][gfx] Metal post-FX shader entrypoints missing\n");
    return nil;
  }

  MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
  desc.vertexFunction = vs;
  desc.fragmentFunction = fs;
  desc.colorAttachments[0].pixelFormat = fmt;

  NSError* err = nil;
  id<MTLRenderPipelineState> pso = [device newRenderPipelineStateWithDescriptor:desc error:&err];
  if (!pso) {
    std::fprintf(stderr,
                 "[ironcrown-feral][gfx] Metal post-FX pipeline failed for fmt=%lu msaa=%d: %s\n",
                 static_cast<unsigned long>(fmt), depth_is_msaa ? 1 : 0,
                 err ? err.localizedDescription.UTF8String : "(unknown)");
    return nil;
  }
  cache.pipelines[pso_key] = pso;
  return pso;
}

id<MTLTexture> GetNextScratchTexture(id<MTLDevice> device, NSUInteger w, NSUInteger h,
                                     MTLPixelFormat fmt) {
  std::lock_guard<std::mutex> lock(g_metal_mutex);
  const uintptr_t dev_key = reinterpret_cast<uintptr_t>((__bridge const void*)device);
  DevicePostFxCache& cache = g_device_caches[dev_key];

  if (cache.scratch_w != w || cache.scratch_h != h || cache.scratch_fmt != fmt) {
    for (size_t i = 0; i < kScratchRingSize; ++i) {
      cache.scratch_ring[i] = nil;
    }
    cache.scratch_w = w;
    cache.scratch_h = h;
    cache.scratch_fmt = fmt;
    cache.scratch_cursor = 0;
  }

  const size_t slot = cache.scratch_cursor;
  cache.scratch_cursor = (cache.scratch_cursor + 1u) % kScratchRingSize;
  if (!cache.scratch_ring[slot]) {
    MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt
                                                                                    width:w
                                                                                   height:h
                                                                                mipmapped:NO];
    desc.storageMode = MTLStorageModePrivate;
    desc.usage = MTLTextureUsageShaderRead;
    cache.scratch_ring[slot] = [device newTextureWithDescriptor:desc];
  }
  return cache.scratch_ring[slot];
}

id<MTLTexture> GetOrCreateDummyDepthTexture(id<MTLDevice> device) {
  std::lock_guard<std::mutex> lock(g_metal_mutex);
  const uintptr_t dev_key = reinterpret_cast<uintptr_t>((__bridge const void*)device);
  DevicePostFxCache& cache = g_device_caches[dev_key];
  if (cache.dummy_depth) return cache.dummy_depth;
  MTLTextureDescriptor* desc =
      [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                         width:1
                                                        height:1
                                                     mipmapped:NO];
  desc.storageMode = MTLStorageModePrivate;
  desc.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
  cache.dummy_depth = [device newTextureWithDescriptor:desc];
  return cache.dummy_depth;
}

id<MTLRenderPipelineState> GetOrCreateBloodPoolPipeline(id<MTLDevice> device, MTLPixelFormat fmt,
                                                        NSUInteger color_samples,
                                                        bool depth_is_msaa) {
  std::lock_guard<std::mutex> lock(g_metal_mutex);
  const uintptr_t dev_key = reinterpret_cast<uintptr_t>((__bridge const void*)device);
  DevicePostFxCache& cache = g_device_caches[dev_key];
  if (cache.blood_init_failed) return nil;

  const uint64_t samples_clamped = std::clamp<uint64_t>(color_samples, 1u, 15u);
  const uint64_t pso_key = (static_cast<uint64_t>(fmt) << 5u) | (samples_clamped << 1u) |
                           (depth_is_msaa ? 1u : 0u);
  auto it = cache.blood_pipelines.find(pso_key);
  if (it != cache.blood_pipelines.end()) return it->second;

  if (!cache.blood_lib) {
    NSError* err = nil;
    cache.blood_lib = [device newLibraryWithSource:kBloodPoolMetalSource options:nil error:&err];
    if (!cache.blood_lib) {
      cache.blood_init_failed = true;
      std::fprintf(stderr, "[ironcrown-feral][blood] Metal blood shader compile failed: %s\n",
                   err ? err.localizedDescription.UTF8String : "(unknown)");
      return nil;
    }
  }

  id<MTLFunction> vs = [cache.blood_lib newFunctionWithName:@"ironcrown_blood_vs"];
  id<MTLFunction> fs = [cache.blood_lib
      newFunctionWithName:depth_is_msaa ? @"ironcrown_blood_ms_fs" : @"ironcrown_blood_fs"];
  if (!vs || !fs) {
    cache.blood_init_failed = true;
    std::fprintf(stderr, "[ironcrown-feral][blood] Metal blood shader entrypoints missing\n");
    return nil;
  }

  MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
  desc.vertexFunction = vs;
  desc.fragmentFunction = fs;
  desc.rasterSampleCount = static_cast<NSUInteger>(samples_clamped);
  MTLRenderPipelineColorAttachmentDescriptor* ca = desc.colorAttachments[0];
  ca.pixelFormat = fmt;
  ca.blendingEnabled = YES;
  ca.rgbBlendOperation = MTLBlendOperationAdd;
  ca.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
  ca.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
  ca.alphaBlendOperation = MTLBlendOperationAdd;
  ca.sourceAlphaBlendFactor = MTLBlendFactorZero;
  ca.destinationAlphaBlendFactor = MTLBlendFactorOne;

  NSError* err = nil;
  id<MTLRenderPipelineState> pso = [device newRenderPipelineStateWithDescriptor:desc error:&err];
  if (!pso) {
    std::fprintf(
        stderr,
        "[ironcrown-feral][blood] Metal blood pipeline failed for fmt=%lu cs=%lu msaa=%d: %s\n",
        static_cast<unsigned long>(fmt), static_cast<unsigned long>(samples_clamped),
        depth_is_msaa ? 1 : 0, err ? err.localizedDescription.UTF8String : "(unknown)");
    return nil;
  }
  cache.blood_pipelines[pso_key] = pso;
  return pso;
}

id<MTLBuffer> AcquireBloodInstanceBuffer(id<MTLDevice> device) {
  const NSUInteger bytes = static_cast<NSUInteger>(mfmtw::blood::kMaxBloodPools *
                                                   sizeof(mfmtw::blood::BloodPoolInstance));
  {
    std::lock_guard<std::mutex> lock(g_metal_mutex);
    const uintptr_t dev_key = reinterpret_cast<uintptr_t>((__bridge const void*)device);
    DevicePostFxCache& cache = g_device_caches[dev_key];
    while (!cache.blood_idle_buffers.empty()) {
      id<MTLBuffer> buf = cache.blood_idle_buffers.back();
      cache.blood_idle_buffers.pop_back();
      if (buf && buf.length >= bytes) return buf;
    }
  }
  return [device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
}

void ReleaseBloodInstanceBuffer(id<MTLDevice> device, id<MTLBuffer> buf) {
  if (!device || !buf) return;
  std::lock_guard<std::mutex> lock(g_metal_mutex);
  const uintptr_t dev_key = reinterpret_cast<uintptr_t>((__bridge const void*)device);
  auto it = g_device_caches.find(dev_key);
  if (it != g_device_caches.end() && it->second.blood_idle_buffers.size() < kMaxIdleBloodBuffers) {
    it->second.blood_idle_buffers.push_back(buf);
  }
}

bool EncodeBloodPoolsPass(id<MTLCommandBuffer> cmdBuf, id<MTLTexture> colorTarget,
                          id<MTLTexture> sceneDepth, const QueuedBlood& blood,
                          const char* inject_mode) {
  if (t_in_ironcrown_metal || !cmdBuf || !colorTarget || !sceneDepth) return false;
  if (!IsCommandBufferEncodable(cmdBuf)) return false;
  if (!mfmtw::qol::GetConfig().blood_pools) return false;
  const mfmtw::blood::BloodCameraFrame& cam = blood.cam;
  const size_t pool_count = std::min(blood.pools.size(), mfmtw::blood::kMaxBloodPools);
  if (pool_count == 0u || !cam.valid || cam.slice_count == 0u) return false;
  if (colorTarget.width < 64 || colorTarget.height < 64 || colorTarget.sampleCount < 1 ||
      colorTarget.sampleCount > 8) {
    return false;
  }
  if ((colorTarget.usage & MTLTextureUsageRenderTarget) == 0) return false;
  if (!IsSupportedColorPixelFormat(colorTarget.pixelFormat)) return false;

  id<MTLDevice> device = cmdBuf.device;
  if (!device || sceneDepth.device != device) return false;
  if (!IsDepthAspectCompatible(sceneDepth.width, sceneDepth.height, colorTarget.width,
                               colorTarget.height) ||
      !IsSupportedDepthTextureType(sceneDepth.textureType) || sceneDepth.sampleCount < 1 ||
      (sceneDepth.usage & MTLTextureUsageShaderRead) == 0 ||
      !IsDepthPixelFormat(sceneDepth.pixelFormat)) {
    return false;
  }

  const bool depth_is_msaa = (sceneDepth.sampleCount > 1) ||
                             (sceneDepth.textureType == MTLTextureType2DMultisample);

  ScopedReentrancyGuard guard;

  id<MTLRenderPipelineState> pso = GetOrCreateBloodPoolPipeline(
      device, colorTarget.pixelFormat, colorTarget.sampleCount, depth_is_msaa);
  id<MTLBuffer> instBuf = AcquireBloodInstanceBuffer(device);
  if (!pso || !instBuf || !instBuf.contents) {
    if (instBuf) ReleaseBloodInstanceBuffer(device, instBuf);
    return false;
  }

  std::memcpy(instBuf.contents, blood.pools.data(),
              pool_count * sizeof(mfmtw::blood::BloodPoolInstance));

  MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
  rp.colorAttachments[0].texture = colorTarget;
  rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
  rp.colorAttachments[0].storeAction = MTLStoreActionStore;

  id<MTLRenderCommandEncoder> enc = [cmdBuf renderCommandEncoderWithDescriptor:rp];
  if (!enc) {
    ReleaseBloodInstanceBuffer(device, instBuf);
    return false;
  }

  [enc setRenderPipelineState:pso];
  [enc setFrontFacingWinding:MTLWindingClockwise];
  [enc setCullMode:MTLCullModeFront];
  [enc setDepthClipMode:MTLDepthClipModeClamp];
  [enc setVertexBuffer:instBuf offset:0 atIndex:1];
  [enc setFragmentTexture:sceneDepth atIndex:0];

  const double bb_w = static_cast<double>(colorTarget.width);
  const double bb_h = static_cast<double>(colorTarget.height);
  const float is_srgb = IsSRGBPixelFormat(colorTarget.pixelFormat) ? 1.0f : 0.0f;

  for (uint32_t s = 0u; s < cam.slice_count; ++s) {
    const mfmtw::blood::BloodCameraSlice& slice = cam.slices[s];
    const double vp_x = std::clamp(static_cast<double>(slice.vp_norm[0]) * bb_w, 0.0, bb_w - 1.0);
    const double vp_y = std::clamp(static_cast<double>(slice.vp_norm[1]) * bb_h, 0.0, bb_h - 1.0);
    const double vp_w = std::clamp(static_cast<double>(slice.vp_norm[2]) * bb_w, 1.0, bb_w - vp_x);
    const double vp_h = std::clamp(static_cast<double>(slice.vp_norm[3]) * bb_h, 1.0, bb_h - vp_y);

    MTLViewport vp{};
    vp.originX = vp_x;
    vp.originY = vp_y;
    vp.width = vp_w;
    vp.height = vp_h;
    vp.znear = 0.0;
    vp.zfar = 1.0;
    [enc setViewport:vp];

    MTLScissorRect sc{};
    sc.x = static_cast<NSUInteger>(vp_x);
    sc.y = static_cast<NSUInteger>(vp_y);
    sc.width = std::max<NSUInteger>(1u, static_cast<NSUInteger>(vp_w));
    sc.height = std::max<NSUInteger>(1u, static_cast<NSUInteger>(vp_h));
    if (sc.x + sc.width > colorTarget.width) sc.width = colorTarget.width - sc.x;
    if (sc.y + sc.height > colorTarget.height) sc.height = colorTarget.height - sc.y;
    [enc setScissorRect:sc];

    BloodSliceUniforms u{};
    std::memcpy(u.viewProj, slice.view_proj, sizeof(u.viewProj));
    std::memcpy(u.invViewProj, slice.inv_view_proj, sizeof(u.invViewProj));
    u.vpPixels[0] = static_cast<float>(vp_x);
    u.vpPixels[1] = static_cast<float>(vp_y);
    u.vpPixels[2] = static_cast<float>(vp_w);
    u.vpPixels[3] = static_cast<float>(vp_h);
    u.screenInvSize[0] = 1.0f / static_cast<float>(colorTarget.width);
    u.screenInvSize[1] = 1.0f / static_cast<float>(colorTarget.height);
    u.screenInvSize[2] = slice.min_z;
    u.screenInvSize[3] = slice.max_z;
    u.eyeAndFlags[0] = cam.eye_xyz[0];
    u.eyeAndFlags[1] = cam.eye_xyz[1];
    u.eyeAndFlags[2] = cam.eye_xyz[2];
    u.eyeAndFlags[3] = is_srgb;

    [enc setVertexBytes:&u length:sizeof(u) atIndex:0];
    [enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle
            vertexStart:0
            vertexCount:36
          instanceCount:pool_count];
  }

  [enc endEncoding];

  // Keep GPU resources alive until completion (Feral uses commandBufferWithUnretainedReferences),
  // and only recycle the shared instance buffer after the GPU finishes reading it.
  [cmdBuf addCompletedHandler:^(__unused id<MTLCommandBuffer> completed) {
    ReleaseBloodInstanceBuffer(device, instBuf);
    (void)colorTarget;
    (void)sceneDepth;
    (void)pso;
  }];

  static std::atomic<bool> logged_blood{false};
  if (!logged_blood.exchange(true)) {
    std::fprintf(
        stderr,
        "[ironcrown-feral][blood] Metal deferred blood pools active (mode=%s pools=%zu slices=%u cs=%lu ds=%lu)\n",
        inject_mode ? inject_mode : "unknown", pool_count, cam.slice_count,
        static_cast<unsigned long>(colorTarget.sampleCount),
        static_cast<unsigned long>(sceneDepth.sampleCount));
    std::fflush(stderr);
  }
  return true;
}

MTLTextureDescriptor* PatchDepthTextureDescriptor(MTLTextureDescriptor* desc,
                                                  bool allow_storage_upgrade,
                                                  const char* src_label) {
  if (!desc || desc.width < 640 || desc.height < 480 || !IsDepthPixelFormat(desc.pixelFormat)) {
    return desc;
  }
  const bool is_msaa =
      (desc.textureType == MTLTextureType2DMultisample) || (desc.sampleCount > 1);
  // Only modify MSAA depth buffers when blood pools are enabled (turning a Memoryless 4x MSAA
  // depth buffer into Private + ShaderRead adds ~84 MB VRAM and per-frame depth store bandwidth).
  if (is_msaa && !mfmtw::qol::GetConfig().blood_pools) {
    return desc;
  }
  if (!IsSupportedDepthTextureType(desc.textureType) || desc.sampleCount < 1) {
    return desc;
  }
  if (!allow_storage_upgrade && desc.storageMode == MTLStorageModeMemoryless) {
    return desc;
  }
  MTLTextureDescriptor* mod = [desc copy];
  // Never turn MTLTextureUsageUnknown (0 = all usages) into ShaderRead-only; that would strip
  // RenderTarget and fail Metal validation when the depth texture is attached to a render pass.
  if (mod.usage == MTLTextureUsageUnknown) {
    mod.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
  } else {
    mod.usage = mod.usage | MTLTextureUsageShaderRead;
  }
  if (allow_storage_upgrade && mod.storageMode == MTLStorageModeMemoryless) {
    mod.storageMode = MTLStorageModePrivate;
  }
  static std::atomic<int> logged_desc{0};
  const int n = ++logged_desc;
  if (n <= 4) {
    std::fprintf(
        stderr,
        "[ironcrown-feral][gfx] depth desc #%d (%s): %lux%lu type=%lu samples=%lu fmt=%lu usage=0x%lx->0x%lx storage=%lu->%lu\n",
        n, src_label ? src_label : "?", static_cast<unsigned long>(desc.width),
        static_cast<unsigned long>(desc.height), static_cast<unsigned long>(desc.textureType),
        static_cast<unsigned long>(desc.sampleCount),
        static_cast<unsigned long>(desc.pixelFormat), static_cast<unsigned long>(desc.usage),
        static_cast<unsigned long>(mod.usage), static_cast<unsigned long>(desc.storageMode),
        static_cast<unsigned long>(mod.storageMode));
    std::fflush(stderr);
  }
  return mod;
}

void ApplyMetalPassesToTarget(id<MTLCommandBuffer> cmdBuf, id<MTLTexture> backbuffer,
                              const char* trigger_via) {
  if (t_in_ironcrown_metal || !cmdBuf || !backbuffer) return;
  if (!IsCommandBufferEncodable(cmdBuf)) return;

  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.enhanced_graphics && !cfg.blood_pools) return;

  if (backbuffer.width < 64 || backbuffer.height < 64 || backbuffer.sampleCount != 1) return;
  if ((backbuffer.usage & MTLTextureUsageRenderTarget) == 0) return;
  if (!IsSupportedColorPixelFormat(backbuffer.pixelFormat)) return;

  g_drawable_width.store(static_cast<uint64_t>(backbuffer.width), std::memory_order_relaxed);
  g_drawable_height.store(static_cast<uint64_t>(backbuffer.height), std::memory_order_relaxed);

  id<MTLDevice> device = cmdBuf.device;
  if (!device) return;

  // Note: Blood pools are injected pre-UI (right before Feral's 2D UI / MSAA-resolve pass on
  // g_last_scene_color), NEVER at swapchain commit after 2D UI, tooltips, and the Escape menu
  // have already drawn. Likewise, we do NOT run 3D depth-buffer SSAO at swapchain commit,
  // because doing so ghosts 3D unit silhouettes onto the Escape menu paper and tooltips.
  if (!cfg.enhanced_graphics) return;
  if (backbuffer.framebufferOnly) return;
  {
    // Exactly once per finished picture. A frame can reach the drawable in more than one command
    // buffer; filtering it again (or not at all) makes the whole screen change brightness.
    std::lock_guard<std::mutex> lock(g_metal_mutex);
    const SwapchainEntry* e = FindSwapchainLocked(backbuffer);
    if (e && e->filtered) {
      ++g_stat_filter_skipped;
      return;
    }
  }
  const uint32_t flags = kPostFxCas | kPostFxTonemap;

  ScopedReentrancyGuard guard;

  id<MTLRenderPipelineState> pso =
      GetOrCreatePostFxPipeline(device, backbuffer.pixelFormat, /*depth_is_msaa=*/false);
  if (!pso) return;

  id<MTLTexture> scratch =
      GetNextScratchTexture(device, backbuffer.width, backbuffer.height, backbuffer.pixelFormat);
  id<MTLTexture> active_depth = GetOrCreateDummyDepthTexture(device);
  if (!scratch || !active_depth) return;

  // 1. Copy the finished frame into this frame's ring-buffered scratch texture.
  id<MTLBlitCommandEncoder> blit = [cmdBuf blitCommandEncoder];
  if (!blit) return;
  [blit copyFromTexture:backbuffer
            sourceSlice:0
            sourceLevel:0
           sourceOrigin:MTLOriginMake(0, 0, 0)
             sourceSize:MTLSizeMake(backbuffer.width, backbuffer.height, 1)
              toTexture:scratch
       destinationSlice:0
       destinationLevel:0
      destinationOrigin:MTLOriginMake(0, 0, 0)];
  [blit endEncoding];

  // 2. Render fullscreen post-FX triangle back onto the drawable.
  MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
  rp.colorAttachments[0].texture = backbuffer;
  rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
  rp.colorAttachments[0].storeAction = MTLStoreActionStore;

  id<MTLRenderCommandEncoder> enc = [cmdBuf renderCommandEncoderWithDescriptor:rp];
  if (!enc) return;

  PostFxUniforms uniforms{};
  uniforms.flags = flags;
  uniforms.isSRGB = IsSRGBPixelFormat(backbuffer.pixelFormat) ? 1u : 0u;
  uniforms.texelW = 1.0f / static_cast<float>(backbuffer.width);
  uniforms.texelH = 1.0f / static_cast<float>(backbuffer.height);
  uniforms.hasDepth = 0.0f;
  uniforms.casStrength = 0.65f;
  uniforms.ssaoStrength = 0.0f;

  [enc setRenderPipelineState:pso];
  [enc setFragmentTexture:scratch atIndex:0];
  [enc setFragmentTexture:active_depth atIndex:1];
  [enc setFragmentBytes:&uniforms length:sizeof(uniforms) atIndex:0];
  [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
  [enc endEncoding];

  // Feral uses commandBufferWithUnretainedReferences; keep GPU resources alive until completion.
  [cmdBuf addCompletedHandler:^(__unused id<MTLCommandBuffer> completed) {
    (void)backbuffer;
    (void)scratch;
    (void)active_depth;
    (void)pso;
  }];

  {
    std::lock_guard<std::mutex> lock(g_metal_mutex);
    if (SwapchainEntry* e = FindSwapchainLocked(backbuffer)) e->filtered = true;
    if (++g_stat_filtered % 7200u == 0u) {
      std::fprintf(stderr,
                   "[ironcrown-feral][gfx] frame check: filtered=%llu skipped-second=%llu blood queued=%llu drawn=%llu dropped=%llu\n",
                   static_cast<unsigned long long>(g_stat_filtered),
                   static_cast<unsigned long long>(g_stat_filter_skipped),
                   static_cast<unsigned long long>(g_stat_queued),
                   static_cast<unsigned long long>(g_stat_drawn),
                   static_cast<unsigned long long>(g_stat_dropped));
    }
  }

  static std::atomic<bool> logged_active{false};
  if (!logged_active.exchange(true)) {
    std::fprintf(
        stderr,
        "[ironcrown-feral][gfx] Metal post-FX active (via=%s %lux%lu fmt=%lu flags=0x%x)\n",
        trigger_via ? trigger_via : "?", static_cast<unsigned long>(backbuffer.width),
        static_cast<unsigned long>(backbuffer.height),
        static_cast<unsigned long>(backbuffer.pixelFormat), flags);
  }
}

void ApplyPostFxBeforePresent(id<MTLCommandBuffer> cmdBuf, id<MTLDrawable> drawable) {
  if (t_in_ironcrown_metal || !cmdBuf || !drawable) return;
  if (![drawable conformsToProtocol:@protocol(CAMetalDrawable)]) return;
  id<MTLTexture> backbuffer = [(id<CAMetalDrawable>)drawable texture];
  if (!backbuffer) return;
  // Defer pass encoding until [cmdBuf commit] so we never encode while an active encoder is open
  // or before subsequent render passes finish.
  RecordSwapchainTexture(backbuffer, false);
  objc_setAssociatedObject(cmdBuf, kCmdBufDrawableTexAssocKey, backbuffer, OBJC_ASSOCIATION_RETAIN);
}

void SwizzleMetalLayerForReadback(bool disable_framebuffer_only) {
  Class cls = objc_getClass("CAMetalLayer");
  if (!cls) return;

  if (disable_framebuffer_only) {
    SEL sel = @selector(setFramebufferOnly:);
    Method m = class_getInstanceMethod(cls, sel);
    if (m) {
      using Fn = void (*)(id, SEL, BOOL);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(^(__unsafe_unretained id self_obj, BOOL /*fbOnly*/) {
        orig(self_obj, sel, NO);
      });
      class_replaceMethod(cls, sel, repl, method_getTypeEncoding(m));
    }
  }
  {
    SEL sel = @selector(nextDrawable);
    Method m = class_getInstanceMethod(cls, sel);
    if (m) {
      using Fn = id<CAMetalDrawable> (*)(id, SEL);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(^id<CAMetalDrawable>(__unsafe_unretained id self_obj) {
        CAMetalLayer* layer = static_cast<CAMetalLayer*>(self_obj);
        if (disable_framebuffer_only && layer.framebufferOnly) {
          layer.framebufferOnly = NO;
        }
        id<CAMetalDrawable> drawable = orig(self_obj, sel);
        if (drawable && drawable.texture) {
          RecordSwapchainTexture(drawable.texture, true);
          g_drawable_width.store(static_cast<uint64_t>(drawable.texture.width),
                                 std::memory_order_relaxed);
          g_drawable_height.store(static_cast<uint64_t>(drawable.texture.height),
                                  std::memory_order_relaxed);
        }
        return drawable;
      });
      class_replaceMethod(cls, sel, repl, method_getTypeEncoding(m));
    }
  }
}

void SwizzleMetalBlitEncoder(Class blit_cls) {
  if (!blit_cls) return;
  static std::mutex swiz_mu;
  static std::unordered_map<uintptr_t, bool> swizzled;
  std::lock_guard<std::mutex> lock(swiz_mu);
  const uintptr_t key = reinterpret_cast<uintptr_t>((__bridge const void*)blit_cls);
  if (swizzled[key]) return;
  swizzled[key] = true;

  auto tag_if_swapchain = [](id blit_enc, id<MTLTexture> dst, bool whole_picture) {
    if (t_in_ironcrown_metal || !blit_enc || !dst) return;
    NoteSwapchainWrite(objc_getAssociatedObject(blit_enc, kBlitCmdBufAssocKey), dst, whole_picture);
  };

  {
    SEL sel = @selector(copyFromTexture:sourceSlice:sourceLevel:sourceOrigin:sourceSize:toTexture:destinationSlice:destinationLevel:destinationOrigin:);
    Method m = class_getInstanceMethod(blit_cls, sel);
    if (m) {
      using Fn = void (*)(id, SEL, id<MTLTexture>, NSUInteger, NSUInteger, MTLOrigin, MTLSize,
                          id<MTLTexture>, NSUInteger, NSUInteger, MTLOrigin);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(
          ^(__unsafe_unretained id self_obj, id<MTLTexture> src, NSUInteger ss, NSUInteger sl,
            MTLOrigin so, MTLSize sz, id<MTLTexture> dst, NSUInteger ds, NSUInteger dl,
            MTLOrigin dstOrigin) {
            tag_if_swapchain(self_obj, dst,
                             dst && sz.width >= dst.width && sz.height >= dst.height);
            orig(self_obj, sel, src, ss, sl, so, sz, dst, ds, dl, dstOrigin);
          });
      class_replaceMethod(blit_cls, sel, repl, method_getTypeEncoding(m));
    }
  }
  {
    SEL sel = @selector(copyFromTexture:sourceSlice:sourceLevel:toTexture:destinationSlice:destinationLevel:sliceCount:levelCount:);
    Method m = class_getInstanceMethod(blit_cls, sel);
    if (m) {
      using Fn = void (*)(id, SEL, id<MTLTexture>, NSUInteger, NSUInteger, id<MTLTexture>,
                          NSUInteger, NSUInteger, NSUInteger, NSUInteger);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(
          ^(__unsafe_unretained id self_obj, id<MTLTexture> src, NSUInteger ss, NSUInteger sl,
            id<MTLTexture> dst, NSUInteger ds, NSUInteger dl, NSUInteger sc, NSUInteger lc) {
            tag_if_swapchain(self_obj, dst, true);
            orig(self_obj, sel, src, ss, sl, dst, ds, dl, sc, lc);
          });
      class_replaceMethod(blit_cls, sel, repl, method_getTypeEncoding(m));
    }
  }
  {
    SEL sel = @selector(copyFromTexture:toTexture:);
    Method m = class_getInstanceMethod(blit_cls, sel);
    if (m) {
      using Fn = void (*)(id, SEL, id<MTLTexture>, id<MTLTexture>);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(
          ^(__unsafe_unretained id self_obj, id<MTLTexture> src, id<MTLTexture> dst) {
            tag_if_swapchain(self_obj, dst, true);
            orig(self_obj, sel, src, dst);
          });
      class_replaceMethod(blit_cls, sel, repl, method_getTypeEncoding(m));
    }
  }
}

void SwizzleMetalHeapForDepth(id<MTLDevice> dev) {
  MTLHeapDescriptor* hdesc = [[MTLHeapDescriptor alloc] init];
  hdesc.size = 64 * 1024;
  hdesc.storageMode = MTLStorageModePrivate;
  id<MTLHeap> probe = [dev newHeapWithDescriptor:hdesc];
  if (!probe) return;
  Class heap_cls = [probe class];
  if (!heap_cls) return;

  {
    SEL sel = @selector(newTextureWithDescriptor:);
    Method m = class_getInstanceMethod(heap_cls, sel);
    if (m) {
      using Fn = id<MTLTexture> (*)(id, SEL, MTLTextureDescriptor*);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(
          ^id<MTLTexture>(__unsafe_unretained id self_obj, MTLTextureDescriptor* desc) {
            if (!t_in_ironcrown_metal) {
              MTLTextureDescriptor* patched = PatchDepthTextureDescriptor(desc, false, "heap");
              if (patched != desc) {
                @try {
                  id<MTLTexture> tex = orig(self_obj, sel, patched);
                  if (tex) return tex;
                } @catch (NSException* ex) {
                  std::fprintf(stderr,
                               "[ironcrown-feral][gfx] heap depth patch exception (falling back): %s\n",
                               ex.reason ? ex.reason.UTF8String : "(unknown)");
                  std::fflush(stderr);
                }
              }
            }
            return orig(self_obj, sel, desc);
          });
      class_replaceMethod(heap_cls, sel, repl, method_getTypeEncoding(m));
    }
  }
  {
    SEL sel = @selector(newTextureWithDescriptor:offset:);
    Method m = class_getInstanceMethod(heap_cls, sel);
    if (m) {
      using Fn = id<MTLTexture> (*)(id, SEL, MTLTextureDescriptor*, NSUInteger);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(
          ^id<MTLTexture>(__unsafe_unretained id self_obj, MTLTextureDescriptor* desc,
                          NSUInteger offset) {
            if (!t_in_ironcrown_metal) {
              MTLTextureDescriptor* patched =
                  PatchDepthTextureDescriptor(desc, false, "heap-offset");
              if (patched != desc) {
                id<MTLDevice> hdev = [static_cast<id<MTLHeap>>(self_obj) device];
                const MTLSizeAndAlign orig_sa =
                    hdev ? [hdev heapTextureSizeAndAlignWithDescriptor:desc] : MTLSizeAndAlign{};
                const MTLSizeAndAlign mod_sa =
                    hdev ? [hdev heapTextureSizeAndAlignWithDescriptor:patched] : MTLSizeAndAlign{};
                if (hdev && mod_sa.size <= orig_sa.size && mod_sa.align <= orig_sa.align) {
                  @try {
                    id<MTLTexture> tex = orig(self_obj, sel, patched, offset);
                    if (tex) return tex;
                  } @catch (NSException* ex) {
                    std::fprintf(
                        stderr,
                        "[ironcrown-feral][gfx] heap-offset depth patch exception (falling back): %s\n",
                        ex.reason ? ex.reason.UTF8String : "(unknown)");
                    std::fflush(stderr);
                  }
                }
              }
            }
            return orig(self_obj, sel, desc, offset);
          });
      class_replaceMethod(heap_cls, sel, repl, method_getTypeEncoding(m));
    }
  }
}

void SwizzleMetalDevice(Class device_cls, bool hook_unit_shaders, bool hook_ssao_depth) {
  if (!device_cls) return;

  if (hook_unit_shaders) {
    {
      SEL sel = @selector(newLibraryWithSource:options:error:);
      Method m = class_getInstanceMethod(device_cls, sel);
      if (m) {
        using Fn = id<MTLLibrary> (*)(id, SEL, NSString*, MTLCompileOptions*, NSError**);
        Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
        IMP repl = imp_implementationWithBlock(
            ^id<MTLLibrary>(__unsafe_unretained id self_obj, NSString* source,
                            MTLCompileOptions* options, NSError** error) {
              if (t_in_ironcrown_metal) {
                return orig(self_obj, sel, source, options, error);
              }
              bool matched = false;
              NSString* upgraded = MaybeUpgradeUnitShaderSource(source, &matched);
              if (!matched) {
                return orig(self_obj, sel, source, options, error);
              }
              NSError* upgrade_err = nil;
              id<MTLLibrary> lib = orig(self_obj, sel, upgraded, options, &upgrade_err);
              if (lib) {
                static std::atomic<int> upgraded_count{0};
                int n = ++upgraded_count;
                if (n <= 4) {
                  std::fprintf(stderr,
                               "[ironcrown-feral][gfx] upgraded live Metal unit shader #%d\n", n);
                }
                if (error) *error = nil;
                return lib;
              }
              static std::atomic<bool> logged_fallback{false};
              if (!logged_fallback.exchange(true)) {
                std::fprintf(stderr,
                             "[ironcrown-feral][gfx] unit shader upgrade compile error (falling back): %s\n",
                             upgrade_err ? upgrade_err.localizedDescription.UTF8String : "(unknown)");
              }
              return orig(self_obj, sel, source, options, error);
            });
        class_replaceMethod(device_cls, sel, repl, method_getTypeEncoding(m));
      }
    }
    {
      SEL sel = @selector(newLibraryWithSource:options:completionHandler:);
      Method m = class_getInstanceMethod(device_cls, sel);
      if (m) {
        using Fn = void (*)(id, SEL, NSString*, MTLCompileOptions*, MTLNewLibraryCompletionHandler);
        Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
        IMP repl = imp_implementationWithBlock(
            ^(__unsafe_unretained id self_obj, NSString* source, MTLCompileOptions* options,
              MTLNewLibraryCompletionHandler handler) {
              if (t_in_ironcrown_metal) {
                orig(self_obj, sel, source, options, handler);
                return;
              }
              bool matched = false;
              NSString* upgraded = MaybeUpgradeUnitShaderSource(source, &matched);
              if (!matched) {
                orig(self_obj, sel, source, options, handler);
                return;
              }
              id strong_dev = self_obj;
              NSString* orig_src = [source copy];
              MTLCompileOptions* orig_opts = [options copy];
              MTLNewLibraryCompletionHandler wrapped = ^(id<MTLLibrary> lib, NSError* err) {
                if (lib) {
                  static std::atomic<int> async_count{0};
                  int n = ++async_count;
                  if (n <= 4) {
                    std::fprintf(stderr,
                                 "[ironcrown-feral][gfx] upgraded async Metal unit shader #%d\n", n);
                  }
                  if (handler) handler(lib, err);
                  return;
                }
                static std::atomic<bool> logged_async_fb{false};
                if (!logged_async_fb.exchange(true)) {
                  std::fprintf(
                      stderr,
                      "[ironcrown-feral][gfx] async unit shader upgrade failed (falling back): %s\n",
                      err ? err.localizedDescription.UTF8String : "(unknown)");
                }
                ScopedReentrancyGuard g;
                orig(strong_dev, sel, orig_src, orig_opts, handler);
              };
              orig(self_obj, sel, upgraded, options, wrapped);
            });
        class_replaceMethod(device_cls, sel, repl, method_getTypeEncoding(m));
      }
    }
  }

  if (hook_ssao_depth) {
    SEL sel = @selector(newTextureWithDescriptor:);
    Method m = class_getInstanceMethod(device_cls, sel);
    if (m) {
      using Fn = id<MTLTexture> (*)(id, SEL, MTLTextureDescriptor*);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(
          ^id<MTLTexture>(__unsafe_unretained id self_obj, MTLTextureDescriptor* desc) {
            if (!t_in_ironcrown_metal) {
              MTLTextureDescriptor* patched = PatchDepthTextureDescriptor(desc, true, "device");
              if (patched != desc) {
                @try {
                  id<MTLTexture> tex = orig(self_obj, sel, patched);
                  if (tex) return tex;
                } @catch (NSException* ex) {
                  std::fprintf(stderr,
                               "[ironcrown-feral][gfx] device depth patch exception (falling back): %s\n",
                               ex.reason ? ex.reason.UTF8String : "(unknown)");
                  std::fflush(stderr);
                }
              }
            }
            return orig(self_obj, sel, desc);
          });
      class_replaceMethod(device_cls, sel, repl, method_getTypeEncoding(m));
    }
  }
}

void SwizzleMetalCommandBuffer(Class cmdbuf_cls, bool hook_postfx, bool hook_ssao) {
  if (!cmdbuf_cls) return;

  if (hook_ssao) {
    SEL sel = @selector(renderCommandEncoderWithDescriptor:);
    Method m = class_getInstanceMethod(cmdbuf_cls, sel);
    if (m) {
      using Fn = id<MTLRenderCommandEncoder> (*)(id, SEL, MTLRenderPassDescriptor*);
      Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
      IMP repl = imp_implementationWithBlock(
          ^id<MTLRenderCommandEncoder>(__unsafe_unretained id self_obj,
                                       MTLRenderPassDescriptor* desc) {
            if (!t_in_ironcrown_metal && desc && desc.colorAttachments[0].texture) {
              id<MTLTexture> ct = desc.colorAttachments[0].texture;
              id<MTLTexture> resolve_ct = desc.colorAttachments[0].resolveTexture;
              if (desc.depthAttachment.texture) {
                id<MTLTexture> dt = desc.depthAttachment.texture;
                const uint64_t dw = g_drawable_width.load(std::memory_order_relaxed);
                const uint64_t dh = g_drawable_height.load(std::memory_order_relaxed);
                const bool dt_is_msaa =
                    (dt.textureType == MTLTextureType2DMultisample) || (dt.sampleCount > 1);
                const bool allow_msaa = mfmtw::qol::GetConfig().blood_pools;
                const bool accepted =
                    IsDepthAspectCompatible(dt.width, dt.height, dw, dh) &&
                    IsSupportedDepthTextureType(dt.textureType) && dt.sampleCount >= 1 &&
                    (!dt_is_msaa || allow_msaa) &&
                    dt.storageMode != MTLStorageModeMemoryless &&
                    (dt.usage & MTLTextureUsageShaderRead) != 0 &&
                    IsDepthPixelFormat(dt.pixelFormat);
                if (accepted) {
                  if (desc.depthAttachment.storeAction == MTLStoreActionMultisampleResolve) {
                    desc.depthAttachment.storeAction = MTLStoreActionStoreAndMultisampleResolve;
                  } else if (desc.depthAttachment.storeAction !=
                             MTLStoreActionStoreAndMultisampleResolve) {
                    desc.depthAttachment.storeAction = MTLStoreActionStore;
                  }
                  const bool continues_scene =
                      (desc.colorAttachments[0].loadAction == MTLLoadActionLoad) &&
                      (desc.depthAttachment.loadAction == MTLLoadActionLoad);
                  {
                    std::lock_guard<std::mutex> lock(g_metal_mutex);
                    if (g_scene_color_states.size() > 16u) {
                      for (auto it = g_scene_color_states.begin();
                           it != g_scene_color_states.end();) {
                        if (it->second.color == nil) {
                          it = g_scene_color_states.erase(it);
                        } else {
                          ++it;
                        }
                      }
                    }
                    auto remember = [&](id<MTLTexture> color) {
                      SceneColorState& st =
                          g_scene_color_states[reinterpret_cast<uintptr_t>((__bridge const void*)color)];
                      if (st.color != color) st = SceneColorState{};
                      st.color = color;
                      st.depth = dt;
                      if (continues_scene && st.last_resolve != nil &&
                          st.last_resolve_frame == g_encoded_frame) {
                        st.mid_scene_copy = st.last_resolve;
                      }
                      st.last_resolve = nil;
                    };
                    remember(ct);
                    if (resolve_ct) remember(resolve_ct);
                  }
                  static std::atomic<bool> logged_depth_capture{false};
                  if (!logged_depth_capture.exchange(true)) {
                    std::fprintf(
                        stderr,
                        "[ironcrown-feral][gfx] captured 3D depth %lux%lu type=%lu samples=%lu fmt=%lu usage=0x%lx resolve=%d\n",
                        static_cast<unsigned long>(dt.width),
                        static_cast<unsigned long>(dt.height),
                        static_cast<unsigned long>(dt.textureType),
                        static_cast<unsigned long>(dt.sampleCount),
                        static_cast<unsigned long>(dt.pixelFormat),
                        static_cast<unsigned long>(dt.usage),
                        desc.colorAttachments[0].resolveTexture ? 1 : 0);
                    std::fflush(stderr);
                  }
                } else {
                  static std::atomic<bool> logged_depth_skip{false};
                  if (!logged_depth_skip.exchange(true)) {
                    std::fprintf(
                        stderr,
                        "[ironcrown-feral][gfx] skipped depth %lux%lu (drawable %llux%llu) type=%lu samples=%lu fmt=%lu usage=0x%lx storage=%lu\n",
                        static_cast<unsigned long>(dt.width),
                        static_cast<unsigned long>(dt.height),
                        static_cast<unsigned long long>(dw),
                        static_cast<unsigned long long>(dh),
                        static_cast<unsigned long>(dt.textureType),
                        static_cast<unsigned long>(dt.sampleCount),
                        static_cast<unsigned long>(dt.pixelFormat),
                        static_cast<unsigned long>(dt.usage),
                        static_cast<unsigned long>(dt.storageMode));
                    std::fflush(stderr);
                  }
                }
              } else if (mfmtw::qol::GetConfig().blood_pools && !desc.stencilAttachment.texture &&
                         desc.colorAttachments[0].loadAction == MTLLoadActionLoad) {
                // Depthless pass on top of a 3D scene target: the 2D UI (HookedBloodUiManagerRender
                // splits it off), or with the HUD hidden the final resolve. The blood captured for
                // this very frame goes in just before it, once.
                id<MTLTexture> dt = nil;
                QueuedBlood blood;
                bool draw = false;
                {
                  std::lock_guard<std::mutex> lock(g_metal_mutex);
                  auto it = g_scene_color_states.find(
                      reinterpret_cast<uintptr_t>((__bridge const void*)ct));
                  if (it != g_scene_color_states.end() && it->second.color == ct) {
                    SceneColorState& st = it->second;
                    dt = st.depth;
                    const bool mid_scene = resolve_ct && st.mid_scene_copy == resolve_ct;
                    if (dt && !mid_scene) draw = TakeBloodForEncodedFrameLocked(&blood);
                    if (resolve_ct) {
                      st.last_resolve = resolve_ct;
                      st.last_resolve_frame = g_encoded_frame;
                    }
                  }
                }
                if (draw && EncodeBloodPoolsPass(static_cast<id<MTLCommandBuffer>>(self_obj), ct, dt,
                                                 blood, resolve_ct ? "pre-ui-resolve" : "pre-ui")) {
                  std::lock_guard<std::mutex> lock(g_metal_mutex);
                  ++g_stat_drawn;
                }
              }
              // After the blood decision: this write is what ends the current frame.
              NoteSwapchainWrite(self_obj, ct,
                                 desc.colorAttachments[0].loadAction != MTLLoadActionLoad);
              if (resolve_ct) NoteSwapchainWrite(self_obj, resolve_ct, true);
            }
            return orig(self_obj, sel, desc);
          });
      class_replaceMethod(cmdbuf_cls, sel, repl, method_getTypeEncoding(m));
    }
  }

  if (hook_postfx) {
    {
      SEL sel = @selector(blitCommandEncoder);
      Method m = class_getInstanceMethod(cmdbuf_cls, sel);
      if (m) {
        using Fn = id<MTLBlitCommandEncoder> (*)(id, SEL);
        Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
        IMP repl = imp_implementationWithBlock(
            ^id<MTLBlitCommandEncoder>(__unsafe_unretained id self_obj) {
              id<MTLBlitCommandEncoder> enc = orig(self_obj, sel);
              if (!t_in_ironcrown_metal && enc) {
                SwizzleMetalBlitEncoder([enc class]);
                objc_setAssociatedObject(enc, kBlitCmdBufAssocKey, self_obj,
                                         OBJC_ASSOCIATION_ASSIGN);
              }
              return enc;
            });
        class_replaceMethod(cmdbuf_cls, sel, repl, method_getTypeEncoding(m));
      }
    }
    {
      SEL sel = @selector(blitCommandEncoderWithDescriptor:);
      Method m = class_getInstanceMethod(cmdbuf_cls, sel);
      if (m) {
        using Fn = id<MTLBlitCommandEncoder> (*)(id, SEL, MTLBlitPassDescriptor*);
        Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
        IMP repl = imp_implementationWithBlock(
            ^id<MTLBlitCommandEncoder>(__unsafe_unretained id self_obj,
                                       MTLBlitPassDescriptor* desc) {
              id<MTLBlitCommandEncoder> enc = orig(self_obj, sel, desc);
              if (!t_in_ironcrown_metal && enc) {
                SwizzleMetalBlitEncoder([enc class]);
                objc_setAssociatedObject(enc, kBlitCmdBufAssocKey, self_obj,
                                         OBJC_ASSOCIATION_ASSIGN);
              }
              return enc;
            });
        class_replaceMethod(cmdbuf_cls, sel, repl, method_getTypeEncoding(m));
      }
    }
    {
      // Feral presents via [drawable present] after [cmdBuf commit] rather than [cmdBuf presentDrawable:],
      // so hooking commit guarantees blood pools and post-FX run on the final swapchain command buffer.
      SEL sel = @selector(commit);
      Method m = class_getInstanceMethod(cmdbuf_cls, sel);
      if (m) {
        using Fn = void (*)(id, SEL);
        Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
        IMP repl = imp_implementationWithBlock(^(__unsafe_unretained id self_obj) {
          if (!t_in_ironcrown_metal) {
            id<MTLTexture> target = objc_getAssociatedObject(self_obj, kCmdBufDrawableTexAssocKey);
            if (target) {
              ApplyMetalPassesToTarget(static_cast<id<MTLCommandBuffer>>(self_obj), target,
                                       "commit");
            }
          }
          orig(self_obj, sel);
        });
        class_replaceMethod(cmdbuf_cls, sel, repl, method_getTypeEncoding(m));
      }
    }
    {
      SEL sel = @selector(presentDrawable:);
      Method m = class_getInstanceMethod(cmdbuf_cls, sel);
      if (m) {
        using Fn = void (*)(id, SEL, id<MTLDrawable>);
        Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
        IMP repl = imp_implementationWithBlock(
            ^(__unsafe_unretained id self_obj, id<MTLDrawable> drawable) {
              ApplyPostFxBeforePresent(static_cast<id<MTLCommandBuffer>>(self_obj), drawable);
              orig(self_obj, sel, drawable);
            });
        class_replaceMethod(cmdbuf_cls, sel, repl, method_getTypeEncoding(m));
      }
    }
    {
      SEL sel = @selector(presentDrawable:atTime:);
      Method m = class_getInstanceMethod(cmdbuf_cls, sel);
      if (m) {
        using Fn = void (*)(id, SEL, id<MTLDrawable>, CFTimeInterval);
        Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
        IMP repl = imp_implementationWithBlock(
            ^(__unsafe_unretained id self_obj, id<MTLDrawable> drawable, CFTimeInterval t) {
              ApplyPostFxBeforePresent(static_cast<id<MTLCommandBuffer>>(self_obj), drawable);
              orig(self_obj, sel, drawable, t);
            });
        class_replaceMethod(cmdbuf_cls, sel, repl, method_getTypeEncoding(m));
      }
    }
    {
      SEL sel = @selector(presentDrawable:afterMinimumDuration:);
      Method m = class_getInstanceMethod(cmdbuf_cls, sel);
      if (m) {
        using Fn = void (*)(id, SEL, id<MTLDrawable>, CFTimeInterval);
        Fn orig = reinterpret_cast<Fn>(method_getImplementation(m));
        IMP repl = imp_implementationWithBlock(
            ^(__unsafe_unretained id self_obj, id<MTLDrawable> drawable, CFTimeInterval d) {
              ApplyPostFxBeforePresent(static_cast<id<MTLCommandBuffer>>(self_obj), drawable);
              orig(self_obj, sel, drawable, d);
            });
        class_replaceMethod(cmdbuf_cls, sel, repl, method_getTypeEncoding(m));
      }
    }
  }
}

}  // namespace

void QueueBloodForFrame() {
  if (!mfmtw::qol::GetConfig().blood_pools) return;
  {
    // Only the first UI pass of a frame counts.
    std::lock_guard<std::mutex> lock(g_metal_mutex);
    if (g_last_queued_after == g_acquisitions) return;
  }
  QueuedBlood q;
  q.pools.resize(mfmtw::blood::kMaxBloodPools);
  q.pools.resize(mfmtw::blood::SnapshotForRender(&q.cam, q.pools.data(), q.pools.size(),
                                                 mfmtw::blood::MonotonicSeconds()));
  if (q.pools.empty() || !q.cam.valid) return;
  std::lock_guard<std::mutex> lock(g_metal_mutex);
  q.after_acquisition = g_acquisitions;
  g_last_queued_after = g_acquisitions;
  ++g_stat_queued;
  if (g_blood_queue.size() >= kMaxQueuedBlood) {
    g_blood_queue.pop_front();
    ++g_stat_dropped;
  }
  g_blood_queue.push_back(std::move(q));
}

void InstallMetalGraphicsHooks() {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.enhanced_graphics && !cfg.blood_pools) return;

  static std::atomic<bool> installed{false};
  if (installed.exchange(true)) return;

  @autoreleasepool {
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    if (!dev) {
      std::fprintf(stderr, "[ironcrown-feral][gfx] no Metal device; Metal graphics hooks skipped\n");
      return;
    }

    SwizzleMetalLayerForReadback(cfg.enhanced_graphics);
    SwizzleMetalDevice([dev class], cfg.enhanced_graphics, true);
    SwizzleMetalHeapForDepth(dev);

    id<MTLCommandQueue> q = [dev newCommandQueue];
    if (q) {
      // Swizzle both retained and unretained command buffer classes if they differ, and pre-swizzle
      // the blit command encoder class so the very first swapchain blit is never missed.
      id<MTLCommandBuffer> cb1 = [q commandBuffer];
      id<MTLCommandBuffer> cb2 = [q commandBufferWithUnretainedReferences];
      if (cb1) {
        id<MTLBlitCommandEncoder> probe_blit = [cb1 blitCommandEncoder];
        if (probe_blit) {
          SwizzleMetalBlitEncoder([probe_blit class]);
          [probe_blit endEncoding];
        }
      }
      Class c1 = cb1 ? [cb1 class] : Nil;
      Class c2 = cb2 ? [cb2 class] : Nil;
      if (c1) SwizzleMetalCommandBuffer(c1, true, true);
      if (c2 && c2 != c1) SwizzleMetalCommandBuffer(c2, true, true);
    }

    std::fprintf(stderr,
                 "[ironcrown-feral][gfx] Metal hooks installed (enhanced=%s blood_pools=%s)\n",
                 cfg.enhanced_graphics ? "on" : "off", cfg.blood_pools ? "on" : "off");
  }
}

}  // namespace mfmtw::feral
