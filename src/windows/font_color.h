#pragma once
#include <array>
#include <cstdint>
#include "decoder/image.h"

namespace mcoimg::font_detail {
// Skia A8 luminance canonicalization and sRGB/contrast correcting coverage.
// Color affects coverage independently of the actual opaque destination.
const std::array<std::uint8_t, 256>& ColorCoverage(std::uint32_t argb);
// Private text working images are premultiplied until this final conversion.
void StraightenTextPixels(Image& image);
}
