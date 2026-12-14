#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace font_audit {
// Diagnostic-only specialization of SkMaskGamma's correcting LUT for a black
// source and inferred white destination. Skia BSD-3; see third_party/skia.
// Policies come from named Skia defaults/build flags, never fitted pixels.
constexpr unsigned kCoveragePolicies = 5;
inline const char* CoverageName(unsigned policy) {
    const char* names[] = {"raw", "contrast-only", "srgb", "srgb-contrast", "fixed-gamma"};
    return names[policy];
}
inline std::array<std::uint8_t, 256> Coverage(unsigned policy) {
    std::array<std::uint8_t, 256> table{};
    const float contrast = policy == 1 || policy == 3 ? 128.f / 255.f : 0.f;
    // SkScalerContextRec stores gamma as truncated 2.6 fixed point.
    constexpr float fixed_gamma = 89.f / 64.f;
    for (unsigned i = 0; i < table.size(); ++i) {
        if (policy == 0) { table[i] = static_cast<std::uint8_t>(i); continue; }
        const float raw = static_cast<float>(i) / 255.f;
        const float alpha = raw + ((1.f - raw) * contrast * raw);
        const float linear_out = 1.f - alpha;
        float out = linear_out;
        if (policy == 2 || policy == 3)
            out = linear_out <= 0.0031308f ? linear_out * 12.92f
                : 1.055f * std::pow(linear_out, 1.f / 2.4f) - 0.055f;
        else if (policy == 4) out = std::pow(linear_out, 1.f / fixed_gamma);
        const float corrected = (out - 1.f) / -1.f;
        table[i] = static_cast<std::uint8_t>(std::clamp(std::floor(255.f * corrected + 0.5f), 0.f, 255.f));
    }
    return table;
}
}
