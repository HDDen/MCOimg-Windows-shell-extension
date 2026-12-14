// Rotation scalar rules follow SkMatrix.cpp/SkScalar.h. Copyright 2006
// The Android Open Source Project. BSD-3-Clause; see third_party/skia/LICENSE.
#include "rendering/v4_ellipse.h"
#include "rendering/v4_dot_scan.h"
#include "rendering/v4_line.h"
#include "rendering/v4_quad_stroke.h"
#include <cmath>

namespace mcoimg {
namespace {
struct Metrics { double x, y, major, minor, angle; };
Metrics Measure(const V4Figure& figure) {
    const auto a = figure.points[0], b = figure.points[1], c = figure.points[2];
    const double ax = a.x + 0.5, ay = a.y + 0.5, bx = b.x + 0.5, by = b.y + 0.5;
    const double dx = bx - ax, dy = by - ay, length = std::sqrt(dx * dx + dy * dy);
    const double x = (ax + bx) / 2, y = (ay + by) / 2;
    return {x, y, length / 2, std::abs((c.x + 0.5 - x) * (-dy / length) +
                                     (c.y + 0.5 - y) * (dx / length)), std::atan2(dy, dx)};
}
struct Geometry {
    std::array<V4RasterPoint, 4> endpoints, controls;
    V4OvalTransform transform;
};
Geometry LocalGeometry(const Metrics& m) {
    // Canvas records rotation in float degrees, then SkMatrix converts back
    // to float radians. Preserve those roundings rather than using dx/length.
    constexpr float pi = 3.14159265358979323846f;
    const float degrees = static_cast<float>(m.angle) * 180.f / pi;
    const float radians = degrees * (pi / 180.f);
    float sine = std::sin(radians), cosine = std::cos(radians);
    if (std::abs(sine) <= 1.f / 65536) sine = 0;
    if (std::abs(cosine) <= 1.f / 65536) cosine = 0;
    const float x = static_cast<float>(m.x), y = static_cast<float>(m.y);
    const float major = static_cast<float>(m.major), minor = static_cast<float>(m.minor);
    return {{{{major, 0}, {0, minor}, {-major, 0}, {0, -minor}}},
            {{{major, minor}, {-major, minor}, {-major, -minor}, {major, -minor}}}, {cosine, sine, x, y}};
}
DotRows Fill(const Metrics& m, Size canvas) {
    auto geometry = LocalGeometry(m);
    const auto t = geometry.transform;
    for (auto* points : {&geometry.endpoints, &geometry.controls}) {
        for (auto& point : *points) {
            const auto p = point;
            point = {(p.x * t.cosine + p.y * -t.sine) + t.x, (p.x * t.sine + p.y * t.cosine) + t.y};
        }
    }
    return ScanV4OvalFill(geometry.endpoints, geometry.controls, canvas);
}
V4RasterRuns Stroke(const Metrics& m, unsigned width, Size canvas) {
    const auto geometry = LocalGeometry(m);
    return StrokeV4Oval(geometry.endpoints, geometry.controls, width, canvas, geometry.transform);
}
}
std::uint64_t V4EllipsePixels(const V4Figure& figure, Size canvas) {
    if (!figure.style.fill && !figure.style.stroke) return 0;
    const auto m = Measure(figure);
    if (m.minor < 0.5)
        return figure.style.stroke ? V4LinePixels(figure.points[0], figure.points[1], figure.style.stroke_width, canvas) : 0;
    std::uint64_t pixels = 0;
    if (figure.style.fill) {
        const auto rows = Fill(m, canvas);
        for (unsigned y = 0; y < canvas.height; ++y) pixels += static_cast<unsigned>(rows[y].second - rows[y].first);
    }
    if (figure.style.stroke) {
        const auto rows = Stroke(m, figure.style.stroke_width, canvas);
        for (unsigned y = 0; y < canvas.height; ++y)
            for (const auto run : rows[y]) pixels += static_cast<unsigned>(run.second - run.first);
    }
    return pixels;
}
void PaintV4Ellipse(Image& image, const V4Figure& figure, const std::vector<std::uint32_t>& colors) {
    if (!figure.style.fill && !figure.style.stroke) return;
    const auto m = Measure(figure);
    if (m.minor < 0.5) {
        if (figure.style.stroke)
            PaintV4Line(image, figure.points[0], figure.points[1], figure.style.stroke_width, colors[*figure.style.stroke]);
        return;
    }
    auto paint = [&](unsigned y, int left, int right, std::uint16_t ref) {
        const auto color = colors[ref];
        for (int x = left; x < right; ++x) {
            const auto offset = (static_cast<std::size_t>(y) * image.width + static_cast<unsigned>(x)) * 4;
            image.rgba[offset] = static_cast<std::uint8_t>(color >> 16);
            image.rgba[offset + 1] = static_cast<std::uint8_t>(color >> 8);
            image.rgba[offset + 2] = static_cast<std::uint8_t>(color);
            image.rgba[offset + 3] = static_cast<std::uint8_t>(color >> 24);
        }
    };
    if (figure.style.fill) {
        const auto rows = Fill(m, {image.width, image.height});
        for (unsigned y = 0; y < image.height; ++y) paint(y, rows[y].first, rows[y].second, *figure.style.fill);
    }
    if (figure.style.stroke) {
        const auto rows = Stroke(m, figure.style.stroke_width, {image.width, image.height});
        for (unsigned y = 0; y < image.height; ++y)
            for (const auto run : rows[y]) paint(y, run.first, run.second, *figure.style.stroke);
    }
}
}
