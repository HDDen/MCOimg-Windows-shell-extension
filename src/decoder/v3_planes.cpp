#include "decoder/v3_planes.h"

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) {
    if (!valid) throw DecodeError(message);
}
std::uint64_t ShortRun(BitReader& r, unsigned remaining) {
    if (r.ReadBits(1) == 0) return 1;
    Require(remaining >= 2, "Bitplane short run exceeds remaining pixels");
    if (r.ReadBits(1) == 0) return 2;
    Require(remaining >= 3, "Bitplane short run exceeds remaining pixels");
    if (r.ReadBits(1) == 0) return 3;
    Require(remaining >= 4, "Bitplane short run exceeds remaining pixels");
    return r.ReadRangeCompactV3(remaining - 4) + 4;
}
}

std::vector<std::uint16_t> DecodeAdaptivePlanes(
    BitReader& r, unsigned pixel_count, const std::vector<std::uint16_t>& palette) {
    Require(pixel_count != 0 && pixel_count <= 256 * 256 && !palette.empty() && palette.size() <= 512,
            "Invalid bitplane dimensions/palette");
    unsigned bits = 0;
    for (auto value = palette.size() - 1; value != 0; value >>= 1) ++bits;
    std::vector<std::uint16_t> pixels(pixel_count, 0);
    for (unsigned bit = 0; bit < bits; ++bit) {
        const auto mask = static_cast<std::uint16_t>(1u << bit);
        const auto set = [&](std::size_t position) {
            pixels[position] = static_cast<std::uint16_t>(pixels[position] | mask);
        };
        if (r.ReadBits(1) == 0) {
            for (unsigned i = 0; i < pixel_count; ++i) {
                if (r.ReadBits(1) != 0) set(i);
            }
            continue;
        }
        const bool legacy_run = r.ReadBits(1) == 0;
        const bool short_run = !legacy_run && r.ReadBits(1) == 0;
        if (legacy_run || short_run) {
            auto value = r.ReadBits(1);
            unsigned position = 0;
            while (position < pixel_count) {
                const auto remaining = pixel_count - position;
                const auto length = short_run ? ShortRun(r, remaining) : r.ReadRangeCompactV3(remaining - 1) + 1;
                Require(length != 0 && length <= remaining, "Bitplane RLE exceeds pixel count");
                if (value != 0) {
                    for (std::uint64_t i = 0; i < length; ++i) set(position + static_cast<std::size_t>(i));
                }
                position += static_cast<unsigned>(length);
                value ^= 1;
            }
            continue;
        }
        const auto mode = r.ReadBits(2);
        if (mode == 1 || mode == 3) {
            for (unsigned i = 0; i < pixel_count; ++i) set(i);
        }
        if (mode < 2) continue;
        const auto count = r.ReadRangeCompactV3(pixel_count - 1) + 1;
        Require(count <= pixel_count, "Sparse bitplane count exceeds pixel count");
        std::int64_t previous = -1;
        for (std::uint64_t i = 0; i < count; ++i) {
            const auto remaining = count - i - 1;
            const auto max_gap = static_cast<std::int64_t>(pixel_count) - previous -
                                 static_cast<std::int64_t>(remaining) - 2;
            Require(max_gap >= 0, "Invalid sparse bitplane residual");
            const auto gap = r.ReadRangeCompactV3(static_cast<unsigned>(max_gap));
            const auto position = previous + static_cast<std::int64_t>(gap) + 1;
            Require(position > previous && position < pixel_count, "Sparse bitplane position out of range");
            const auto index = static_cast<std::size_t>(position);
            if (mode == 3) pixels[index] = static_cast<std::uint16_t>(pixels[index] & ~mask);
            else set(index);
            previous = position;
        }
    }
    for (auto& pixel : pixels) {
        Require(pixel < palette.size(), "Adaptive bitplane color index out of range");
        pixel = palette[pixel];
    }
    return pixels;
}
}
