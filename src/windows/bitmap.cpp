#include "windows/bitmap.h"
#include "windows/com_boundary.h"
#include "rendering/scaling.h"

namespace mcoimg {
namespace {
struct BitmapOwner {
    HBITMAP value = nullptr;
    ~BitmapOwner() { if (value) DeleteObject(value); }
};
}
static HRESULT CreateBitmapCore(const Image& image, Size bounds, HBITMAP* bitmap, WTS_ALPHATYPE* alpha, bool exact) noexcept {
    if (bitmap) *bitmap = nullptr;
    if (alpha) *alpha = WTSAT_UNKNOWN;
    if (!bitmap || !alpha) return E_POINTER;
    return ComBoundary([&]() -> HRESULT {
        const auto scaled = exact ? ResizeNearestTo(image, bounds) : ScaleNearest(image, bounds);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = static_cast<LONG>(scaled.width);
        info.bmiHeader.biHeight = -static_cast<LONG>(scaled.height);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* output = nullptr;
        BitmapOwner owned;
        SetLastError(ERROR_SUCCESS);
        owned.value = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &output, nullptr, 0);
        if (!owned.value || !output) {
            const auto error = GetLastError();
            return error ? HRESULT_FROM_WIN32(error) : E_OUTOFMEMORY;
        }
        auto* bgra = static_cast<std::uint8_t*>(output);
        bool opaque = true;
        for (std::size_t p = 0; p < scaled.rgba.size(); p += 4) {
            const unsigned a = scaled.rgba[p + 3];
            bgra[p] = static_cast<std::uint8_t>((scaled.rgba[p + 2] * a + 127) / 255);
            bgra[p + 1] = static_cast<std::uint8_t>((scaled.rgba[p + 1] * a + 127) / 255);
            bgra[p + 2] = static_cast<std::uint8_t>((scaled.rgba[p] * a + 127) / 255);
            bgra[p + 3] = static_cast<std::uint8_t>(a);
            opaque = opaque && a == 255;
        }
        *alpha = opaque ? WTSAT_RGB : WTSAT_ARGB;
        *bitmap = owned.value; owned.value = nullptr;
        return S_OK;
    });
}
HRESULT CreateBgraBitmap(const Image& image, Size bounds, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept {
    return CreateBitmapCore(image, bounds, bitmap, alpha, false);
}
HRESULT CreateBgraBitmapExact(const Image& image, Size size, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept {
    return CreateBitmapCore(image, size, bitmap, alpha, true);
}
}
