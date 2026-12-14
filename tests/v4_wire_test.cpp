#include "decoder/v4_wire.h"
#include "decoder/v3_palette.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
void Check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}
template<class Function> void Reject(Function action) {
    bool rejected = false;
    try { action(); } catch (const mcoimg::DecodeError&) { rejected = true; }
    Check(rejected, "Invalid v4 wire accepted");
}
std::string Prefix(unsigned value) {
    const auto text = std::to_string(value);
    return std::string(4 - text.size(), '0') + text;
}
void HeaderCase(unsigned index, const char* profile_name, unsigned profile, bool mixed,
                unsigned width, unsigned height, bool transparent) {
    const auto mode = mixed ? "mixed" : "vector";
    const auto name = Prefix(index) + "-v4-" + profile_name + "-" + mode + "-" + std::to_string(index) + ".bin";
    const auto path = std::filesystem::path(MCOIMG_REFERENCE_DIR) / name;
    std::ifstream file(path, std::ios::binary);
    Check(file.is_open(), "Missing frozen v4 seed");
    Check(std::filesystem::file_size(path) <= mcoimg::kImageInputLimit, "Oversize v4 seed");
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    Check(bytes.size() >= 3 && bytes[0] == 0x14, "Wrong frozen v4 version");
    mcoimg::BitReader reader(bytes.data() + 2, bytes.size() - 2);
    const auto header = mcoimg::ReadV4Header(reader);
    Check(header.profile == profile && header.size.width == width && header.size.height == height,
          "V4 frozen preamble mismatch");
    Check(header.mode == (mixed ? mcoimg::V4Mode::mixed : mcoimg::V4Mode::vector), "V4 mode mismatch");
    Check(header.background.has_value() != transparent, "V4 background presence mismatch");
    if (header.background) Check(*header.background == 0, "V4 seed white background mismatch");
    const auto colors = mcoimg::V3Palette(profile);
    Check(header.initial_stroke < colors.size() && colors[header.initial_stroke] == 0xff000000u,
          "V4 default stroke is not canonical black");
    Check(reader.Remaining() >= 4, "Missing first v4 opcode");
}
}

int main() {
    try {
        const char* names[]{"mono", "master4", "master8", "master16", "master32", "master64",
            "grayscale16", "grayscale32", "grayscale8", "dynamicGlobal8", "dynamicGlobal16",
            "dynamicGlobal32", "dynamicGlobal64", "dynamicGlobal128", "dynamicGlobal256", "dynamicGlobal512"};
        for (unsigned p = 0; p < 16; ++p) {
            HeaderCase(39 + 2 * p, names[p], p, false, 32, 24, true);
            HeaderCase(40 + 2 * p, names[p], p, true, 32, 24, false);
        }
        HeaderCase(71, "mono", 0, false, 32, 24, true);
        HeaderCase(72, "mono", 0, false, 1, 1, false);
        HeaderCase(73, "mono", 0, false, 256, 256, false);

        const auto header = [](const std::vector<std::uint8_t>& wire) {
            mcoimg::BitReader r(wire);
            return mcoimg::ReadV4Header(r);
        };
        const auto minimum = header({0, 0});
        Check(minimum.size.width == 1 && minimum.size.height == 1 && minimum.scalar_bits == 1 &&
              minimum.color_bits == 1 && minimum.x_bits == 2 && minimum.y_bits == 2, "V4 minimum field widths");
        Check(!header({0, 0x40}).background, "Transparent background override");
        Check(header({0, 0xc0, 1}).background == 1, "Explicit black background override");
        Reject([&] { header({2}); }); // reserved raster mode
        Reject([&] { header({3}); }); // reserved mode
        Reject([&] { header({0x40, 0, 0}); }); // small square in rectangular form
        Reject([&] { header({0x80, 0, 0}); }); // noncanonical medium dimensions
        Reject([&] { header({0xc0, 0, 0}); }); // extended square <=64
        Reject([&] { header({}); });
        const auto coordinate = [](const std::vector<std::uint8_t>& wire, unsigned size) {
            mcoimg::BitReader r(wire);
            return mcoimg::ReadV4Coordinate(r, size);
        };
        Check(coordinate({0}, 1) == -1 && coordinate({1}, 1) == 0 && coordinate({2}, 1) == 1,
              "Tiny-canvas overscan coordinates");
        Reject([&] { coordinate({3}, 1); });
        Check(coordinate({0, 0}, 256) == -16 && coordinate({0x1f, 1}, 256) == 271,
              "Large-canvas overscan coordinates");
        Reject([&] { coordinate({0x20, 1}, 256); });
        Reject([&] { coordinate({0}, 256); });
        Reject([&] { coordinate({0}, 0); });

        using mcoimg::ReadV4Transport;
        Check(!ReadV4Transport({}).target_name && !ReadV4Transport({0}).reply_timestamp, "Empty tail");
        Check(ReadV4Transport({2, 0x78, 0x56, 0x34, 0x12}).reply_timestamp == 0x12345678u, "LE timestamp");
        const auto both = ReadV4Transport({3, 1, 65, 255, 255, 255, 255});
        Check(both.target_name == "A" && both.reply_timestamp == 0xffffffffu, "Both tail fields");
        Check(ReadV4Transport({1, 6, 0xd0, 0xaf, 0xf0, 0x9f, 0x98, 0x80}).target_name ==
              std::string("\xd0\xaf\xf0\x9f\x98\x80", 6), "Valid multibyte target");
        Check(ReadV4Transport({1, 3, 32, 65, 32}).target_name == " A ", "Target was trimmed");
        Check(ReadV4Transport({1, 3, 65, 0, 66}).target_name == std::string("A\0B", 3), "Embedded NUL lost");
        Check(ReadV4Transport({1, 4, 0xef, 0xbb, 0xbf, 65}).target_name == "A", "Initial BOM not discarded");
        Check(ReadV4Transport({1, 3, 0xef, 0xbb, 0xbf}).target_name == "", "BOM-only nonempty byte field");
        for (const std::vector<std::uint8_t>& bad : std::vector<std::vector<std::uint8_t>>{
            {4}, {0, 0}, {1, 0}, {1, 0x81, 0, 65}, {1, 0x80}, {1, 2, 65}, {2, 0, 0, 0},
            {1, 1, 65, 0}, {1, 1, 0x80}, {1, 2, 0xc0, 0x80}, {1, 3, 0xed, 0xa0, 0x80},
            {1, 4, 0xf4, 0x90, 0x80, 0x80}, {1, 3, 0xf0, 0x9f, 0x98},
            {1, 0xff, 0xff, 0xff, 0xff, 0x7f}}) {
            Reject([&] { ReadV4Transport(bad); });
        }
        std::cout << "Checked 35 frozen v4 preambles and transport/coordinate edge cases; commands/rendering pending.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
