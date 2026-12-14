#pragma once
#include "decoder/canvas_size.h"
#include <optional>
#include <string>

namespace mcoimg {
enum class V4Mode { vector, mixed };
struct V4Header {
    V4Mode mode;
    unsigned profile;
    CanvasSize size;
    unsigned color_bits, x_bits, y_bits, scalar_bits;
    // Profile color references, not indices in Dart's reconstructed palette.
    std::optional<std::uint16_t> background;
    std::uint16_t initial_stroke;
};
struct V4Transport {
    std::optional<std::string> target_name; // Valid UTF-8, initial BOM discarded as in Dart.
    std::optional<std::uint32_t> reply_timestamp;
};

// Reader starts at the canonical document, AFTER subtype/version and nonce.
// Leaves it at the first opcode. This does not validate commands or the mixed
// mode raster requirement and must not be used as a complete file decoder.
V4Header ReadV4Header(BitReader& reader);
int ReadV4Coordinate(BitReader& reader, unsigned axis_size);
bool V4CoordinateInRange(int value, unsigned axis_size);
// Tail starts AFTER END and checked byte padding; discovering that boundary is
// the command parser's responsibility. The whole tail must be consumed.
V4Transport ReadV4Transport(const std::vector<std::uint8_t>& tail);
}
