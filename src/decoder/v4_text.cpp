#include "decoder/v4_text.h"
#include "decoder/mcotxt.h"
#include <utility>

namespace mcoimg {
V4Figure ReadV4Text(BitReader& reader, const V4Header& header, V4Style style,
                   V4TextState& state, unsigned byte_budget) {
    const auto x = ReadV4Coordinate(reader, header.size.width);
    const auto y = ReadV4Coordinate(reader, header.size.height);
    const auto mask = reader.ReadBits(3);
    std::optional<unsigned> width;
    if ((mask & 1) != 0) width = reader.ReadBits(header.x_bits) + 1;
    auto next = state;
    if ((mask & 2) != 0) {
        next.align = reader.ReadBits(2);
        if (next.align >= 3) throw DecodeError("Invalid v4 text alignment");
    }
    if ((mask & 4) != 0) next.font_size = reader.ReadBits(header.scalar_bits) + 1;
    const auto bits = reader.ReadCompactV4();
    if (bits > reader.Remaining()) throw DecodeError("Truncated v4 MCOtxt bits");
    std::vector<std::uint8_t> payload(static_cast<std::size_t>((bits + 7) / 8));
    for (std::size_t i = 0; i < bits; ++i)
        payload[i / 8] |= static_cast<std::uint8_t>(reader.ReadBits(1) << (7 - i % 8));
    auto text = DecodeMCOtxt(payload, static_cast<std::size_t>(bits), byte_budget);
    V4Figure figure{V4FigureKind::text, style, {{x, y}}, false, 0};
    figure.text = V4Text{width, next.font_size, next.align, std::move(text)};
    state = next;
    return figure;
}
}
