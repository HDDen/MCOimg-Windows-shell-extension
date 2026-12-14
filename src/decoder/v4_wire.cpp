#include "decoder/v4_wire.h"
#include "decoder/v3_palette.h"
#include <algorithm>

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) {
    if (!valid) throw DecodeError(message);
}
unsigned Bits(unsigned value) {
    unsigned bits = 0;
    while (value != 0) { ++bits; value >>= 1; }
    return std::max(1u, bits);
}
unsigned Margin(unsigned size) {
    Require(size >= 1 && size <= 256, "Invalid coordinate axis");
    return std::min(16u, std::max(1u, (size + 7) / 8));
}

std::string StrictUtf8(const std::vector<std::uint8_t>& bytes) {
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto first = bytes[offset++];
        if (first < 0x80) continue;
        unsigned extra;
        std::uint32_t code, minimum;
        if (first >= 0xc2 && first <= 0xdf) { extra = 1; code = first & 0x1f; minimum = 0x80; }
        else if (first >= 0xe0 && first <= 0xef) { extra = 2; code = first & 0x0f; minimum = 0x800; }
        else if (first >= 0xf0 && first <= 0xf4) { extra = 3; code = first & 0x07; minimum = 0x10000; }
        else throw DecodeError("Invalid target UTF-8 lead byte");
        Require(extra <= bytes.size() - offset, "Truncated target UTF-8");
        for (unsigned i = 0; i < extra; ++i) {
            const auto next = bytes[offset++];
            Require((next & 0xc0) == 0x80, "Invalid target UTF-8 continuation");
            code = (code << 6) | (next & 0x3f);
        }
        Require(code >= minimum && code <= 0x10ffff && !(code >= 0xd800 && code <= 0xdfff),
                "Invalid target UTF-8 scalar");
    }
    const std::size_t start = bytes.size() >= 3 && bytes[0] == 0xef && bytes[1] == 0xbb && bytes[2] == 0xbf ? 3 : 0;
    return {bytes.begin() + static_cast<std::ptrdiff_t>(start), bytes.end()};
}
}

V4Header ReadV4Header(BitReader& r) {
    const auto mode = r.ReadBits(2);
    if (mode > 1) throw UnsupportedDecode("Unsupported v4 mode");
    const auto profile = r.ReadBits(4);
    const auto size = ReadCanvasSize(r);
    const auto colors = V3Palette(profile);
    const auto color_bits = Bits(static_cast<unsigned>(colors.size() - 1));
    std::optional<std::uint16_t> background = std::uint16_t{0};
    if (r.ReadBits(1) != 0) {
        background.reset();
        if (r.ReadBits(1) != 0) {
            const auto color = r.ReadBits(color_bits);
            Require(color < colors.size(), "V4 background reference out of range");
            background = static_cast<std::uint16_t>(color);
        }
    }
    const auto black = std::find(colors.begin(), colors.end(), 0xff000000u);
    Require(black != colors.end(), "Canonical profile lacks black");
    return {static_cast<V4Mode>(mode), profile, size, color_bits,
            Bits(size.width + 2 * Margin(size.width) - 1),
            Bits(size.height + 2 * Margin(size.height) - 1),
            Bits(std::max(size.width, size.height) - 1), background,
            static_cast<std::uint16_t>(black - colors.begin())};
}

int ReadV4Coordinate(BitReader& r, unsigned axis_size) {
    const auto margin = Margin(axis_size);
    const auto count = axis_size + margin * 2;
    const auto value = r.ReadBits(Bits(count - 1));
    Require(value < count, "V4 coordinate out of range");
    return static_cast<int>(value) - static_cast<int>(margin);
}

bool V4CoordinateInRange(int value, unsigned axis_size) {
    const auto margin = static_cast<int>(Margin(axis_size));
    return value >= -margin && value < static_cast<int>(axis_size) + margin;
}

V4Transport ReadV4Transport(const std::vector<std::uint8_t>& tail) {
    BitReader reader(tail);
    V4Transport result;
    if (tail.empty()) return result;
    const auto flags = reader.ReadBits(8);
    Require((flags & ~3u) == 0, "Unknown v4 transport flags");
    if ((flags & 1) != 0) {
        const auto length = reader.ReadVarUintV4();
        Require(length != 0 && length <= reader.Remaining() / 8, "Invalid v4 target byte length");
        result.target_name = StrictUtf8(reader.ReadBytes(static_cast<std::size_t>(length)));
    }
    if ((flags & 2) != 0) result.reply_timestamp = reader.ReadBits(32);
    Require(reader.Remaining() == 0, "Trailing v4 transport bytes");
    return result;
}
}
