#include "windows/v4_text_renderer.h"
#include "font_reference_cases.h"
#include <objbase.h>
#include <algorithm>
#include <iostream>
#include <set>

namespace {
using namespace font_reference;
template<class Function> void Reject(Function function) {
    bool rejected = false;
    try { function(); } catch (const mcoimg::DecodeError&) { rejected = true; }
    Check(rejected, "Invalid document/resource limit was accepted");
}
unsigned Compare(const mcoimg::NativeFont& font, const char* directory, const char* magic,
                 unsigned count, unsigned expected_matches) {
    Corpus corpus(std::filesystem::u8path(directory) / "cases.bin");
    Check(corpus.String(8) == magic && corpus.Integer(4) == count, "Unexpected frozen render corpus");
    unsigned matched = 0, failures = 0;
    std::set<std::string> names;
    for (unsigned index = 0; index < count; ++index) {
        const auto name_size = corpus.Integer(2);
        Check(name_size > 0 && name_size <= 256, "Invalid render fixture name");
        const auto name = corpus.String(name_size);
        Check(names.insert(name).second, "Duplicate render fixture name");
        const auto size = corpus.Integer(4);
        Check(size >= 3 && size <= 1048576, "Invalid render fixture input size");
        const auto input = corpus.Take(size);
        const auto width = corpus.Integer(2), height = corpus.Integer(2);
        Check(width == 256 && height == 128, "Unexpected render fixture canvas");
        std::vector<std::uint8_t> expected;
        expected.reserve(static_cast<std::size_t>(width) * height * 4);
        for (unsigned y = 0; y < height; ++y) {
            const auto runs = corpus.Integer(2);
            Check(runs > 0 && runs <= width, "Invalid render fixture row");
            unsigned x = 0, previous = 0;
            for (unsigned run = 0; run < runs; ++run) {
                const auto length = corpus.Integer(2), rgba = corpus.Integer(4);
                Check(length > 0 && length <= width - x && (!run || rgba != previous), "Invalid render fixture run");
                Check((rgba >> 24) != 0 || rgba == 0, "Noncanonical transparent fixture RGB");
                for (unsigned p = 0; p < length; ++p) for (unsigned c = 0; c < 4; ++c)
                    expected.push_back(static_cast<std::uint8_t>(rgba >> (8 * c)));
                x += length; previous = rgba;
            }
            Check(x == width, "Incomplete render fixture row");
        }
        // These 15 pre-existing records explicitly require host font fallback.
        if (name.rfind("fallback-", 0) == 0) continue;
        try {
            const auto document = mcoimg::ParseV4Document(input);
            const auto image = mcoimg::RenderV4WithText(document, font);
            Check(image.width == width && image.height == height && image.format_version == 4, "Rendered dimensions/version differ");
            Check(image.rgba.size() == expected.size(), "Rendered buffer size differs");
            if (image.rgba != expected) {
                const auto mismatch = std::mismatch(expected.begin(), expected.end(), image.rgba.begin());
                const auto offset = static_cast<std::size_t>(mismatch.first - expected.begin());
                if (failures < 32) std::cerr << name << " pixel=" << (offset / 4) % width << ',' << (offset / 4) / width
                          << " channel=" << offset % 4 << " expected=" << static_cast<unsigned>(*mismatch.first)
                          << " actual=" << static_cast<unsigned>(*mismatch.second) << '\n';
                throw std::runtime_error("Complete document RGBA differs (zero tolerance)");
            }
            ++matched;
        } catch (const std::exception& error) {
            if (failures < 32) std::cerr << name << ": " << error.what() << '\n';
            ++failures;
        }
    }
    Check(corpus.Done(), "Trailing render corpus bytes");
    std::cout << magic << ": matched=" << matched << " failures=" << failures << '\n';
    Check(failures == 0 && matched == expected_matches, "Full-document frozen corpus comparison failed");
    return matched;
}
void Limits(const mcoimg::NativeFont& font) {
    mcoimg::V4Document document{};
    document.header.size = {256, 128};
    document.header.profile = 0;
    document.header.mode = mcoimg::V4Mode::vector;
    mcoimg::V4Figure figure{mcoimg::V4FigureKind::text, {std::nullopt, std::uint16_t{1}, 1}, {{8, 8}}};
    figure.text = mcoimg::V4Text{96u, 16, 0, "A"};
    document.figures = {figure};
    const auto good = mcoimg::RenderV4WithText(document, font);
    Reject([&] { mcoimg::RenderV4(document); });
    Reject([&] { mcoimg::RenderV4WithText(document, font, 0); });
    auto limits = mcoimg::TextParagraphLimits{};
    limits.glyphs = 0;
    Reject([&] { mcoimg::RenderV4WithText(document, font, 16777216, limits); });
    document.figures.push_back(figure);
    limits = {}; limits.lines = 1;
    Reject([&] { mcoimg::RenderV4WithText(document, font, 16777216, limits); });
    limits = {}; limits.glyphs = 1;
    Reject([&] { mcoimg::RenderV4WithText(document, font, 16777216, limits); });
    limits = {}; limits.painting.glyph_pixels = 1;
    Reject([&] { mcoimg::RenderV4WithText(document, font, 16777216, limits); });
    document.figures.assign(mcoimg::kTextSceneLayers + 1, figure);
    Reject([&] { mcoimg::RenderV4WithText(document, font); });
    document.figures = {figure};
    document.figures[0].text->utf8 = std::string("\xc0\xaf", 2);
    Reject([&] { mcoimg::RenderV4WithText(document, font); });
    document.figures[0].text->utf8 = "\xd7\x90"; // Unsupported RTL requires explicit fallback policy.
    Reject([&] { mcoimg::RenderV4WithText(document, font); });
    document.figures = {figure};
    Check(mcoimg::RenderV4WithText(document, font).rgba == good.rgba, "Failure contaminated a later render");
    document.figures[0].points[0] = {0, 0};
    document.figures[0].style = {std::uint16_t{0}, std::nullopt, 1};
    document.figures[0].text = mcoimg::V4Text{8u, 16, 0, ""};
    limits = {}; limits.glyphs = 0; limits.lines = 0;
    limits.painting.glyph_pixels = 0; limits.panel_pixels = 160;
    const auto panel = mcoimg::RenderV4WithText(document, font, 160, limits);
    Check(panel.rgba[(1 * 256 + 1) * 4 + 3] == 255 && panel.rgba[3] == 0, "Empty panel fill/clipping differs");
    Reject([&] { mcoimg::RenderV4WithText(document, font, 159, limits); });
    limits.panel_pixels = 159;
    Reject([&] { mcoimg::RenderV4WithText(document, font, 160, limits); });
    document.figures[0].style = {};
    document.figures[0].text->utf8 = "\xd7\x90";
    const auto hidden = mcoimg::RenderV4WithText(document, font, 0, limits);
    Check(std::all_of(hidden.rgba.begin(), hidden.rgba.end(), [](auto byte) { return byte == 0; }), "Unpainted text changed pixels");
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        mcoimg::NativeFont font(Read(std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE), mcoimg::kFontResourceLimit));
        unsigned matched = 0;
        matched += Compare(font, MCOIMG_COMPOSITION_DIR, "MCOV4C01", 144, 144);
        matched += Compare(font, MCOIMG_GLYPH_REFERENCE_DIR, "MCOV4Y01", 947, 932);
        matched += Compare(font, MCOIMG_TEXT_EDGES_DIR, "MCOV4E01", 514, 514);
        Limits(font);
        Check(matched == 1590, "Incomplete full-document coverage");
        std::cout << "1590 complete documents match unchanged Dart; resource regressions passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize();
    return result;
}
