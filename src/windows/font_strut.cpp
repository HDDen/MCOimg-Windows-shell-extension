// Half-leading arithmetic follows SkParagraph ParagraphImpl.cpp (Skia BSD-3),
// with the application's unchanged Inter strut parameters.
#include "windows/memory_font.h"
#include "decoder/bit_reader.h"
#include <cmath>

namespace mcoimg {
NativeTextStrut NativeFont::TextStrut(unsigned font_size) const {
    if (font_size < 1 || font_size > 256) throw DecodeError("Invalid text strut size");
    const auto metrics = Metrics();
    if (!metrics.units_per_em) throw DecodeError("Invalid text strut font units");
    constexpr double scale = 0.727 / (0.969 - 0.241);
    const double strut_size = font_size * scale;
    const auto line_height = static_cast<unsigned>(std::ceil(font_size * (0.727 + 2 * 0.241)));
    const float size = static_cast<float>(strut_size);
    const float height = static_cast<float>(line_height / strut_size);
    const float units = static_cast<float>(metrics.units_per_em);
    const float ascent = -size * static_cast<float>(metrics.ascent) / units;
    const float descent = size * static_cast<float>(metrics.descent) / units;
    const float occupied = descent - ascent;
    float flexible = height * size - occupied;
    flexible /= 2;
    const float strut_ascent = ascent - flexible;
    const float strut_descent = descent + flexible;
    // InternalLineMetrics::height rounds the double-precision difference.
    // TextLine::getMetrics reports height - descent, not -ascent: the two
    // expressions need not be bit-equal after rounding the line height.
    const float rounded_height = static_cast<float>(std::round(static_cast<double>(strut_descent) - strut_ascent));
    const float metric_baseline = rounded_height - strut_descent;
    // TextLine::buildTextBlob instead rounds the internal baseline before
    // the caller's fractional canvas origin is applied (no baseline shift).
    const float paint_baseline = static_cast<float>(std::floor(static_cast<double>(-strut_ascent) + 0.5));
    return {static_cast<unsigned>(rounded_height), metric_baseline, paint_baseline, strut_descent};
}
}
