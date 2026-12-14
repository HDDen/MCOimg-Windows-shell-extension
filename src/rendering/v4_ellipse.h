#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
std::uint64_t V4EllipsePixels(const V4Figure& figure, Size canvas);
void PaintV4Ellipse(Image& image, const V4Figure& figure, const std::vector<std::uint32_t>& colors);
}
