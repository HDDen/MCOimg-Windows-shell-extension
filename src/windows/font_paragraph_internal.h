#pragma once
#include "windows/font_paragraph.h"

namespace mcoimg::font_detail {
struct TextWork { std::size_t glyphs = 0, lines = 0, panels = 0, masks = 0; };
struct PreparedTextRun { NativeShapedRun run; float shift, baseline_y; };
struct PreparedTextLayer {
    BlackTextParagraph paragraph;
    std::vector<PreparedTextRun> runs;
    unsigned font_size;
    int origin_x, left, top, right, bottom;
    TextPanelPaint paint;
    TextWork work;
};
// Layout/shaping and all non-mask budgets are checked without an image allocation.
PreparedTextLayer PrepareTextLayer(const NativeFont& font, const TextSceneLayer& layer,
                                  Size canvas, TextParagraphLimits limits);
// The caller owns a private premultiplied surface and finalizes it only once.
void PaintPreparedTextLayer(const NativeFont& font, const PreparedTextLayer& layer,
                           Image& image, TextLineLimits limits, std::size_t& mask_work);
}
