#include "rendering/v4_axis_line.h"
#include <algorithm>

namespace mcoimg {
namespace {
struct Bounds { int left, top, right, bottom; };
Bounds Coverage(V4Point start, V4Point end, unsigned width, Size canvas) {
    if (width < 1 || width > 256 || canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid axis line dimensions");
    if (start.x != end.x && start.y != end.y) throw UnsupportedDecode("Oblique line rendering not implemented yet");
    if (start.x < -32 || start.x > 287 || start.y < -32 || start.y > 287 ||
        end.x < -32 || end.x > 287 || end.y < -32 || end.y > 287)
        throw DecodeError("Invalid axis line coordinates");
    // Pixel centers are p+0.5. Square caps extend both endpoints by width/2.
    // The resulting axis-aligned rectangle rounds half-pixel edges upward.
    const auto low = static_cast<int>((width + 1) / 2), high = static_cast<int>(width / 2);
    Bounds result{
        std::clamp(std::min(start.x, end.x) + 1 - low, 0, static_cast<int>(canvas.width)),
        std::clamp(std::min(start.y, end.y) + 1 - low, 0, static_cast<int>(canvas.height)),
        std::clamp(std::max(start.x, end.x) + 1 + high, 0, static_cast<int>(canvas.width)),
        std::clamp(std::max(start.y, end.y) + 1 + high, 0, static_cast<int>(canvas.height))};
    return result;
}
}
std::uint64_t V4AxisLinePixels(V4Point start, V4Point end, unsigned width, Size canvas) {
    const auto bounds = Coverage(start, end, width, canvas);
    return static_cast<std::uint64_t>(bounds.right - bounds.left) * static_cast<unsigned>(bounds.bottom - bounds.top);
}
void PaintV4AxisLine(Image& image, V4Point start, V4Point end, unsigned width, std::uint32_t argb) {
    const auto bounds = Coverage(start, end, width, {image.width, image.height});
    for (int y = bounds.top; y < bounds.bottom; ++y) {
        for (int x = bounds.left; x < bounds.right; ++x) {
            const auto offset = (static_cast<std::size_t>(y) * image.width + static_cast<unsigned>(x)) * 4;
            image.rgba[offset] = static_cast<std::uint8_t>(argb >> 16);
            image.rgba[offset + 1] = static_cast<std::uint8_t>(argb >> 8);
            image.rgba[offset + 2] = static_cast<std::uint8_t>(argb);
            image.rgba[offset + 3] = static_cast<std::uint8_t>(argb >> 24);
        }
    }
}
}
