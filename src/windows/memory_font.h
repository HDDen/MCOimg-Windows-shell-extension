#pragma once
#include "decoder/image.h"
#include <windows.h>
#undef GetGlyphIndices
#include <dwrite.h>
#include <wrl/client.h>
#include <memory>
#include <string>

namespace mcoimg {
constexpr std::size_t kFontResourceLimit = 4 * 1024 * 1024;
// The stream owns its immutable bytes; fragments borrow that storage until release.
Microsoft::WRL::ComPtr<IDWriteFontFileStream> MakeFontStream(
    std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::size_t limit = kFontResourceLimit);
struct NativeFontMetrics {
    unsigned units_per_em, ascent, descent, cap_height, glyphs;
    int line_gap;
};
struct NativeGlyphPlacement {
    std::uint16_t glyph;
    float advance, advance_offset, ascender_offset;
};
struct NativeShapedRun {
    std::vector<NativeGlyphPlacement> glyphs;
    std::vector<std::uint16_t> clusters;
};
constexpr std::size_t kNativeGlyphLimit = 16384;
constexpr std::size_t kGlyphMaskLimit = 262144;
struct NativeGlyphMask {
    int left = 0, top = 0;
    unsigned width = 0, height = 0;
    std::vector<std::uint8_t> alpha;
};
struct NativeGlyphOptions {
    bool grid_fit = false, symmetric = true;
    std::size_t pixel_budget = kGlyphMaskLimit;
};
struct NativeTextStrut {
    unsigned line_height;
    // Reported line metric and actual text-blob placement differ in SkParagraph.
    float baseline;
    float paint_baseline;
    float descent;
};
// Private in-memory DirectWrite resource, with an isolated factory and no system registration.
class NativeFont {
public:
    explicit NativeFont(std::vector<std::uint8_t> bytes, std::size_t limit = kFontResourceLimit);
    ~NativeFont();
    NativeFont(const NativeFont&) = delete;
    NativeFont& operator=(const NativeFont&) = delete;
    NativeFontMetrics Metrics() const;
    std::uint16_t GlyphFor(std::uint32_t scalar) const;
    unsigned AdvanceFor(std::uint16_t glyph) const;
    NativeTextStrut TextStrut(unsigned font_size) const;
    // Prototype single-script printable ASCII. Other text explicitly rejects.
    NativeShapedRun ShapeLatin(const std::u16string& text, float font_size,
                               std::size_t glyph_budget = kNativeGlyphLimit) const;
    // Bounded LTR Latin/Cyrillic itemization, including inherited combining marks.
    // NUL/standalone CR retain their control glyphs/advances; other controls, bidi scripts,
    // supplementary characters and font fallback reject.
    NativeShapedRun ShapeLtr(const std::u16string& text, float font_size,
                            std::size_t glyph_budget = kNativeGlyphLimit) const;
    // UTF-16 boundaries via Windows ICU; shaping clusters stay atomic.
    std::vector<std::uint8_t> LineBreaks(const std::u16string& text) const;
    // Raw grayscale coverage; color blending/gamma and placement policy are separate.
    NativeGlyphMask RasterizeGlyph(std::uint16_t glyph, float font_size, float x, float y,
                                   NativeGlyphOptions options = {}) const;
private:
    friend class EmojiTextPlan;
    friend class DisplayPainter;
    struct State;
    std::unique_ptr<State> state_;
};
}
