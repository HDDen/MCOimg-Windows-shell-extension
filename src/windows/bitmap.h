#pragma once
#include "decoder/image.h"
#include <windows.h>
#include <thumbcache.h>

namespace mcoimg {
// Nearest scaling, top-down 32-bit premultiplied BGRA DIB. On success the caller
// owns the HBITMAP and must DeleteObject it. Failure clears both output values.
HRESULT CreateBgraBitmap(const Image& image, Size bounds, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept;
HRESULT CreateBgraBitmapExact(const Image& image, Size size, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept;
}
