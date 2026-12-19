#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mfmtw::feral {

// Wraps a raw 32-bit Granny 2.6.0.9 granny_file_info blob (from a Windows M2TW
// .anim Boost archive) into an uncompressed 1-section 32-bit LE GR2 Version 6
// file buffer with TypeTag=0x80000015 so Feral's Granny 2.9 runtime performs
// full 32->64 platform conversion and 2.6->2.9 schema conversion.
bool WrapLegacyGrannyAnimAsGr2(const uint8_t* blob,
                               size_t blob_size,
                               std::vector<uint8_t>* out_gr2,
                               uint32_t* out_reloc_count = nullptr);

}  // namespace mfmtw::feral
