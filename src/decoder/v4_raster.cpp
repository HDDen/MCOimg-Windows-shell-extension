#include "decoder/v4_raster.h"
#include <algorithm>
#include <utility>

namespace mcoimg {
V4Figure ReadV4Raster(BitReader& reader, const V4Header& header, unsigned pixel_budget) {
    const auto x = ReadV4Coordinate(reader, header.size.width);
    const auto y = ReadV4Coordinate(reader, header.size.height);
    const auto high = reader.ReadBits(4);
    const auto length = reader.ReadCompactV4();
    if (length < 2) throw DecodeError("V4 raster payload too short");
    if (length > reader.Remaining() / 8 || length > kImageInputLimit - 3)
        throw DecodeError("V4 raster payload exceeds input");
    std::vector<std::uint8_t> input{0x13, 0, static_cast<std::uint8_t>((high << 4) | header.profile)};
    input.reserve(static_cast<std::size_t>(length) + 3);
    for (std::uint64_t i = 0; i < length; ++i) input.push_back(static_cast<std::uint8_t>(reader.ReadBits(8)));
    auto raster = DecodeV3Pixels(input, std::min(pixel_budget, 65536u));
    V4Figure figure{V4FigureKind::raster, {std::nullopt, std::nullopt, 1}, {{x, y}}, false, 0};
    figure.raster = std::move(raster);
    return figure;
}
}
