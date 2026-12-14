#include "rendering/v4_path.h"
#include "rendering/v4_polygon.h"
#include "rendering/v4_miter.h"

namespace mcoimg {
namespace {
template<class Emit> void Coverage(const V4Figure& figure, Size canvas, Emit emit) {
    if (!figure.style.fill && !figure.style.stroke) return;
    std::array<std::vector<V4RasterPoint>, 2> contours;
    contours[0].reserve(figure.points.size());
    for (const auto point : figure.points)
        contours[0].push_back({static_cast<float>(point.x) + 0.5f, static_cast<float>(point.y) + 0.5f});
    auto emit_rows = [&](const V4RasterRuns& rows, std::uint16_t color) {
        for (unsigned y = 0; y < canvas.height; ++y)
            for (const auto run : rows[y]) emit(y, run.first, run.second, color);
    };
    if (figure.style.fill) {
        // Fill closes the contour even when the stroke remains open.
        emit_rows(ScanV4WindingContours(contours, canvas, {262144, 1048576}), *figure.style.fill);
    }
    if (figure.style.stroke)
        emit_rows(StrokeV4Polyline(contours[0], figure.closed, figure.style.stroke_width, canvas), *figure.style.stroke);
}
}
std::uint64_t V4PathPixels(const V4Figure& figure, Size canvas) {
    std::uint64_t pixels = 0;
    Coverage(figure, canvas, [&](unsigned, int left, int right, std::uint16_t) {
        pixels += static_cast<unsigned>(right - left);
    });
    return pixels;
}
void PaintV4Path(Image& image, const V4Figure& figure, const std::vector<std::uint32_t>& colors) {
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
