#pragma once
#include "decoder/bit_reader.h"

namespace mcoimg {
std::vector<std::uint16_t> DecodeAdaptivePlanes(
    BitReader& reader, unsigned pixel_count, const std::vector<std::uint16_t>& palette);
}
