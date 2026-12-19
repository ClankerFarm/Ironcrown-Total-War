#include "granny_anim_convert.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mfmtw::feral {
namespace {

constexpr size_t kMinFileInfoSize = 0x5c;
constexpr size_t kMaxBlobSize = 0x20000000;  // 512 MiB sanity cap (uint32-safe)
constexpr int kMaxWalkDepth = 64;
constexpr size_t kGrnTypeDefEntrySize = 32;  // <8I on 32-bit Granny
constexpr uint32_t kGrnTypeTagFileInfo = 0x80000015u;
constexpr uint32_t kGrnHeaderSize = 0x84u;
constexpr uint32_t kGrnVersion = 6u;

constexpr std::array<uint8_t, 16> kGrnMagic = {
    0xb8, 0x67, 0xb0, 0xca, 0xf8, 0x6d, 0xb1, 0x0f,
    0x84, 0x72, 0x8c, 0x7e, 0x5e, 0x19, 0x00, 0x1e,
};

enum MemberType : uint32_t {
  kEnd = 0,
  kInline = 1,
  kRef = 2,
  kRefToArray = 3,
  kArrayOfRefs = 4,
  kVariantRef = 5,
  // 6 unused
  kRefToVarArray = 7,
  kString = 8,
  kTransform = 9,
  kReal32 = 10,
  kInt8 = 11,
  kUInt8 = 12,
  kBinormalInt8 = 13,
  kNormalUInt8 = 14,
  kInt16 = 15,
  kUInt16 = 16,
  kBinormalInt16 = 17,
  kNormalUInt16 = 18,
  kInt32 = 19,
  kUInt32 = 20,
  kReal16 = 21,
  kEmptyRef = 22,
};

enum StructId : uint16_t {
  kStructNone = 0,
  kStructUInt8,
  kStructInt16,
  kStructInt32,
  kStructReal32,
  kStructString,
  kStructArtToolInfo,
  kStructExporterInfo,
  kStructPixelLayout,
  kStructTextureMIPLevel,
  kStructTextureImage,
  kStructTexture,
  kStructMaterialMap,
  kStructMaterial,
  kStructBone,
  kStructSkeleton,
  kStructVertexAnnotationSet,
  kStructVertexData,
  kStructTriMaterialGroup,
  kStructTriAnnotationSet,
  kStructTriTopology,
  kStructMorphTarget,
  kStructMaterialBinding,
  kStructBoneBinding,
  kStructMesh,
  kStructModelMeshBinding,
  kStructModel,
  kStructCurve2,
  kStructVectorTrack,
  kStructTransformTrack,
  kStructTextTrackEntry,
  kStructTextTrack,
  kStructPeriodicLoop,
  kStructTrackGroup,
  kStructAnimation,
  kStructFileInfo,
  kStructCount,
};

struct FieldDef {
  MemberType type;
  const char* name;
  StructId ref_type;
  uint32_t array_width;
};

constexpr FieldDef kFieldsUInt8[] = {
    {kUInt8, "UInt8", kStructNone, 0},
};
constexpr FieldDef kFieldsInt16[] = {
    {kInt16, "Int16", kStructNone, 0},
};
constexpr FieldDef kFieldsInt32[] = {
    {kInt32, "Int32", kStructNone, 0},
};
constexpr FieldDef kFieldsReal32[] = {
    {kReal32, "Real32", kStructNone, 0},
};
constexpr FieldDef kFieldsString[] = {
    {kString, "String", kStructNone, 0},
};
constexpr FieldDef kFieldsArtToolInfo[] = {
    {kString, "FromArtToolName", kStructNone, 0},
    {kInt32, "ArtToolMajorRevision", kStructNone, 0},
    {kInt32, "ArtToolMinorRevision", kStructNone, 0},
    {kReal32, "UnitsPerMeter", kStructNone, 0},
    {kReal32, "Origin", kStructNone, 3},
    {kReal32, "RightVector", kStructNone, 3},
    {kReal32, "UpVector", kStructNone, 3},
    {kReal32, "BackVector", kStructNone, 3},
};
constexpr FieldDef kFieldsExporterInfo[] = {
    {kString, "ExporterName", kStructNone, 0},
    {kInt32, "ExporterMajorRevision", kStructNone, 0},
    {kInt32, "ExporterMinorRevision", kStructNone, 0},
    {kInt32, "ExporterCustomization", kStructNone, 0},
    {kInt32, "ExporterBuildNumber", kStructNone, 0},
};
constexpr FieldDef kFieldsPixelLayout[] = {
    {kInt32, "BytesPerPixel", kStructNone, 0},
    {kInt32, "ShiftForComponent", kStructNone, 4},
    {kInt32, "BitsForComponent", kStructNone, 4},
};
constexpr FieldDef kFieldsTextureMIPLevel[] = {
    {kInt32, "Stride", kStructNone, 0},
    {kRefToArray, "Pixels", kStructUInt8, 0},
};
constexpr FieldDef kFieldsTextureImage[] = {
    {kRefToArray, "MIPLevels", kStructTextureMIPLevel, 0},
};
constexpr FieldDef kFieldsTexture[] = {
    {kString, "FromFileName", kStructNone, 0},
    {kInt32, "TextureType", kStructNone, 0},
    {kInt32, "Width", kStructNone, 0},
    {kInt32, "Height", kStructNone, 0},
    {kInt32, "Encoding", kStructNone, 0},
    {kInt32, "SubFormat", kStructNone, 0},
    {kInline, "Layout", kStructPixelLayout, 0},
    {kRefToArray, "Images", kStructTextureImage, 0},
    {kVariantRef, "ExtendedData", kStructNone, 0},
};
constexpr FieldDef kFieldsMaterialMap[] = {
    {kString, "Usage", kStructNone, 0},
    {kRef, "Map", kStructMaterial, 0},
};
constexpr FieldDef kFieldsMaterial[] = {
    {kString, "Name", kStructNone, 0},
    {kRefToArray, "Maps", kStructMaterialMap, 0},
    {kRef, "Texture", kStructTexture, 0},
    {kVariantRef, "ExtendedData", kStructNone, 0},
};
constexpr FieldDef kFieldsBone[] = {
    {kString, "Name", kStructNone, 0},
    {kInt32, "ParentIndex", kStructNone, 0},
    {kTransform, "Transform", kStructNone, 0},
    {kReal32, "InverseWorldTransform", kStructNone, 16},
    {kReal32, "LODError", kStructNone, 0},
    {kVariantRef, "ExtendedData", kStructNone, 0},
};
constexpr FieldDef kFieldsSkeleton[] = {
    {kString, "Name", kStructNone, 0},
    {kRefToArray, "Bones", kStructBone, 0},
    {kInt32, "LODType", kStructNone, 0},
};
constexpr FieldDef kFieldsVertexAnnotationSet[] = {
    {kString, "Name", kStructNone, 0},
    {kRefToVarArray, "VertexAnnotations", kStructNone, 0},
    {kInt32, "IndicesMapFromVertexToAnnotation", kStructNone, 0},
    {kRefToArray, "VertexAnnotationIndices", kStructInt32, 0},
};
constexpr FieldDef kFieldsVertexData[] = {
    {kRefToVarArray, "Vertices", kStructNone, 0},
    {kRefToArray, "VertexComponentNames", kStructString, 0},
    {kRefToArray, "VertexAnnotationSets", kStructVertexAnnotationSet, 0},
};
constexpr FieldDef kFieldsTriMaterialGroup[] = {
    {kInt32, "MaterialIndex", kStructNone, 0},
    {kInt32, "TriFirst", kStructNone, 0},
    {kInt32, "TriCount", kStructNone, 0},
};
constexpr FieldDef kFieldsTriAnnotationSet[] = {
    {kString, "Name", kStructNone, 0},
    {kRefToVarArray, "TriAnnotations", kStructNone, 0},
    {kInt32, "IndicesMapFromTriToAnnotation", kStructNone, 0},
    {kRefToArray, "TriAnnotationIndices", kStructInt32, 0},
};
constexpr FieldDef kFieldsTriTopology[] = {
    {kRefToArray, "Groups", kStructTriMaterialGroup, 0},
    {kRefToArray, "Indices", kStructInt32, 0},
    {kRefToArray, "Indices16", kStructInt16, 0},
    {kRefToArray, "VertexToVertexMap", kStructInt32, 0},
    {kRefToArray, "VertexToTriangleMap", kStructInt32, 0},
    {kRefToArray, "SideToNeighborMap", kStructInt32, 0},
    {kRefToArray, "BonesForTriangle", kStructInt32, 0},
    {kRefToArray, "TriangleToBoneIndices", kStructInt32, 0},
    {kRefToArray, "TriAnnotationSets", kStructTriAnnotationSet, 0},
};
constexpr FieldDef kFieldsMorphTarget[] = {
    {kString, "ScalarName", kStructNone, 0},
    {kRef, "VertexData", kStructVertexData, 0},
};
constexpr FieldDef kFieldsMaterialBinding[] = {
    {kRef, "Material", kStructMaterial, 0},
};
constexpr FieldDef kFieldsBoneBinding[] = {
    {kString, "BoneName", kStructNone, 0},
    {kReal32, "OBBMin", kStructNone, 3},
    {kReal32, "OBBMax", kStructNone, 3},
    {kRefToArray, "TriangleIndices", kStructInt32, 0},
};
constexpr FieldDef kFieldsMesh[] = {
    {kString, "Name", kStructNone, 0},
    {kRef, "PrimaryVertexData", kStructVertexData, 0},
    {kRefToArray, "MorphTargets", kStructMorphTarget, 0},
    {kRef, "PrimaryTopology", kStructTriTopology, 0},
    {kRefToArray, "MaterialBindings", kStructMaterialBinding, 0},
    {kRefToArray, "BoneBindings", kStructBoneBinding, 0},
    {kVariantRef, "ExtendedData", kStructNone, 0},
};
constexpr FieldDef kFieldsModelMeshBinding[] = {
    {kRef, "Mesh", kStructMesh, 0},
};
constexpr FieldDef kFieldsModel[] = {
    {kString, "Name", kStructNone, 0},
    {kRef, "Skeleton", kStructSkeleton, 0},
    {kTransform, "InitialPlacement", kStructNone, 0},
    {kRefToArray, "MeshBindings", kStructModelMeshBinding, 0},
};
constexpr FieldDef kFieldsCurve2[] = {
    {kVariantRef, "CurveData", kStructNone, 0},
};
constexpr FieldDef kFieldsVectorTrack[] = {
    {kString, "Name", kStructNone, 0},
    {kInt32, "Dimension", kStructNone, 0},
    {kInline, "ValueCurve", kStructCurve2, 0},
};
constexpr FieldDef kFieldsTransformTrack[] = {
    {kString, "Name", kStructNone, 0},
    {kInline, "PositionCurve", kStructCurve2, 0},
    {kInline, "OrientationCurve", kStructCurve2, 0},
    {kInline, "ScaleShearCurve", kStructCurve2, 0},
};
constexpr FieldDef kFieldsTextTrackEntry[] = {
    {kReal32, "TimeStamp", kStructNone, 0},
    {kString, "Text", kStructNone, 0},
};
constexpr FieldDef kFieldsTextTrack[] = {
    {kString, "Name", kStructNone, 0},
    {kRefToArray, "Entries", kStructTextTrackEntry, 0},
};
constexpr FieldDef kFieldsPeriodicLoop[] = {
    {kReal32, "Radius", kStructNone, 0},
    {kReal32, "dAngle", kStructNone, 0},
    {kReal32, "dZ", kStructNone, 0},
    {kReal32, "BasisX", kStructNone, 3},
    {kReal32, "BasisY", kStructNone, 3},
    {kReal32, "Axis", kStructNone, 3},
};
constexpr FieldDef kFieldsTrackGroup[] = {
    {kString, "Name", kStructNone, 0},
    {kRefToArray, "VectorTracks", kStructVectorTrack, 0},
    {kRefToArray, "TransformTracks", kStructTransformTrack, 0},
    {kRefToArray, "TransformLODErrors", kStructReal32, 0},
    {kRefToArray, "TextTracks", kStructTextTrack, 0},
    {kTransform, "InitialPlacement", kStructNone, 0},
    {kInt32, "AccumulationFlags", kStructNone, 0},
    {kReal32, "LoopTranslation", kStructNone, 3},
    {kRef, "PeriodicLoop", kStructPeriodicLoop, 0},
    {kRef, "RootMotion", kStructTransformTrack, 0},
    {kVariantRef, "ExtendedData", kStructNone, 0},
};
constexpr FieldDef kFieldsAnimation[] = {
    {kString, "Name", kStructNone, 0},
    {kReal32, "Duration", kStructNone, 0},
    {kReal32, "TimeStep", kStructNone, 0},
    {kReal32, "Oversampling", kStructNone, 0},
    {kArrayOfRefs, "TrackGroups", kStructTrackGroup, 0},
};
constexpr FieldDef kFieldsFileInfo[] = {
    {kRef, "ArtToolInfo", kStructArtToolInfo, 0},
    {kRef, "ExporterInfo", kStructExporterInfo, 0},
    {kString, "FromFileName", kStructNone, 0},
    {kArrayOfRefs, "Textures", kStructTexture, 0},
    {kArrayOfRefs, "Materials", kStructMaterial, 0},
    {kArrayOfRefs, "Skeletons", kStructSkeleton, 0},
    {kArrayOfRefs, "VertexDatas", kStructVertexData, 0},
    {kArrayOfRefs, "TriTopologies", kStructTriTopology, 0},
    {kArrayOfRefs, "Meshes", kStructMesh, 0},
    {kArrayOfRefs, "Models", kStructModel, 0},
    {kArrayOfRefs, "TrackGroups", kStructTrackGroup, 0},
    {kArrayOfRefs, "Animations", kStructAnimation, 0},
    {kVariantRef, "ExtendedData", kStructNone, 0},
};

struct StructDef {
  const FieldDef* fields;
  size_t count;
};

#define STRUCT_DEF(arr) \
  StructDef { arr, sizeof(arr) / sizeof((arr)[0]) }

constexpr std::array<StructDef, kStructCount> kStructs = {{
    {nullptr, 0},  // kStructNone
    STRUCT_DEF(kFieldsUInt8),
    STRUCT_DEF(kFieldsInt16),
    STRUCT_DEF(kFieldsInt32),
    STRUCT_DEF(kFieldsReal32),
    STRUCT_DEF(kFieldsString),
    STRUCT_DEF(kFieldsArtToolInfo),
    STRUCT_DEF(kFieldsExporterInfo),
    STRUCT_DEF(kFieldsPixelLayout),
    STRUCT_DEF(kFieldsTextureMIPLevel),
    STRUCT_DEF(kFieldsTextureImage),
    STRUCT_DEF(kFieldsTexture),
    STRUCT_DEF(kFieldsMaterialMap),
    STRUCT_DEF(kFieldsMaterial),
    STRUCT_DEF(kFieldsBone),
    STRUCT_DEF(kFieldsSkeleton),
    STRUCT_DEF(kFieldsVertexAnnotationSet),
    STRUCT_DEF(kFieldsVertexData),
    STRUCT_DEF(kFieldsTriMaterialGroup),
    STRUCT_DEF(kFieldsTriAnnotationSet),
    STRUCT_DEF(kFieldsTriTopology),
    STRUCT_DEF(kFieldsMorphTarget),
    STRUCT_DEF(kFieldsMaterialBinding),
    STRUCT_DEF(kFieldsBoneBinding),
    STRUCT_DEF(kFieldsMesh),
    STRUCT_DEF(kFieldsModelMeshBinding),
    STRUCT_DEF(kFieldsModel),
    STRUCT_DEF(kFieldsCurve2),
    STRUCT_DEF(kFieldsVectorTrack),
    STRUCT_DEF(kFieldsTransformTrack),
    STRUCT_DEF(kFieldsTextTrackEntry),
    STRUCT_DEF(kFieldsTextTrack),
    STRUCT_DEF(kFieldsPeriodicLoop),
    STRUCT_DEF(kFieldsTrackGroup),
    STRUCT_DEF(kFieldsAnimation),
    STRUCT_DEF(kFieldsFileInfo),
}};

#undef STRUCT_DEF

uint32_t ReadU32LE(const std::vector<uint8_t>& buf, size_t off) {
  return static_cast<uint32_t>(buf[off]) |
         (static_cast<uint32_t>(buf[off + 1]) << 8) |
         (static_cast<uint32_t>(buf[off + 2]) << 16) |
         (static_cast<uint32_t>(buf[off + 3]) << 24);
}

void WriteU32LE(std::vector<uint8_t>& buf, size_t off, uint32_t val) {
  buf[off] = static_cast<uint8_t>(val & 0xFFu);
  buf[off + 1] = static_cast<uint8_t>((val >> 8) & 0xFFu);
  buf[off + 2] = static_cast<uint8_t>((val >> 16) & 0xFFu);
  buf[off + 3] = static_cast<uint8_t>((val >> 24) & 0xFFu);
}

void AppendU32LE(std::vector<uint8_t>& buf, uint32_t val) {
  buf.push_back(static_cast<uint8_t>(val & 0xFFu));
  buf.push_back(static_cast<uint8_t>((val >> 8) & 0xFFu));
  buf.push_back(static_cast<uint8_t>((val >> 16) & 0xFFu));
  buf.push_back(static_cast<uint8_t>((val >> 24) & 0xFFu));
}

void PadTo4(std::vector<uint8_t>& buf) {
  while ((buf.size() & 3u) != 0) {
    buf.push_back(0);
  }
}

uint32_t Crc32Ieee(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= static_cast<uint32_t>(data[i]);
    for (int bit = 0; bit < 8; ++bit) {
      const uint32_t mask = static_cast<uint32_t>(-static_cast<int32_t>(crc & 1u));
      crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
  }
  return ~crc;
}

uint32_t ScalarOrPointerSize(uint32_t member_type) {
  switch (member_type) {
    case kRef:
    case kString:
    case kReal32:
    case kInt32:
    case kUInt32:
    case kEmptyRef:
      return 4;
    case kRefToArray:
    case kArrayOfRefs:
    case kVariantRef:
      return 8;
    case kRefToVarArray:
      return 12;
    case kTransform:
      return 68;
    case kInt8:
    case kUInt8:
    case kBinormalInt8:
    case kNormalUInt8:
      return 1;
    case kInt16:
    case kUInt16:
    case kBinormalInt16:
    case kNormalUInt16:
    case kReal16:
      return 2;
    default:
      return 0;
  }
}

bool StaticStructSize(StructId id, uint32_t* out_size);

bool StaticFieldSize(const FieldDef& field, uint32_t* out_size) {
  uint32_t elem = 0;
  if (field.type == kInline) {
    if (!StaticStructSize(field.ref_type, &elem)) return false;
  } else {
    elem = ScalarOrPointerSize(field.type);
    if (elem == 0) return false;
  }
  const uint64_t width = field.array_width == 0 ? 1u : field.array_width;
  const uint64_t total = static_cast<uint64_t>(elem) * width;
  if (total > std::numeric_limits<uint32_t>::max()) return false;
  *out_size = static_cast<uint32_t>(total);
  return true;
}

bool StaticStructSize(StructId id, uint32_t* out_size) {
  if (id == kStructNone || id >= kStructCount) return false;
  static const std::array<uint32_t, kStructCount> kSizes = []() {
    std::array<uint32_t, kStructCount> sizes{};
    // Compute in dependency order (iteratively until fixed point).
    bool progress = true;
    while (progress) {
      progress = false;
      for (size_t s = 1; s < kStructCount; ++s) {
        if (sizes[s] != 0) continue;
        const auto& def = kStructs[s];
        uint64_t sum = 0;
        bool ok = true;
        for (size_t i = 0; i < def.count; ++i) {
          const auto& f = def.fields[i];
          uint32_t elem = 0;
          if (f.type == kInline) {
            elem = sizes[f.ref_type];
            if (elem == 0) {
              ok = false;
              break;
            }
          } else {
            elem = ScalarOrPointerSize(f.type);
            if (elem == 0) {
              ok = false;
              break;
            }
          }
          const uint64_t width = f.array_width == 0 ? 1u : f.array_width;
          sum += static_cast<uint64_t>(elem) * width;
        }
        if (ok && sum > 0 && sum <= std::numeric_limits<uint32_t>::max()) {
          sizes[s] = static_cast<uint32_t>(sum);
          progress = true;
        }
      }
    }
    return sizes;
  }();
  const uint32_t sz = kSizes[id];
  if (sz == 0) return false;
  *out_size = sz;
  return true;
}

bool StaticStructHasPointers(StructId id) {
  if (id == kStructNone || id >= kStructCount) return false;
  const auto& def = kStructs[id];
  for (size_t i = 0; i < def.count; ++i) {
    const auto& f = def.fields[i];
    switch (f.type) {
      case kRef:
      case kRefToArray:
      case kArrayOfRefs:
      case kVariantRef:
      case kRefToVarArray:
      case kString:
      case kEmptyRef:
        return true;
      case kInline:
        if (StaticStructHasPointers(f.ref_type)) return true;
        break;
      default:
        break;
    }
  }
  return false;
}

static_assert(sizeof(FieldDef) > 0);

struct DynMember {
  uint32_t type;
  uint32_t name_ptr;
  uint32_t ref_type_ptr;
  uint32_t array_width;
};

struct DynType {
  std::vector<DynMember> members;
  uint32_t byte_size = 0;
  bool has_pointers = false;
};

class Converter {
 public:
  Converter(const uint8_t* blob, size_t blob_size)
      : orig_size_(blob_size), sec0_(blob, blob + blob_size) {
    PadTo4(sec0_);
  }

  bool Run(std::vector<uint8_t>* out_gr2, uint32_t* out_reloc_count) {
    uint32_t file_info_size = 0;
    if (!StaticStructSize(kStructFileInfo, &file_info_size) || file_info_size != kMinFileInfoSize) {
      return false;
    }
    // Sanity check Bone (152B = 0x98) and Skeleton (16B) sizes match 2.6.0.9.
    uint32_t bone_sz = 0;
    uint32_t skel_sz = 0;
    if (!StaticStructSize(kStructBone, &bone_sz) || bone_sz != 0x98u) return false;
    if (!StaticStructSize(kStructSkeleton, &skel_sz) || skel_sz != 16u) return false;

    if (!WalkStaticStruct(0, kStructFileInfo, 0)) {
      return false;
    }

    const uint32_t root_type_off = AppendStaticSchema();
    if (root_type_off == 0) {
      return false;
    }

    std::vector<std::pair<uint32_t, uint32_t>> sorted_relocs;
    sorted_relocs.reserve(relocs_.size());
    for (const auto& kv : relocs_) {
      sorted_relocs.push_back(kv);
    }
    std::sort(sorted_relocs.begin(), sorted_relocs.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    const uint32_t reloc_count = static_cast<uint32_t>(sorted_relocs.size());
    const uint64_t data_off_64 =
        static_cast<uint64_t>(kGrnHeaderSize) + static_cast<uint64_t>(reloc_count) * 12u;
    const uint64_t total_size_64 = data_off_64 + static_cast<uint64_t>(sec0_.size());
    if (total_size_64 > std::numeric_limits<uint32_t>::max()) {
      return false;
    }
    const uint32_t data_off = static_cast<uint32_t>(data_off_64);
    const uint32_t total_size = static_cast<uint32_t>(total_size_64);
    const uint32_t sec0_size = static_cast<uint32_t>(sec0_.size());

    out_gr2->clear();
    out_gr2->reserve(total_size);

    // 0x00..0x10: magic
    out_gr2->insert(out_gr2->end(), kGrnMagic.begin(), kGrnMagic.end());
    // 0x10..0x20: HeaderSize, HeaderFormat, Reserved[2]
    AppendU32LE(*out_gr2, kGrnHeaderSize);
    AppendU32LE(*out_gr2, 0u);
    AppendU32LE(*out_gr2, 0u);
    AppendU32LE(*out_gr2, 0u);
    // 0x20..0x58: File header
    AppendU32LE(*out_gr2, kGrnVersion);          // 0x20 Version
    AppendU32LE(*out_gr2, total_size);           // 0x24 TotalSize
    AppendU32LE(*out_gr2, 0u);                   // 0x28 CRC (patched below)
    AppendU32LE(*out_gr2, 0x38u);                // 0x2C SectionArrayOffset (from 0x20 -> 0x58)
    AppendU32LE(*out_gr2, 1u);                   // 0x30 SectionArrayCount
    AppendU32LE(*out_gr2, 0u);                   // 0x34 RootObjectTypeDefinition.SectionIndex
    AppendU32LE(*out_gr2, root_type_off);        // 0x38 RootObjectTypeDefinition.Offset
    AppendU32LE(*out_gr2, 0u);                   // 0x3C RootObject.SectionIndex
    AppendU32LE(*out_gr2, 0u);                   // 0x40 RootObject.Offset
    AppendU32LE(*out_gr2, kGrnTypeTagFileInfo);  // 0x44 TypeTag
    AppendU32LE(*out_gr2, 0u);                   // 0x48 ExtraTags[0]
    AppendU32LE(*out_gr2, 0u);                   // 0x4C ExtraTags[1]
    AppendU32LE(*out_gr2, 0u);                   // 0x50 ExtraTags[2]
    AppendU32LE(*out_gr2, 0u);                   // 0x54 ExtraTags[3]
    // 0x58..0x84: Section 0 header
    AppendU32LE(*out_gr2, 0u);           // 0x58 Format (uncompressed)
    AppendU32LE(*out_gr2, data_off);     // 0x5C DataOffset
    AppendU32LE(*out_gr2, sec0_size);    // 0x60 DataSize
    AppendU32LE(*out_gr2, sec0_size);    // 0x64 ExpandedDataSize
    AppendU32LE(*out_gr2, 4u);           // 0x68 InternalAlignment
    AppendU32LE(*out_gr2, sec0_size);    // 0x6C First16Bit
    AppendU32LE(*out_gr2, sec0_size);    // 0x70 First8Bit
    AppendU32LE(*out_gr2, kGrnHeaderSize);  // 0x74 PointerFixupArrayOffset
    AppendU32LE(*out_gr2, reloc_count);  // 0x78 PointerFixupArrayCount
    AppendU32LE(*out_gr2, data_off);     // 0x7C MixedMarshallingFixupArrayOffset
    AppendU32LE(*out_gr2, 0u);           // 0x80 MixedMarshallingFixupArrayCount

    // 0x84..data_off: relocation triples {from_off, 0u, to_off}
    for (const auto& [from_off, to_off] : sorted_relocs) {
      AppendU32LE(*out_gr2, from_off);
      AppendU32LE(*out_gr2, 0u);
      AppendU32LE(*out_gr2, to_off);
    }

    // data_off..total_size: section 0 payload
    out_gr2->insert(out_gr2->end(), sec0_.begin(), sec0_.end());

    if (out_gr2->size() != total_size) return false;
    const uint32_t crc = Crc32Ieee(out_gr2->data() + 0x58u, out_gr2->size() - 0x58u);
    WriteU32LE(*out_gr2, 0x28u, crc);

    if (out_reloc_count) {
      *out_reloc_count = reloc_count;
    }
    return true;
  }

 private:
  bool AddRelocBlob(uint32_t src, uint32_t dst) {
    if (static_cast<uint64_t>(src) + 4u > orig_size_) return false;
    if (dst == 0 || static_cast<uint64_t>(dst) >= orig_size_) return false;
    auto it = relocs_.find(src);
    if (it != relocs_.end()) {
      return it->second == dst;
    }
    relocs_.emplace(src, dst);
    return true;
  }

  bool AddRelocSchema(uint32_t src, uint32_t dst) {
    if (static_cast<uint64_t>(src) + 4u > sec0_.size()) return false;
    if (dst == 0 || static_cast<uint64_t>(dst) >= sec0_.size()) return false;
    auto it = relocs_.find(src);
    if (it != relocs_.end()) {
      return it->second == dst;
    }
    WriteU32LE(sec0_, src, dst);
    relocs_.emplace(src, dst);
    return true;
  }

  bool CheckCString(uint32_t off) const {
    if (off == 0 || static_cast<size_t>(off) >= orig_size_) return false;
    const uint8_t* p = sec0_.data() + off;
    const size_t rem = orig_size_ - off;
    return std::memchr(p, 0, rem) != nullptr;
  }

  bool WalkStaticStruct(uint32_t off, StructId id, int depth) {
    if (depth > kMaxWalkDepth) return false;
    if (id == kStructNone || id >= kStructCount) return false;
    uint32_t struct_size = 0;
    if (!StaticStructSize(id, &struct_size)) return false;
    if (static_cast<uint64_t>(off) + struct_size > orig_size_) return false;

    const uint64_t key = (static_cast<uint64_t>(off) << 16) | static_cast<uint64_t>(id);
    if (!visited_static_.insert(key).second) return true;

    const auto& def = kStructs[id];
    uint32_t pos = off;
    for (size_t i = 0; i < def.count; ++i) {
      const auto& f = def.fields[i];
      uint32_t field_size = 0;
      if (!StaticFieldSize(f, &field_size)) return false;
      const uint32_t count = f.array_width == 0 ? 1u : f.array_width;
      const uint32_t elem_size = field_size / count;
      for (uint32_t w = 0; w < count; ++w) {
        const uint32_t elem_pos = pos + w * elem_size;
        if (!WalkStaticMember(elem_pos, f.type, f.ref_type, depth + 1)) {
          return false;
        }
      }
      pos += field_size;
    }
    return true;
  }

  bool WalkStaticMember(uint32_t pos, MemberType type, StructId ref_type, int depth) {
    if (depth > kMaxWalkDepth) return false;
    switch (type) {
      case kInline:
        return WalkStaticStruct(pos, ref_type, depth);
      case kRef: {
        const uint32_t ptr = ReadU32LE(sec0_, pos);
        if (ptr != 0) {
          if (!AddRelocBlob(pos, ptr)) return false;
          if (!WalkStaticStruct(ptr, ref_type, depth)) return false;
        }
        return true;
      }
      case kEmptyRef: {
        const uint32_t ptr = ReadU32LE(sec0_, pos);
        if (ptr != 0) {
          if (!AddRelocBlob(pos, ptr)) return false;
        }
        return true;
      }
      case kString: {
        const uint32_t ptr = ReadU32LE(sec0_, pos);
        if (ptr != 0) {
          if (!CheckCString(ptr)) return false;
          if (!AddRelocBlob(pos, ptr)) return false;
        }
        return true;
      }
      case kRefToArray: {
        const uint32_t count = ReadU32LE(sec0_, pos);
        const uint32_t ptr = ReadU32LE(sec0_, pos + 4u);
        if (count == 0) {
          if (ptr != 0) WriteU32LE(sec0_, pos + 4u, 0u);
          return true;
        }
        if (ptr == 0) return true;
        if (!AddRelocBlob(pos + 4u, ptr)) return false;
        uint32_t elem_sz = 0;
        if (!StaticStructSize(ref_type, &elem_sz)) return false;
        const uint64_t end = static_cast<uint64_t>(ptr) +
                             static_cast<uint64_t>(count) * static_cast<uint64_t>(elem_sz);
        if (end > orig_size_) return false;
        if (StaticStructHasPointers(ref_type)) {
          for (uint32_t i = 0; i < count; ++i) {
            if (!WalkStaticStruct(ptr + i * elem_sz, ref_type, depth)) return false;
          }
        }
        return true;
      }
      case kArrayOfRefs: {
        const uint32_t count = ReadU32LE(sec0_, pos);
        const uint32_t ptr = ReadU32LE(sec0_, pos + 4u);
        if (count == 0) {
          if (ptr != 0) WriteU32LE(sec0_, pos + 4u, 0u);
          return true;
        }
        if (ptr == 0) return true;
        if (!AddRelocBlob(pos + 4u, ptr)) return false;
        const uint64_t end =
            static_cast<uint64_t>(ptr) + static_cast<uint64_t>(count) * 4u;
        if (end > orig_size_) return false;
        for (uint32_t i = 0; i < count; ++i) {
          const uint32_t elem_ptr_off = ptr + i * 4u;
          const uint32_t elem_ptr = ReadU32LE(sec0_, elem_ptr_off);
          if (elem_ptr != 0) {
            if (!AddRelocBlob(elem_ptr_off, elem_ptr)) return false;
            if (!WalkStaticStruct(elem_ptr, ref_type, depth)) return false;
          }
        }
        return true;
      }
      case kVariantRef: {
        const uint32_t type_ptr = ReadU32LE(sec0_, pos);
        const uint32_t obj_ptr = ReadU32LE(sec0_, pos + 4u);
        if (type_ptr == 0) {
          if (obj_ptr != 0) WriteU32LE(sec0_, pos + 4u, 0u);
          return true;
        }
        if (!AddRelocBlob(pos, type_ptr)) return false;
        if (!ParseDynamicType(type_ptr, depth)) return false;
        if (obj_ptr != 0) {
          if (!AddRelocBlob(pos + 4u, obj_ptr)) return false;
          if (!WalkDynamicStruct(obj_ptr, type_ptr, depth)) return false;
        }
        return true;
      }
      case kRefToVarArray: {
        const uint32_t type_ptr = ReadU32LE(sec0_, pos);
        const uint32_t count = ReadU32LE(sec0_, pos + 4u);
        const uint32_t ptr = ReadU32LE(sec0_, pos + 8u);
        if (type_ptr != 0) {
          if (!AddRelocBlob(pos, type_ptr)) return false;
          if (!ParseDynamicType(type_ptr, depth)) return false;
        }
        if (count == 0) {
          if (ptr != 0) WriteU32LE(sec0_, pos + 8u, 0u);
          return true;
        }
        if (ptr == 0 || type_ptr == 0) {
          if (type_ptr == 0 && ptr != 0) WriteU32LE(sec0_, pos + 8u, 0u);
          return true;
        }
        if (!AddRelocBlob(pos + 8u, ptr)) return false;
        const auto it = dyn_types_.find(type_ptr);
        if (it == dyn_types_.end()) return false;
        const DynType& dt = it->second;
        const uint64_t end = static_cast<uint64_t>(ptr) +
                             static_cast<uint64_t>(count) * static_cast<uint64_t>(dt.byte_size);
        if (end > orig_size_) return false;
        if (dt.has_pointers) {
          for (uint32_t i = 0; i < count; ++i) {
            if (!WalkDynamicStruct(ptr + i * dt.byte_size, type_ptr, depth)) return false;
          }
        }
        return true;
      }
      default:
        return true;
    }
  }

  bool ParseDynamicType(uint32_t type_off, int depth) {
    if (depth > kMaxWalkDepth) return false;
    if (dyn_types_.find(type_off) != dyn_types_.end()) return true;
    if (!dyn_type_in_progress_.insert(type_off).second) return false;

    DynType parsed{};
    uint32_t cur = type_off;
    uint64_t total_size = 0;
    for (;;) {
      if (static_cast<uint64_t>(cur) + kGrnTypeDefEntrySize > orig_size_) {
        dyn_type_in_progress_.erase(type_off);
        return false;
      }
      const uint32_t mtype = ReadU32LE(sec0_, cur);
      if (mtype == kEnd) {
        break;
      }
      const uint32_t name_ptr = ReadU32LE(sec0_, cur + 4u);
      const uint32_t ref_type_ptr = ReadU32LE(sec0_, cur + 8u);
      const uint32_t array_width = ReadU32LE(sec0_, cur + 12u);

      if (name_ptr != 0) {
        if (!CheckCString(name_ptr) || !AddRelocBlob(cur + 4u, name_ptr)) {
          dyn_type_in_progress_.erase(type_off);
          return false;
        }
      }
      if (ref_type_ptr != 0) {
        if (!AddRelocBlob(cur + 8u, ref_type_ptr) ||
            !ParseDynamicType(ref_type_ptr, depth + 1)) {
          dyn_type_in_progress_.erase(type_off);
          return false;
        }
      }

      uint32_t elem_size = 0;
      if (mtype == kInline) {
        const auto it = dyn_types_.find(ref_type_ptr);
        if (it == dyn_types_.end()) {
          dyn_type_in_progress_.erase(type_off);
          return false;
        }
        elem_size = it->second.byte_size;
        if (it->second.has_pointers) {
          parsed.has_pointers = true;
        }
      } else {
        elem_size = ScalarOrPointerSize(mtype);
        if (elem_size == 0) {
          dyn_type_in_progress_.erase(type_off);
          return false;
        }
        if (mtype == kRef || mtype == kRefToArray || mtype == kArrayOfRefs ||
            mtype == kVariantRef || mtype == kRefToVarArray ||
            mtype == kString || mtype == kEmptyRef) {
          parsed.has_pointers = true;
        }
      }

      const uint64_t width = array_width == 0 ? 1u : array_width;
      total_size += static_cast<uint64_t>(elem_size) * width;
      if (total_size > std::numeric_limits<uint32_t>::max()) {
        dyn_type_in_progress_.erase(type_off);
        return false;
      }

      parsed.members.push_back(DynMember{mtype, name_ptr, ref_type_ptr, array_width});
      cur += static_cast<uint32_t>(kGrnTypeDefEntrySize);
    }

    parsed.byte_size = static_cast<uint32_t>(total_size);
    dyn_type_in_progress_.erase(type_off);
    dyn_types_.emplace(type_off, std::move(parsed));
    return true;
  }

  bool WalkDynamicStruct(uint32_t off, uint32_t type_off, int depth) {
    if (depth > kMaxWalkDepth) return false;
    const auto it = dyn_types_.find(type_off);
    if (it == dyn_types_.end()) return false;
    const DynType dt = it->second;  // copy ref fields remain stable
    if (static_cast<uint64_t>(off) + dt.byte_size > orig_size_) return false;

    const uint64_t key = (static_cast<uint64_t>(off) << 32) | static_cast<uint64_t>(type_off);
    if (!visited_dynamic_.insert(key).second) return true;

    uint32_t pos = off;
    for (const DynMember& m : dt.members) {
      const uint32_t count = m.array_width == 0 ? 1u : m.array_width;
      uint32_t elem_size = 0;
      if (m.type == kInline) {
        const auto rit = dyn_types_.find(m.ref_type_ptr);
        if (rit == dyn_types_.end()) return false;
        elem_size = rit->second.byte_size;
      } else {
        elem_size = ScalarOrPointerSize(m.type);
        if (elem_size == 0) return false;
      }
      for (uint32_t w = 0; w < count; ++w) {
        const uint32_t elem_pos = pos + w * elem_size;
        if (!WalkDynamicMember(elem_pos, m.type, m.ref_type_ptr, depth + 1)) {
          return false;
        }
      }
      pos += elem_size * count;
    }
    return true;
  }

  bool WalkDynamicMember(uint32_t pos, uint32_t mtype, uint32_t ref_type_off, int depth) {
    if (depth > kMaxWalkDepth) return false;
    switch (mtype) {
      case kInline:
        return ref_type_off != 0 && WalkDynamicStruct(pos, ref_type_off, depth);
      case kRef: {
        const uint32_t ptr = ReadU32LE(sec0_, pos);
        if (ptr != 0) {
          if (!AddRelocBlob(pos, ptr)) return false;
          if (ref_type_off != 0 && !WalkDynamicStruct(ptr, ref_type_off, depth)) {
            return false;
          }
        }
        return true;
      }
      case kEmptyRef: {
        const uint32_t ptr = ReadU32LE(sec0_, pos);
        if (ptr != 0) {
          if (!AddRelocBlob(pos, ptr)) return false;
        }
        return true;
      }
      case kString: {
        const uint32_t ptr = ReadU32LE(sec0_, pos);
        if (ptr != 0) {
          if (!CheckCString(ptr)) return false;
          if (!AddRelocBlob(pos, ptr)) return false;
        }
        return true;
      }
      case kRefToArray: {
        const uint32_t count = ReadU32LE(sec0_, pos);
        const uint32_t ptr = ReadU32LE(sec0_, pos + 4u);
        if (count == 0) {
          if (ptr != 0) WriteU32LE(sec0_, pos + 4u, 0u);
          return true;
        }
        if (ptr == 0) return true;
        if (!AddRelocBlob(pos + 4u, ptr)) return false;
        if (ref_type_off == 0) return false;
        const auto it = dyn_types_.find(ref_type_off);
        if (it == dyn_types_.end()) return false;
        const DynType& dt = it->second;
        const uint64_t end = static_cast<uint64_t>(ptr) +
                             static_cast<uint64_t>(count) * static_cast<uint64_t>(dt.byte_size);
        if (end > orig_size_) return false;
        if (dt.has_pointers) {
          for (uint32_t i = 0; i < count; ++i) {
            if (!WalkDynamicStruct(ptr + i * dt.byte_size, ref_type_off, depth)) return false;
          }
        }
        return true;
      }
      case kArrayOfRefs: {
        const uint32_t count = ReadU32LE(sec0_, pos);
        const uint32_t ptr = ReadU32LE(sec0_, pos + 4u);
        if (count == 0) {
          if (ptr != 0) WriteU32LE(sec0_, pos + 4u, 0u);
          return true;
        }
        if (ptr == 0) return true;
        if (!AddRelocBlob(pos + 4u, ptr)) return false;
        const uint64_t end =
            static_cast<uint64_t>(ptr) + static_cast<uint64_t>(count) * 4u;
        if (end > orig_size_) return false;
        for (uint32_t i = 0; i < count; ++i) {
          const uint32_t elem_ptr_off = ptr + i * 4u;
          const uint32_t elem_ptr = ReadU32LE(sec0_, elem_ptr_off);
          if (elem_ptr != 0) {
            if (!AddRelocBlob(elem_ptr_off, elem_ptr)) return false;
            if (ref_type_off != 0 && !WalkDynamicStruct(elem_ptr, ref_type_off, depth)) {
              return false;
            }
          }
        }
        return true;
      }
      case kVariantRef: {
        const uint32_t type_ptr = ReadU32LE(sec0_, pos);
        const uint32_t obj_ptr = ReadU32LE(sec0_, pos + 4u);
        if (type_ptr == 0) {
          if (obj_ptr != 0) WriteU32LE(sec0_, pos + 4u, 0u);
          return true;
        }
        if (!AddRelocBlob(pos, type_ptr)) return false;
        if (!ParseDynamicType(type_ptr, depth)) return false;
        if (obj_ptr != 0) {
          if (!AddRelocBlob(pos + 4u, obj_ptr)) return false;
          if (!WalkDynamicStruct(obj_ptr, type_ptr, depth)) return false;
        }
        return true;
      }
      case kRefToVarArray: {
        const uint32_t type_ptr = ReadU32LE(sec0_, pos);
        const uint32_t count = ReadU32LE(sec0_, pos + 4u);
        const uint32_t ptr = ReadU32LE(sec0_, pos + 8u);
        if (type_ptr != 0) {
          if (!AddRelocBlob(pos, type_ptr)) return false;
          if (!ParseDynamicType(type_ptr, depth)) return false;
        }
        if (count == 0) {
          if (ptr != 0) WriteU32LE(sec0_, pos + 8u, 0u);
          return true;
        }
        if (ptr == 0 || type_ptr == 0) {
          if (type_ptr == 0 && ptr != 0) WriteU32LE(sec0_, pos + 8u, 0u);
          return true;
        }
        if (!AddRelocBlob(pos + 8u, ptr)) return false;
        const auto it = dyn_types_.find(type_ptr);
        if (it == dyn_types_.end()) return false;
        const DynType& dt = it->second;
        const uint64_t end = static_cast<uint64_t>(ptr) +
                             static_cast<uint64_t>(count) * static_cast<uint64_t>(dt.byte_size);
        if (end > orig_size_) return false;
        if (dt.has_pointers) {
          for (uint32_t i = 0; i < count; ++i) {
            if (!WalkDynamicStruct(ptr + i * dt.byte_size, type_ptr, depth)) return false;
          }
        }
        return true;
      }
      default:
        return true;
    }
  }

  uint32_t InternString(const char* s) {
    auto it = string_pool_.find(s);
    if (it != string_pool_.end()) {
      return it->second;
    }
    const uint32_t off = static_cast<uint32_t>(sec0_.size());
    const size_t len = std::strlen(s);
    sec0_.insert(sec0_.end(), s, s + len);
    sec0_.push_back(0);
    string_pool_.emplace(s, off);
    return off;
  }

  uint32_t AppendStaticSchema() {
    PadTo4(sec0_);
    std::array<uint32_t, kStructCount> table_offs{};
    for (size_t s = 1; s < kStructCount; ++s) {
      const uint32_t off = static_cast<uint32_t>(sec0_.size());
      table_offs[s] = off;
      const size_t entry_count = kStructs[s].count + 1;  // +1 for End terminator
      sec0_.resize(sec0_.size() + entry_count * kGrnTypeDefEntrySize, 0);
    }

    for (size_t s = 1; s < kStructCount; ++s) {
      const auto& def = kStructs[s];
      uint32_t cur = table_offs[s];
      for (size_t i = 0; i < def.count; ++i) {
        const auto& f = def.fields[i];
        WriteU32LE(sec0_, cur + 0u, static_cast<uint32_t>(f.type));
        const uint32_t name_off = InternString(f.name);
        if (!AddRelocSchema(cur + 4u, name_off)) return 0;
        if (f.ref_type != kStructNone) {
          if (!AddRelocSchema(cur + 8u, table_offs[f.ref_type])) return 0;
        }
        WriteU32LE(sec0_, cur + 12u, f.array_width);
        cur += static_cast<uint32_t>(kGrnTypeDefEntrySize);
      }
      // Terminator entry is already zeroed.
    }

    PadTo4(sec0_);
    return table_offs[kStructFileInfo];
  }

  size_t orig_size_;
  std::vector<uint8_t> sec0_;
  std::unordered_map<uint32_t, uint32_t> relocs_;
  std::unordered_set<uint64_t> visited_static_;
  std::unordered_set<uint64_t> visited_dynamic_;
  std::unordered_set<uint32_t> dyn_type_in_progress_;
  std::unordered_map<uint32_t, DynType> dyn_types_;
  std::unordered_map<std::string, uint32_t> string_pool_;
};

}  // namespace

bool WrapLegacyGrannyAnimAsGr2(const uint8_t* blob,
                               size_t blob_size,
                               std::vector<uint8_t>* out_gr2,
                               uint32_t* out_reloc_count) {
  if (!blob || !out_gr2) return false;
  if (blob_size < kMinFileInfoSize || blob_size > kMaxBlobSize) return false;
  Converter converter(blob, blob_size);
  return converter.Run(out_gr2, out_reloc_count);
}

}  // namespace mfmtw::feral
