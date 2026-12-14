#pragma once
#include "decoder/bit_reader.h"

namespace mcoimg {
// Returns row-local scalar/index values. Palette mapping happens in the caller.
std::vector<std::uint16_t> DecodeRows(BitReader& reader, unsigned pixel_count,
    unsigned row_length, unsigned value_bits, unsigned maximum,
    bool compact, bool direct_grayscale);
}
