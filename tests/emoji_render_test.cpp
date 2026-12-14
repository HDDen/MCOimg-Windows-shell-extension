#include "windows/v4_text_renderer.h"
#include "font_reference_cases.h"
#include "decoder/v3_palette.h"
#include <objbase.h>
#include <iostream>
#include <algorithm>

namespace {
using namespace font_reference;
template<class Action> void Reject(Action action) {
    bool rejected = false;
    try { action(); } catch (const mcoimg::DecodeError&) { rejected = true; }
    Check(rejected, "Emoji resource limit did not reject");
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) return 1;
    int result = 0;
    try {
        mcoimg::NativeFont font(Read(std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE), mcoimg::kFontResourceLimit));
        Corpus corpus(std::filesystem::u8path(MCOIMG_EMOJI_DIR) / "cases.bin");
        Check(corpus.String(8) == "MCOV4C01" && corpus.Integer(4) == 18, "Invalid desktop emoji reference");
        std::size_t changed_pixels = 0;
        mcoimg::V4Document first;
        for (unsigned record = 0; record < 18; ++record) {
            const auto name = corpus.String(corpus.Integer(2));
            const auto input = corpus.Take(corpus.Integer(4));
            const auto width = corpus.Integer(2), height = corpus.Integer(2);
            Check(width == 256 && height == 128, "Invalid emoji canvas");
            std::vector<std::uint8_t> expected;
            for (unsigned y = 0; y < height; ++y) {
                const auto runs = corpus.Integer(2);
                Check(runs > 0 && runs <= width, "Invalid emoji row runs");
                unsigned x = 0;
                for (unsigned run = 0; run < runs; ++run) {
                    const auto length = corpus.Integer(2), rgba = corpus.Integer(4);
                    Check(length && length <= width - x, "Invalid emoji row length");
                    for (unsigned pixel = 0; pixel < length; ++pixel)
                        for (unsigned c = 0; c < 4; ++c) expected.push_back(static_cast<std::uint8_t>(rgba >> (c * 8)));
                    x += length;
                }
                Check(x == width, "Incomplete emoji row");
            }
            const auto document = mcoimg::ParseV4Document(input);
            Check(document.figures.size() == 3, "Emoji reference lost a layer");
            if (!record) first = document;
            const auto image = mcoimg::RenderV4WithText(document, font);
            Check(image.rgba.size() == expected.size(), "Emoji output size differs");
            bool color = false, expected_color = false, visible = false;
            for (std::size_t p = 0; p < 54 * width * 4; p += 4) {
                visible |= image.rgba[p + 3] != 0;
                color |= image.rgba[p + 3] && (image.rgba[p] != image.rgba[p + 1] || image.rgba[p + 1] != image.rgba[p + 2]);
                expected_color |= expected[p + 3] && (expected[p] != expected[p + 1] || expected[p + 1] != expected[p + 2]);
                if (!std::equal(image.rgba.begin() + p, image.rgba.begin() + p + 4, expected.begin() + p)) ++changed_pixels;
            }
            Check(visible && (!expected_color || color), (name + ": emoji pixels missing or lost color").c_str());
            // Compare the surviving link/Inter layers against the established
            // native path, independent of host emoji font/rasterizer revisions.
            auto controls = document;
            controls.figures.erase(controls.figures.begin());
            const auto control_image = mcoimg::RenderV4WithText(controls, font);
            const auto lower = static_cast<std::size_t>(54 * width * 4);
            Check(std::equal(image.rgba.begin() + lower, image.rgba.end(), control_image.rgba.begin() + lower),
                  "Emoji path changed link/control layers");
            Check(std::any_of(image.rgba.begin() + lower, image.rgba.end(), [](auto c) { return c != 0; }), "Link/control layers disappeared");
        }
        Check(corpus.Done(), "Trailing emoji reference bytes");
        for (unsigned kind = 0; kind < 4; ++kind) {
            auto limits = mcoimg::TextParagraphLimits{};
            if (kind == 0) limits.glyphs = 0;
            if (kind == 1) limits.lines = 0;
            if (kind == 2) limits.painting.glyph_pixels = 0;
            if (kind == 3) limits.lines = 2;
            Reject([&] { mcoimg::RenderV4WithText(first, font, 16777216, limits); });
        }
        Reject([&] { mcoimg::RenderV4WithText(first, font, 0); });
        // Later geometry must cover emoji, preserving the original drawing order.
        auto covered = first;
        // Rectangle storage is first corner, opposite corner, adjacent corner.
        covered.figures.push_back({mcoimg::V4FigureKind::rectangle,
            {std::uint16_t{0}, std::nullopt, 1}, {{0, 0}, {96, 54}, {96, 0}}});
        auto rectangle_only = covered;
        rectangle_only.figures = {covered.figures.back()};
        const auto rectangle_image = mcoimg::RenderV4(rectangle_only);
        const auto covered_image = mcoimg::RenderV4WithText(covered, font);
        const auto cover_color = mcoimg::V3Palette(covered.header.profile)[0];
        const auto p = (16 * covered_image.width + 16) * 4;
        Check(rectangle_image.rgba[p + 3] == 255, "Test rectangle does not contain the coverage probe");
        Check(covered_image.rgba[p] == static_cast<std::uint8_t>(cover_color >> 16) &&
              covered_image.rgba[p + 1] == static_cast<std::uint8_t>(cover_color >> 8) &&
              covered_image.rgba[p + 2] == static_cast<std::uint8_t>(cover_color) && covered_image.rgba[p + 3] == 255,
              "Later geometry did not cover emoji pixels");
        std::cout << "18 emoji scenes: color output, preserved other layers and resource guards passed\n"
                  << "Diagnostic only: host emoji differingPixels=" << changed_pixels
                  << " (not an exact emoji pixel-conformance assertion; Inter goldens remain zero tolerance)\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize();
    return result;
}
