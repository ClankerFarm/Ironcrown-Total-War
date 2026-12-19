#pragma once

#include <cstddef>
#include <cstdint>

namespace mfmtw::feral {

inline constexpr size_t kCampHeaderOff = 0x235000u;

// Return addresses of the three ParseStratMask calls in the campaign loader.
// The preview parser and unrelated script masks must not change this state.
inline constexpr uint64_t kAfterPlayable = 0x100bef34cULL;
inline constexpr uint64_t kAfterUnlockable = 0x100bef3c3ULL;
inline constexpr uint64_t kAfterNonplayable = 0x100bef425ULL;

struct CampaignHeader {
  uint64_t listed;
  uint64_t playable;

  void record(uint64_t caller, uint64_t mask, bool unlock_all, uint32_t slave) {
    mask &= ~(1ULL << 31);  // reserved invalid faction
    if (caller == kAfterPlayable) {
      listed = playable = mask;
    } else if (caller == kAfterUnlockable) {
      listed |= mask;
      if (unlock_all) playable |= mask;
    } else if (caller == kAfterNonplayable) {
      listed |= mask;
      if (slave < 64 && slave != 31) listed |= 1ULL << slave;
    }
  }
};

}  // namespace mfmtw::feral
