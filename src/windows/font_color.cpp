#include "windows/font_color.h"
#include "decoder/bit_reader.h"
#include <algorithm>
#include <cmath>

namespace mcoimg::font_detail {
namespace {
// Bounded specialization of SkMaskGamma / SkScalerContext's A8 policy.
// Skia BSD-3; see third_party/skia. No fixture-derived table entries.
unsigned Canonical(unsigned value) {
    const unsigned base = value & 0xe0u;
    return base | (base >> 3) | (base >> 6);
}
float Linear(float value) {
    return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}
float Srgb(float value) {
    return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.f / 2.4f) - 0.055f;
}
}
const std::array<std::uint8_t, 256>& ColorCoverage(std::uint32_t argb) {
    static const auto tables = [] {
        std::array<std::array<std::uint8_t, 256>, 8> result{};
        for (unsigned bucket = 0; bucket < result.size(); ++bucket) {
            const float src = static_cast<float>(Canonical(bucket << 5)) / 255.f;
            const float dst = 1.f - src;
            const float linear_src = Linear(src), linear_dst = Linear(dst);
            const float contrast = (128.f / 255.f) * linear_dst;
            for (unsigned i = 0; i < 256; ++i) {
                const float raw = static_cast<float>(i) / 255.f;
                const float alpha = raw + ((1.f - raw) * contrast * raw);
                const float out = Srgb(linear_src * alpha + (1.f - alpha) * linear_dst);
                const float corrected = (out - dst) / (src - dst);
                result[bucket][i] = static_cast<std::uint8_t>(std::clamp(std::floor(255.f * corrected + 0.5f), 0.f, 255.f));
            }
        }
        return result;
    }();
    // MakeRec canonicalizes paint RGB before PreprocessRec computes A8 luma.
    const unsigned r = Canonical((argb >> 16) & 255), g = Canonical((argb >> 8) & 255), b = Canonical(argb & 255);
    const unsigned luminance = (54 * r + 183 * g + 19 * b) >> 8;
    return tables[luminance >> 5];
}
void StraightenTextPixels(Image& image) {
    if (!image.width || !image.height || image.width > 256 || image.height > 256 ||
        image.rgba.size() != static_cast<std::size_t>(image.width) * image.height * 4)
        throw DecodeError("Invalid text pixel buffer");
    for (std::size_t p = 0; p < image.rgba.size(); p += 4) {
        const unsigned alpha = image.rgba[p + 3];
        if (alpha == 255) continue;
        if (!alpha) {
            image.rgba[p] = image.rgba[p + 1] = image.rgba[p + 2] = 0;
            continue;
        }
        // SkRasterPipeline load_8888 -> unpremul -> store_8888. Keep float
        // operation order, then round to nearest even without changing fenv.
        const float normalized_alpha = static_cast<float>(alpha) * (1.f / 255.f);
        const float scale = 1.f / normalized_alpha;
        for (unsigned c = 0; c < 3; ++c) {
            if (image.rgba[p + c] > alpha) throw DecodeError("Invalid premultiplied text component");
            const float normalized = static_cast<float>(image.rgba[p + c]) * (1.f / 255.f);
            const float straight = normalized * scale;
            const float value = std::clamp(straight * 255.f, 0.f, 255.f);
            const float base = std::floor(value), fraction = value - base;
            unsigned rounded = static_cast<unsigned>(base);
            if (fraction > 0.5f || (fraction == 0.5f && (rounded & 1u))) ++rounded;
            image.rgba[p + c] = static_cast<std::uint8_t>(rounded);
        }
    }
}
}
