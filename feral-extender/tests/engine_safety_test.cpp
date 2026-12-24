#include "engine_safety_helpers.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using mfmtw::feral::safety::BuildModPrefixedDataPath;
using mfmtw::feral::safety::ComputeAnimPayloadBytes;
using mfmtw::feral::safety::FindMemStreamCString;
using mfmtw::feral::safety::FindMemStreamUtf16String;
using mfmtw::feral::safety::HasAnyLoadedRigidLod;
using mfmtw::feral::safety::RigidLodSet;
using mfmtw::feral::safety::SelectRigidLodSafe;
using mfmtw::feral::safety::ValidateAnimPackEntry;
using mfmtw::feral::safety::ValidateEvtPackEntry;
using mfmtw::feral::safety::ValidatePackEntryRecord;
using mfmtw::feral::safety::ValidateSkeletonPackEntry;
using mfmtw::feral::safety::ValidateSoundMapRange;
using mfmtw::feral::safety::ValidateSoundPackIdxEntry;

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
  bool guarded = false;
  assert(SelectRigidLodSafe(nullptr, 10.0f, 0u, &guarded) == nullptr);
  assert(guarded);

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
  assert(SelectRigidLodSafe(&set, 0.0f, 0u, &guarded) == &m2);
  assert(!guarded);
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
  assert(SelectRigidLodSafe(&partial, 500.0f, 0u, &guarded) == &m0);
  assert(guarded);
  assert(SelectRigidLodSafe(&partial, 500.0f, 5u, &guarded) == &m0);
  assert(!guarded);
  for (uint32_t d = 0u; d <= 5u; ++d) {
    assert(SelectRigidLodSafe(&partial, 500.0f, d) == &m0);
  }

  // All LOD pointers null -> returns nullptr cleanly.
  RigidLodSet all_null{};
  all_null.count = 2u;
  assert(!HasAnyLoadedRigidLod(&all_null));
  assert(SelectRigidLodSafe(&all_null, 50.0f, 0u, &guarded) == nullptr);
  assert(guarded);
  for (uint32_t d = 0u; d <= 5u; ++d) {
    assert(SelectRigidLodSafe(&all_null, 50.0f, d) == nullptr);
  }

  // Out-of-bounds count clamped to kMaxRigidLods (8).
  RigidLodSet huge{};
  huge.count = 999u;
  huge.models[7] = &m2;
  guarded = false;
  assert(SelectRigidLodSafe(&huge, 0.0f, 0u, &guarded) == &m2);
  assert(guarded);
}

void AppendLe16(std::vector<uint8_t>* out, uint16_t v) {
  out->push_back(static_cast<uint8_t>(v & 0xffu));
  out->push_back(static_cast<uint8_t>((v >> 8) & 0xffu));
}

void AppendLe32(std::vector<uint8_t>* out, uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    out->push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xffu));
  }
}

void TestPackEntryRecordValidation() {
  std::vector<uint8_t> idx(0x14u, 0u);
  AppendLe32(&idx, 12u);   // entry_len
  AppendLe32(&idx, 100u);  // dat_off
  AppendLe32(&idx, 50u);   // dat_size
  idx.insert(idx.end(), 12u, 0x41u);

  uint32_t elen = 0, doff = 0, dsz = 0;
  uint64_t next = 0;
  bool idx_ok = false;

  // Exact fit in both idx and dat.
  assert(ValidatePackEntryRecord(idx.data(), idx.size(), 150u, 0x14u, &elen, &doff, &dsz, &next,
                                 &idx_ok));
  assert(idx_ok && elen == 12u && doff == 100u && dsz == 50u && next == idx.size());

  // .dat span exceeds dat_file_size -> returns false, but idx_ok is true so caller can skip.
  assert(!ValidatePackEntryRecord(idx.data(), idx.size(), 149u, 0x14u, &elen, &doff, &dsz, &next,
                                  &idx_ok));
  assert(idx_ok && next == idx.size());

  // 32-bit dat_off + dat_size overflow -> rejected cleanly without wrap.
  std::vector<uint8_t> wrap(0x14u, 0u);
  AppendLe32(&wrap, 4u);
  AppendLe32(&wrap, 0xfffffff0u);
  AppendLe32(&wrap, 0x20u);
  wrap.insert(wrap.end(), 4u, 0u);
  assert(!ValidatePackEntryRecord(wrap.data(), wrap.size(), 0xffffffffu, 0x14u, &elen, &doff, &dsz,
                                  &next, &idx_ok));
  assert(idx_ok);

  // Truncated .idx record -> returns false and idx_ok == false.
  assert(!ValidatePackEntryRecord(idx.data(), idx.size() - 1u, 200u, 0x14u, &elen, &doff, &dsz,
                                  &next, &idx_ok));
  assert(!idx_ok);
}

void TestAnimPackValidation() {
  // Valid ANIM entry matching FireAndBlood entry 8518 (w4=25, w6=23, b8=10 -> 12845 bytes).
  assert(ComputeAnimPayloadBytes(25u, 23u, 10u) == 12845u);
  std::vector<uint8_t> idx_meta;
  AppendLe32(&idx_meta, 0x3eb33333u);  // 0.35f
  AppendLe16(&idx_meta, 25u);
  AppendLe16(&idx_meta, 23u);
  idx_meta.push_back(10u);
  const char* name = "mods/test/anim.cas";
  idx_meta.insert(idx_meta.end(), name, name + std::strlen(name) + 1u);

  std::vector<uint8_t> dat(12845u, 0u);
  dat[0] = 25u;
  dat[1] = 0u;
  dat[2] = 23u;
  dat[3] = 0u;
  dat[4] = 10u;
  assert(ValidateAnimPackEntry(idx_meta.data(), static_cast<uint32_t>(idx_meta.size()), dat.data(),
                               static_cast<uint32_t>(dat.size())));

  // Truncated by 1 byte -> rejected.
  assert(!ValidateAnimPackEntry(idx_meta.data(), static_cast<uint32_t>(idx_meta.size()), dat.data(),
                                static_cast<uint32_t>(dat.size() - 1u)));

  // Mismatched dat header vs idx header -> rejected.
  dat[2] = 24u;
  assert(!ValidateAnimPackEntry(idx_meta.data(), static_cast<uint32_t>(idx_meta.size()), dat.data(),
                                static_cast<uint32_t>(dat.size())));
  dat[2] = 23u;

  // Unterminated name in idx_entry -> rejected.
  assert(!ValidateAnimPackEntry(idx_meta.data(), static_cast<uint32_t>(idx_meta.size() - 1u),
                                dat.data(), static_cast<uint32_t>(dat.size())));

  // Exact FireAndBlood crash repro: raw .CAS v3.2 packed into pack.dat (0x404ccccd = 3.2f ->
  // w4=52429, w6=16460, b8=38, dat_size=13993, needed=13,832,867,405 bytes!).
  assert(ComputeAnimPayloadBytes(52429u, 16460u, 38u) == 13832867405ULL);
  std::vector<uint8_t> bad_idx;
  AppendLe32(&bad_idx, 0x3f800000u);  // 1.0f
  AppendLe16(&bad_idx, 52429u);
  AppendLe16(&bad_idx, 16460u);
  bad_idx.push_back(38u);
  bad_idx.insert(bad_idx.end(), name, name + std::strlen(name) + 1u);
  std::vector<uint8_t> bad_dat(13993u, 0u);
  bad_dat[0] = 0xcdu;
  bad_dat[1] = 0xccu;
  bad_dat[2] = 0x4cu;
  bad_dat[3] = 0x40u;
  bad_dat[4] = 0x26u;
  assert(!ValidateAnimPackEntry(bad_idx.data(), static_cast<uint32_t>(bad_idx.size()),
                                bad_dat.data(), static_cast<uint32_t>(bad_dat.size())));

  // Zero-frame valid entry (b8=0 uses max(1, b8)=1 -> needed = 45 bytes).
  assert(ComputeAnimPayloadBytes(0u, 0u, 0u) == 45u);
  std::vector<uint8_t> zero_idx(10u, 0u);
  std::vector<uint8_t> zero_dat(45u, 0u);
  assert(ValidateAnimPackEntry(zero_idx.data(), static_cast<uint32_t>(zero_idx.size()),
                               zero_dat.data(), static_cast<uint32_t>(zero_dat.size())));
}

void TestSkeletonAndEvtPackValidation() {
  // Minimal valid skeleton: 1 bone, 0x2af empty anim slots, no loco1/loco2, empty tail string,
  // 52-byte final struct.
  const char skel_name[] = "test_skel";
  std::vector<uint8_t> skel;
  AppendLe32(&skel, 0x3f800000u);  // scale
  AppendLe16(&skel, 1u);           // 1 bone
  AppendLe32(&skel, 0u);
  skel.insert(skel.end(), 0x4cu, 0u);
  skel.push_back('b');
  skel.push_back('\0');
  skel.insert(skel.end(), 0x2afu, 0u);  // 687 empty anim strings
  skel.insert(skel.end(), 14u, 0u);     // tail scalars
  skel.push_back(0u);                   // has_loco1 = 0
  skel.push_back(0u);                   // has_loco2 = 0
  skel.push_back('\0');                 // hashed string ""
  skel.insert(skel.end(), 52u, 0u);     // final 52-byte struct

  assert(ValidateSkeletonPackEntry(reinterpret_cast<const uint8_t*>(skel_name), sizeof(skel_name),
                                   skel.data(), static_cast<uint32_t>(skel.size())));
  // Truncated by 1 byte -> rejected.
  assert(!ValidateSkeletonPackEntry(reinterpret_cast<const uint8_t*>(skel_name), sizeof(skel_name),
                                    skel.data(), static_cast<uint32_t>(skel.size() - 1u)));
  // Unterminated idx name -> rejected.
  assert(!ValidateSkeletonPackEntry(reinterpret_cast<const uint8_t*>(skel_name),
                                    sizeof(skel_name) - 1u, skel.data(),
                                    static_cast<uint32_t>(skel.size())));

  // Bone name >= 256 bytes would overflow stack buffer -0x140(%rbp) -> rejected.
  std::vector<uint8_t> long_bone;
  AppendLe32(&long_bone, 0x3f800000u);
  AppendLe16(&long_bone, 1u);
  AppendLe32(&long_bone, 0u);
  long_bone.insert(long_bone.end(), 0x4cu, 0u);
  long_bone.insert(long_bone.end(), 256u, 'x');
  long_bone.push_back('\0');
  long_bone.insert(long_bone.end(), 0x2afu + 16u + 1u + 52u, 0u);
  assert(!ValidateSkeletonPackEntry(reinterpret_cast<const uint8_t*>(skel_name), sizeof(skel_name),
                                    long_bone.data(), static_cast<uint32_t>(long_bone.size())));

  // EVT.PACK entry checks.
  uint8_t evt_t1[4] = {1u, 0u, 0u, 0u};
  uint8_t evt_t2[4] = {2u, 0u, 0u, 0u};
  uint8_t evt_t3[4] = {3u, 0u, 0u, 0u};
  std::vector<uint8_t> buf100(0x64u, 0u);
  assert(ValidateEvtPackEntry(evt_t1, 4u, buf100.data(), 0x64u));
  assert(!ValidateEvtPackEntry(evt_t1, 4u, buf100.data(), 0x63u));
  assert(!ValidateEvtPackEntry(evt_t1, 3u, buf100.data(), 0x64u));
  assert(ValidateEvtPackEntry(evt_t2, 4u, buf100.data(), 5u));
  assert(!ValidateEvtPackEntry(evt_t2, 4u, buf100.data(), 4u));
  const uint8_t non_nul[4] = {'a', 'b', 'c', 'd'};
  assert(!ValidateEvtPackEntry(evt_t3, 4u, non_nul, 4u));
  const uint8_t ok_str[4] = {'a', 'b', '\0', 'd'};
  assert(ValidateEvtPackEntry(evt_t3, 4u, ok_str, 4u));
}

void TestSoundPackAndMemStreamValidation() {
  // SND.PACK idx entry: 0x18 header + "foo\0" + 3 pad bytes -> step = 3 + 0x1c = 0x1f.
  std::vector<uint8_t> snd(0x18u + 0x1fu, 0u);
  snd[0x18u + 0x18u + 0u] = 'f';
  snd[0x18u + 0x18u + 1u] = 'o';
  snd[0x18u + 0x18u + 2u] = 'o';
  snd[0x18u + 0x18u + 3u] = '\0';
  uint64_t next = 0u;
  assert(ValidateSoundPackIdxEntry(snd.data(), snd.size(), 0x18u, &next));
  assert(next == snd.size());

  // Missing NUL terminator -> rejected.
  snd[0x18u + 0x18u + 3u] = 'x';
  snd[0x18u + 0x18u + 4u] = 'y';
  snd[0x18u + 0x18u + 5u] = 'z';
  snd[0x18u + 0x18u + 6u] = 'w';
  assert(!ValidateSoundPackIdxEntry(snd.data(), snd.size(), 0x18u, &next));

  // Final entry with just 0x18 header + '\0' (25 bytes remaining, < 0x1c) must not underflow.
  std::vector<uint8_t> short_snd(0x18u + 0x19u, 0u);
  assert(ValidateSoundPackIdxEntry(short_snd.data(), short_snd.size(), 0x18u, &next));
  assert(next == short_snd.size());

  // SND_PACK_ENTRY::map range checks.
  assert(ValidateSoundMapRange(0x10020u, 0x400u, 0x10000u));
  assert(!ValidateSoundMapRange(0x10020u, 0u, 0x10000u));
  assert(!ValidateSoundMapRange(0x0ff00u, 0x400u, 0x10000u));
  assert(!ValidateSoundMapRange(0xfffff000u, 0x2000u, 0xffff0000u));

  // MEM_STREAM C-string & UTF-16 string bounds checks.
  const uint8_t cbuf[5] = {'h', 'i', '\0', 'x', 'y'};
  size_t len = 0u;
  assert(FindMemStreamCString(cbuf, 5u, 0u, &len) && len == 2u);
  assert(!FindMemStreamCString(cbuf, 5u, 3u, &len));
  assert(!FindMemStreamCString(cbuf, 5u, 5u, &len));
  assert(!FindMemStreamCString(cbuf, 5u, 99u, &len));

  const uint8_t u16buf[6] = {'A', 0u, 0u, 0u, 'B', 0u};
  size_t units = 0u;
  assert(FindMemStreamUtf16String(u16buf, 6u, 0u, &units) && units == 1u);
  assert(!FindMemStreamUtf16String(u16buf, 6u, 4u, &units));
  assert(!FindMemStreamUtf16String(u16buf, 5u, 4u, &units));
}

}  // namespace

int main() {
  TestBuildModPrefixedDataPath();
  TestSelectRigidLodSafe();
  TestPackEntryRecordValidation();
  TestAnimPackValidation();
  TestSkeletonAndEvtPackValidation();
  TestSoundPackAndMemStreamValidation();
  std::printf("engine_safety_test: ok\n");
  return 0;
}
