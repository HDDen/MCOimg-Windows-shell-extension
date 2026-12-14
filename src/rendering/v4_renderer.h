#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
// Optional platform text adapter. Prepare runs during document preflight and
// returns panel pixel work; Paint consumes the remaining glyph-mask budget.
// All painting uses one private premultiplied surface; Finish converts once.
class V4TextPainter {
public:
    virtual ~V4TextPainter() = default;
    virtual std::uint64_t Prepare(const V4Figure& figure, const V4Header& header) = 0;
    virtual void Paint(Image& image, const V4Figure& figure, std::uint64_t& remaining) = 0;
    virtual void Finish(Image& image) = 0;
};
// Background, raster and vector figures at canvas size. Text requires an adapter;
// absent/unsupported text rejects the entire document. Never returns partial output.
Image RenderV4(const V4Document& document, std::uint64_t pixel_budget = 16777216,
               V4TextPainter* text = nullptr);
}
