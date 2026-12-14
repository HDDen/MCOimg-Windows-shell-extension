#include "windows/memory_font_internal.h"
#include "decoder/bit_reader.h"
#include <cmath>

namespace mcoimg {
NativeGlyphMask NativeFont::RasterizeGlyph(std::uint16_t glyph, float font_size, float x, float y, NativeGlyphOptions options) const {
    if (glyph >= state_->face->GetGlyphCount() || !std::isfinite(font_size) || font_size < 1 || font_size > 256 ||
        !std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 4096 || std::abs(y) > 4096 || options.pixel_budget > kGlyphMaskLimit)
        throw DecodeError("Invalid glyph raster parameters/budget");
    const UINT16 index = glyph;
    const FLOAT advance = 0;
    const DWRITE_GLYPH_OFFSET offset{};
    const DWRITE_GLYPH_RUN run{state_->face.Get(), font_size, 1, &index, &advance, &offset, FALSE, 0};
    const DWRITE_MATRIX transform{1, 0, 0, 1, x, y};
    Microsoft::WRL::ComPtr<IDWriteGlyphRunAnalysis> analysis;
    auto hr = state_->factory2->CreateGlyphRunAnalysis(&run, &transform,
        options.symmetric ? DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC : DWRITE_RENDERING_MODE_NATURAL,
        DWRITE_MEASURING_MODE_NATURAL, options.grid_fit ? DWRITE_GRID_FIT_MODE_ENABLED : DWRITE_GRID_FIT_MODE_DISABLED,
        DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE, 0, 0, analysis.GetAddressOf());
    if (FAILED(hr)) throw DecodeError("Cannot analyze grayscale glyph");
    RECT bounds{};
    hr = analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_ALIASED_1x1, &bounds);
    if (FAILED(hr)) throw DecodeError("Cannot measure grayscale glyph mask");
    const auto width = static_cast<std::int64_t>(bounds.right) - bounds.left;
    const auto height = static_cast<std::int64_t>(bounds.bottom) - bounds.top;
    if (width < 0 || height < 0 || width > 1024 || height > 1024 ||
        static_cast<std::uint64_t>(width * height) > options.pixel_budget) throw DecodeError("Glyph mask pixel budget exceeded");
    NativeGlyphMask result{static_cast<int>(bounds.left), static_cast<int>(bounds.top), static_cast<unsigned>(width), static_cast<unsigned>(height), {}};
    if (!width || !height) return result;
    result.alpha.resize(static_cast<std::size_t>(width * height));
    hr = analysis->CreateAlphaTexture(DWRITE_TEXTURE_ALIASED_1x1, &bounds, result.alpha.data(), static_cast<UINT32>(result.alpha.size()));
    if (FAILED(hr)) throw DecodeError("Cannot create grayscale glyph mask");
    return result;
}
}
