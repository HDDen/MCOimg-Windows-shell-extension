#include "decoder/v4_document.h"
#include "decoder/v4_extended.h"
#include "decoder/v4_figures.h"
#include "decoder/v4_raster.h"
#include "decoder/v4_text.h"
#include <algorithm>
#include <functional>
#include <utility>

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) {
    if (!valid) throw DecodeError(message);
}
int ZigZag(std::uint32_t value) {
    const auto decoded = value % 2 == 0 ? static_cast<std::int64_t>(value / 2) :
                                       -static_cast<std::int64_t>((static_cast<std::uint64_t>(value) + 1) / 2);
    return static_cast<int>(decoded);
}
}

V4Document ParseV4Document(const std::vector<std::uint8_t>& input, V4Limits limits) {
    Require(input.size() >= 3 && input.size() <= kImageInputLimit, "Invalid v4 input length");
    if (input[0] != 0x14) throw UnsupportedDecode("Expected portable MCOimg v4 BIN");
    Require(limits.commands <= 262144 && limits.figures <= 65536 && limits.points <= 262144 &&
            limits.group_depth <= 32 && limits.raster_pixels <= 1048576 && limits.text_bytes <= 1048576,
            "V4 limits may only lower the decoder budgets");
    BitReader reader(input.data() + 2, input.size() - 2);
    const auto header = ReadV4Header(reader);
    unsigned commands = 0, raster_pixels_used = 0;
    const auto point = [&]() {
        const auto x = ReadV4Coordinate(reader, header.size.width);
        const auto y = ReadV4Coordinate(reader, header.size.height);
        return V4Point{x, y};
    };
    const auto color = [&]() -> std::optional<std::uint16_t> {
        if (reader.ReadBits(1) == 0) return std::nullopt;
        return static_cast<std::uint16_t>(reader.ReadBits(header.color_bits));
    };
    // Each scope owns its immediate history/style and remaining tree budget.
    // Commands share one counter, including style-only commands in nested groups.
    std::function<std::vector<V4Figure>(V4Style, V4TextState, std::uint64_t, unsigned, unsigned, unsigned, unsigned)> scope;
    scope = [&](V4Style style, V4TextState text_state, std::uint64_t expected, unsigned depth,
                unsigned figure_budget, unsigned point_budget, unsigned text_budget) {
      std::vector<V4Figure> figures;
      std::vector<std::size_t> history; // Stable indices; raster layers never enter repeat history.
      unsigned nodes_used = 0, points_used = 0, text_used = 0;
      const auto reserve_points = [&](std::uint64_t count) {
          Require(count <= point_budget - points_used, "V4 point budget exceeded");
      };
      const auto append = [&](V4Figure figure) {
          Require(expected == 0 || figures.size() < expected, "V4 group contains too many figures");
          const auto cost = V4FigureResources(figure);
          Require(cost.figures <= figure_budget - nodes_used, "V4 figure budget exceeded");
          reserve_points(cost.points);
          Require(cost.text_bytes <= text_budget - text_used, "V4 text byte budget exceeded");
          ValidateV4Figure(figure, header);
          nodes_used += static_cast<unsigned>(cost.figures);
          points_used += static_cast<unsigned>(cost.points);
          text_used += static_cast<unsigned>(cost.text_bytes);
          figures.push_back(std::move(figure));
          if (figures.back().kind != V4FigureKind::raster) history.push_back(figures.size() - 1);
      };
      while (expected == 0 || figures.size() < expected) {
        Require(commands++ < limits.commands, "V4 command budget exceeded");
        const auto opcode = reader.ReadBits(4);
        if (opcode == 0) {
            Require(expected == 0, "Unexpected v4 END inside group");
            break;
        }
        if (opcode == 1) { style.fill = color(); continue; }
        if (opcode == 2) { style.stroke = color(); continue; }
        if (opcode == 3) { style.stroke_width = reader.ReadBits(header.scalar_bits) + 1; continue; }
        if (opcode == 15) {
            const auto command = reader.ReadBits(4);
            if (command == 13) {
                Require(depth < limits.group_depth, "V4 group depth budget exceeded");
                Require(nodes_used < figure_budget, "V4 figure budget exceeded");
                const auto count = reader.ReadCompactV4() + 1;
                // Every immediate child consumes at least one tree node.
                const auto child_budget = figure_budget - nodes_used - 1;
                Require(count <= child_budget, "V4 figure budget exceeded");
                V4Figure group{V4FigureKind::group, style, {}, false, 0};
                group.children = scope(style, text_state, count, depth + 1, child_budget,
                    point_budget - points_used, text_budget - text_used);
                append(std::move(group));
            } else if (command == 14) {
                Require(header.mode == V4Mode::mixed && depth == 0, "V4 raster layer is only allowed at mixed document root");
                Require(nodes_used < figure_budget, "V4 figure budget exceeded");
                reserve_points(1);
                auto raster = ReadV4Raster(reader, header, limits.raster_pixels - raster_pixels_used);
                raster_pixels_used += static_cast<unsigned>(raster.raster->pixels.size());
                append(std::move(raster));
            } else if (command == 15) {
                if (reader.ReadBits(4) != 0) throw UnsupportedDecode("Unknown v4 second escape command");
                Require(nodes_used < figure_budget, "V4 figure budget exceeded");
                reserve_points(1);
                append(ReadV4Text(reader, header, style, text_state, text_budget - text_used));
            } else {
                auto next = ReadV4Extended(command, reader, header, style, figures, history,
                    figure_budget - nodes_used, point_budget - points_used, text_budget - text_used);
                Require(expected == 0 || next.size() <= expected - figures.size(), "V4 group contains too many figures");
                for (auto& figure : next) append(std::move(figure));
            }
            continue;
        }
        Require(nodes_used < figure_budget, "V4 figure budget exceeded");
        V4Figure figure{V4FigureKind::dot, style, {}, false, 0};
        if (opcode == 12 || opcode == 14) {
            Require(!history.empty(), "V4 repeat has no previous figure");
            const auto& previous = figures[history.back()];
            const auto cost = V4FigureResources(previous);
            Require(cost.figures <= figure_budget - nodes_used, "V4 figure budget exceeded");
            reserve_points(cost.points); // Before copying the complete tree allocation.
            Require(cost.text_bytes <= text_budget - text_used, "V4 text byte budget exceeded");
            unsigned x_bits = header.x_bits + 1, y_bits = header.y_bits + 1;
            if (opcode == 14) x_bits = y_bits = 3 + reader.ReadBits(2);
            const auto dx = ZigZag(reader.ReadBits(x_bits));
            const auto dy = ZigZag(reader.ReadBits(y_bits));
            figure = RepeatV4Figure(previous, {dx, dy}, style, header);
        } else if (opcode == 9 || opcode == 10) {
            figure.kind = V4FigureKind::path;
            figure.closed = reader.ReadBits(1) != 0;
            const auto short_bits = opcode == 10 ? 3 + reader.ReadBits(2) : 0;
            const auto count = reader.ReadCompactV4() + (figure.closed ? 3 : 2);
            const auto minimum_bits = opcode == 9 ? header.x_bits + header.y_bits : 2 * (short_bits + 1);
            Require(count - 1 <= reader.Remaining() / minimum_bits, "V4 path count exceeds payload");
            reserve_points(count);
            figure.points.reserve(static_cast<std::size_t>(count));
            figure.points.push_back(point());
            while (figure.points.size() < count) {
                if (opcode == 9) figure.points.push_back(point());
                else {
                    const auto previous = figure.points.back();
                    const auto x = reader.ReadBits(1) != 0 ? ReadV4Coordinate(reader, header.size.width) :
                                                           previous.x + ZigZag(reader.ReadBits(short_bits));
                    const auto y = reader.ReadBits(1) != 0 ? ReadV4Coordinate(reader, header.size.height) :
                                                           previous.y + ZigZag(reader.ReadBits(short_bits));
                    Require(V4CoordinateInRange(x, header.size.width) && V4CoordinateInRange(y, header.size.height),
                            "V4 delta path point outside coordinate range");
                    figure.points.push_back({x, y});
                }
            }
        } else {
            const unsigned count = opcode == 4 ? 1u : opcode == 6 || opcode == 7 ? 3u : 2u;
            const auto total_points = count + (opcode == 8 || opcode == 13 ? 1u : 0u);
            reserve_points(total_points);
            figure.points.reserve(total_points);
            bool swapped = false;
            if (opcode == 8 || opcode == 13) swapped = reader.ReadBits(1) != 0;
            if (opcode == 11) figure.closed = reader.ReadBits(1) != 0;
            for (unsigned i = 0; i < count; ++i) figure.points.push_back(point());
            switch (opcode) {
            case 4: figure.kind = V4FigureKind::dot; break;
            case 5: figure.kind = V4FigureKind::line; break;
            case 6: case 8: figure.kind = V4FigureKind::rectangle; break;
            case 7: case 13: figure.kind = V4FigureKind::ellipse; break;
            case 11: {
                figure.kind = V4FigureKind::wave;
                const bool negative = reader.ReadBits(1) != 0;
                const auto magnitude = static_cast<int>(reader.ReadBits(header.scalar_bits) + 1);
                figure.depth = negative ? -magnitude : magnitude;
                break;
            }
            default: throw DecodeError("Invalid v4 base opcode");
            }
            if (opcode == 8 || opcode == 13) {
                const auto a = figure.points[0], b = figure.points[1];
                figure.points.push_back(swapped ? V4Point{b.x, a.y} : V4Point{a.x, b.y});
            }
        }
        append(std::move(figure));
      }
      return figures;
    };
    const V4TextState initial_text{0, std::max(1u, header.size.width * 12 / 100)};
    auto figures = scope({std::nullopt, header.initial_stroke, 1}, initial_text, 0, 0,
        limits.figures, limits.points, limits.text_bytes);
    Require(header.mode != V4Mode::mixed || raster_pixels_used != 0, "V4 mixed document has no raster layers");
    reader.FinishByte();
    const auto canonical_bytes = reader.ByteOffset();
    const auto tail_start = input.begin() + static_cast<std::ptrdiff_t>(2 + canonical_bytes);
    const std::vector<std::uint8_t> tail(tail_start, input.end());
    return {header, input[1], canonical_bytes, std::move(figures), ReadV4Transport(tail)};
}
}
