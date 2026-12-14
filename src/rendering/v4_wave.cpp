#include "rendering/v4_wave.h"
#include "rendering/v4_dot_scan.h"
#include "rendering/v4_quad_stroke.h"
#include <cmath>

namespace mcoimg {
namespace {
template<class Emit> void Coverage(const V4Figure& figure, Size canvas, Emit emit) {
    const auto a = figure.points[0], b = figure.points[1];
    // The painter returns before constructing a path for coincident endpoints,
    // including stroked/closed waves. This differs from a zero-length line.
    if (a.x == b.x && a.y == b.y) return;
    if (!figure.style.fill && !figure.style.stroke) return;
    const double ax = a.x + 0.5, ay = a.y + 0.5, bx = b.x + 0.5, by = b.y + 0.5;
    const double dx = bx - ax, dy = by - ay, length = std::sqrt(dx * dx + dy * dy);
    const double depth = figure.depth * 2.0;
    // Dart constructs the control point in double precision; Path stores floats.
    const V4RasterPoint control{static_cast<float>((ax + bx) / 2 + (-dy / length) * depth),
                                static_cast<float>((ay + by) / 2 + (dx / length) * depth)};
    const std::array<V4RasterPoint, 3> quad{{{static_cast<float>(ax), static_cast<float>(ay)}, control,
                                           {static_cast<float>(bx), static_cast<float>(by)}}};
    if (figure.style.fill) {
        const auto rows = ScanV4QuadraticFill(quad, canvas);
        for (unsigned y = 0; y < canvas.height; ++y) emit(y, rows[y].first, rows[y].second, *figure.style.fill);
    }
    if (figure.style.stroke) {
        const auto rows = figure.closed ? StrokeV4ClosedQuadratic(quad, figure.style.stroke_width, canvas) :
                                          StrokeV4OpenQuadratic(quad, figure.style.stroke_width, canvas);
        for (unsigned y = 0; y < canvas.height; ++y)
            for (const auto run : rows[y]) emit(y, run.first, run.second, *figure.style.stroke);
    }
}
}
std::uint64_t V4WavePixels(const V4Figure& figure, Size canvas) {
    std::uint64_t pixels = 0;
    Coverage(figure, canvas, [&](unsigned, int left, int right, std::uint16_t) {
        pixels += static_cast<unsigned>(right - left);
    });
    return pixels;
}
void PaintV4Wave(Image& image, const V4Figure& figure, const std::vector<std::uint32_t>& colors) {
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
