// Late-faction storage helpers: scouting bytes, diplomacy deal terms and crusade masks.
#include "faction_ext_codec.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <vector>

using namespace mfmtw::feral::codec;

int main() {
  for (int base = -1; base <= 3; ++base) {
    for (int extra = -1; extra <= 3; ++extra) {
      const auto raw = static_cast<uint8_t>(base);
      const uint8_t stored = PackSpyByte(raw, static_cast<int8_t>(extra));
      if (extra < 0) assert(stored == raw);
      uint8_t raw2 = 0x55;
      int8_t extra2 = 0x55;
      assert(UnpackSpyByte(stored, &raw2, &extra2) && raw2 == raw && extra2 == extra);
    }
  }
  {  // Bytes PackSpyByte cannot produce stay as they are, in both directions.
    uint8_t raw = 7;
    int8_t extra = 7;
    assert(!UnpackSpyByte(0x04, &raw, &extra) && !UnpackSpyByte(0x90, &raw, &extra));
    assert(raw == 7 && extra == 7);
    assert(PackSpyByte(0x44, 2) == 0x44 && PackSpyByte(0x02, 9) == 0x02);
  }

  for (const DealSide side : {kDealSideA, kDealSideB}) {
    std::vector<uint8_t> deal(0x400, 0);
    const std::vector<uint8_t> empty = deal;
    assert(DealSetTerm(deal.data(), side, 35, 10) && DealSetTerm(deal.data(), side, 33, -4));
    assert(DealHasTerm(deal.data(), side, 35) && DealTermValue(deal.data(), side, 35) == 10);
    assert(DealTermValue(deal.data(), side, 33) == -4 && !DealHasTerm(deal.data(), side, 34));
    for (uint32_t f = 0; f < 32; ++f) assert(!DealHasTerm(deal.data(), side, f));
    // A normal term evicts the late one from its slot; neither is lost.
    for (uint32_t f = 0; f < 20; ++f) assert(DealSetTerm(deal.data(), side, f, static_cast<int>(f) + 100));
    for (uint32_t f = 0; f < 20; ++f) assert(DealTermValue(deal.data(), side, f) == static_cast<int>(f) + 100);
    assert(DealTermValue(deal.data(), side, 35) == 10 && DealTermValue(deal.data(), side, 33) == -4);
    const std::vector<uint8_t> copy = deal;
    assert(DealTermValue(copy.data(), side, 35) == 10);
    DealClearTerm(deal.data(), side, 25);  // No term: must not disturb a borrowed slot.
    assert(DealHasTerm(deal.data(), side, 35) && DealHasTerm(deal.data(), side, 33));
    // Nothing outside this side's mask and values may change (stock overflowed into both).
    for (size_t i = 0; i < deal.size(); ++i) {
      const bool mine = (i >= side.mask_off && i < side.mask_off + 4u) ||
                        (i >= side.values_off && i < side.values_off + 124u);
      if (!mine) assert(deal[i] == 0);
    }
    for (uint32_t f = 0; f < 64; ++f) DealClearTerm(deal.data(), side, f);
    assert(deal == empty);
    assert(!DealSetTerm(deal.data(), side, 31, 1) && !DealSetTerm(deal.data(), side, 64, 1) && deal == empty);
  }

  {
    std::vector<uint8_t> m(0x4000, 0);
    uint32_t in[2][4] = {{1, 2, 3, 4}, {5, 6, 7, 8}};
    uint32_t out[2][4] = {};
    assert(!TakeCrusadeRow(m.data(), out));
    StoreCrusadeRow(m.data(), in);
    assert(TakeCrusadeRow(m.data(), out) && std::memcmp(in, out, sizeof(in)) == 0);
    for (const uint8_t b : m) assert(b == 0);
  }
  std::puts("faction_ext_codec_test: all assertions passed");
  return 0;
}
