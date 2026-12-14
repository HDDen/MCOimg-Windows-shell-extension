#pragma once
#include "decoder/bit_reader.h"
#include "decoder/image.h"
#include <optional>

namespace mcoimg {
struct V3Raster {
    unsigned width, height, profile;
    std::optional<std::uint16_t> transparent;
    std::vector<std::uint16_t> pixels;
};
// Preserves profile references, including transparent pixels. The caller may
// lower the pixel cap; dimensions are checked before allocating decoded planes.
V3Raster DecodeV3Pixels(const std::vector<std::uint8_t>& input, unsigned pixel_budget = 65536);
// Native v3 port; wire/profile combination coverage is still being audited.
// Input is the portable BIN, including subtype/version 0x13 and packet nonce.
// Shell providers remain unimplemented; do not register this library alone.
Image DecodeV3(const std::vector<std::uint8_t>& input);
}
