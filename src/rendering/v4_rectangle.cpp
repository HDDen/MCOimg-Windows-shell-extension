#include "rendering/v4_rectangle.h"
#include "rendering/v4_polygon.h"
#include "rendering/v4_miter.h"
#include <algorithm>
#include <cmath>

namespace mcoimg {
namespace {
struct Bounds { float left, top, right, bottom; };
struct Shape { std::array<V4RasterPoint, 4> corners; Bounds bounds; bool axis, degenerate; };
Shape Geometry(const V4Figure& figure) {
    const auto a = figure.points[0], b = figure.points[2], c = figure.points[1];
    const V4Point d{a.x + c.x - b.x, a.y + c.y - b.y};
    const std::array<V4Point, 4> points{{a, b, c, d}};
    Shape result{};
    result.axis = (a.x == b.x && b.y == c.y) || (a.y == b.y && b.x == c.x);
    result.degenerate = static_cast<std::int64_t>(b.x - a.x) * (c.y - b.y) ==
        static_cast<std::int64_t>(b.y - a.y) * (c.x - b.x);
    for (unsigned i = 0; i < points.size(); ++i)
        result.corners[i] = {static_cast<float>(points[i].x) + 0.5f, static_cast<float>(points[i].y) + 0.5f};
    result.bounds = {result.corners[0].x, result.corners[0].y, result.corners[0].x, result.corners[0].y};
    for (const auto point : result.corners) {
        result.bounds.left = std::min(result.bounds.left, point.x);
        result.bounds.right = std::max(result.bounds.right, point.x);
        result.bounds.top = std::min(result.bounds.top, point.y);
        result.bounds.bottom = std::max(result.bounds.bottom, point.y);
    }
    return result;
}
std::pair<int, int> Interval(Bounds bounds, unsigned y, Size canvas) {
    const int top = static_cast<int>(std::floor(bounds.top + 0.5f));
    const int bottom = static_cast<int>(std::floor(bounds.bottom + 0.5f));
    if (static_cast<int>(y) < top || static_cast<int>(y) >= bottom) return {0, 0};
    const int left = std::clamp(static_cast<int>(std::floor(bounds.left + 0.5f)), 0, static_cast<int>(canvas.width));
    const int right = std::clamp(static_cast<int>(std::floor(bounds.right + 0.5f)), 0, static_cast<int>(canvas.width));
    return left < right ? std::pair<int, int>{left, right} : std::pair<int, int>{0, 0};
}
template<class Emit> void Coverage(const V4Figure& figure, Size canvas, Emit emit) {
    const auto shape = Geometry(figure);
    if (figure.style.fill && !shape.degenerate) {
        const auto rows = ScanV4ConvexQuad(shape.corners, canvas);
        for (unsigned y = 0; y < canvas.height; ++y) emit(y, rows[y].first, rows[y].second, *figure.style.fill);
    }
    if (!figure.style.stroke) return;
    if (!shape.axis) {
        const auto rows = StrokeV4ClosedQuad(shape.corners, figure.style.stroke_width, canvas);
        for (unsigned y = 0; y < canvas.height; ++y)
            for (const auto span : rows[y]) emit(y, span.first, span.second, *figure.style.stroke);
        return;
    }
    const float radius = static_cast<float>(figure.style.stroke_width) * 0.5f;
    const auto bounds = shape.bounds;
    const Bounds outer{bounds.left - radius, bounds.top - radius, bounds.right + radius, bounds.bottom + radius};
    const Bounds inner{bounds.left + radius, bounds.top + radius, bounds.right - radius, bounds.bottom - radius};
    const bool hole = inner.left < inner.right && inner.top < inner.bottom;
    for (unsigned y = 0; y < canvas.height; ++y) {
        const auto span = Interval(outer, y, canvas);
        const auto gap = hole ? Interval(inner, y, canvas) : std::pair<int, int>{0, 0};
        if (gap.first >= gap.second) emit(y, span.first, span.second, *figure.style.stroke);
        else {
            emit(y, span.first, std::min(span.second, gap.first), *figure.style.stroke);
            emit(y, std::max(span.first, gap.second), span.second, *figure.style.stroke);
        }
    }
}
}
std::uint64_t V4RectanglePixels(const V4Figure& figure, Size canvas) {
    std::uint64_t pixels = 0;
    Coverage(figure, canvas, [&](unsigned, int left, int right, std::uint16_t) {
        if (right > left) pixels += static_cast<unsigned>(right - left);
    });
    return pixels;
}
void PaintV4Rectangle(Image& image, const V4Figure& figure, const std::vector<std::uint32_t>& colors) {
    Coverage(figure, {image.width, image.height}, [&](unsigned y, int left, int right, std::uint16_t ref) {
        const auto color = colors[ref];
        for (int x = left; x < right; ++x) {
            const auto offset = (static_cast<std::size_t>(y) * image.width + static_cast<unsigned>(x)) * 4;
            image.rgba[offset] = static_cast<std::uint8_t>(color >> 16);
            image.rgba[offset + 1] = static_cast<std::uint8_t>(color >> 8);
            image.rgba[offset + 2] = static_cast<std::uint8_t>(color);
            image.rgba[offset + 3] = static_cast<std::uint8_t>(color >> 24);
        }
    });
}
}
