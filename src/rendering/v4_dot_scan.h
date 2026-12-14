#pragma once
#include "rendering/v4_dot.h"
#include "rendering/v4_polygon.h"
#include <array>
#include <utility>

namespace mcoimg {
using DotRows = std::array<std::pair<int, int>, kMaximumCanvasSide>;
// Device-coordinate scan conversion; no translated coverage lookup.
DotRows ScanV4Dot(V4Point origin, unsigned diameter, Size canvas);
// One quadratic closed by its chord, a convex nonzero fill.
DotRows ScanV4QuadraticFill(const std::array<V4RasterPoint, 3>& points, Size canvas);
// Four quarter-conics in device coordinates; caller supplies a convex oval.
DotRows ScanV4OvalFill(const std::array<V4RasterPoint, 4>& endpoints,
                     const std::array<V4RasterPoint, 4>& controls, Size canvas);
struct V4CurveEdge {
    std::array<V4RasterPoint, 3> points;
    bool quadratic;
};
// Explicit, connected closed contour; line edges use points[0] and points[2].
V4RasterRuns ScanV4CurveContour(const std::vector<V4CurveEdge>& edges, Size canvas,
                               V4WindingLimits limits = {262144, 1048576});
// Both contours participate in one nonzero winding fill (inner may be reversed).
V4RasterRuns ScanV4CurveContours(const std::array<std::vector<V4CurveEdge>, 2>& contours, Size canvas,
                                V4WindingLimits limits = {262144, 1048576});
}
