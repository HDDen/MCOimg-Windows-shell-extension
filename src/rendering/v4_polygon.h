#pragma once
#include "decoder/image.h"
#include <array>
#include <cstddef>
#include <utility>
#include <vector>

namespace mcoimg {
struct V4RasterPoint { float x, y; };
using V4RasterRows = std::array<std::pair<int, int>, kMaximumCanvasSide>;
// Internal convex, nondegenerate four-edge fill; caller establishes geometry.
V4RasterRows ScanV4ConvexQuad(const std::array<V4RasterPoint, 4>& points, Size canvas);
// Unnormalized edge bounds for closing a convex curve. Empty rows retain width,0.
V4RasterRows ScanV4ClosingEdge(V4RasterPoint start, V4RasterPoint end, Size canvas, bool clip);
using V4RasterRuns = std::array<std::vector<std::pair<int, int>>, kMaximumCanvasSide>;
struct V4RasterEvent { std::int64_t x; int winding; };
using V4RasterEvents = std::array<std::vector<V4RasterEvent>, kMaximumCanvasSide>;
void AppendV4LineEvents(V4RasterPoint start, V4RasterPoint end, Size canvas, bool clip,
                        V4RasterEvents& events, std::size_t& remaining);
V4RasterRuns ResolveV4Winding(V4RasterEvents& events, Size canvas);
struct V4WindingLimits {
    std::size_t points = 64;
    std::size_t events = 16384;
};
// Two bounded closed contours, filled together with the nonzero winding rule.
V4RasterRuns ScanV4WindingContours(const std::array<std::vector<V4RasterPoint>, 2>& contours, Size canvas,
                                 V4WindingLimits limits = {});
}
