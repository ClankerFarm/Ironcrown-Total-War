#include "granny_anim_convert.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

uint32_t ReadU32(const std::vector<uint8_t>& buf, size_t off) {
  assert(off + 4 <= buf.size());
  return static_cast<uint32_t>(buf[off]) |
         (static_cast<uint32_t>(buf[off + 1]) << 8) |
         (static_cast<uint32_t>(buf[off + 2]) << 16) |
         (static_cast<uint32_t>(buf[off + 3]) << 24);
}

void WriteU32(std::vector<uint8_t>& buf, size_t off, uint32_t val) {
  assert(off + 4 <= buf.size());
  buf[off] = static_cast<uint8_t>(val & 0xFFu);
  buf[off + 1] = static_cast<uint8_t>((val >> 8) & 0xFFu);
  buf[off + 2] = static_cast<uint8_t>((val >> 16) & 0xFFu);
  buf[off + 3] = static_cast<uint8_t>((val >> 24) & 0xFFu);
}

uint32_t AppendBytes(std::vector<uint8_t>& buf, const void* data, size_t len) {
  while ((buf.size() & 3u) != 0) buf.push_back(0);
  const uint32_t off = static_cast<uint32_t>(buf.size());
  const auto* p = static_cast<const uint8_t*>(data);
  buf.insert(buf.end(), p, p + len);
  return off;
}

uint32_t AppendCString(std::vector<uint8_t>& buf, const char* s) {
  return AppendBytes(buf, s, std::strlen(s) + 1);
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

struct ParsedGr2 {
  uint32_t version = 0;
  uint32_t total_size = 0;
  uint32_t crc = 0;
  uint32_t sec_arr_off = 0;
  uint32_t sec_arr_cnt = 0;
  uint32_t root_type_sec = 0;
  uint32_t root_type_off = 0;
  uint32_t root_obj_sec = 0;
  uint32_t root_obj_off = 0;
  uint32_t type_tag = 0;
  uint32_t data_off = 0;
  uint32_t data_size = 0;
  uint32_t reloc_off = 0;
  uint32_t reloc_cnt = 0;
  std::unordered_map<uint32_t, uint32_t> relocs;
  std::vector<uint8_t> sec0;
};

ParsedGr2 VerifyAndParseGr2(const std::vector<uint8_t>& gr2, uint32_t reported_relocs) {
  constexpr std::array<uint8_t, 16> kMagic = {
      0xb8, 0x67, 0xb0, 0xca, 0xf8, 0x6d, 0xb1, 0x0f,
      0x84, 0x72, 0x8c, 0x7e, 0x5e, 0x19, 0x00, 0x1e,
  };
  assert(gr2.size() >= 0x84);
  assert(std::memcmp(gr2.data(), kMagic.data(), 16) == 0);
  assert(ReadU32(gr2, 0x10) == 0x84u);
  assert(ReadU32(gr2, 0x14) == 0u);

  ParsedGr2 p;
  p.version = ReadU32(gr2, 0x20);
  p.total_size = ReadU32(gr2, 0x24);
  p.crc = ReadU32(gr2, 0x28);
  p.sec_arr_off = ReadU32(gr2, 0x2C);
  p.sec_arr_cnt = ReadU32(gr2, 0x30);
  p.root_type_sec = ReadU32(gr2, 0x34);
  p.root_type_off = ReadU32(gr2, 0x38);
  p.root_obj_sec = ReadU32(gr2, 0x3C);
  p.root_obj_off = ReadU32(gr2, 0x40);
  p.type_tag = ReadU32(gr2, 0x44);

  assert(p.version == 6u);
  assert(p.total_size == gr2.size());
  assert(p.sec_arr_off == 0x38u);
  assert(p.sec_arr_cnt == 1u);
  assert(p.root_type_sec == 0u);
  assert(p.root_obj_sec == 0u);
  assert(p.root_obj_off == 0u);
  assert(p.type_tag == 0x80000015u);

  const uint32_t expected_crc = Crc32Ieee(gr2.data() + 0x58, gr2.size() - 0x58);
  assert(p.crc == expected_crc);

  assert(ReadU32(gr2, 0x58) == 0u);  // uncompressed
  p.data_off = ReadU32(gr2, 0x5C);
  p.data_size = ReadU32(gr2, 0x60);
  assert(ReadU32(gr2, 0x64) == p.data_size);
  assert(ReadU32(gr2, 0x68) == 4u);
  assert(ReadU32(gr2, 0x6C) == p.data_size);
  assert(ReadU32(gr2, 0x70) == p.data_size);
  p.reloc_off = ReadU32(gr2, 0x74);
  p.reloc_cnt = ReadU32(gr2, 0x78);
  assert(p.reloc_off == 0x84u);
  assert(p.reloc_cnt == reported_relocs);
  assert(p.data_off == 0x84u + p.reloc_cnt * 12u);
  assert(p.data_off + p.data_size == gr2.size());
  assert(ReadU32(gr2, 0x7C) == p.data_off);
  assert(ReadU32(gr2, 0x80) == 0u);

  p.sec0.assign(gr2.begin() + p.data_off, gr2.end());

  uint32_t prev_from = 0;
  for (uint32_t i = 0; i < p.reloc_cnt; ++i) {
    const uint32_t base = p.reloc_off + i * 12u;
    const uint32_t from_off = ReadU32(gr2, base);
    const uint32_t target_sec = ReadU32(gr2, base + 4u);
    const uint32_t to_off = ReadU32(gr2, base + 8u);
    assert(target_sec == 0u);
    assert(from_off + 4u <= p.sec0.size());
    assert(to_off > 0u && to_off < p.sec0.size());
    if (i > 0) assert(from_off > prev_from);
    prev_from = from_off;
    p.relocs[from_off] = to_off;
  }

  return p;
}

void TestValidAnimBlobAndRootSchema() {
  std::vector<uint8_t> blob(0x5c, 0);

  const uint32_t from_file_off = AppendCString(blob, "test_sword.gr2");
  WriteU32(blob, 0x08, from_file_off);  // FileInfo.FromFileName

  // Build Skeleton (16B) with 1 Bone (152B = 0x98).
  const uint32_t skel_name_off = AppendCString(blob, "root_skel");
  const uint32_t bone_name_off = AppendCString(blob, "bone_root");
  const uint32_t ext_name_off = AppendCString(blob, "Tag");
  const uint32_t ext_val_off = AppendCString(blob, "sword");

  // Dynamic type definition for Bone.ExtendedData: { String("Tag"), End }
  std::vector<uint8_t> dyn_type(64, 0);
  WriteU32(dyn_type, 0, 8u);            // String
  WriteU32(dyn_type, 4, ext_name_off);  // NamePtr
  const uint32_t dyn_type_off = AppendBytes(blob, dyn_type.data(), dyn_type.size());

  std::vector<uint8_t> dyn_obj(4, 0);
  WriteU32(dyn_obj, 0, ext_val_off);
  const uint32_t dyn_obj_off = AppendBytes(blob, dyn_obj.data(), dyn_obj.size());

  std::vector<uint8_t> bone(0x98, 0);
  WriteU32(bone, 0x00, bone_name_off);
  WriteU32(bone, 0x04, 0xFFFFFFFFu);   // ParentIndex = -1
  WriteU32(bone, 0x90, dyn_type_off);  // ExtendedData.Type
  WriteU32(bone, 0x94, dyn_obj_off);   // ExtendedData.Object
  const uint32_t bone_off = AppendBytes(blob, bone.data(), bone.size());

  std::vector<uint8_t> skel(16, 0);
  WriteU32(skel, 0x00, skel_name_off);
  WriteU32(skel, 0x04, 1u);        // Bones.count
  WriteU32(skel, 0x08, bone_off);  // Bones.ptr
  const uint32_t skel_off = AppendBytes(blob, skel.data(), skel.size());

  std::vector<uint8_t> skel_arr(4, 0);
  WriteU32(skel_arr, 0, skel_off);
  const uint32_t skel_arr_off = AppendBytes(blob, skel_arr.data(), skel_arr.size());
  WriteU32(blob, 0x1c, 1u);            // FileInfo.Skeletons.count
  WriteU32(blob, 0x20, skel_arr_off);  // FileInfo.Skeletons.ptr

  // Build VertexData with a ReferenceToVariantArray.
  const uint32_t pos_name_off = AppendCString(blob, "Position");
  std::vector<uint8_t> vtype(64, 0);
  WriteU32(vtype, 0, 10u);           // Real32
  WriteU32(vtype, 4, pos_name_off);  // NamePtr
  WriteU32(vtype, 12, 3u);           // ArrayWidth = 3
  const uint32_t vtype_off = AppendBytes(blob, vtype.data(), vtype.size());

  std::vector<uint8_t> verts(24, 0);  // 2 vertices * 12 bytes
  const uint32_t verts_off = AppendBytes(blob, verts.data(), verts.size());

  std::vector<uint8_t> vdata(28, 0);
  WriteU32(vdata, 0x00, vtype_off);  // Vertices.Type
  WriteU32(vdata, 0x04, 2u);         // Vertices.Count
  WriteU32(vdata, 0x08, verts_off);  // Vertices.Ptr
  const uint32_t vdata_off = AppendBytes(blob, vdata.data(), vdata.size());

  std::vector<uint8_t> vdata_arr(4, 0);
  WriteU32(vdata_arr, 0, vdata_off);
  const uint32_t vdata_arr_off = AppendBytes(blob, vdata_arr.data(), vdata_arr.size());
  WriteU32(blob, 0x24, 1u);             // FileInfo.VertexDatas.count
  WriteU32(blob, 0x28, vdata_arr_off);  // FileInfo.VertexDatas.ptr

  std::vector<uint8_t> gr2;
  uint32_t reloc_count = 0;
  const bool ok = mfmtw::feral::WrapLegacyGrannyAnimAsGr2(
      blob.data(), blob.size(), &gr2, &reloc_count);
  assert(ok);
  assert(reloc_count > 0);

  const ParsedGr2 p = VerifyAndParseGr2(gr2, reloc_count);

  // Verify blob relocations.
  assert(p.relocs.at(0x08) == from_file_off);
  assert(p.relocs.at(0x20) == skel_arr_off);
  assert(p.relocs.at(skel_arr_off) == skel_off);
  assert(p.relocs.at(skel_off + 0x08) == bone_off);
  assert(p.relocs.at(bone_off + 0x90) == dyn_type_off);
  assert(p.relocs.at(bone_off + 0x94) == dyn_obj_off);
  assert(p.relocs.at(dyn_type_off + 4) == ext_name_off);
  assert(p.relocs.at(dyn_obj_off) == ext_val_off);

  // Verify ReferenceToVariantArray relocations.
  assert(p.relocs.at(vdata_off + 0x00) == vtype_off);
  assert(p.relocs.at(vdata_off + 0x08) == verts_off);
  assert(p.relocs.at(vtype_off + 4) == pos_name_off);

  // Verify root FileInfo type definition entries and field names.
  std::unordered_set<std::string> fields;
  uint32_t cur = p.root_type_off;
  while (true) {
    assert(cur + 32 <= p.sec0.size());
    const uint32_t mtype = ReadU32(p.sec0, cur);
    if (mtype == 0) break;
    const uint32_t name_off = p.relocs.at(cur + 4);
    assert(ReadU32(p.sec0, cur + 4) == name_off);
    const char* name = reinterpret_cast<const char*>(p.sec0.data() + name_off);
    fields.insert(name);
    cur += 32;
  }
  assert(fields.count("ArtToolInfo") == 1);
  assert(fields.count("ExporterInfo") == 1);
  assert(fields.count("FromFileName") == 1);
  assert(fields.count("Skeletons") == 1);
  assert(fields.count("TrackGroups") == 1);
  assert(fields.count("Animations") == 1);
  assert(fields.count("ExtendedData") == 1);
}

void TestStaleHeapPointerSanitization() {
  std::vector<uint8_t> blob(0x5c, 0);

  // ArrayOfRefs with count=0 and stale Windows heap pointer.
  WriteU32(blob, 0x0c, 0u);
  WriteU32(blob, 0x10, 0xDEADBEEFu);  // FileInfo.Textures.ptr

  // VariantRef with type_ptr=0 and stale obj_ptr.
  WriteU32(blob, 0x54, 0u);
  WriteU32(blob, 0x58, 0xBAADF00Du);  // FileInfo.ExtendedData.Object

  // Skeleton with RefToArray Bones count=0 and stale ptr.
  std::vector<uint8_t> skel(16, 0);
  WriteU32(skel, 0x04, 0u);
  WriteU32(skel, 0x08, 0xCAFEBABEu);
  const uint32_t skel_off = AppendBytes(blob, skel.data(), skel.size());

  std::vector<uint8_t> skel_arr(4, 0);
  WriteU32(skel_arr, 0, skel_off);
  const uint32_t skel_arr_off = AppendBytes(blob, skel_arr.data(), skel_arr.size());
  WriteU32(blob, 0x1c, 1u);
  WriteU32(blob, 0x20, skel_arr_off);

  // VertexData with RefToVarArray count=0 and stale ptr.
  std::vector<uint8_t> vdata(28, 0);
  WriteU32(vdata, 0x00, 0u);
  WriteU32(vdata, 0x04, 0u);
  WriteU32(vdata, 0x08, 0xFEEDFACEu);
  const uint32_t vdata_off = AppendBytes(blob, vdata.data(), vdata.size());

  std::vector<uint8_t> vdata_arr(4, 0);
  WriteU32(vdata_arr, 0, vdata_off);
  const uint32_t vdata_arr_off = AppendBytes(blob, vdata_arr.data(), vdata_arr.size());
  WriteU32(blob, 0x24, 1u);
  WriteU32(blob, 0x28, vdata_arr_off);

  std::vector<uint8_t> gr2;
  uint32_t relocs = 0;
  assert(mfmtw::feral::WrapLegacyGrannyAnimAsGr2(blob.data(), blob.size(), &gr2, &relocs));
  const ParsedGr2 p = VerifyAndParseGr2(gr2, relocs);

  assert(ReadU32(p.sec0, 0x10) == 0u);
  assert(p.relocs.count(0x10) == 0);
  assert(ReadU32(p.sec0, 0x58) == 0u);
  assert(p.relocs.count(0x58) == 0);
  assert(ReadU32(p.sec0, skel_off + 0x08) == 0u);
  assert(p.relocs.count(skel_off + 0x08) == 0);
  assert(ReadU32(p.sec0, vdata_off + 0x08) == 0u);
  assert(p.relocs.count(vdata_off + 0x08) == 0);
}

void TestMalformedInputsRejected() {
  std::vector<uint8_t> gr2;
  uint8_t small[16] = {};

  assert(!mfmtw::feral::WrapLegacyGrannyAnimAsGr2(nullptr, 0x5c, &gr2));
  assert(!mfmtw::feral::WrapLegacyGrannyAnimAsGr2(small, 0x5c, nullptr));
  assert(!mfmtw::feral::WrapLegacyGrannyAnimAsGr2(small, sizeof(small), &gr2));

  // Out-of-bounds string pointer.
  std::vector<uint8_t> oob_str(0x5c, 0);
  WriteU32(oob_str, 0x08, 0x1000u);
  assert(!mfmtw::feral::WrapLegacyGrannyAnimAsGr2(oob_str.data(), oob_str.size(), &gr2));

  // Unterminated string.
  std::vector<uint8_t> bad_str(0x60, 0);
  WriteU32(bad_str, 0x08, 0x5cu);
  bad_str[0x5c] = 'a';
  bad_str[0x5d] = 'b';
  bad_str[0x5e] = 'c';
  bad_str[0x5f] = 'd';
  assert(!mfmtw::feral::WrapLegacyGrannyAnimAsGr2(bad_str.data(), bad_str.size(), &gr2));

  // Out-of-bounds RefToArray count.
  std::vector<uint8_t> oob_arr(0x64, 0);
  WriteU32(oob_arr, 0x0c, 100u);
  WriteU32(oob_arr, 0x10, 0x5cu);
  assert(!mfmtw::feral::WrapLegacyGrannyAnimAsGr2(oob_arr.data(), oob_arr.size(), &gr2));
}

}  // namespace

int main() {
  TestValidAnimBlobAndRootSchema();
  TestStaleHeapPointerSanitization();
  TestMalformedInputsRejected();
  std::printf("granny_anim_convert_test: ALL PASSED\n");
  return 0;
}
