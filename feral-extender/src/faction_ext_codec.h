#pragma once

// Pure helpers for data the engine stores for 31 factions only. No engine calls, so the unit test
// (tests/faction_ext_codec_test.cpp) covers them on their own.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace mfmtw::feral::codec {

// ---------------------------------------------------------------------------------------------
// Scouting levels (SPYING_INFO +0x08, int8[31], values -1..3), written to the save byte by byte.
// Byte i keeps faction i in its low nibble and carries faction 31+i in the high nibble. A level of
// -1 (unknown) leaves the byte exactly as the stock game writes it, so older saves read back
// unchanged and saves without late-faction scouting are byte-identical to before.
// ---------------------------------------------------------------------------------------------
inline constexpr size_t kSpySlots = 31;

inline bool SpyLevelPackable(int8_t level) { return level >= -1 && level <= 3; }

inline uint8_t PackSpyByte(uint8_t raw, int8_t extra) {
  const auto base = static_cast<int8_t>(raw);
  if (!SpyLevelPackable(base) || !SpyLevelPackable(extra) || extra < 0) return raw;
  return static_cast<uint8_t>(raw ^ static_cast<uint8_t>((extra + 1) << 4));
}

// Returns false (outputs untouched) when `stored` is not something PackSpyByte can produce.
inline bool UnpackSpyByte(uint8_t stored, uint8_t* raw, int8_t* extra) {
  const uint8_t low = stored & 0x0fu;
  if (low > 3u && low != 0x0fu) return false;
  const uint8_t stock = (low == 0x0fu) ? 0xffu : low;
  const uint8_t code = static_cast<uint8_t>((stored ^ stock) >> 4);
  if (code > 4u) return false;
  *raw = stock;
  *extra = static_cast<int8_t>(static_cast<int>(code) - 1);
  return true;
}

// ---------------------------------------------------------------------------------------------
// Diplomacy deal terms that name a third faction. Stock: a 32-bit mask plus int32[31] per side.
// Bit 31 is never a real faction (31 is the engine's INVALID id), so it marks "late factions
// present"; each late term sits in the slot of a faction that has no term on that side, tagged
// 0xE7 | id | value. The deal object can therefore be copied, compared and saved as it is.
// ---------------------------------------------------------------------------------------------
struct DealSide {
  uint32_t mask_off;
  uint32_t values_off;
};
inline constexpr DealSide kDealSideA{0xdcu, 0xe4u};
inline constexpr DealSide kDealSideB{0xe0u, 0x160u};
inline constexpr uint32_t kDealSlots = 31u;
inline constexpr uint32_t kDealLateBit = 0x80000000u;
inline constexpr uint32_t kDealTag = 0xe7000000u;

inline uint32_t DealRead(const uint8_t* deal, uint32_t off) {
  uint32_t v;
  std::memcpy(&v, deal + off, sizeof(v));
  return v;
}
inline void DealWrite(uint8_t* deal, uint32_t off, uint32_t v) { std::memcpy(deal + off, &v, sizeof(v)); }

inline bool DealSlotIsLate(const uint8_t* deal, DealSide side, uint32_t slot) {
  const uint32_t mask = DealRead(deal, side.mask_off);
  return (mask & kDealLateBit) != 0u && ((mask >> slot) & 1u) == 0u &&
         (DealRead(deal, side.values_off + slot * 4u) & 0xff000000u) == kDealTag;
}

inline int32_t DealFindLate(const uint8_t* deal, DealSide side, uint32_t fid) {
  for (uint32_t s = 0; s < kDealSlots; ++s) {
    if (DealSlotIsLate(deal, side, s) &&
        ((DealRead(deal, side.values_off + s * 4u) >> 16) & 0xffu) == fid) {
      return static_cast<int32_t>(s);
    }
  }
  return -1;
}

inline bool DealHasTerm(const uint8_t* deal, DealSide side, uint32_t fid) {
  if (fid < kDealSlots) return ((DealRead(deal, side.mask_off) >> fid) & 1u) != 0u;
  return fid != 31u && fid < 64u && DealFindLate(deal, side, fid) >= 0;
}

inline int32_t DealTermValue(const uint8_t* deal, DealSide side, uint32_t fid) {
  if (fid < kDealSlots) return static_cast<int32_t>(DealRead(deal, side.values_off + fid * 4u));
  const int32_t s = (fid != 31u && fid < 64u) ? DealFindLate(deal, side, fid) : -1;
  if (s < 0) return 0;
  return static_cast<int16_t>(DealRead(deal, side.values_off + static_cast<uint32_t>(s) * 4u) & 0xffffu);
}

inline void DealClearTerm(uint8_t* deal, DealSide side, uint32_t fid) {
  if (fid < kDealSlots) {
    if (DealSlotIsLate(deal, side, fid)) return;  // The slot is on loan to a late faction.
    DealWrite(deal, side.mask_off, DealRead(deal, side.mask_off) & ~(1u << fid));
    DealWrite(deal, side.values_off + fid * 4u, 0u);
    return;
  }
  const int32_t s = DealFindLate(deal, side, fid);
  if (s < 0) return;
  DealWrite(deal, side.values_off + static_cast<uint32_t>(s) * 4u, 0u);
  for (uint32_t i = 0; i < kDealSlots; ++i) {
    if (DealSlotIsLate(deal, side, i)) return;
  }
  DealWrite(deal, side.mask_off, DealRead(deal, side.mask_off) & ~kDealLateBit);
}

inline bool DealSetTerm(uint8_t* deal, DealSide side, uint32_t fid, int32_t value) {
  if (fid == 31u || fid >= 64u) return false;
  if (fid < kDealSlots) {
    const bool late = DealSlotIsLate(deal, side, fid);
    const uint32_t moved = DealRead(deal, side.values_off + fid * 4u);
    DealWrite(deal, side.mask_off, DealRead(deal, side.mask_off) | (1u << fid));
    DealWrite(deal, side.values_off + fid * 4u, static_cast<uint32_t>(value));
    if (late) {  // Give the late faction that was borrowing this slot another one.
      return DealSetTerm(deal, side, (moved >> 16) & 0xffu, static_cast<int16_t>(moved & 0xffffu));
    }
    return true;
  }
  int32_t slot = DealFindLate(deal, side, fid);
  const uint32_t mask = DealRead(deal, side.mask_off);
  for (uint32_t s = 0; slot < 0 && s < kDealSlots; ++s) {
    if (((mask >> s) & 1u) == 0u && !DealSlotIsLate(deal, side, s)) slot = static_cast<int32_t>(s);
  }
  if (slot < 0) return false;
  if (value > 32767) value = 32767;
  if (value < -32768) value = -32768;
  DealWrite(deal, side.mask_off, mask | kDealLateBit);
  DealWrite(deal, side.values_off + static_cast<uint32_t>(slot) * 4u,
            kDealTag | (fid << 16) | (static_cast<uint32_t>(value) & 0xffffu));
  return true;
}

// ---------------------------------------------------------------------------------------------
// Crusade/jihad participants for factions 32..63: the high halves of four masks per object, kept
// in row 63 of the 64x64 diplomacy table that large-mod saves already contain (faction 63 cannot
// exist while a mod has fewer than 64 factions).
// ---------------------------------------------------------------------------------------------
inline constexpr size_t kCrusadeRowOff = 63u * 0x100u;
inline constexpr uint32_t kCrusadeMagic = 0x31464349u;  // "ICF1"

inline void StoreCrusadeRow(uint8_t* matrix, const uint32_t (&high)[2][4]) {
  std::memcpy(matrix + kCrusadeRowOff, &kCrusadeMagic, 4u);
  std::memcpy(matrix + kCrusadeRowOff + 4u, high, sizeof(high));
}

// Reads the row back and clears it. False when the save predates it.
inline bool TakeCrusadeRow(uint8_t* matrix, uint32_t (&high)[2][4]) {
  uint32_t magic;
  std::memcpy(&magic, matrix + kCrusadeRowOff, 4u);
  if (magic != kCrusadeMagic) return false;
  std::memcpy(high, matrix + kCrusadeRowOff + 4u, sizeof(high));
  std::memset(matrix + kCrusadeRowOff, 0, 0x100u);
  return true;
}

}  // namespace mfmtw::feral::codec
