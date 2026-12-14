#pragma once
#include "decoder/image.h"

namespace mcoimg {
// Invalid input throws std::invalid_argument before allocating output pixels.
Size FitSize(Size source, Size bounds);
// Continuous aspect fit for a freshly rendered v4 display surface. Raster-only
// legacy callers retain FitSize's preference for integral enlargement.
Size FitDisplaySize(Size source, Size bounds);
Image ScaleNearest(const Image& source, Size bounds);
// For a fit already rounded using the original logical canvas. Do not fit the
// 512-pixel display surface a second time and lose another pixel to rounding.
Image ResizeNearestTo(const Image& source, Size size);
}
