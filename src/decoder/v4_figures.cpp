#include "decoder/v4_figures.h"
#include <algorithm>

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) {
    if (!valid) throw DecodeError(message);
}
bool Same(V4Point a, V4Point b) { return a.x == b.x && a.y == b.y; }
bool Same(V4Style a, V4Style b) {
    return a.fill == b.fill && a.stroke == b.stroke && a.stroke_width == b.stroke_width;
}
void Restyle(V4Figure& figure, V4Style style) {
    if (figure.kind == V4FigureKind::raster) return;
    if (figure.kind == V4FigureKind::group && Same(figure.style, style)) return;
    figure.style = style;
    for (auto& child : figure.children) Restyle(child, style);
}
void Shift(V4Figure& figure, V4Point delta, const V4Header& header) {
    for (auto& p : figure.points) {
        p.x += delta.x; p.y += delta.y;
        Require(V4CoordinateInRange(p.x, header.size.width) && V4CoordinateInRange(p.y, header.size.height),
                "V4 repeated point outside coordinate range");
    }
    for (auto& child : figure.children) Shift(child, delta, header);
}
}
V4Resources V4FigureResources(const V4Figure& figure) {
    V4Resources result{1, figure.points.size(), figure.text ? figure.text->utf8.size() : 0};
    for (const auto& child : figure.children) {
        const auto cost = V4FigureResources(child);
        result.figures += cost.figures; result.points += cost.points;
        result.text_bytes += cost.text_bytes;
    }
    return result;
}
void ValidateV4Figure(const V4Figure& figure, const V4Header& header) {
    Require(figure.style.stroke_width >= 1 && figure.style.stroke_width <= std::max(header.size.width, header.size.height),
            "Invalid v4 stroke width");
    for (const auto p : figure.points)
        Require(V4CoordinateInRange(p.x, header.size.width) && V4CoordinateInRange(p.y, header.size.height),
                "V4 point outside coordinate range");
    if (figure.kind == V4FigureKind::dot) Require(figure.style.stroke.has_value(), "V4 dot requires stroke");
    if (figure.kind == V4FigureKind::rectangle || figure.kind == V4FigureKind::ellipse)
        Require(!Same(figure.points[0], figure.points[1]) && !Same(figure.points[0], figure.points[2]) &&
                !Same(figure.points[1], figure.points[2]), "Duplicate v4 area control points");
    if (figure.kind == V4FigureKind::wave)
        Require(figure.depth != 0 && static_cast<unsigned>(figure.depth < 0 ? -figure.depth : figure.depth) <=
                std::max(header.size.width, header.size.height), "Invalid v4 wave depth");
    if (figure.kind == V4FigureKind::group) {
        Require(!figure.children.empty(), "Empty v4 group");
        for (const auto& child : figure.children) {
            Require(child.kind != V4FigureKind::raster, "V4 raster layer cannot be nested in group");
            ValidateV4Figure(child, header);
        }
    }
    if (figure.kind == V4FigureKind::raster) {
        Require(figure.raster.has_value() && figure.points.size() == 1, "Invalid v4 raster layer");
        const auto& raster = *figure.raster;
        Require(raster.profile == header.profile && raster.width >= 1 && raster.width <= 256 &&
                raster.height >= 1 && raster.height <= 256 && raster.pixels.size() == raster.width * raster.height,
                "Invalid v4 raster dimensions/profile");
    }
    if (figure.kind == V4FigureKind::text) {
        Require(figure.text.has_value() && figure.points.size() == 1, "Invalid v4 text figure");
        const auto& text = *figure.text;
        Require(!text.width || (*text.width >= 1 && *text.width <= header.size.width), "Invalid v4 text width");
        Require(text.font_size >= 1 && text.font_size <= std::max(header.size.width, header.size.height), "Invalid v4 text font size");
        Require(text.align < 3, "Invalid v4 text alignment");
    }
}
V4Figure RepeatV4Figure(const V4Figure& source, V4Point delta, V4Style style, const V4Header& header) {
    auto figure = source; // Caller checks the complete tree's cost before copying.
    Shift(figure, delta, header);
    Restyle(figure, style);
    return figure;
}
}
