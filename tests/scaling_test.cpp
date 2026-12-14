#include "rendering/scaling.h"
#include <iostream>
#include <stdexcept>

void Check(bool value) { if (!value) throw std::runtime_error("Scaling regression"); }
int main() {
    try {
        const mcoimg::Image source{2, 1, 3, {255, 0, 0, 255, 0, 0, 255, 128}};
        const auto result = mcoimg::ScaleNearest(source, {6, 6});
        Check(result.width == 6 && result.height == 3 && result.format_version == 3);
        for (unsigned y = 0; y < 3; ++y) for (unsigned x = 0; x < 6; ++x) {
            for (unsigned c = 0; c < 4; ++c)
                Check(result.rgba[(y * 6 + x) * 4 + c] == source.rgba[(x / 3) * 4 + c]);
        }
        const auto down = mcoimg::FitSize({256, 128}, {16, 16});
        Check(down.width == 16 && down.height == 8);
        bool rejected = false;
        try { mcoimg::ScaleNearest(source, {0, 1}); }
        catch (const std::invalid_argument&) { rejected = true; }
        Check(rejected);
        rejected = false;
        try { mcoimg::ScaleNearest({2, 2, 4, {}}, {32, 32}); }
        catch (const std::invalid_argument&) { rejected = true; }
        Check(rejected);
        rejected = false;
        try { mcoimg::ScaleNearest(source, {0xffffffffu, 1}); }
        catch (const std::invalid_argument&) { rejected = true; }
        Check(rejected);
        // A 17x16 logical canvas fits in 10x10 as 10x9. Its cached
        // 510x480 surface must not be fitted again as 9x9.
        const auto logical_fit = mcoimg::FitSize({17, 16}, {10, 10});
        Check(logical_fit.width == 10 && logical_fit.height == 9);
        const auto display_fit = mcoimg::FitDisplaySize({17, 16}, {32, 32});
        Check(display_fit.width == 32 && display_fit.height == 30);
        mcoimg::Image surface{510, 480, 4, std::vector<std::uint8_t>(510 * 480 * 4)};
        for (unsigned y = 0; y < 480; ++y) for (unsigned x = 0; x < 510; ++x) {
            const auto p = (static_cast<std::size_t>(y) * 510 + x) * 4;
            surface.rgba[p + (x < 255 ? 0 : 2)] = 255; surface.rgba[p + 3] = 255;
        }
        const auto exact = mcoimg::ResizeNearestTo(surface, logical_fit);
        Check(exact.width == 10 && exact.height == 9 && exact.rgba[0] == 255 && exact.rgba[5 * 4 + 2] == 255);
        rejected = false;
        try { mcoimg::FitSize({513, 1}, {10, 10}); }
        catch (const std::invalid_argument&) { rejected = true; }
        Check(rejected);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
