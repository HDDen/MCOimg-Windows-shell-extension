#include "windows/font_line.h"
#include "font_reference_cases.h"
#include <objbase.h>
#include <iostream>

namespace {
using font_reference::Check;
template<class Function> void Reject(Function action, bool unsupported = false) {
    try { action(); }
    catch (const mcoimg::UnsupportedDecode&) { Check(unsupported, "Invalid line classified as unsupported"); return; }
    catch (const mcoimg::DecodeError&) { Check(!unsupported, "Unsupported line classified as damaged"); return; }
    throw std::runtime_error("Invalid/unsupported text line accepted");
}
void CompareCrop(const mcoimg::Image& original, const mcoimg::Image& cropped, unsigned dx, unsigned dy) {
    for (unsigned y = 0; y < cropped.height; ++y) for (unsigned x = 0; x < cropped.width; ++x) {
        for (unsigned channel = 0; channel < 4; ++channel) {
            const auto actual = cropped.rgba[(static_cast<std::size_t>(y) * cropped.width + x) * 4 + channel];
            const auto expected = x + dx < original.width && y + dy < original.height
                ? original.rgba[(static_cast<std::size_t>(y + dy) * original.width + x + dx) * 4 + channel] : std::uint8_t{0};
            Check(actual == expected, "Integer translation/clipping changed line coverage");
        }
    }
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        mcoimg::NativeFont font(font_reference::Read(std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE), mcoimg::kFontResourceLimit));
        const auto cases = font_reference::Inputs(std::filesystem::u8path(MCOIMG_GLYPH_REFERENCE_DIR), font);
        for (const auto& item : cases) {
            const auto image = mcoimg::RenderBlackLatinLine(font, u"AgjpWQ 09", item.font_size, {256, 128}, 8, 0);
            Check(image.width == 256 && image.height == 128 && image.format_version == 4 &&
                  image.rgba.size() == item.alpha.size() * 4, "Rendered line dimensions/version differ");
            Check(item.strut.baseline == item.expected_baseline && item.strut.line_height == item.expected_height,
                  "Native line metrics differ from frozen layout");
            for (std::size_t p = 0; p < item.alpha.size(); ++p) {
                if (image.rgba[4 * p] || image.rgba[4 * p + 1] || image.rgba[4 * p + 2] || image.rgba[4 * p + 3] != item.alpha[p]) {
                    std::cerr << "font-" << item.font_size << " first differing RGBA pixel " << p % 256 << ',' << p / 256
                              << " expected alpha=" << static_cast<unsigned>(item.alpha[p])
                              << " actual=" << static_cast<unsigned>(image.rgba[4 * p + 3]) << '\n';
                    throw std::runtime_error("Native line differs from unchanged Dart RGBA reference (zero tolerance)");
                }
            }
        }
        const auto original = mcoimg::RenderBlackLatinLine(font, u"A", 16, {64, 64}, 8, 8);
        const auto translated = mcoimg::RenderBlackLatinLine(font, u"A", 16, {64, 64}, 7, 7);
        CompareCrop(original, translated, 1, 1);
        const auto clipped = mcoimg::RenderBlackLatinLine(font, u"A", 16, {64, 64}, -8, -8);
        CompareCrop(original, clipped, 16, 16);
        const auto empty = mcoimg::RenderBlackLatinLine(font, u"", 16, {64, 64}, 0, 0, {4096, 0});
        Check(std::all_of(empty.rgba.begin(), empty.rgba.end(), [](auto value) { return !value; }), "Empty text paints coverage");
        Reject([&] { mcoimg::RenderBlackLatinLine(font, u"A", 16, {64, 64}, 0, 0, {4095, mcoimg::kTextLineGlyphPixels}); });
        Reject([&] { mcoimg::RenderBlackLatinLine(font, u"A", 16, {64, 64}, 0, 0, {4096, 1}); });
        Reject([&] { mcoimg::RenderBlackLatinLine(font, u"A", 16, {64, 64}, 0, 0, {mcoimg::kTextLineCanvasPixels + 1, 0}); });
        Reject([&] { mcoimg::RenderBlackLatinLine(font, u"A", 16, {64, 64}, 0, 0, {4096, mcoimg::kTextLineGlyphPixels + 1}); });
        Reject([&] { mcoimg::RenderBlackLatinLine(font, u"A", 0, {64, 64}, 0, 0); });
        Reject([&] { mcoimg::RenderBlackLatinLine(font, u"A", 16, {257, 64}, 0, 0); });
        Reject([&] { mcoimg::RenderBlackLatinLine(font, u"A", 16, {64, 64}, -17, 0); });
        Reject([&] { mcoimg::RenderBlackLatinLine(font, std::u16string(50, u'A'), 16, {64, 64}, 0, 0); }, true);
        Reject([&] { mcoimg::RenderBlackLatinLine(font, u"\u0410", 16, {64, 64}, 0, 0); }, true);
        std::cout << "46 frozen full-RGBA lines, layout metrics, translation/clipping and resource rejection checked. Full V4 text remains pending.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize(); return result;
}
