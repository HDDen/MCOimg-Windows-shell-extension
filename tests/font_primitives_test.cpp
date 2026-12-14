#include "windows/memory_font.h"
#include "decoder/bit_reader.h"
#include <objbase.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
template<class Function> void Reject(Function action, bool unsupported = false) {
    try { action(); }
    catch (const mcoimg::UnsupportedDecode&) { Check(unsupported, "Invalid primitive classified as unsupported"); return; }
    catch (const mcoimg::DecodeError&) { Check(!unsupported, "Unsupported primitive classified as damaged"); return; }
    throw std::runtime_error("Invalid/unsupported font primitive accepted");
}
std::vector<std::uint8_t> ReadFont() {
    const auto path = std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE);
    const auto size = std::filesystem::file_size(path);
    Check(size == 876576 && size <= mcoimg::kFontResourceLimit, "Pinned font size differs");
    std::ifstream input(path, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    Check(input.gcount() == static_cast<std::streamsize>(size) && input.peek() == std::char_traits<char>::eof(), "Cannot read pinned font");
    return bytes;
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        mcoimg::NativeFont font(ReadFont());
        // Literal baselines from accepted, unchanged Dart layout records.
        const auto small_strut = font.TextStrut(1), normal_strut = font.TextStrut(16);
        if (normal_strut.baseline != 15.812318801879883f)
            std::cerr << std::setprecision(17) << "Size-16 expected metric baseline=" << 15.812318801879883f
                      << " actual=" << normal_strut.baseline << " height=" << normal_strut.line_height << '\n';
        Check(small_strut.line_height == 2 && small_strut.baseline == 1.3632698059082031f,
              "Size-1 strut differs from frozen Dart baseline");
        Check(normal_strut.line_height == 20 && normal_strut.baseline == 15.812318801879883f,
              "Size-16 strut differs from frozen Dart baseline");
        Check(small_strut.paint_baseline == 1 && normal_strut.paint_baseline == 16,
              "Text-blob placement no longer rounds internal strut ascent");
        Reject([&] { font.TextStrut(0); });
        Reject([&] { font.TextStrut(257); });
        // The accepted font-1..font-46 Dart layout records each contain this
        // single-line width, exactly scaled. Raw hmtx summation differs (11141).
        for (unsigned size = 1; size <= 46; ++size) {
            const auto run = font.ShapeLatin(u"AgjpWQ 09", static_cast<float>(size));
            Check(run.glyphs.size() == 9 && run.clusters.size() == 9, "Unexpected dense glyph/cluster count");
            float width = 0;
            for (const auto glyph : run.glyphs) width += glyph.advance;
            const auto expected = 5.38916015625f * static_cast<float>(size);
            if (width != expected) {
                std::cerr << "font-" << size << " expected width=" << expected << " actual=" << width << '\n';
                throw std::runtime_error("DirectWrite shaped width differs from frozen Dart line");
            }
        }
        Check(font.ShapeLatin(u"", 16, 0).glyphs.empty(), "Empty shaping allocates glyphs");
        const auto single = font.ShapeLatin(u"A", 16);
        Check(single.glyphs.size() == 1 && single.glyphs[0].glyph == font.GlyphFor(0x41) &&
              single.glyphs[0].advance == 1413.f * 16 / 2048, "Single glyph design advance changed");
        Reject([&] { font.ShapeLatin(u"A", 0); });
        Reject([&] { font.ShapeLatin(u"A", std::numeric_limits<float>::quiet_NaN()); });
        Reject([&] { font.ShapeLatin(u"A", 16, 0); });
        Reject([&] { font.ShapeLatin(u"AgjpWQ 09", 16, 1); });
        Reject([&] { font.ShapeLatin(u"A", 16, mcoimg::kNativeGlyphLimit + 1); });
        Reject([&] { font.ShapeLatin(u"\n", 16); }, true);
        Reject([&] { font.ShapeLatin(u"\u0410", 16); }, true);
        Reject([&] { font.ShapeLatin(std::u16string(4097, u'A'), 16); }, true);
        const auto glyph = font.GlyphFor(0x41);
        const auto mask = font.RasterizeGlyph(glyph, 32, 0.5f, 0.5f);
        Check(mask.width > 0 && mask.height > 0 && mask.alpha.size() == static_cast<std::size_t>(mask.width) * mask.height,
              "Grayscale glyph dimensions differ from coverage size");
        Check(std::any_of(mask.alpha.begin(), mask.alpha.end(), [](auto alpha) { return alpha > 0 && alpha < 255; }),
              "Grayscale primitive lost fractional coverage");
        const auto shifted = font.RasterizeGlyph(glyph, 32, 1.5f, 1.5f);
        Check(shifted.left == mask.left + 1 && shifted.top == mask.top + 1 && shifted.width == mask.width &&
              shifted.height == mask.height && shifted.alpha == mask.alpha, "Integer glyph translation changed its coverage");
        Check(font.RasterizeGlyph(font.GlyphFor(0x20), 32, 0, 0).alpha.empty(), "Space paints visible glyph coverage");
        Reject([&] { font.RasterizeGlyph(glyph, 32, 0, 0, {false, true, 0}); });
        Reject([&] { font.RasterizeGlyph(glyph, 32, 0, 0, {false, true, mcoimg::kGlyphMaskLimit + 1}); });
        Reject([&] { font.RasterizeGlyph(65535, 32, 0, 0); });
        Reject([&] { font.RasterizeGlyph(glyph, 257, 0, 0); });
        Reject([&] { font.RasterizeGlyph(glyph, 32, std::numeric_limits<float>::infinity(), 0); });
        std::cout << "46 frozen single-line widths and bounded grayscale primitives checked. Glyph RGBA/layout parity remains pending.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize(); return result;
}
