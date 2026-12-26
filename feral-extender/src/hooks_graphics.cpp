#include "hooks_modules.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "qol_features.h"

// Engine-level graphics upgrades on Feral's macOS Medieval II binary, gated by
// MFMTW_ENHANCED_GRAPHICS (the single encoder thread also applies with MFMTW_BLOOD_POOLS):
//  - Keeps Metal frames encoded in order, which graphics_metal.mm depends on.
//  - Unlocks Feral's internal 4096x4096 depth shadow map resolution (res=3).
//  - Forces anisotropic texture filtering at 16x.
//  - Increases directional light contrast on battle units.
//  - Pushes soldier, mount, and model LOD / 2D-sprite distances ~1.82x further out (~3.3x area).

namespace mfmtw::feral {
namespace {

constexpr uint64_t kAddrDepthShadows = 0x101fad568ULL;
constexpr uint64_t kAddrDepthShadowsRes = 0x101fad56cULL;
constexpr uint64_t kAddrAnisoLevel = 0x101fad570ULL;
constexpr uint64_t kAddrTextureFiltering = 0x103a09510ULL;
constexpr uint64_t kAddrUnitDetail = 0x101faefa4ULL;

// Balanced 1.82x LOD distance (~3.3x area): keeps battle units sharp across tactical view
// without overwhelming single-threaded Rosetta 2 CPU skinning in huge modded battles.
constexpr float kLodDistScale = 0.55f;
constexpr float kLodDistSqScale = kLodDistScale * kLodDistScale;  // 0.3025f (~1.82x distance)

using CreateShadowMapRtFn = void (*)(void* self);
using ApplyTextureFilteringFn = void (*)(void* self);
using LoadBattleLightingFn = uint8_t (*)(void* self, float* out_struct);
using BattleModelUseSpriteFn = uint8_t (*)(void* self, float dist, float min_dist);
using BattleModelUseSpriteSqFn = uint8_t (*)(void* self, float dist_sq);
using ModelLodSelectFn = uint32_t (*)(void* self, float dist_sq);

CreateShadowMapRtFn g_orig_create_shadow_map_rt = nullptr;
ApplyTextureFilteringFn g_orig_apply_texture_filtering = nullptr;
LoadBattleLightingFn g_orig_load_battle_lighting = nullptr;
BattleModelUseSpriteFn g_orig_battle_model_use_sprite = nullptr;
BattleModelUseSpriteSqFn g_orig_battle_model_use_sprite_sq = nullptr;
ModelLodSelectFn g_orig_model_lod_select1 = nullptr;
ModelLodSelectFn g_orig_model_lod_select2 = nullptr;

// 1. 4096x4096 battle shadow maps (0x10056ae60).
// Temporarily elevates depth_shadows_resolution to 3 (4096) only during shadow-map creation, then
// restores the original global so Feral's Video Options UI and saved preferences are never mutated.
void HookedCreateShadowMapRT(void* self) {
  int32_t* shadow_res = nullptr;
  int32_t saved_res = 0;
  bool overridden = false;
  if (mfmtw::qol::GetConfig().enhanced_graphics) {
    auto* depth_shadows = GamePtr<int32_t>(kAddrDepthShadows);
    shadow_res = GamePtr<int32_t>(kAddrDepthShadowsRes);
    if (depth_shadows && shadow_res && *depth_shadows != 0 && *shadow_res < 3) {
      saved_res = *shadow_res;
      *shadow_res = 3;  // 0=512, 1=1024, 2=2048, 3=4096 (clamped by device max texture size).
      overridden = true;
      static bool logged = false;
      if (!logged) {
        logged = true;
        std::fprintf(stderr, "[ironcrown-feral][gfx] unlocked 4096x4096 battle shadow map\n");
      }
    }
  }
  if (g_orig_create_shadow_map_rt) {
    g_orig_create_shadow_map_rt(self);
  }
  if (overridden && shadow_res) {
    *shadow_res = saved_res;
  }
}

// 2. 16x anisotropic texture filtering (0x10056de80).
// Saves and restores Feral's globals around the call so saved preferences stay untouched.
void HookedApplyTextureFiltering(void* self) {
  int32_t* tex_filter = nullptr;
  int32_t* aniso_level = nullptr;
  int32_t saved_filter = 0;
  int32_t saved_aniso = 0;
  bool overridden = false;
  if (mfmtw::qol::GetConfig().enhanced_graphics) {
    tex_filter = GamePtr<int32_t>(kAddrTextureFiltering);
    aniso_level = GamePtr<int32_t>(kAddrAnisoLevel);
    if (tex_filter && aniso_level) {
      saved_filter = *tex_filter;
      saved_aniso = *aniso_level;
      *tex_filter = 2;   // 0=bilinear, 1=trilinear, 2=anisotropic
      *aniso_level = 16; // max supported by Metal / D3D9 caps
      overridden = true;
      static bool logged = false;
      if (!logged) {
        logged = true;
        std::fprintf(stderr, "[ironcrown-feral][gfx] forced 16x anisotropic texture filtering\n");
      }
    }
  }
  if (g_orig_apply_texture_filtering) {
    g_orig_apply_texture_filtering(self);
  }
  if (overridden && tex_filter && aniso_level) {
    *tex_filter = saved_filter;
    *aniso_level = saved_aniso;
  }
}

// 3. Enhanced battle unit lighting contrast (0x100577010).
// Struct layout verified from 0x100577037..0x100577174 & defaults at 0x101b80ca0:
//   +0x28: unit_max_light_intensity (default 1.6)
//   +0x48: unit_ambient_multiplier  (default 1.3)
//   +0x4c: unit_diffuse_multiplier  (default 1.3)
uint8_t HookedLoadBattleLighting(void* self, float* out_struct) {
  const uint8_t ok = g_orig_load_battle_lighting ? g_orig_load_battle_lighting(self, out_struct) : 0u;
  if (ok && out_struct && mfmtw::qol::GetConfig().enhanced_graphics) {
    float& unit_max_light = out_struct[0x28u / sizeof(float)];
    float& unit_ambient_mult = out_struct[0x48u / sizeof(float)];
    float& unit_diffuse_mult = out_struct[0x4cu / sizeof(float)];

    const float orig_amb = unit_ambient_mult;
    const float orig_diff = unit_diffuse_mult;
    const float orig_max = unit_max_light;

    unit_max_light = std::max(unit_max_light, 2.15f);
    unit_ambient_mult = std::clamp(unit_ambient_mult * 0.88f, 0.50f, 2.50f);
    unit_diffuse_mult = std::clamp(unit_diffuse_mult * 1.28f, 0.50f, 3.00f);

    static bool logged = false;
    if (!logged) {
      logged = true;
      std::fprintf(
          stderr,
          "[ironcrown-feral][gfx] enhanced unit lighting: ambient %.2f->%.2f diffuse %.2f->%.2f max %.2f->%.2f\n",
          orig_amb, unit_ambient_mult, orig_diff, unit_diffuse_mult, orig_max, unit_max_light);
    }
  }
  return ok;
}

// 4. Extended unit/soldier/model LOD & sprite distances.
// Exact C++ equivalent of 0x10029ce60 (BattleModel::SelectLOD), with dist_sq scaled when enabled.
uint32_t HookedBattleModelSelectLod(void* self_raw, uint32_t force_lowest, float dist_sq) {
  if (!self_raw) return 0u;
  const auto* self = static_cast<const uint8_t*>(self_raw);
  const auto* container = *reinterpret_cast<const uint8_t* const*>(self + 0x20u);
  if (!container) return 0u;
  const auto* begin = *reinterpret_cast<const uint8_t* const*>(container + 0x20u);
  const auto* end = *reinterpret_cast<const uint8_t* const*>(container + 0x28u);
  if (!begin || end <= begin) return 0u;

  const uint32_t count = static_cast<uint32_t>(static_cast<size_t>(end - begin) >> 5u);
  if (count == 0u) return 0u;
  if (force_lowest != 0u) return count - 1u;

  const auto* detail_ptr = GamePtr<uint32_t>(kAddrUnitDetail);
  const uint32_t detail = detail_ptr ? *detail_ptr : 4u;
  if (detail == 5u) return 0u;

  uint32_t start_lod = 3u;
  if (detail == 3u || detail == 4u) {
    start_lod = 0u;
  } else if (detail == 2u) {
    start_lod = 1u;
  }
  if (start_lod >= count) return count - 1u;

  if (mfmtw::qol::GetConfig().enhanced_graphics) {
    dist_sq *= kLodDistSqScale;
  }

  const uint32_t last = count - 1u;
  for (uint32_t idx = start_lod; idx < last; ++idx) {
    const int32_t thresh_i = *reinterpret_cast<const int32_t*>(begin + static_cast<size_t>(idx) * 0x20u + 0x18u);
    if (dist_sq <= static_cast<float>(thresh_i)) {
      return idx;
    }
  }
  return last;
}

uint8_t HookedBattleModelUseSprite(void* self, float dist, float min_dist) {
  if (mfmtw::qol::GetConfig().enhanced_graphics) {
    dist *= kLodDistScale;
  }
  return g_orig_battle_model_use_sprite ? g_orig_battle_model_use_sprite(self, dist, min_dist) : 0u;
}

uint8_t HookedBattleModelUseSpriteSq(void* self, float dist_sq) {
  if (mfmtw::qol::GetConfig().enhanced_graphics) {
    dist_sq *= kLodDistSqScale;
  }
  return g_orig_battle_model_use_sprite_sq ? g_orig_battle_model_use_sprite_sq(self, dist_sq) : 0u;
}

uint32_t HookedModelLodSelect1(void* self, float dist_sq) {
  if (mfmtw::qol::GetConfig().enhanced_graphics) {
    dist_sq *= kLodDistSqScale;
  }
  return g_orig_model_lod_select1 ? g_orig_model_lod_select1(self, dist_sq) : 0u;
}

uint32_t HookedModelLodSelect2(void* self, float dist_sq) {
  if (mfmtw::qol::GetConfig().enhanced_graphics) {
    dist_sq *= kLodDistSqScale;
  }
  return g_orig_model_lod_select2 ? g_orig_model_lod_select2(self, dist_sq) : 0u;
}

}  // namespace

HookStats InstallGraphicsHooks() {
  HookStats stats{};
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.enhanced_graphics && !cfg.blood_pools) return stats;

  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  {
    // Feral spreads command buffers over NumEncoderThreads (default 2, F3DConfig+0xa4) that encode
    // at the same time, so graphics_metal.mm saw parts of neighbouring frames in random order and
    // blood or the whole picture flickered. One encoder thread keeps encoding off the game thread
    // but in frame order: movl 0xa4(%rax),%r14d -> movl $1,%r14d.
    static constexpr uint8_t kOldEncoderThreads[7] = {0x44, 0x8b, 0xb0, 0xa4, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewEncoderThreads[7] = {0x41, 0xbe, 0x01, 0x00, 0x00, 0x00, 0x90};
    record(PatchBytes(0x1012a946aULL, kOldEncoderThreads, kNewEncoderThreads,
                      sizeof(kOldEncoderThreads), "Gfx_SingleMetalEncoderThread"));
  }

  if (!cfg.enhanced_graphics) return stats;

  {
    static constexpr uint8_t kPreCreateShadowMapRT[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xb8, 0x01, 0x00, 0x00};
    record(InstallDetour(0x10056ae60ULL, 20, kPreCreateShadowMapRT, sizeof(kPreCreateShadowMapRT),
                         reinterpret_cast<void*>(&HookedCreateShadowMapRT),
                         reinterpret_cast<void**>(&g_orig_create_shadow_map_rt),
                         "Gfx_CreateShadowMapRT_4096"));
  }

  {
    static constexpr uint8_t kPreApplyTextureFiltering[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x38};
    record(InstallDetour(0x10056de80ULL, 17, kPreApplyTextureFiltering,
                         sizeof(kPreApplyTextureFiltering),
                         reinterpret_cast<void*>(&HookedApplyTextureFiltering),
                         reinterpret_cast<void**>(&g_orig_apply_texture_filtering),
                         "Gfx_ApplyTextureFiltering_16x"));
  }

  {
    static constexpr uint8_t kPreLoadBattleLighting[18] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x54, 0x53, 0x48, 0x81, 0xec, 0x80, 0x00, 0x00, 0x00};
    record(InstallDetour(0x100577010ULL, 18, kPreLoadBattleLighting, sizeof(kPreLoadBattleLighting),
                         reinterpret_cast<void*>(&HookedLoadBattleLighting),
                         reinterpret_cast<void**>(&g_orig_load_battle_lighting),
                         "Gfx_LoadBattleLighting_UnitContrast"));
  }

  {
    static constexpr uint8_t kPreBattleModelSelectLod[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x85, 0xf6, 0x74, 0x14,
        0x48, 0x8b, 0x4f, 0x20, 0x48, 0x8b, 0x41, 0x28};
    record(InstallDetour(0x10029ce60ULL, 16, kPreBattleModelSelectLod,
                         sizeof(kPreBattleModelSelectLod),
                         reinterpret_cast<void*>(&HookedBattleModelSelectLod), nullptr,
                         "Gfx_BattleModel_SelectLod"));

    static constexpr RipRelFixup kFixupUnitDetail[1] = {{7, 11}};

    static constexpr uint8_t kPreBattleModelUseSprite[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x8d, 0x05, 0x99,
        0x20, 0xd1, 0x01, 0x8b, 0x00, 0x85, 0xc0};
    record(InstallDetourRelocated(0x10029cf00ULL, 15, kPreBattleModelUseSprite,
                                  sizeof(kPreBattleModelUseSprite), kFixupUnitDetail, 1,
                                  reinterpret_cast<void*>(&HookedBattleModelUseSprite),
                                  reinterpret_cast<void**>(&g_orig_battle_model_use_sprite),
                                  "Gfx_BattleModel_UseSprite"));

    static constexpr uint8_t kPreBattleModelUseSpriteSq[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x8d, 0x05, 0x29,
        0x20, 0xd1, 0x01, 0x8b, 0x00, 0x85, 0xc0};
    record(InstallDetourRelocated(0x10029cf70ULL, 15, kPreBattleModelUseSpriteSq,
                                  sizeof(kPreBattleModelUseSpriteSq), kFixupUnitDetail, 1,
                                  reinterpret_cast<void*>(&HookedBattleModelUseSpriteSq),
                                  reinterpret_cast<void**>(&g_orig_battle_model_use_sprite_sq),
                                  "Gfx_BattleModel_UseSpriteSq"));

    static constexpr uint8_t kPreModelLodSelect1[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x8d, 0x05, 0x39,
        0xc7, 0x50, 0x01, 0x8b, 0x08, 0x8d, 0x41, 0xfd};
    record(InstallDetourRelocated(0x100aa2860ULL, 16, kPreModelLodSelect1,
                                  sizeof(kPreModelLodSelect1), kFixupUnitDetail, 1,
                                  reinterpret_cast<void*>(&HookedModelLodSelect1),
                                  reinterpret_cast<void**>(&g_orig_model_lod_select1),
                                  "Gfx_ModelLod_Select1"));

    static constexpr uint8_t kPreModelLodSelect2[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x8d, 0x05, 0xb9,
        0xc6, 0x50, 0x01, 0x8b, 0x08, 0x8d, 0x41, 0xfd};
    record(InstallDetourRelocated(0x100aa28e0ULL, 16, kPreModelLodSelect2,
                                  sizeof(kPreModelLodSelect2), kFixupUnitDetail, 1,
                                  reinterpret_cast<void*>(&HookedModelLodSelect2),
                                  reinterpret_cast<void**>(&g_orig_model_lod_select2),
                                  "Gfx_ModelLod_Select2"));
  }

  return stats;
}

}  // namespace mfmtw::feral
