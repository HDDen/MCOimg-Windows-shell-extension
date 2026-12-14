#pragma once
#include "decoder/v4_wire.h"
#include "decoder/v3_decoder.h"
#include <string>

namespace mcoimg {
struct V4Point { int x, y; };
struct V4Style {
    std::optional<std::uint16_t> fill, stroke;
    unsigned stroke_width = 1;
};
struct V4Text {
    std::optional<unsigned> width;
    unsigned font_size, align;
    std::string utf8;
};
enum class V4FigureKind { dot, line, rectangle, ellipse, path, wave, group, raster, text };
struct V4Figure {
    V4FigureKind kind;
    V4Style style;
    std::vector<V4Point> points;
    bool closed = false;
    int depth = 0;
    std::vector<V4Figure> children = {};
    std::optional<V3Raster> raster = std::nullopt;
    std::optional<V4Text> text = std::nullopt;
};
struct V4Document {
    V4Header header;
    std::uint8_t nonce;
    std::size_t canonical_bytes;
    std::vector<V4Figure> figures;
    V4Transport transport;
};
struct V4Limits {
    unsigned commands = 262144;
    unsigned figures = 65536;
    unsigned points = 262144;
    unsigned group_depth = 32;
    unsigned raster_pixels = 1048576;
    unsigned text_bytes = 1048576;
};

// Vector commands, groups, mixed/raster layers and TEXT/MCOtxt generation 0.
// No native rendering is performed by this parser.
V4Document ParseV4Document(const std::vector<std::uint8_t>& input, V4Limits limits = {});
}
