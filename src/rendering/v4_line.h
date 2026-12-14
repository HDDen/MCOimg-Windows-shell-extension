#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
std::uint64_t V4LinePixels(V4Point start, V4Point end, unsigned width, Size canvas);
void PaintV4Line(Image& image, V4Point start, V4Point end, unsigned width, std::uint32_t argb);
}
