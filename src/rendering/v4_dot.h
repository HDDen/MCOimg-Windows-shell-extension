#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
// Internal draw operation; RenderV4 validates the model and RGBA buffer first.
void PaintV4Dot(Image& image, V4Point origin, unsigned diameter, std::uint32_t argb);
std::uint64_t V4DotPixels(V4Point origin, unsigned diameter, Size canvas);
}
