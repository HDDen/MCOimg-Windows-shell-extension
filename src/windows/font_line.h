#pragma once
#include "windows/memory_font.h"
#include <optional>

namespace mcoimg {
constexpr std::size_t kTextLineCanvasPixels = 256 * 256;
constexpr std::size_t kTextLineGlyphPixels = 4 * 1024 * 1024;
struct TextLineLimits {
    std::size_t canvas_pixels = kTextLineCanvasPixels;
    std::size_t glyph_pixels = kTextLineGlyphPixels;
};
struct TextLineLayout {
    std::optional<unsigned> width;
    unsigned align = 0; // 0 left, 1 center, 2 right, as in the v4 text model.
};
// First text subset: one fitting printable-ASCII line, left aligned,
// opaque black on transparent. Wrapping, other colors and scripts reject.
Image RenderBlackLatinLine(const NativeFont& font, const std::u16string& text,
                          unsigned font_size, Size canvas, int origin_x, int origin_y,
                          TextLineLimits limits = {});
// Same painting policy with bounded Latin/Cyrillic script itemization.
Image RenderBlackLtrLine(const NativeFont& font, const std::u16string& text,
                        unsigned font_size, Size canvas, int origin_x, int origin_y,
                        TextLineLimits limits = {}, TextLineLayout layout = {});
}
