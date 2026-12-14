#pragma once
#include "windows/font_line.h"

namespace mcoimg::font_detail {
unsigned ValidateCanvas(Size canvas, int origin_x, int origin_y, TextLineLimits limits, TextLineLayout layout);
float LineShift(float width, unsigned available, unsigned align);
// Paint into a private premultiplied working image, never straight RGB.
void PaintRun(const NativeFont& font, const NativeShapedRun& run, unsigned font_size,
              int origin_x, float baseline_y, float shift, TextLineLimits limits,
              std::size_t& work, Image& image, bool composite_rgb = false, std::uint32_t color = 0xff000000u);
}
