#include "decoder/v3_decoder.h"
#include "decoder/v3_planes.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {
void Check(bool valid, const std::string& message) {
    if (!valid) throw std::runtime_error(message);
}
std::vector<std::uint8_t> Read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    Check(file.is_open(), "Missing reference: " + path.string());
    const auto size = std::filesystem::file_size(path);
    Check(size <= mcoimg::kImageInputLimit, "Oversize reference");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
template<class Function> void Reject(Function action) {
    bool rejected = false;
    try { action(); } catch (const mcoimg::DecodeError&) { rejected = true; }
    Check(rejected, "Invalid image accepted");
}
struct Case { const char* stem; unsigned width, height; };
// Every v3 case from the original captured seed. Combinations beyond the seed
// still require coverage audit; this is not exhaustive wire-format validation.
constexpr Case cases[]{
    {"0000-v3-rawGlobal", 4, 2}, {"0001-v3-rawLocal", 4, 2},
    {"0002-v3-compactRle", 4, 2}, {"0003-v3-compactSparse", 4, 2},
    {"0004-v3-biColorMask", 4, 2}, {"0005-v3-rowRepeat", 4, 2},
    {"0006-v3-lzPixels", 4, 2}, {"0007-v3-quadtree", 2, 2},
    {"0008-v3-bitplanesRawAndRle", 4, 2}, {"0014-v3-varUintRle", 4, 2},
    {"0015-v3-varUintSparse", 4, 2}, {"0026-v3-solidBackground", 1, 1},
    {"0028-v3-implicitWhiteSolid", 2, 2}, {"0029-v3-transparentSolid", 2, 2},
    {"0030-v3-scanV", 3, 2}, {"0031-v3-scanS", 3, 2},
    {"0032-v3-scanSV", 3, 2}, {"0033-v3-paletteBitmap", 4, 1},
    {"0034-v3-paletteSortedDelta", 4, 1}, {"0035-v3-paletteRangeRuns", 4, 1},
    {"0009-v3-adaptiveBitplanesRaw", 4, 2}, {"0010-v3-directBitplanes", 4, 2},
    {"0016-v3-adaptiveLegacyRle", 8, 1}, {"0017-v3-adaptiveShortRle", 8, 1},
    {"0018-v3-adaptiveConstantZero", 8, 1}, {"0019-v3-adaptiveConstantOne", 8, 1},
    {"0020-v3-adaptiveSparseOne", 8, 1}, {"0021-v3-adaptiveSparseZero", 8, 1},
    {"0022-v3-boundsBlock", 4, 4}, {"0023-v3-compactBoundsBlock", 4, 4},
    {"0027-v3-solidRects", 4, 4},
    {"0011-v3-compactRowDelta", 4, 2}, {"0012-v3-directRowDelta", 4, 2},
    {"0013-v3-rowDelta", 4, 2},
    {"0024-v3-regions", 4, 4}, {"0025-v3-compactRegionsSharedDelta", 4, 2},
    {"0036-v3-paletteBankBitmaps", 4, 1}, {"0037-v3-paletteOrderedSingleBank", 4, 1},
    {"0038-v3-paletteOrderedMultiBank", 4, 1},
};
}

int main() {
    try {
        const std::filesystem::path root(MCOIMG_REFERENCE_DIR);
        for (const auto& test : cases) {
            const auto bin = Read(root / (std::string(test.stem) + ".bin"));
            const auto rgba = Read(root / (std::string(test.stem) + ".rgba"));
            const auto image = mcoimg::DecodeV3(bin);
            Check(image.width == test.width && image.height == test.height && image.format_version == 3,
                  std::string(test.stem) + ": dimensions/version mismatch");
            Check(image.rgba == rgba, std::string(test.stem) + ": reference RGBA mismatch");
            for (std::size_t length = 0; length < bin.size(); ++length) {
                const std::vector<std::uint8_t> truncated(bin.begin(), bin.begin() + static_cast<std::ptrdiff_t>(length));
                Reject([&] { mcoimg::DecodeV3(truncated); });
            }
            auto trailing = bin;
            trailing.push_back(0); // V3 forbids even an all-zero trailing byte.
            Reject([&] { mcoimg::DecodeV3(trailing); });
            // The nonce is transport variation, not pixel content.
            auto nonce = bin;
            nonce[1] ^= 0xff;
            Check(mcoimg::DecodeV3(nonce).rgba == rgba, "Nonce changed image");
        }
        auto unported = Read(root / "0000-v3-rawGlobal.bin");
        unported[0] = 0x14;
        bool explicit_unsupported = false;
        try { mcoimg::DecodeV3(unported); }
        catch (const mcoimg::UnsupportedDecode&) { explicit_unsupported = true; }
        Check(explicit_unsupported, "Wrong format version was not reported as unsupported");

        // Literal 1x1 region wires. Geometry needs zero bits in the compact
        // container; colors/headers below are independent of a native encoder.
        const auto black_region = [](const std::vector<std::uint8_t>& wire) {
            const auto image = mcoimg::DecodeV3(wire);
            Check(image.width == 1 && image.height == 1 &&
                  image.rgba == std::vector<std::uint8_t>{0, 0, 0, 255}, "Region header/geometry mismatch");
        };
        black_region({0x13, 0, 1, 0, 0x80, 0, 0, 0, 0, 0x80, 0x01}); // ordinary region
        black_region({0x13, 0, 1, 0, 0xa0, 0x04, 0x0c}); // common rawGlobal header
        black_region({0x13, 0, 1, 0, 0xa0, 0x34, 0x60}); // shared one-color local palette
        black_region({0x13, 0, 1, 0, 0xa0, 0xe4, 0x03, 0x03}); // hybrid without override
        black_region({0x13, 0, 1, 0, 0xa0, 0xe4, 0x83, 0x01, 0x03}); // override to rawLocal
        black_region({0x13, 0, 1, 0, 0xa0, 0x74, 0x20, 0x0e}); // shared sparse palette may contain background
        const auto overlap = mcoimg::DecodeV3({0x13, 0, 1, 0, 0xa1, 0x0c, 0x0c, 0, 1});
        Check(overlap.rgba == std::vector<std::uint8_t>{192, 192, 192, 255}, "Later region did not overwrite earlier pixels");
        Reject([] { mcoimg::DecodeV3({0x13, 0, 1, 0, 0xa1, 0x0c, 0x0c, 0x08}); }); // delta makes width zero
        Reject([] { mcoimg::DecodeV3({0x13, 0, 1, 0, 0xa0, 0xe4, 0x83, 0x1f}); }); // unknown individual algorithm
        Reject([] { mcoimg::DecodeV3({0x13, 0, 1, 0, 0xa0, 0xe4, 0x7f}); }); // unknown hybrid common algorithm
        Reject([] { mcoimg::DecodeV3({0x13, 0, 1, 0, 0xa0, 0x14, 0x60}); }); // shared rawGlobal is forbidden
        Reject([] { mcoimg::DecodeV3({0x13, 0, 1, 0, 0xa0, 0x74, 0x20, 0x06}); }); // shared sparse segment selects background

        // Literal adaptive-plane streams independent of the native decoder.
        const auto planes = [](const std::vector<std::uint8_t>& wire, unsigned count,
                               const std::vector<std::uint16_t>& palette) {
            mcoimg::BitReader reader(wire);
            return mcoimg::DecodeAdaptivePlanes(reader, count, palette);
        };
        Check(planes({0x0f}, 8, {10, 20}) == std::vector<std::uint16_t>(8, 20), "constant-one plane");
        Check(planes({0x07}, 8, {10, 20}) == std::vector<std::uint16_t>(8, 10), "constant-zero plane");
        Check(planes({0x1f, 0x03}, 8, {10, 20}) ==
              std::vector<std::uint16_t>{20, 20, 20, 10, 20, 20, 20, 20}, "sparse-zero clearing");
        Reject([&] { planes({0xef, 0x01}, 1, {10, 20, 30}); }); // decoded local index 3
        Reject([&] { planes({0x13}, 1, {10, 20}); }); // short run longer than the residual
        Reject([&] { planes({0x77}, 3, {10, 20}); }); // sparse count outside the tiny range
        Reject([&] { planes({0x00}, 8, {10, 20}); }); // raw plane truncated at its eighth pixel
        Reject([&] { planes({}, 0, {10, 20}); });
        Reject([&] { planes({}, 65537, {10, 20}); });
        Reject([&] { planes({}, 1, {}); });

        const auto gray = mcoimg::DecodeV3({0x13, 0, 0x08, 0, 0xc6});
        Check(gray.rgba == std::vector<std::uint8_t>{36, 36, 36, 255}, "grayscale8 table mismatch");
        const auto mono = mcoimg::DecodeV3({0x13, 0, 0x00, 0, 0xc1});
        Check(mono.rgba == std::vector<std::uint8_t>{0, 0, 0, 255}, "mono table mismatch");
        const auto tiny_bounds = mcoimg::DecodeV3({0x13, 0, 0x01, 0, 0x60, 0x0c});
        Check(tiny_bounds.width == 1 && tiny_bounds.height == 1 &&
              tiny_bounds.rgba == std::vector<std::uint8_t>{0, 0, 0, 255},
              "compact bounds must consume zero geometry bits on a 1x1 canvas");
        const auto large = mcoimg::DecodeV3({0x13, 0, 0x01, 0xfb, 0x07, 0x06});
        Check(large.width == 256 && large.height == 256 && large.rgba.size() == 256 * 256 * 4,
              "extended square boundary rejected");
        Check(std::all_of(large.rgba.begin(), large.rgba.end(), [](auto byte) { return byte == 255; }),
              "extended solid image mismatch");

        // Literal independent malformed wires for a one-pixel master4 image.
        Reject([] { mcoimg::DecodeV3({0x13, 0, 0x01, 0, 0}); }); // rawGlobal must be compactBlock
        Reject([] { mcoimg::DecodeV3({0x13, 0, 0x41, 0, 0x20, 0}); }); // invalid implicit-white rawGlobal
        Reject([] { mcoimg::DecodeV3({0x13, 0, 0x11, 0, 0x20, 0}); }); // compactBlock with vertical scan
        Reject([] { mcoimg::DecodeV3({0x13, 0, 0x01, 0, 0x1f, 0}); }); // unknown algorithm
        Reject([] { mcoimg::DecodeV3({0x13, 0, 0x01, 0, 0xc4}); }); // solid color outside master4
        Reject([] { mcoimg::DecodeV3({0x13, 0, 0x41, 0, 0xc1}); }); // implicit white with nonzero context
        Reject([] { mcoimg::DecodeV3({0x13, 0, 0x01, 0, 0x20, 0x04}); }); // nonzero padding
        Reject([] { mcoimg::DecodeV3({0x13, 0, 0x01, 0, 0x40, 0x04, 0x00}); }); // normal bounds origin outside 1x1
        Reject([] { mcoimg::DecodeV3(std::vector<std::uint8_t>(mcoimg::kImageInputLimit + 1)); });
        std::cout << "Compared all 39 fixed v3 BIN/RGBA references; full wire combination audit remains pending.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
