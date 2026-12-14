// Scalar edge clipping/setup and square-cap contour construction adapted from
// Skia. Copyright 2006 The Android Open Source Project; Copyright 2011 Google Inc.
// BSD-3-Clause; see third_party/skia/LICENSE and README.md.
#include "rendering/v4_line.h"
#include "rendering/v4_axis_line.h"
#include "rendering/v4_polygon.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace mcoimg {
namespace {
using Point = V4RasterPoint;
using Rows = V4RasterRows;
using Event = V4RasterEvent;
using Events = V4RasterEvents;
std::int64_t Down(std::int64_t value, unsigned bits) {
    const auto divisor = std::int64_t{1} << bits;
    return value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
}
Point Add(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point Subtract(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
float HorizontalIntersection(Point a, Point b, float y) {
    if (std::abs(b.y - a.y) <= 1.f / 4096) return (a.x + b.x) * 0.5f;
    const double value = a.x + (static_cast<double>(y) - a.y) * (static_cast<double>(b.x) - a.x) /
        (static_cast<double>(b.y) - a.y);
    return static_cast<float>(std::clamp(value, static_cast<double>(std::min(a.x, b.x)), static_cast<double>(std::max(a.x, b.x))));
}
float VerticalIntersection(Point a, Point b, float x) {
    float value;
    if (std::abs(b.x - a.x) <= 1.f / 4096) value = (a.y + b.y) * 0.5f;
    else value = static_cast<float>(a.y + (static_cast<double>(x) - a.x) * (static_cast<double>(b.y) - a.y) /
        (static_cast<double>(b.x) - a.x));
    return std::clamp(value, std::min(a.y, b.y), std::max(a.y, b.y));
}
class LineScan {
public:
    explicit LineScan(Size size, Events* events = nullptr, std::size_t* remaining = nullptr)
        : size_(size), events_(events), remaining_(remaining) { rows.fill({static_cast<int>(size.width), 0}); }
    void Edge(Point a, Point b) {
        int x0 = static_cast<int>(a.x * 64), y0 = static_cast<int>(a.y * 64);
        int x1 = static_cast<int>(b.x * 64), y1 = static_cast<int>(b.y * 64);
        const int winding = y0 > y1 ? -1 : 1;
        if (y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); }
        const auto top = Down(y0 + 32, 6), bottom = Down(y1 + 32, 6);
        if (top == bottom) return;
        const auto slope = static_cast<std::int64_t>(x1 - x0) * 65536 / (y1 - y0);
        auto x = (x0 + Down(slope * (top * 64 + 32 - y0), 16)) * 1024;
        for (auto y = top; y < bottom; ++y, x += slope) {
            if (y < 0 || y >= size_.height) continue;
            if (events_) {
                if (remaining_) {
                    if (!*remaining_) throw DecodeError("Winding intersection budget exceeded");
                    --*remaining_;
                }
                (*events_)[static_cast<std::size_t>(y)].push_back({x, winding});
                continue;
            }
            const auto boundary = static_cast<int>(Down(x + 32768, 16));
            auto& row = rows[static_cast<std::size_t>(y)];
            row.first = std::min(row.first, boundary);
            row.second = std::max(row.second, boundary);
        }
    }
    void ClippedEdge(Point a, Point b) {
        // Preserve the original point order for intersection arithmetic.
        const Point original_a = a, original_b = b;
        const bool descending = a.y >= b.y;
        Point& top = descending ? b : a;
        Point& bottom = descending ? a : b;
        const float canvas_bottom = static_cast<float>(size_.height);
        const float canvas_right = static_cast<float>(size_.width);
        if (bottom.y <= 0 || top.y >= canvas_bottom) return;
        if (top.y < 0) top = {HorizontalIntersection(original_a, original_b, 0), 0};
        if (bottom.y > canvas_bottom) bottom = {HorizontalIntersection(original_a, original_b, canvas_bottom), canvas_bottom};
        // A convex fill needs both boundaries even when an edge is outside X.
        const bool reverse_x = original_a.x >= original_b.x;
        const Point left = reverse_x ? b : a, right = reverse_x ? a : b;
        if (right.x <= 0) { Edge({0, a.y}, {0, b.y}); return; }
        if (left.x >= canvas_right) { Edge({canvas_right, a.y}, {canvas_right, b.y}); return; }
        std::array<Point, 4> points;
        unsigned count = 0;
        if (left.x < 0) {
            points[count++] = {0, left.y};
            points[count++] = {0, VerticalIntersection(a, b, 0)};
        } else points[count++] = left;
        if (right.x > canvas_right) {
            points[count++] = {canvas_right, VerticalIntersection(a, b, canvas_right)};
            points[count++] = {canvas_right, right.y};
        } else points[count++] = right;
        if (events_ && reverse_x) {
            for (unsigned i = count - 1; i > 0; --i) Edge(points[i], points[i - 1]);
        } else {
            for (unsigned i = 1; i < count; ++i) Edge(points[i - 1], points[i]);
        }
    }
    Rows rows;
private:
    Size size_;
    Events* events_;
    std::size_t* remaining_;
};
template<std::size_t Count> Rows ConvexCoverage(const std::array<Point, Count>& outline, Size canvas) {
    float left = outline[0].x, right = left, top = outline[0].y, bottom = top;
    for (const auto point : outline) {
        left = std::min(left, point.x); right = std::max(right, point.x);
        top = std::min(top, point.y); bottom = std::max(bottom, point.y);
    }
    constexpr double bias = 0.5 + 1.5 / 64;
    const bool clip = std::ceil(static_cast<double>(left) - bias) < 0 ||
        std::ceil(static_cast<double>(top) - bias) < 0 ||
        std::floor(static_cast<double>(right) + bias) > canvas.width ||
        std::floor(static_cast<double>(bottom) + bias) > canvas.height;
    LineScan scan(canvas);
    for (unsigned i = 0; i < outline.size(); ++i) {
        if (clip) scan.ClippedEdge(outline[i], outline[(i + 1) % outline.size()]);
        else scan.Edge(outline[i], outline[(i + 1) % outline.size()]);
    }
    for (auto& row : scan.rows) {
        row.first = std::clamp(row.first, 0, static_cast<int>(canvas.width));
        row.second = std::clamp(row.second, 0, static_cast<int>(canvas.width));
        if (row.first >= row.second) row = {0, 0};
    }
    return scan.rows;
}
Rows Coverage(V4Point start, V4Point end, unsigned width, Size canvas) {
    if (width < 1 || width > 256 || canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid line scan dimensions");
    if (start.x < -32 || start.x > 287 || start.y < -32 || start.y > 287 ||
        end.x < -32 || end.x > 287 || end.y < -32 || end.y > 287)
        throw DecodeError("Invalid line scan coordinates");
    if (start.x == end.x || start.y == end.y) throw DecodeError("Axis line passed to oblique scanner");
    const Point a{static_cast<float>(start.x) + 0.5f, static_cast<float>(start.y) + 0.5f};
    const Point b{static_cast<float>(end.x) + 0.5f, static_cast<float>(end.y) + 0.5f};
    const float dx = b.x - a.x, dy = b.y - a.y;
    const double inverse = 1.0 / std::sqrt(static_cast<double>(dx) * dx + static_cast<double>(dy) * dy);
    const float unit_x = static_cast<float>(dx * inverse), unit_y = static_cast<float>(dy * inverse);
    const float radius = static_cast<float>(width) * 0.5f;
    const Point normal{unit_y * radius, -unit_x * radius};
    const Point parallel{-normal.y, normal.x};
    // Keep the stroker's addition order and initial uncapped outer point.
    const std::array<Point, 5> outline{{Add(a, normal), Add(Add(b, normal), parallel),
        Add(Subtract(b, normal), parallel), Subtract(Subtract(a, normal), parallel),
        Subtract(Add(a, normal), parallel)}};
    return ConvexCoverage(outline, canvas);
}
}
V4RasterRows ScanV4ConvexQuad(const std::array<V4RasterPoint, 4>& points, Size canvas) {
    if (canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid quad scan dimensions");
    for (const auto point : points)
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || std::abs(point.x) > 1024 || std::abs(point.y) > 1024)
            throw DecodeError("Invalid quad scan coordinates");
    return ConvexCoverage(points, canvas);
}
V4RasterRuns ScanV4WindingContours(const std::array<std::vector<V4RasterPoint>, 2>& contours, Size canvas, V4WindingLimits limits) {
    if (canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid winding scan dimensions");
    if (limits.points > 262144 || limits.events > 1048576) throw DecodeError("Invalid winding resource limits");
    std::size_t count = 0;
    float left = 2048, top = 2048, right = -2048, bottom = -2048;
    for (const auto& contour : contours) {
        if (contour.size() > limits.points - count) throw DecodeError("Winding contour point budget exceeded");
        count += contour.size();
        for (const auto point : contour) {
            if (!std::isfinite(point.x) || !std::isfinite(point.y) || std::abs(point.x) > 2048 || std::abs(point.y) > 2048)
                throw DecodeError("Invalid winding scan coordinates");
            left = std::min(left, point.x); right = std::max(right, point.x);
            top = std::min(top, point.y); bottom = std::max(bottom, point.y);
        }
    }
    V4RasterRuns result;
    if (!count) return result;
    constexpr double bias = 0.5 + 1.5 / 64;
    const bool clip = std::ceil(static_cast<double>(left) - bias) < 0 ||
        std::ceil(static_cast<double>(top) - bias) < 0 ||
        std::floor(static_cast<double>(right) + bias) > canvas.width ||
        std::floor(static_cast<double>(bottom) + bias) > canvas.height;
    Events events;
    auto remaining = limits.events;
    LineScan scan(canvas, &events, &remaining);
    for (const auto& contour : contours) {
        for (std::size_t i = 0; i < contour.size(); ++i) {
            const auto a = contour[i], b = contour[(i + 1) % contour.size()];
            if (clip) scan.ClippedEdge(a, b); else scan.Edge(a, b);
        }
    }
    return ResolveV4Winding(events, canvas);
}
void AppendV4LineEvents(V4RasterPoint start, V4RasterPoint end, Size canvas, bool clip,
                        V4RasterEvents& events, std::size_t& remaining) {
    if (canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256 || remaining > 1048576 ||
        !std::isfinite(start.x) || !std::isfinite(start.y) || !std::isfinite(end.x) || !std::isfinite(end.y) ||
        std::abs(start.x) > 4096 || std::abs(start.y) > 4096 || std::abs(end.x) > 4096 || std::abs(end.y) > 4096)
        throw DecodeError("Invalid directed edge geometry/budget");
    LineScan scan(canvas, &events, &remaining);
    if (clip) scan.ClippedEdge(start, end); else scan.Edge(start, end);
}
V4RasterRuns ResolveV4Winding(V4RasterEvents& events, Size canvas) {
    if (canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid winding result dimensions");
    V4RasterRuns result;
    for (unsigned y = 0; y < canvas.height; ++y) {
        auto& row = events[y];
        std::sort(row.begin(), row.end(), [](const Event& a, const Event& b) { return a.x < b.x; });
        int winding = 0, start = 0;
        for (const auto event : row) {
            const auto x = static_cast<int>(Down(event.x + 32768, 16));
            if (!winding) start = x;
            winding += event.winding;
            if (!winding) {
                const int clipped_left = std::clamp(start, 0, static_cast<int>(canvas.width));
                const int clipped_right = std::clamp(x, 0, static_cast<int>(canvas.width));
                if (clipped_left < clipped_right) {
                    auto& runs = result[y];
                    if (!runs.empty() && runs.back().second >= clipped_left) runs.back().second = clipped_right;
                    else runs.push_back({clipped_left, clipped_right});
                }
            }
        }
        if (winding) throw DecodeError("Unbalanced polygon winding");
    }
    return result;
}
V4RasterRows ScanV4ClosingEdge(V4RasterPoint start, V4RasterPoint end, Size canvas, bool clip) {
    if (canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256 ||
        !std::isfinite(start.x) || !std::isfinite(start.y) || !std::isfinite(end.x) || !std::isfinite(end.y) ||
        std::abs(start.x) > 1024 || std::abs(start.y) > 1024 || std::abs(end.x) > 1024 || std::abs(end.y) > 1024)
        throw DecodeError("Invalid closing edge geometry");
    LineScan scan(canvas);
    if (clip) scan.ClippedEdge({start.x, start.y}, {end.x, end.y});
    else scan.Edge({start.x, start.y}, {end.x, end.y});
    return scan.rows;
}
std::uint64_t V4LinePixels(V4Point start, V4Point end, unsigned width, Size canvas) {
    if (start.x == end.x || start.y == end.y) return V4AxisLinePixels(start, end, width, canvas);
    const auto rows = Coverage(start, end, width, canvas);
    std::uint64_t pixels = 0;
    for (unsigned y = 0; y < canvas.height; ++y) pixels += static_cast<unsigned>(rows[y].second - rows[y].first);
    return pixels;
}
void PaintV4Line(Image& image, V4Point start, V4Point end, unsigned width, std::uint32_t argb) {
    if (start.x == end.x || start.y == end.y) { PaintV4AxisLine(image, start, end, width, argb); return; }
    const auto rows = Coverage(start, end, width, {image.width, image.height});
    for (unsigned y = 0; y < image.height; ++y) {
        for (int x = rows[y].first; x < rows[y].second; ++x) {
            const auto offset = (static_cast<std::size_t>(y) * image.width + static_cast<unsigned>(x)) * 4;
            image.rgba[offset] = static_cast<std::uint8_t>(argb >> 16);
            image.rgba[offset + 1] = static_cast<std::uint8_t>(argb >> 8);
            image.rgba[offset + 2] = static_cast<std::uint8_t>(argb);
            image.rgba[offset + 3] = static_cast<std::uint8_t>(argb >> 24);
        }
    }
}
}
