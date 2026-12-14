#pragma once
#include "windows/memory_font.h"
#include "decoder/v4_document.h"

namespace mcoimg {
// Separate Shell representation; logical wire dimensions and canonical rendering
// stay unchanged. Raster cells retain nearest-neighbor sampling.
Image RenderV4Display(const V4Document& document, const NativeFont* font = nullptr);
}
