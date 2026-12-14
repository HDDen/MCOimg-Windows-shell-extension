#pragma once
#include "windows/font_line.h"

namespace mcoimg {
constexpr std::size_t kTextParagraphLines = 64;
struct TextParagraphLimits {
    TextLineLimits painting;
    std::size_t lines = kTextParagraphLines;
    std::size_t glyphs = kNativeGlyphLimit;
    std::size_t panel_pixels = 2 * kTextLineCanvasPixels;
};
struct TextPanelPaint {
    std::optional<std::uint32_t> fill, background; // Opaque ARGB panel colors, independent of the glyph color.
    bool text = true;
    std::uint32_t color = 0xff000000u;
};
struct NativeLineMetrics {
    float width, left, baseline;
};
struct BlackTextParagraph {
    Image image;
    unsigned height;
    std::vector<NativeLineMetrics> lines;
};
constexpr std::size_t kTextSceneLayers = 64;
struct TextSceneLayer {
    std::u16string text;
    unsigned font_size = 16;
    int origin_x = 0, origin_y = 0;
    TextLineLayout layout;
    TextPanelPaint paint; // Per-layer background must be absent.
};
struct TextSceneLayerMetrics { unsigned height; std::vector<NativeLineMetrics> lines; };
struct TextScene { Image image; std::vector<TextSceneLayerMetrics> layers; };
// Paint in supplied order, sharing all paragraph budgets across layers.
// Background is painted once; straight RGBA conversion occurs once at the end.
TextScene RenderColorTextScene(const NativeFont& font, const std::vector<TextSceneLayer>& layers,
    Size canvas, std::optional<std::uint32_t> background = std::nullopt, TextParagraphLimits limits = {});
// Hard LF breaks only at this checkpoint; soft wrapping and CR/control text
// explicitly reject. Empty input has paragraph height but no line metrics.
BlackTextParagraph RenderBlackLtrParagraph(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y,
    TextParagraphLimits limits = {}, TextLineLayout layout = {});
// Automatic ASCII word wrapping; overlong words and nonstandard spaces reject.
BlackTextParagraph RenderBlackWordParagraph(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y,
    TextParagraphLimits limits = {}, TextLineLayout layout = {});
// Latin/Cyrillic word wrapping with indivisible shaped-cluster splitting.
// Oversized clusters retain natural width; only the output canvas clips paint.
// ASCII space runs are retained or trimmed according to paragraph boundaries.
// CRLF and TAB normalize in a copy; NUL and standalone CR retain their control glyphs.
BlackTextParagraph RenderBlackClusterParagraph(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y,
    TextParagraphLimits limits = {}, TextLineLayout layout = {});
// Text fill is the paragraph rectangle, stroke presence controls black glyphs.
// Color glyph rendering is a separate checkpoint; fill/background are opaque.
BlackTextParagraph RenderBlackTextPanel(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextPanelPaint paint,
    TextParagraphLimits limits = {}, TextLineLayout layout = {});
// Opaque source color through glyph coverage onto opaque or clear destinations.
// Working RGB is premultiplied; the returned image is straight RGBA.
BlackTextParagraph RenderColorTextPanel(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextPanelPaint paint,
    TextParagraphLimits limits = {}, TextLineLayout layout = {});
}
