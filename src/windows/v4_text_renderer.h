#pragma once
#include "rendering/v4_renderer.h"
#include "windows/font_paragraph.h"

namespace mcoimg {
// Render with the caller's isolated, pinned font; no font discovery or fallback.
// Shared document limits cover text layers, glyphs, lines, masks and panel fills.
Image RenderV4WithText(const V4Document& document, const NativeFont& font,
                       std::uint64_t pixel_budget = 16777216, TextParagraphLimits limits = {});
}
