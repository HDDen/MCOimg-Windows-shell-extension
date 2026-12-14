#pragma once
#include "decoder/bit_reader.h"
#include <string>

namespace mcoimg {
// UTF-8 output; input is MSB-first with an exact bit length, independent of v4.
// The cap applies to decoded UTF-8 bytes and may only be lowered.
std::string DecodeMCOtxt(const std::vector<std::uint8_t>& input, std::size_t bits,
                        std::size_t byte_budget = 1048576);
}
