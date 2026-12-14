#include "decoder/v4_extended.h"
#include "decoder/v4_figures.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) {
    if (!valid) throw DecodeError(message);
}
int Signed(BitReader& reader, unsigned bits) {
    const auto value = reader.ReadBits(bits);
    return value % 2 == 0 ? static_cast<int>(value / 2) : -static_cast<int>(value / 2) - 1;
}
unsigned LocalBits(unsigned size) {
    unsigned bits = 0;
    for (auto value = size - 1; value != 0; value >>= 1) ++bits;
    return std::max(1u, bits);
}
class Extended {
public:
    Extended(BitReader& reader, const V4Header& header, V4Style& style,
             const std::vector<V4Figure>& scene, const std::vector<std::size_t>& history, unsigned figures, unsigned points, unsigned text)
        : r_(reader), h_(header), style_(style), scene_(scene), history_(history), figures_(figures), points_(points), text_(text) {}
    std::vector<V4Figure> Read(unsigned command);
private:
    BitReader& r_;
    const V4Header& h_;
    V4Style& style_;
    const std::vector<V4Figure>& scene_;
    const std::vector<std::size_t>& history_;
    unsigned figures_, points_, text_;
    void Need(std::uint64_t figures, std::uint64_t points, std::uint64_t text = 0) const {
        Require(figures <= figures_, "V4 figure budget exceeded");
        Require(points <= points_, "V4 point budget exceeded");
        Require(text <= text_, "V4 text byte budget exceeded");
    }
    V4Point Checked(V4Point p) const {
        Require(V4CoordinateInRange(p.x, h_.size.width) && V4CoordinateInRange(p.y, h_.size.height),
                "V4 extended point outside coordinate range");
        return p;
    }
    V4Point Point() {
        const auto x = ReadV4Coordinate(r_, h_.size.width);
        const auto y = ReadV4Coordinate(r_, h_.size.height);
        return {x, y};
    }
    V4Point Delta(V4Point previous, unsigned bits) {
        const auto dx = Signed(r_, bits);
        const auto dy = Signed(r_, bits);
        return Checked({previous.x + dx, previous.y + dy});
    }
    std::optional<std::uint16_t> Color() {
        if (r_.ReadBits(1) == 0) return std::nullopt;
        return static_cast<std::uint16_t>(r_.ReadBits(h_.color_bits));
    }
    V4Point Translation() {
        const bool short_form = r_.ReadBits(1) != 0;
        const auto bits = short_form ? 3 + r_.ReadBits(2) : 0;
        const auto dx = Signed(r_, short_form ? bits : h_.x_bits + 1);
        const auto dy = Signed(r_, short_form ? bits : h_.y_bits + 1);
        return {dx, dy};
    }
    V4Figure Translated(const V4Figure& source, V4Point delta, V4Style style) {
        return RepeatV4Figure(source, delta, style, h_);
    }
    std::vector<V4Point> Sequence(unsigned count) {
        Need(1, count);
        const auto bits = 3 + r_.ReadBits(2);
        std::vector<V4Point> points;
        points.reserve(count);
        points.push_back(Point());
        while (points.size() < count) points.push_back(Delta(points.back(), bits));
        return points;
    }
    V4Figure Path(unsigned command);
};

V4Figure Extended::Path(unsigned command) {
    const bool closed = r_.ReadBits(1) != 0;
    const auto bits = command == 5 ? 0 : 3 + r_.ReadBits(2);
    const auto count = r_.ReadCompactV4() + (closed ? 3 : 2);
    Need(1, count);
    V4Figure path{V4FigureKind::path, style_, {}, closed, 0};
    if (command == 4) {
        Require(count - 1 <= r_.Remaining() / (bits + 1), "V4 orthogonal path count exceeds payload");
        path.points.reserve(static_cast<std::size_t>(count));
        path.points.push_back(Point());
        while (path.points.size() < count) {
            auto p = path.points.back();
            const bool vertical = r_.ReadBits(1) != 0;
            const auto delta = Signed(r_, bits);
            if (vertical) p.y += delta; else p.x += delta;
            path.points.push_back(Checked(p));
        }
        return path;
    }
    const auto origin = Point();
    const auto width = r_.ReadBits(h_.x_bits) + 1;
    const auto height = r_.ReadBits(h_.y_bits) + 1;
    Checked({origin.x + static_cast<int>(width) - 1, origin.y + static_cast<int>(height) - 1});
    const auto x_bits = LocalBits(width), y_bits = LocalBits(height);
    const auto per_point = command == 5 ? x_bits + y_bits : bits * 2;
    Require(count - (command == 6 ? 1 : 0) <= r_.Remaining() / per_point,
            "V4 bounds path count exceeds payload");
    path.points.reserve(static_cast<std::size_t>(count));
    V4Point local{0, 0};
    while (path.points.size() < count) {
        if (command == 5 || path.points.empty()) {
            local.x = static_cast<int>(r_.ReadBits(x_bits));
            local.y = static_cast<int>(r_.ReadBits(y_bits));
        } else {
            local.x += Signed(r_, bits);
            local.y += Signed(r_, bits);
        }
        Require(local.x >= 0 && static_cast<unsigned>(local.x) < width &&
                local.y >= 0 && static_cast<unsigned>(local.y) < height,
                "V4 local path point outside bounds");
        path.points.push_back({origin.x + local.x, origin.y + local.y});
    }
    return path;
}

std::vector<V4Figure> Extended::Read(unsigned command) {
    if (command >= 14) throw DecodeError("V4 scope command dispatched as geometry");
    if (command == 11) {
        const auto mask = r_.ReadBits(3);
        Require(mask != 0, "Empty v4 style change");
        if ((mask & 1) != 0) style_.fill = Color();
        if ((mask & 2) != 0) style_.stroke = Color();
        if ((mask & 4) != 0) style_.stroke_width = r_.ReadBits(h_.scalar_bits) + 1;
        return {};
    }
    if (command == 9) {
        const auto distance = r_.ReadBits(3) + 1;
        Require(distance >= 2 && distance <= history_.size(), "V4 repeat back has no matching figure");
        const auto& source = scene_[history_[history_.size() - distance]];
        const auto cost = V4FigureResources(source);
        Need(cost.figures, cost.points, cost.text_bytes);
        return {Translated(source, Translation(), style_)};
    }
    if (command == 12) {
        Require(!history_.empty(), "V4 repeat color run has no previous figure");
        const bool stroke = r_.ReadBits(1) != 0;
        const auto delta = Translation();
        const auto count = r_.ReadCompactV4() + 2;
        const auto& original = scene_[history_.back()];
        const auto cost = V4FigureResources(original);
        Need(count * cost.figures, count * cost.points, count * cost.text_bytes);
        const bool changes = r_.ReadBits(1) != 0;
        std::vector<V4Figure> result;
        result.reserve(static_cast<std::size_t>(count));
        auto current = style_;
        for (std::uint64_t i = 0; i < count; ++i) {
            if (i != 0 && changes) {
                current = style_;
                if (stroke) current.stroke = Color(); else current.fill = Color();
            }
            const auto& source = result.empty() ? original : result.back();
            result.push_back(Translated(source, delta, current));
        }
        style_ = current;
        return result;
    }
    if (command == 10) {
        const bool delta = r_.ReadBits(1) != 0;
        const auto bits = delta ? 3 + r_.ReadBits(2) : 0;
        const auto count = r_.ReadCompactV4() + 2;
        Need(count, count);
        const auto per_point = delta ? 2 * bits : h_.x_bits + h_.y_bits;
        Require(count - 1 <= r_.Remaining() / per_point, "V4 dot run count exceeds payload");
        std::vector<V4Figure> result;
        result.reserve(static_cast<std::size_t>(count));
        auto p = Point();
        for (std::uint64_t i = 0; i < count; ++i) {
            if (i != 0) p = delta ? Delta(p, bits) : Point();
            result.push_back({V4FigureKind::dot, style_, {p}, false, 0});
        }
        return result;
    }
    if (command >= 4 && command <= 6) return {Path(command)};
    Need(1, command == 2 || command == 8 ? 3 : 2);
    V4Figure figure{V4FigureKind::line, style_, {}, false, 0};
    switch (command) {
    case 0: figure.points = Sequence(2); break;
    case 1: {
        const bool vertical = r_.ReadBits(1) != 0;
        const auto bits = 3 + r_.ReadBits(2);
        const auto a = Point();
        auto b = a;
        const auto delta = Signed(r_, bits);
        if (vertical) b.y += delta; else b.x += delta;
        figure.points = {a, Checked(b)};
        break;
    }
    case 2:
        figure.kind = r_.ReadBits(1) != 0 ? V4FigureKind::ellipse : V4FigureKind::rectangle;
        figure.points = Sequence(3);
        break;
    case 3: {
        figure.kind = V4FigureKind::wave;
        figure.closed = r_.ReadBits(1) != 0;
        const bool negative = r_.ReadBits(1) != 0;
        const auto magnitude = static_cast<int>(r_.ReadBits(h_.scalar_bits) + 1);
        figure.depth = negative ? -magnitude : magnitude;
        figure.points = Sequence(2);
        break;
    }
    case 7: {
        const bool vertical = r_.ReadBits(1) != 0;
        const auto fixed = ReadV4Coordinate(r_, vertical ? h_.size.width : h_.size.height);
        const auto start = ReadV4Coordinate(r_, vertical ? h_.size.height : h_.size.width);
        const auto end = ReadV4Coordinate(r_, vertical ? h_.size.height : h_.size.width);
        figure.points = vertical ? std::vector<V4Point>{{fixed, start}, {fixed, end}} :
                                   std::vector<V4Point>{{start, fixed}, {end, fixed}};
        break;
    }
    case 8: {
        figure.kind = V4FigureKind::ellipse;
        const auto a = Point(), b = Point();
        const bool negative = r_.ReadBits(1) != 0;
        const auto magnitude = static_cast<int>(r_.ReadBits(h_.scalar_bits) + 1);
        const auto depth = negative ? -magnitude : magnitude;
        const double dx = b.x - a.x, dy = b.y - a.y;
        const auto length = std::sqrt(dx * dx + dy * dy);
        Require(length != 0, "Invalid v4 ellipse depth axis");
        const auto x = (a.x + b.x) / 2.0 + (-dy / length) * depth;
        const auto y = (a.y + b.y) / 2.0 + (dx / length) * depth;
        const auto rx = std::round(x), ry = std::round(y);
        Require(std::abs(x - rx) <= 1e-9 && std::abs(y - ry) <= 1e-9, "Nonintegral v4 ellipse depth point");
        figure.points = {a, b, Checked({static_cast<int>(rx), static_cast<int>(ry)})};
        break;
    }
    default: throw DecodeError("Invalid v4 extended command");
    }
    return {std::move(figure)};
}
}

std::vector<V4Figure> ReadV4Extended(unsigned command, BitReader& reader, const V4Header& header,
    V4Style& style, const std::vector<V4Figure>& scene, const std::vector<std::size_t>& history,
    unsigned figures, unsigned points, unsigned text) {
    return Extended(reader, header, style, scene, history, figures, points, text).Read(command);
}
}
