#include "rendering/v4_renderer.h"
#include "rendering/v4_dot.h"
#include "rendering/v4_line.h"
#include "rendering/v4_rectangle.h"
#include "rendering/v4_path.h"
#include "rendering/v4_wave.h"
#include "rendering/v4_ellipse.h"
#include "decoder/v3_palette.h"
#include "decoder/v4_figures.h"
#include <algorithm>
#include <functional>

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) { if (!valid) throw DecodeError(message); }
void Pixel(Image& image, unsigned x, unsigned y, std::uint32_t argb) {
    const auto offset = (static_cast<std::size_t>(y) * image.width + x) * 4;
    image.rgba[offset] = static_cast<std::uint8_t>(argb >> 16);
    image.rgba[offset + 1] = static_cast<std::uint8_t>(argb >> 8);
    image.rgba[offset + 2] = static_cast<std::uint8_t>(argb);
    image.rgba[offset + 3] = static_cast<std::uint8_t>(argb >> 24);
}
}
Image RenderV4(const V4Document& document, std::uint64_t pixel_budget, V4TextPainter* text) {
    Require(pixel_budget <= 16777216, "V4 render pixel budget may only be lowered");
    const auto& header = document.header;
    Require(header.size.width >= 1 && header.size.width <= kMaximumCanvasSide &&
            header.size.height >= 1 && header.size.height <= kMaximumCanvasSide, "Invalid v4 render dimensions");
    Require(header.mode == V4Mode::vector || header.mode == V4Mode::mixed, "Invalid v4 render mode");
    const auto palette = V3Palette(header.profile);
    Require(!header.background || *header.background < palette.size(), "Invalid v4 render background");
    // Canonical profiles have opaque colors; transparency is a skipped raster ref.
    for (const auto color : palette) Require((color >> 24) == 255, "Nonopaque canonical v4 palette color");
    Require(document.figures.size() <= 65536, "V4 render figure budget exceeded");
    std::uint64_t pixels = 0, nodes = 0, points = 0;
    std::uint64_t work = header.background ? static_cast<std::uint64_t>(header.size.width) * header.size.height : 0;
    Require(work <= pixel_budget, "V4 render pixel work budget exceeded");
    bool raster_seen = false;
    bool text_seen = false;
    // Complete preflight before allocating output. Do not silently omit unsupported shapes.
    std::function<void(const V4Figure&, unsigned)> preflight;
    preflight = [&](const V4Figure& figure, unsigned depth) {
        Require(++nodes <= 65536, "V4 render figure budget exceeded");
        points += figure.points.size();
        Require(points <= 262144, "V4 render point budget exceeded");
        Require(figure.style.stroke_width >= 1 && figure.style.stroke_width <= std::max(header.size.width, header.size.height),
                "Invalid v4 render stroke width");
        Require(!figure.style.fill || *figure.style.fill < palette.size(), "Invalid v4 render fill reference");
        Require(!figure.style.stroke || *figure.style.stroke < palette.size(), "Invalid v4 render stroke reference");
        if (figure.kind == V4FigureKind::group) {
            Require(depth < 32, "V4 render group depth budget exceeded");
            Require(figure.points.empty() && !figure.text && !figure.raster && !figure.children.empty(), "Invalid v4 render group");
            for (const auto& child : figure.children) preflight(child, depth + 1);
            return;
        }
        if (figure.kind == V4FigureKind::dot) {
            Require(figure.points.size() == 1 && figure.children.empty() && !figure.text && !figure.raster, "Invalid v4 render dot");
            ValidateV4Figure(figure, header);
            work += V4DotPixels(figure.points[0], figure.style.stroke_width, {header.size.width, header.size.height});
            Require(work <= pixel_budget, "V4 render pixel work budget exceeded");
            return;
        }
        if (figure.kind == V4FigureKind::line) {
            Require(figure.points.size() == 2 && figure.children.empty() && !figure.text && !figure.raster,
                    "Invalid v4 render line");
            ValidateV4Figure(figure, header);
            if (!figure.style.stroke) return;
            work += V4LinePixels(figure.points[0], figure.points[1], figure.style.stroke_width,
                                    {header.size.width, header.size.height});
            Require(work <= pixel_budget, "V4 render pixel work budget exceeded");
            return;
        }
        if (figure.kind == V4FigureKind::rectangle) {
            Require(figure.points.size() == 3 && figure.children.empty() && !figure.text && !figure.raster, "Invalid v4 render rectangle");
            ValidateV4Figure(figure, header);
            work += V4RectanglePixels(figure, {header.size.width, header.size.height});
            Require(work <= pixel_budget, "V4 render pixel work budget exceeded");
            return;
        }
        if (figure.kind == V4FigureKind::path) {
            Require(figure.points.size() >= (figure.closed ? 3u : 2u) && figure.children.empty() && !figure.text && !figure.raster,
                    "Invalid v4 render path");
            ValidateV4Figure(figure, header);
            work += V4PathPixels(figure, {header.size.width, header.size.height});
            Require(work <= pixel_budget, "V4 render pixel work budget exceeded");
            return;
        }
        if (figure.kind == V4FigureKind::wave) {
            Require(figure.points.size() == 2 && figure.children.empty() && !figure.text && !figure.raster,
                    "Invalid v4 render wave");
            // Validate before abs(depth) in the shared model validator.
            const auto limit = static_cast<int>(std::max(header.size.width, header.size.height));
            Require(figure.depth >= -limit && figure.depth <= limit && figure.depth != 0, "Invalid v4 render wave depth");
            ValidateV4Figure(figure, header);
            work += V4WavePixels(figure, {header.size.width, header.size.height});
            Require(work <= pixel_budget, "V4 render pixel work budget exceeded");
            return;
        }
        if (figure.kind == V4FigureKind::ellipse) {
            Require(figure.points.size() == 3 && figure.children.empty() && !figure.text && !figure.raster,
                    "Invalid v4 render ellipse");
            ValidateV4Figure(figure, header);
            work += V4EllipsePixels(figure, {header.size.width, header.size.height});
            Require(work <= pixel_budget, "V4 render pixel work budget exceeded");
            return;
        }
        if (figure.kind == V4FigureKind::text) {
            Require(figure.points.size() == 1 && figure.children.empty() && figure.text && !figure.raster,
                    "Invalid v4 render text");
            ValidateV4Figure(figure, header);
            if (!text) throw UnsupportedDecode("V4 rendering requires a text adapter");
            const auto cost = text->Prepare(figure, header);
            Require(cost <= pixel_budget - work, "V4 render text panel work budget exceeded");
            work += cost;
            text_seen = true;
            return;
        }
        Require(figure.kind == V4FigureKind::raster, "Invalid v4 render figure kind");
        Require(header.mode == V4Mode::mixed && depth == 0 && figure.children.empty() && !figure.text,
                "Invalid v4 render raster placement");
        ValidateV4Figure(figure, header);
        const auto& raster = *figure.raster;
        Require(!raster.transparent || *raster.transparent < palette.size(), "Invalid raster transparent reference");
        pixels += raster.pixels.size();
        Require(pixels <= 1048576, "V4 render raster pixel budget exceeded");
        for (const auto ref : raster.pixels) Require(ref < palette.size(), "Invalid raster color reference");
        const auto origin = figure.points[0];
        const auto visible_width = std::max(0, std::min(static_cast<int>(header.size.width), origin.x + static_cast<int>(raster.width)) - std::max(0, origin.x));
        const auto visible_height = std::max(0, std::min(static_cast<int>(header.size.height), origin.y + static_cast<int>(raster.height)) - std::max(0, origin.y));
        work += static_cast<std::uint64_t>(visible_width) * static_cast<unsigned>(visible_height);
        Require(work <= pixel_budget, "V4 render pixel work budget exceeded");
        raster_seen = true;
    };
    for (const auto& figure : document.figures) preflight(figure, 0);
    Require(header.mode != V4Mode::mixed || raster_seen, "V4 mixed render document has no raster layer");
    Image result{header.size.width, header.size.height, 4,
        std::vector<std::uint8_t>(static_cast<std::size_t>(header.size.width) * header.size.height * 4)};
    if (header.background) {
        const auto color = palette[*header.background];
        for (unsigned y = 0; y < result.height; ++y)
            for (unsigned x = 0; x < result.width; ++x) Pixel(result, x, y, color);
    }
    auto remaining = pixel_budget - work;
    std::function<void(const V4Figure&)> draw;
    draw = [&](const V4Figure& figure) {
        if (figure.kind == V4FigureKind::group) {
            for (const auto& child : figure.children) draw(child);
            return;
        }
        if (figure.kind == V4FigureKind::dot) {
            PaintV4Dot(result, figure.points[0], figure.style.stroke_width, palette[*figure.style.stroke]);
            return;
        }
        if (figure.kind == V4FigureKind::line) {
            if (figure.style.stroke)
                PaintV4Line(result, figure.points[0], figure.points[1], figure.style.stroke_width, palette[*figure.style.stroke]);
            return;
        }
        if (figure.kind == V4FigureKind::rectangle) {
            PaintV4Rectangle(result, figure, palette);
            return;
        }
        if (figure.kind == V4FigureKind::path) {
            PaintV4Path(result, figure, palette);
            return;
        }
        if (figure.kind == V4FigureKind::wave) {
            PaintV4Wave(result, figure, palette);
            return;
        }
        if (figure.kind == V4FigureKind::ellipse) {
            PaintV4Ellipse(result, figure, palette);
            return;
        }
        if (figure.kind == V4FigureKind::text) {
            text->Paint(result, figure, remaining);
            return;
        }
        const auto& raster = *figure.raster;
        const auto origin = figure.points[0];
        const auto left = std::max(0, origin.x), top = std::max(0, origin.y);
        const auto right = std::min(static_cast<int>(result.width), origin.x + static_cast<int>(raster.width));
        const auto bottom = std::min(static_cast<int>(result.height), origin.y + static_cast<int>(raster.height));
        for (int y = top; y < bottom; ++y) {
            for (int x = left; x < right; ++x) {
                const auto source = static_cast<std::size_t>(y - origin.y) * raster.width + static_cast<unsigned>(x - origin.x);
                const auto ref = raster.pixels[source];
                if (raster.transparent && ref == *raster.transparent) continue;
                Pixel(result, static_cast<unsigned>(x), static_cast<unsigned>(y), palette[ref]);
            }
        }
    };
    for (const auto& figure : document.figures) draw(figure);
    if (text_seen) text->Finish(result);
    return result;
}
}
