#pragma once
#include "decoder/bit_reader.h"

namespace mcoimg {
std::vector<std::uint32_t> V3Palette(unsigned profile);
// Values remain profile color references until the final RGBA conversion.
std::vector<std::uint16_t> ReadV3LocalPalette(BitReader& reader, unsigned color_bits,
                                           unsigned palette_size);
}
