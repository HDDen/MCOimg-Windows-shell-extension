#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
std::uint64_t V4AxisLinePixels(V4Point start, V4Point end, unsigned width, Size canvas);
void PaintV4AxisLine(Image& image, V4Point start, V4Point end, unsigned width, std::uint32_t argb);
}
