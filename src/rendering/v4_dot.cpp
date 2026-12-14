#include "rendering/v4_dot.h"
#include "rendering/v4_dot_scan.h"

namespace mcoimg {
std::uint64_t V4DotPixels(V4Point origin, unsigned diameter, Size canvas) {
    const auto rows = ScanV4Dot(origin, diameter, canvas);
    std::uint64_t pixels = 0;
    for (unsigned y = 0; y < canvas.height; ++y) {
        pixels += static_cast<unsigned>(rows[y].second - rows[y].first);
    }
    return pixels;
}
void PaintV4Dot(Image& image, V4Point origin, unsigned diameter, std::uint32_t argb) {
    const auto rows = ScanV4Dot(origin, diameter, {image.width, image.height});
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
