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
inline void* SelectRigidLodSafe(const RigidLodSet* set, float dist_sq, uint32_t detail_level,
                                bool* guarded = nullptr) {
  if (!set || set->count == 0u) {
    if (guarded) *guarded = true;
    return nullptr;
  }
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

  if (set->models[idx] != nullptr) {
    if (guarded) *guarded = set->count > kMaxRigidLods;
    return set->models[idx];
  }
  if (guarded) *guarded = true;
  for (uint32_t i = 0u; i < count; ++i) {
    if (set->models[i] != nullptr) return set->models[i];
  }
  return nullptr;
}

// ---------------------------------------------------------------------------------------------
// Pack-file (.idx / .dat) and binary MEM_STREAM bounds validators.
// Used engine-wide by ANIM.PACK, SKEL.PACK, EVT.PACK, SND.PACK and MEM_STREAM string readers.
// ---------------------------------------------------------------------------------------------

inline constexpr uint64_t kPackHeaderSize = 0x14u;
inline constexpr size_t kSkeletonStackBufMax = 256u;  // SKELETON::deserialise stack buffer -0x140(%rbp)
inline constexpr uint32_t kSkeletonAnimSlots = 0x2afu;

inline uint16_t ReadLe16(const uint8_t* p) {
  uint16_t v = 0;
  std::memcpy(&v, p, sizeof(v));
  return v;
}

inline uint32_t ReadLe32(const uint8_t* p) {
  uint32_t v = 0;
  std::memcpy(&v, p, sizeof(v));
  return v;
}

// Validates one PACK_FILE (.idx/.dat) directory record at idx_pos:
//   [u32 entry_len][u32 dat_off][u32 dat_size][entry_len bytes of idx_entry]
// Returns false (with *idx_ok=false if the .idx itself is truncated so iteration must stop,
// or *idx_ok=true if only the .dat span is OOB so the caller can skip this entry and continue).
inline bool ValidatePackEntryRecord(const uint8_t* idx_base, uint64_t idx_size,
                                    uint64_t dat_file_size, uint64_t idx_pos,
                                    uint32_t* out_entry_len, uint32_t* out_dat_off,
                                    uint32_t* out_dat_size, uint64_t* out_next_pos,
                                    bool* out_idx_ok) {
  if (out_idx_ok) *out_idx_ok = false;
  if (!idx_base || idx_pos > idx_size || (idx_size - idx_pos) < 12u) {
    return false;
  }
  const uint32_t entry_len = ReadLe32(idx_base + idx_pos);
  const uint32_t dat_off = ReadLe32(idx_base + idx_pos + 4u);
  const uint32_t dat_size = ReadLe32(idx_base + idx_pos + 8u);
  const uint64_t meta_pos = idx_pos + 12u;
  if (static_cast<uint64_t>(entry_len) > (idx_size - meta_pos)) {
    return false;
  }
  if (out_idx_ok) *out_idx_ok = true;
  if (out_entry_len) *out_entry_len = entry_len;
  if (out_dat_off) *out_dat_off = dat_off;
  if (out_dat_size) *out_dat_size = dat_size;
  if (out_next_pos) *out_next_pos = meta_pos + static_cast<uint64_t>(entry_len);

  if (static_cast<uint64_t>(dat_off) > dat_file_size ||
      static_cast<uint64_t>(dat_size) > (dat_file_size - static_cast<uint64_t>(dat_off))) {
    return false;
  }
  return true;
}

// Exact byte count read by ANIM::ANIM (0x1004b54b0) from pack.dat for header (w4, w6, b8).
inline uint64_t ComputeAnimPayloadBytes(uint16_t frames, uint16_t bones, uint8_t dist_count) {
  const uint64_t f = static_cast<uint64_t>(frames);
  const uint64_t b = static_cast<uint64_t>(bones);
  const uint64_t d = static_cast<uint64_t>(dist_count >= 2u ? dist_count : 1u);
  // 5-byte header + 5 vectors (16B, 12B, 8B, 4B, 12B) + 0x28-byte tail.
  return 5u + (f * b * 16u) + (f * d * 12u) + (f * 24u) + 0x28u;
}

// Validates an ANIM.PACK entry before ANIM_add_entry (0x1004b51d0) -> ANIM::ANIM (0x1004b54b0).
// Catches raw .CAS files accidentally packed into pack.dat (e.g. FireAndBlood med_elephant
// scale 1.0 where bytes 0..3 are float 3.2 -> 13.8 GB vector allocation & mmap overrun),
// mismatched idx/dat headers, truncated payloads, and unterminated idx names.
inline bool ValidateAnimPackEntry(const uint8_t* idx_entry, uint32_t entry_len,
                                  const uint8_t* dat_ptr, uint32_t dat_size) {
  if (!idx_entry || !dat_ptr) return false;
  // idx_entry layout: float scale (0..3), u16 frames (4..5), u16 bones (6..7), u8 dist (8),
  // NUL-terminated path (9..entry_len-1).
  if (entry_len < 10u) return false;
  if (std::memchr(idx_entry + 9u, '\0', static_cast<size_t>(entry_len - 9u)) == nullptr) {
    return false;
  }
  if (dat_size < 45u) return false;

  const uint16_t w4 = ReadLe16(idx_entry + 4u);
  const uint16_t w6 = ReadLe16(idx_entry + 6u);
  const uint8_t b8 = idx_entry[8u];

  const uint16_t dw4 = ReadLe16(dat_ptr + 0u);
  const uint16_t dw6 = ReadLe16(dat_ptr + 2u);
  const uint8_t db8 = dat_ptr[4u];
  if (w4 != dw4 || w6 != dw6 || b8 != db8) return false;

  const uint64_t needed = ComputeAnimPayloadBytes(w4, w6, b8);
  return needed <= static_cast<uint64_t>(dat_size);
}

namespace detail {

inline bool AdvancePackCString(const uint8_t* buf, size_t size, size_t* pos, size_t max_buf_len,
                               size_t* out_str_len = nullptr) {
  if (!buf || !pos || *pos >= size) return false;
  const size_t rem = size - *pos;
  const void* nul = std::memchr(buf + *pos, '\0', rem);
  if (!nul) return false;
  const size_t slen = static_cast<const uint8_t*>(nul) - (buf + *pos);
  if (max_buf_len > 0u && slen >= max_buf_len) return false;
  if (out_str_len) *out_str_len = slen;
  *pos += slen + 1u;
  return true;
}

inline bool AdvanceSkeletonU16Vec(const uint8_t* buf, size_t size, size_t* pos) {
  if (*pos > size || (size - *pos) < 4u) return false;
  const uint32_t count = ReadLe32(buf + *pos);
  *pos += 4u;
  if (static_cast<uint64_t>(count) * 2u > static_cast<uint64_t>(size - *pos)) return false;
  *pos += static_cast<size_t>(count) * 2u;
  return true;
}

inline bool AdvanceSkeletonLoco1(const uint8_t* buf, size_t size, size_t* pos) {
  if (*pos > size || (size - *pos) < 4u) return false;
  const uint32_t n1 = ReadLe32(buf + *pos);
  *pos += 4u;
  if (static_cast<uint64_t>(n1) * 0x30u > static_cast<uint64_t>(size - *pos)) return false;
  *pos += static_cast<size_t>(n1) * 0x30u;

  for (int list = 0; list < 2; ++list) {
    if (*pos > size || (size - *pos) < 4u) return false;
    const uint32_t nk = ReadLe32(buf + *pos);
    *pos += 4u;
    for (uint32_t i = 0u; i < nk; ++i) {
      if ((size - *pos) < 2u) return false;
      *pos += 2u;
      if (!AdvanceSkeletonU16Vec(buf, size, pos)) return false;
      if ((size - *pos) < 4u) return false;
      *pos += 4u;
    }
  }

  if (*pos > size || (size - *pos) < 4u) return false;
  const uint32_t n4 = ReadLe32(buf + *pos);
  *pos += 4u;
  for (uint32_t i = 0u; i < n4; ++i) {
    if ((size - *pos) < 6u) return false;
    *pos += 6u;
    if (!AdvanceSkeletonU16Vec(buf, size, pos)) return false;
    if ((size - *pos) < 8u) return false;
    *pos += 8u;
  }

  // 3 * 0x28 table + 10-byte tail (u32 + u16 + u32).
  if ((size - *pos) < (0x78u + 10u)) return false;
  *pos += 0x78u + 10u;
  return true;
}

}  // namespace detail

// Dry-run bounds validator for SKEL.PACK entries before SKEL_add_entry (0x1004b3c90) ->
// SKELETON::deserialise (0x100879800). Prevents mmap overruns and stack buffer overflows
// in SKELETON::deserialise's fixed 256-byte stack string buffer (-0x140(%rbp)).
inline bool ValidateSkeletonPackEntry(const uint8_t* idx_entry, uint32_t entry_len,
                                      const uint8_t* dat_ptr, uint32_t dat_size) {
  if (!idx_entry || !dat_ptr || entry_len == 0u) return false;
  if (std::memchr(idx_entry, '\0', static_cast<size_t>(entry_len)) == nullptr) return false;

  const size_t size = static_cast<size_t>(dat_size);
  size_t pos = 0u;
  if (size < 10u) return false;
  const uint16_t num_bones = ReadLe16(dat_ptr + 4u);
  pos = 10u;

  for (uint32_t i = 0u; i < num_bones; ++i) {
    if ((size - pos) < 0x4cu) return false;
    pos += 0x4cu;
    if (!detail::AdvancePackCString(dat_ptr, size, &pos, kSkeletonStackBufMax)) return false;
  }

  for (uint32_t slot = 0u; slot < kSkeletonAnimSlots; ++slot) {
    size_t anim_len = 0u;
    if (!detail::AdvancePackCString(dat_ptr, size, &pos, kSkeletonStackBufMax, &anim_len)) {
      return false;
    }
    if (anim_len == 0u) continue;
    if ((size - pos) < 0x2eu) return false;
    const uint32_t num_events = ReadLe32(dat_ptr + pos + 0x2au);
    pos += 0x2eu;
    for (uint32_t e = 0u; e < num_events; ++e) {
      if ((size - pos) < 8u) return false;
      pos += 8u;
      if (!detail::AdvancePackCString(dat_ptr, size, &pos, 0u)) return false;
      if ((size - pos) < 2u) return false;
      pos += 2u;
    }
    if ((size - pos) < 6u) return false;
    pos += 6u;
  }

  if ((size - pos) < 15u) return false;
  pos += 14u;
  const uint8_t has_loco1 = dat_ptr[pos++];
  if (has_loco1 != 0u) {
    if (!detail::AdvanceSkeletonLoco1(dat_ptr, size, &pos)) return false;
  }
  if ((size - pos) < 1u) return false;
  const uint8_t has_loco2 = dat_ptr[pos++];
  if (has_loco2 != 0u) {
    if ((size - pos) < 0xa4u) return false;
    pos += 0xa4u;
  }
  if (!detail::AdvancePackCString(dat_ptr, size, &pos, 0u)) return false;
  if ((size - pos) < 52u) return false;
  return true;
}

// Validates an EVT.PACK entry header before EVT_add_entry (0x1003ce660) ->
// EVT::deserialise (0x1003ce740). Paired with MEM_STREAM string bounds guards.
inline bool ValidateEvtPackEntry(const uint8_t* idx_entry, uint32_t entry_len,
                                 const uint8_t* dat_ptr, uint32_t dat_size) {
  if (!idx_entry || !dat_ptr || entry_len < 4u) return false;
  const uint32_t type = ReadLe32(idx_entry);
  switch (type) {
    case 1u:
      return dat_size >= 0x64u;
    case 2u:
    case 4u:
      return dat_size >= 5u;
    case 3u:
      return dat_size >= 1u &&
             std::memchr(dat_ptr, '\0', static_cast<size_t>(dat_size)) != nullptr;
    default:
      // Stock 0x1003ce758 ignores unknown types without reading dat_ptr.
      return true;
  }
}

// Validates a SND.PACK (.idx) record starting at idx_pos:
//   [0x18 bytes fixed header][NUL-terminated name][3 bytes padding/flags?]
// Stock advances by strlen(entry + 0x18) + 0x1c.
inline bool ValidateSoundPackIdxEntry(const uint8_t* idx_base, uint64_t idx_size,
                                      uint64_t idx_pos, uint64_t* out_next_pos) {
  if (!idx_base || idx_pos > idx_size || (idx_size - idx_pos) <= 0x18u) return false;
  const uint64_t name_off = idx_pos + 0x18u;
  const size_t rem = static_cast<size_t>(idx_size - name_off);
  const void* nul = std::memchr(idx_base + name_off, '\0', rem);
  if (!nul) return false;
  const uint64_t slen = static_cast<uint64_t>(static_cast<const uint8_t*>(nul) - (idx_base + name_off));
  const uint64_t rem_from_entry = idx_size - idx_pos;
  if (rem_from_entry < 0x1cu || slen > rem_from_entry - 0x1cu) {
    // Allow final entry whose trailing NUL fits before EOF without extra 3 bytes,
    // while still preventing walking past idx_size on the next iteration.
    if (out_next_pos) *out_next_pos = idx_size;
    return true;
  }
  if (out_next_pos) *out_next_pos = idx_pos + slen + 0x1cu;
  return true;
}

// Validates SND_PACK_ENTRY::map (0x1003a18a0) offset/size arithmetic before MapViewOfFile.
inline bool ValidateSoundMapRange(uint32_t offset, uint32_t size, uint32_t aligned_offset) {
  if (size == 0u || offset < aligned_offset) return false;
  const uint64_t end = static_cast<uint64_t>(offset) + static_cast<uint64_t>(size);
  if (end > 0xffffffffULL) return false;
  return (end - static_cast<uint64_t>(aligned_offset)) > 0u;
}

// Bounded C-string scan inside a MEM_STREAM buffer. Returns true if a NUL terminator exists
// within [cursor, size), setting *out_len to the string length (excluding NUL).
inline bool FindMemStreamCString(const uint8_t* data, uint32_t size, uint32_t cursor,
                                 size_t* out_len) {
  if (!data || cursor >= size) return false;
  const size_t rem = static_cast<size_t>(size - cursor);
  const void* nul = std::memchr(data + cursor, '\0', rem);
  if (!nul) return false;
  if (out_len) *out_len = static_cast<size_t>(static_cast<const uint8_t*>(nul) - (data + cursor));
  return true;
}

// Bounded UTF-16LE string scan inside a MEM_STREAM buffer. Returns true if a 0x0000 code unit
// exists within [cursor, size), setting *out_units to the code-unit length (excluding NUL).
inline bool FindMemStreamUtf16String(const uint8_t* data, uint32_t size, uint32_t cursor,
                                     size_t* out_units) {
  if (!data || cursor >= size) return false;
  const size_t max_units = static_cast<size_t>(size - cursor) / 2u;
  const uint8_t* p = data + cursor;
  for (size_t i = 0u; i < max_units; ++i) {
    if (p[i * 2u] == 0u && p[i * 2u + 1u] == 0u) {
      if (out_units) *out_units = i;
      return true;
    }
  }
  return false;
}

}  // namespace mfmtw::feral::safety
