#include "windows/bitmap.h"
#include "gdi_bitmap_view.h"
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
struct Bitmap {
    HBITMAP value = nullptr;
    ~Bitmap() { if (value) DeleteObject(value); }
};
DIBSECTION Section(HBITMAP bitmap) {
    DIBSECTION section{};
    Check(GetObjectW(bitmap, static_cast<int>(sizeof(section)), &section) == static_cast<int>(sizeof(section)), "Not a DIB section");
    Check(section.dsBm.bmBits != nullptr && section.dsBm.bmBitsPixel == 32 && section.dsBm.bmPlanes == 1,
          "Bitmap is not a 32-bit DIB");
    return section;
}
}
int main() {
    try {
        const mcoimg::Image source{2, 2, 4, {200, 100, 50, 128, 10, 20, 30, 255,
                                           255, 255, 255, 0, 1, 2, 3, 1}};
        const std::vector<std::uint8_t> expected{25, 50, 100, 128, 30, 20, 10, 255,
                                                0, 0, 0, 0, 0, 0, 0, 1};
        Bitmap bitmap;
        WTS_ALPHATYPE alpha = WTSAT_UNKNOWN;
        Check(mcoimg::CreateBgraBitmap(source, {2, 2}, &bitmap.value, &alpha) == S_OK && alpha == WTSAT_ARGB,
              "Transparent bitmap creation failed");
        auto section = Section(bitmap.value);
        Check(section.dsBm.bmWidth == 2 && section.dsBm.bmHeight == 2 && section.dsBm.bmWidthBytes == 8,
              "Native bitmap dimensions/stride differ");
        Check(std::equal(expected.begin(), expected.end(), static_cast<const std::uint8_t*>(section.dsBm.bmBits)),
              "BGRA premultiplication or row orientation differs");
        {
            bitmap_test::View view(bitmap.value);
            Check(view.Pixel(0, 0) == RGB(100, 50, 25) && view.Pixel(1, 0) == RGB(10, 20, 30) &&
                  view.Pixel(0, 1) == RGB(0, 0, 0), "GDI sees vertically reversed thumbnail rows");
        }
        // Same raw rows in a deliberately bottom-up DIB must appear reversed.
        // This control ensures the coordinate check detects an orientation bug.
        Bitmap reversed;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = 2; info.bmiHeader.biHeight = 2;
        info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* reversed_pixels = nullptr;
        reversed.value = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &reversed_pixels, nullptr, 0);
        Check(reversed.value && reversed_pixels, "Cannot create bottom-up orientation control");
        std::copy(expected.begin(), expected.end(), static_cast<std::uint8_t*>(reversed_pixels));
        {
            bitmap_test::View view(reversed.value);
            Check(view.Pixel(0, 0) == RGB(0, 0, 0) && view.Pixel(0, 1) == RGB(100, 50, 25),
                  "Orientation control does not distinguish top-down and bottom-up");
        }
        Bitmap scaled;
        Check(mcoimg::CreateBgraBitmap(source, {5, 6}, &scaled.value, &alpha) == S_OK, "Integer bitmap scaling failed");
        section = Section(scaled.value);
        Check(section.dsBm.bmWidth == 4 && section.dsBm.bmHeight == 4, "Integer scale/aspect was lost");
        const auto* pixels = static_cast<const std::uint8_t*>(section.dsBm.bmBits);
        for (unsigned y = 0; y < 4; ++y) for (unsigned x = 0; x < 4; ++x) for (unsigned c = 0; c < 4; ++c)
            Check(pixels[(y * 4 + x) * 4 + c] == expected[((y / 2) * 2 + x / 2) * 4 + c], "Nearest bitmap pixels differ");
        Bitmap downscaled;
        Check(mcoimg::CreateBgraBitmap(source, {1, 1}, &downscaled.value, &alpha) == S_OK, "Bitmap downscale failed");
        section = Section(downscaled.value);
        Check(section.dsBm.bmWidth == 1 && section.dsBm.bmHeight == 1 &&
              std::equal(expected.begin(), expected.begin() + 4, static_cast<const std::uint8_t*>(section.dsBm.bmBits)),
              "Downscale changed nearest sample");
        const mcoimg::Image opaque{2, 1, 3, {12, 34, 56, 255, 90, 80, 70, 255}};
        Bitmap rgb;
        Check(mcoimg::CreateBgraBitmap(opaque, {3, 3}, &rgb.value, &alpha) == S_OK && alpha == WTSAT_RGB,
              "Opaque alpha classification differs");
        section = Section(rgb.value);
        Check(section.dsBm.bmWidth == 2 && section.dsBm.bmHeight == 1, "Non-square aspect differs");
        HBITMAP output = reinterpret_cast<HBITMAP>(static_cast<UINT_PTR>(1));
        alpha = WTSAT_RGB;
        Check(mcoimg::CreateBgraBitmap(source, {2, 2}, nullptr, &alpha) == E_POINTER && alpha == WTSAT_UNKNOWN,
              "Missing bitmap output was not cleared/rejected");
        Check(mcoimg::CreateBgraBitmap(source, {2, 2}, &output, nullptr) == E_POINTER && output == nullptr,
              "Missing alpha output was not cleared/rejected");
        for (const auto bounds : {mcoimg::Size{0, 1}, mcoimg::Size{1, 0}, mcoimg::Size{4097, 1},
                                  mcoimg::Size{1, (std::numeric_limits<std::uint32_t>::max)()}}) {
            output = reinterpret_cast<HBITMAP>(static_cast<UINT_PTR>(1)); alpha = WTSAT_RGB;
            Check(mcoimg::CreateBgraBitmap(source, bounds, &output, &alpha) == E_INVALIDARG &&
                  output == nullptr && alpha == WTSAT_UNKNOWN, "Invalid bitmap bounds escaped outputs");
        }
        auto damaged = source; damaged.rgba.pop_back();
        Check(mcoimg::CreateBgraBitmap(damaged, {2, 2}, &output, &alpha) == E_INVALIDARG && !output,
              "Short source buffer accepted");
        damaged = source; damaged.width = 257;
        Check(mcoimg::CreateBgraBitmap(damaged, {2, 2}, &output, &alpha) == E_INVALIDARG && !output,
              "Invalid source dimensions accepted");
        {
            const mcoimg::Image surface{510, 480, 4, std::vector<std::uint8_t>(510 * 480 * 4)};
            HBITMAP exact = nullptr; WTS_ALPHATYPE exact_alpha;
            Check(mcoimg::CreateBgraBitmapExact(surface, {10, 9}, &exact, &exact_alpha) == S_OK, "Exact display bitmap failed");
            BITMAP details{};
            const auto read = GetObjectW(exact, sizeof(details), &details); DeleteObject(exact);
            Check(read == sizeof(details) && details.bmWidth == 10 && details.bmHeight == 9, "Rounded display fit was fitted twice");
        }
        std::cout << "Top-down BGRA, exact alpha, nearest sizing and failure ownership passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
