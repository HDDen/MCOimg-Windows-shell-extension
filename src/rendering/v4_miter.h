#pragma once
#include "rendering/v4_polygon.h"

namespace mcoimg {
V4RasterRuns StrokeV4ClosedQuad(const std::array<V4RasterPoint, 4>& corners, unsigned width, Size canvas);
V4RasterRuns StrokeV4Polyline(const std::vector<V4RasterPoint>& points, bool closed, unsigned width, Size canvas,
                             V4WindingLimits limits = {262144, 1048576});
}
