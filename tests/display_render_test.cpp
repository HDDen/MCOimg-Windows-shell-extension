#include "windows/display_renderer.h"
#include "windows/v4_text_renderer.h"
#include "rendering/scaling.h"
#include "decoder/v3_palette.h"
#include "scaled_reference.h"
#include <algorithm>
#include <iostream>

int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) return 1;
    int result = 0;
    try {
        using font_reference::Check;
        mcoimg::NativeFont font(font_reference::Read(std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE), mcoimg::kFontResourceLimit));
        const auto records = scaled_reference::Read(MCOIMG_SCALED_DIR);
        unsigned matched_rasters = 0, detailed = 0;
        for (const auto& record : records) {
            const auto document = mcoimg::ParseV4Document(record.input);
            const bool raster = record.name.rfind("raster-512", 0) == 0 || record.name.rfind("raster-128", 0) == 0 || record.name.rfind("raster-211", 0) == 0;
            const auto base = mcoimg::RenderV4Display(document, raster ? nullptr : &font);
            Check(base.width == 512 && base.height == 384 && base.format_version == 4, "Display base dimensions differ");
            // The frozen record already specifies the final rounded size.
            // Match the Shell's exact resize, rather than fitting it again.
            const auto image = mcoimg::ResizeNearestTo(base, {record.expected.width, record.expected.height});
            Check(image.width == record.expected.width && image.height == record.expected.height, "Display reduction dimensions differ");
            if (raster) {
                Check(image.rgba == record.expected.rgba, "Nearest raster display differs from frozen Dart pixels");
                ++matched_rasters;
            } else {
                std::size_t changed = 0;
                for (std::size_t p = 0; p < image.rgba.size(); p += 4)
                    if (!std::equal(image.rgba.begin() + p, image.rgba.begin() + p + 4, record.expected.rgba.begin() + p)) ++changed;
                std::cout << "diagnostic " << record.name << " differingPixels=" << changed << '\n';
            }
            if (record.name == "text-512x384" || record.name == "vectors-512x384" || record.name == "emoji-512x384") {
                Check(scaled_reference::SubcellDetail(base.rgba.data(), base.width, base.height), "Display is still an enlarged logical bitmap");
                ++detailed;
            }
            if (record.name == "emoji-512x384") {
                bool colored = false;
                for (std::size_t p = 0; p < base.rgba.size(); p += 4)
                    colored |= base.rgba[p] != base.rgba[p + 1] || base.rgba[p + 1] != base.rgba[p + 2];
                Check(colored, "Scaled emoji lost its colors");
            }
        }
        Check(matched_rasters == 3 && detailed == 3, "Incomplete scaled coverage");
        auto transparent = mcoimg::ParseV4Document(records.front().input);
        transparent.header.background.reset(); transparent.figures[0].raster->transparent = std::uint16_t{2};
        const auto cleared = mcoimg::RenderV4Display(transparent);
        Check(cleared.rgba[3] == 0 && cleared.rgba[(32 * 4) + 3] == 255, "Raster transparency/cell placement differs");
        auto invalid = transparent;
        invalid.figures[0].points.clear();
        bool rejected = false;
        try { mcoimg::RenderV4Display(invalid); } catch (const mcoimg::DecodeError&) { rejected = true; }
        Check(rejected, "Invalid display points accepted");
        auto ordered = mcoimg::ParseV4Document(records[9].input);
        ordered.figures.push_back({mcoimg::V4FigureKind::rectangle,
            {std::uint16_t{3}, std::nullopt, 1}, {{0, 0}, {32, 24}, {32, 0}}});
        const auto covered = mcoimg::RenderV4Display(ordered, &font);
        const auto color = mcoimg::V3Palette(ordered.header.profile)[3];
        const auto center = (static_cast<std::size_t>(covered.height / 2) * covered.width + covered.width / 2) * 4;
        Check(covered.rgba[center] == static_cast<std::uint8_t>(color >> 16) && covered.rgba[center + 1] == static_cast<std::uint8_t>(color >> 8) &&
              covered.rgba[center + 2] == static_cast<std::uint8_t>(color) && covered.rgba[center + 3] == 255, "Display layer order differs");
        std::cout << "21 scaled cases: exact raster samples, text/vector detail, emoji and transparency passed. Non-raster pixel reports are diagnostic, not exact conformance.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize(); return result;
}
