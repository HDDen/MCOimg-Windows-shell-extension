#pragma once
#include <cstdint>
#include <vector>

namespace mcoimg {
inline constexpr std::uint32_t kMaximumCanvasSide = 256;
inline constexpr std::uint32_t kMaximumDisplaySide = 512;
inline constexpr std::uint32_t kMaximumPreviewSide = 4096;
inline constexpr std::uint64_t kBinInputLimit = 500;
inline constexpr std::uint64_t kImageInputLimit = 1'048'576;

struct Image {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint8_t format_version = 0;
    std::vector<std::uint8_t> rgba; // Straight RGBA, row-major, top-left origin.
};
struct Size { std::uint32_t width; std::uint32_t height; };
}
