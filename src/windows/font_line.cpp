#include "windows/font_line.h"
#include "windows/font_line_internal.h"
#include "windows/font_color.h"
#include "decoder/bit_reader.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace mcoimg {
namespace {
// SkMaskGamma black-source correcting LUT, sRGB and quantized contrast 0.5.
// Skia BSD-3; provenance in third_party/skia. No fixture-derived entries.
const std::array<std::uint8_t, 256>& BlackCoverage() {
    static const auto table = [] {
        std::array<std::uint8_t, 256> values{};
        constexpr float contrast = 128.f / 255.f;
        for (unsigned i = 0; i < values.size(); ++i) {
            const float raw = static_cast<float>(i) / 255.f;
            const float alpha = raw + ((1.f - raw) * contrast * raw);
            const float linear_out = 1.f - alpha;
            const float out = linear_out <= 0.0031308f ? linear_out * 12.92f
                : 1.055f * std::pow(linear_out, 1.f / 2.4f) - 0.055f;
            const float corrected = (out - 1.f) / -1.f;
            values[i] = static_cast<std::uint8_t>(std::clamp(std::floor(255.f * corrected + 0.5f), 0.f, 255.f));
        }
        return values;
    }();
    return table;
}
}
namespace font_detail {
unsigned ValidateCanvas(Size canvas, int origin_x, int origin_y, TextLineLimits limits, TextLineLayout layout) {
    if (!canvas.width || !canvas.height || canvas.width > 256 || canvas.height > 256 ||
        origin_x < -16 || origin_y < -16 || origin_x > static_cast<int>(canvas.width) + 15 ||
        origin_y > static_cast<int>(canvas.height) + 15 ||
        layout.align > 2 || (layout.width && (!*layout.width || *layout.width > canvas.width)) ||
        limits.canvas_pixels > kTextLineCanvasPixels || limits.glyph_pixels > kTextLineGlyphPixels ||
        static_cast<std::size_t>(canvas.width) * canvas.height > limits.canvas_pixels)
        throw DecodeError("Invalid text line canvas/origin/budget");
    return layout.width.value_or(static_cast<unsigned>(std::clamp(static_cast<int>(canvas.width) - origin_x, 1, static_cast<int>(canvas.width))));
}
float LineShift(float width, unsigned available, unsigned align) {
    if (width > static_cast<float>(available)) throw UnsupportedDecode("Text line requires wrapping");
    // TextLine::format shifts a fitting line before glyph position quantization.
    const float delta = static_cast<float>(available) - width;
    return align == 1 ? delta / 2 : align == 2 ? delta : 0;
}
void PaintRun(const NativeFont& font, const NativeShapedRun& run, unsigned font_size,
              int origin_x, float baseline_y, float shift, TextLineLimits limits, std::size_t& work, Image& image,
              bool composite_rgb, std::uint32_t color) {
    if (work > limits.glyph_pixels) throw DecodeError("Text glyph-mask work budget exceeded");
    const bool colored = color != 0xff000000u;
    const auto& coverage = colored ? ColorCoverage(color) : BlackCoverage();
    const unsigned channels[] = {(color >> 16) & 255, (color >> 8) & 255, color & 255};
    float cursor = 0;
    for (const auto& glyph : run.glyphs) {
        const float x = std::floor((((static_cast<float>(origin_x) + 0.5f + shift) + cursor) + glyph.advance_offset + 0.125f) * 4) / 4;
        const float y = std::floor((baseline_y - glyph.ascender_offset) + 0.5f);
        const auto mask = font.RasterizeGlyph(glyph.glyph, static_cast<float>(font_size), x, y,
                                            {true, true, std::min(kGlyphMaskLimit, limits.glyph_pixels - work)});
        work += mask.alpha.size();
        for (unsigned row = 0; row < mask.height; ++row) {
            const int py = mask.top + static_cast<int>(row);
            if (py < 0 || py >= static_cast<int>(image.height)) continue;
            for (unsigned column = 0; column < mask.width; ++column) {
                const int px = mask.left + static_cast<int>(column);
                if (px < 0 || px >= static_cast<int>(image.width)) continue;
                const unsigned alpha = coverage[mask.alpha[static_cast<std::size_t>(row) * mask.width + column]];
                const auto offset = (static_cast<std::size_t>(py) * image.width + static_cast<unsigned>(px)) * 4;
                if (colored) {
                    if (!alpha) continue;
                    for (unsigned c = 0; c < 3; ++c)
                        image.rgba[offset + c] = static_cast<std::uint8_t>((channels[c] * alpha + image.rgba[offset + c] * (255 - alpha) + 127) / 255);
                } else if (composite_rgb) for (unsigned c = 0; c < 3; ++c)
                    image.rgba[offset + c] = static_cast<std::uint8_t>((image.rgba[offset + c] * (255 - alpha) + 127) / 255);
                auto& destination = image.rgba[offset + 3];
                destination = static_cast<std::uint8_t>(alpha + (destination * (255 - alpha) + 127) / 255);
            }
        }
        cursor += glyph.advance;
    }
}
}
namespace {
Image RenderBlackLine(const NativeFont& font, const std::u16string& text,
                      unsigned font_size, Size canvas, int origin_x, int origin_y, TextLineLimits limits, bool ascii, TextLineLayout layout) {
    const auto available = font_detail::ValidateCanvas(canvas, origin_x, origin_y, limits, layout);
    if (text.find(u'\r') != std::u16string::npos) throw UnsupportedDecode("Standalone CR requires paragraph control handling");
    if (layout.align && !text.empty() && (text.back() == u' ' || text.back() == u'\u00a0'))
        throw UnsupportedDecode("Aligned trailing whitespace requires paragraph layout");
    const auto strut = font.TextStrut(font_size);
    const auto run = ascii ? font.ShapeLatin(text, static_cast<float>(font_size)) : font.ShapeLtr(text, static_cast<float>(font_size));
    float width = 0;
    for (const auto& glyph : run.glyphs) width += glyph.advance;
    const float shift = font_detail::LineShift(width, available, layout.align);
    Image image{canvas.width, canvas.height, 4, std::vector<std::uint8_t>(static_cast<std::size_t>(canvas.width) * canvas.height * 4)};
    std::size_t work = 0;
    font_detail::PaintRun(font, run, font_size, origin_x, static_cast<float>(origin_y) + 0.5f + strut.paint_baseline, shift, limits, work, image);
    return image;
}
}
Image RenderBlackLatinLine(const NativeFont& font, const std::u16string& text,
                          unsigned font_size, Size canvas, int origin_x, int origin_y, TextLineLimits limits) {
    return RenderBlackLine(font, text, font_size, canvas, origin_x, origin_y, limits, true, {});
}
Image RenderBlackLtrLine(const NativeFont& font, const std::u16string& text,
                        unsigned font_size, Size canvas, int origin_x, int origin_y, TextLineLimits limits, TextLineLayout layout) {
    return RenderBlackLine(font, text, font_size, canvas, origin_x, origin_y, limits, false, layout);
}
}
