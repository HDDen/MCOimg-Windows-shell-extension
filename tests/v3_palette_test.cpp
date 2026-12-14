#include "decoder/v3_decoder.h"
#include "decoder/v3_palette.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {
void Check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}
template<class Function> void Reject(Function action) {
    bool rejected = false;
    try { action(); } catch (const mcoimg::DecodeError&) { rejected = true; }
    Check(rejected, "Invalid palette input accepted");
}
std::vector<std::uint8_t> Read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    Check(file.is_open(), "Missing validated palette reference; run the documented palette capture first");
    Check(std::filesystem::file_size(path) <= mcoimg::kImageInputLimit, "Oversize palette fixture");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
}
int main() {
    try {
        const unsigned counts[]{2, 4, 8, 16, 32, 64, 16, 32, 8, 8, 16, 32, 64, 128, 256, 512};
        const std::filesystem::path root(MCOIMG_PALETTE_REFERENCE_DIR);
        for (unsigned profile = 0; profile < 16; ++profile) {
            const auto stem = "profile_" + std::to_string(profile);
            const auto wire = Read(root / (stem + ".mcoimg"));
            const auto expected = Read(root / (stem + ".rgba"));
            const auto image = mcoimg::DecodeV3(wire);
            Check(image.width == (counts[profile] > 256u ? 256u : counts[profile]) &&
                  image.height == (counts[profile] > 256u ? 2u : 1u), "Palette corpus geometry mismatch");
            Check(expected.size() == counts[profile] * 4 && image.rgba == expected,
                  "Palette colors differ from Dart-validated RGBA");
            Check(image.format_version == 3, "Wrong palette fixture version");
            auto truncated = wire;
            truncated.pop_back();
            Reject([&] { mcoimg::DecodeV3(truncated); });
            auto trailing = wire;
            trailing.push_back(0);
            Reject([&] { mcoimg::DecodeV3(trailing); });
        }

        // Literal wires: the first non-white dynamic8 reference maps to global
        // color 83, not global color 1. Dynamic direct-row bodies have no
        // grayscale residual selector.
        const auto dynamic_planes = mcoimg::DecodeV3({0x13, 0, 9, 0, 10, 0xef, 0x1c});
        Check(dynamic_planes.rgba == std::vector<std::uint8_t>{141, 141, 141, 255}, "Dynamic direct-plane mapping");
        const auto dynamic_rows = mcoimg::DecodeV3({0x13, 0, 9, 0, 12, 0x25});
        Check(dynamic_rows.rgba == dynamic_planes.rgba, "Dynamic row body consumed a grayscale residual flag");
        const auto gray_planes = mcoimg::DecodeV3({0x13, 0, 6, 0, 10, 0xef, 0x9c, 0x03});
        Check(gray_planes.rgba == std::vector<std::uint8_t>{238, 238, 238, 255}, "grayscale16 direct planes");
        const auto solid = mcoimg::DecodeV3({0x13, 0, 15, 0, 0xdf, 0x0f});
        Check(solid.rgba == std::vector<std::uint8_t>{47, 0, 100, 255}, "Solid color contextual high bits");
        const auto transparent = mcoimg::DecodeV3({0x13, 0, 0x8f, 0, 0xdf, 0xff, 0x1f});
        Check(transparent.rgba == std::vector<std::uint8_t>(4, 0), "Dynamic transparent reference/high bits");
        const auto white = mcoimg::DecodeV3({0x13, 0, 0x4f, 0, 0xc0});
        Check(white.rgba == std::vector<std::uint8_t>(4, 255), "Implicit Global512 white consumed high bits");
        Reject([] { mcoimg::DecodeV3({0x13, 0, 1, 0, 10, 0xef, 0x1c}); }); // direct codec on a master profile

        const auto local = [](const std::vector<std::uint8_t>& wire, unsigned bits, unsigned size) {
            mcoimg::BitReader reader(wire);
            const auto colors = mcoimg::ReadV3LocalPalette(reader, bits, size);
            reader.FinishV3();
            return colors;
        };
        Check(local({0x80, 0xff}, 9, 512) == std::vector<std::uint16_t>{511}, "Large-profile flat palette");
        Check(local({0x7f, 0x01, 0x08, 0x01}, 9, 512) == std::vector<std::uint16_t>({2, 1}),
              "Ordered bank descriptor reordered colors");
        Reject([&] { local({0x03, 0x00}, 7, 128); }); // flat length 129 exceeds profile128
        Reject([&] { local({0x3f, 0x00}, 9, 512); }); // empty bank mask
        Reject([&] { local({0xbf, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 9, 512); }); // selected bank with no colors
        Reject([&] { local({0x07}, 3, 8); }); // bank descriptor requires Global512
        Reject([&] { local({0x7f, 0x01, 0x08, 0x02}, 9, 512); }); // duplicate ordered colors
        Reject([&] { local({0x7f, 0xc1, 0x00}, 9, 512); }); // multi-bank form with only one bank
        Reject([&] { local({0x7f, 0xc1, 0x01, 0x80, 0x00}, 9, 512); }); // unused selected bank
        std::cout << "Compared every color in all 16 Dart-validated profile references.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
