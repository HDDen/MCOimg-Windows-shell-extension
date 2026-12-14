#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
// Internal operations after renderer validation of the model/palette/buffer.
std::uint64_t V4RectanglePixels(const V4Figure& figure, Size canvas);
void PaintV4Rectangle(Image& image, const V4Figure& figure, const std::vector<std::uint32_t>& colors);
}
