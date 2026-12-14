#pragma once
#include "rendering/v4_dot_scan.h"

namespace mcoimg {
// One nondegenerate open quadratic, positive width, square caps.
V4RasterRuns StrokeV4OpenQuadratic(const std::array<V4RasterPoint, 3>& quad, unsigned width, Size canvas,
                                  V4WindingLimits limits = {262144, 1048576});
// The same quadratic closed by a straight chord, with miter limit 4.
V4RasterRuns StrokeV4ClosedQuadratic(const std::array<V4RasterPoint, 3>& quad, unsigned width, Size canvas,
                                    V4WindingLimits limits = {262144, 1048576});
struct V4OvalTransform {
    float cosine = 1, sine = 0, x = 0, y = 0;
};
// Stroke four local quarter-conics, then rotate/translate the fitted contours.
V4RasterRuns StrokeV4Oval(const std::array<V4RasterPoint, 4>& endpoints,
                          const std::array<V4RasterPoint, 4>& controls, unsigned width, Size canvas,
                          V4OvalTransform transform = {}, V4WindingLimits limits = {262144, 1048576});
}
