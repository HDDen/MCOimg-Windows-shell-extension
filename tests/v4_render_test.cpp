#include "rendering/v4_renderer.h"
#include "rendering/v4_polygon.h"
#include "rendering/v4_miter.h"
#include "rendering/v4_quad_stroke.h"
#include "rendering/scaling.h"
#include <algorithm>
#include <limits>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool valid, const std::string& message) { if (!valid) throw std::runtime_error(message); }
template<class Function> void Reject(Function action, bool unsupported = false) {
    try { action(); }
    catch (const mcoimg::UnsupportedDecode&) { Check(unsupported, "Damage classified as unsupported rendering"); return; }
    catch (const mcoimg::DecodeError&) { Check(!unsupported, "Supported render subset failed to decode"); return; }
    throw std::runtime_error("Invalid/unsupported render input accepted");
}
class Corpus {
public:
    explicit Corpus(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        Check(file.is_open(), "Missing v4-render corpus; run the documented accepted Dart capture");
        const auto size = std::filesystem::file_size(path);
        Check(size >= 12 && size <= 64 * 1024 * 1024, "Invalid render corpus size");
        data_.resize(static_cast<std::size_t>(size));
        file.read(reinterpret_cast<char*>(data_.data()), static_cast<std::streamsize>(size));
        Check(file.gcount() == static_cast<std::streamsize>(size) && file.peek() == std::char_traits<char>::eof(), "Render corpus changed");
    }
    std::vector<std::uint8_t> Take(std::size_t length) {
        Check(length <= data_.size() - offset_, "Truncated render corpus");
        const auto begin = data_.begin() + static_cast<std::ptrdiff_t>(offset_);
        offset_ += length;
        return {begin, begin + static_cast<std::ptrdiff_t>(length)};
    }
    unsigned Integer(unsigned bytes) {
        const auto data = Take(bytes);
        unsigned value = 0;
        for (unsigned i = 0; i < bytes; ++i) value |= static_cast<unsigned>(data[i]) << (8 * i);
        return value;
    }
    std::string String(std::size_t length) { const auto data = Take(length); return {data.begin(), data.end()}; }
    bool Done() const { return offset_ == data_.size(); }
private:
    std::vector<std::uint8_t> data_;
    std::size_t offset_ = 0;
};
bool Supported(const mcoimg::V4Figure& figure) {
    if (figure.kind == mcoimg::V4FigureKind::group)
        return std::all_of(figure.children.begin(), figure.children.end(), Supported);
    if (figure.kind == mcoimg::V4FigureKind::line)
        return figure.points.size() == 2;
    if (figure.kind == mcoimg::V4FigureKind::rectangle) {
        return figure.points.size() == 3;
    }
    if (figure.kind == mcoimg::V4FigureKind::path)
        return figure.points.size() >= (figure.closed ? 3u : 2u);
    if (figure.kind == mcoimg::V4FigureKind::wave)
        return figure.points.size() == 2;
    if (figure.kind == mcoimg::V4FigureKind::ellipse) return figure.points.size() == 3;
    return figure.kind == mcoimg::V4FigureKind::raster || figure.kind == mcoimg::V4FigureKind::dot;
}
}

int main() {
    try {
        Corpus corpus(std::filesystem::path(MCOIMG_V4_RENDER_REFERENCE_DIR) / "cases.bin");
        Check(corpus.String(8) == "MCOV4P01" && corpus.Integer(4) == 2368, "Wrong frozen render corpus");
        unsigned compared = 0, compositor = 0, unsupported = 0;
        for (unsigned i = 0; i < 2368; ++i) {
            const auto name_size = corpus.Integer(2);
            Check(name_size > 0 && name_size <= 512, "Invalid render case name");
            const auto name = corpus.String(name_size);
            try {
                const auto input_size = corpus.Integer(4);
                Check(input_size >= 3 && input_size <= mcoimg::kImageInputLimit, "Invalid render fixture input size");
                const auto input = corpus.Take(input_size);
                const auto width = corpus.Integer(2), height = corpus.Integer(2), rgba_size = corpus.Integer(4);
                Check(width >= 1 && width <= 256 && height >= 1 && height <= 256 && rgba_size == width * height * 4,
                      "Invalid render fixture dimensions");
                const auto expected = corpus.Take(rgba_size);
                const auto document = mcoimg::ParseV4Document(input);
                Check(document.header.size.width == width && document.header.size.height == height, "Parsed render dimensions differ");
                const auto supported = std::all_of(document.figures.begin(), document.figures.end(), Supported);
                if (!supported) { Reject([&] { mcoimg::RenderV4(document); }, true); ++unsupported; continue; }
                const auto rendered = mcoimg::RenderV4(document);
                Check(rendered.format_version == 4 && rendered.width == width && rendered.height == height && rendered.rgba == expected,
                      "V4 compositor pixels differ from frozen Dart");
                const auto scaled = mcoimg::ScaleNearest(rendered, {width * 2, height * 2});
                Check(scaled.width == width * 2 && scaled.height == height * 2 && scaled.format_version == 4, "Scaled compositor size/version");
                for (unsigned y = 0; y < scaled.height; ++y)
                    for (unsigned x = 0; x < scaled.width; ++x)
                        for (unsigned c = 0; c < 4; ++c)
                            Check(scaled.rgba[(y * scaled.width + x) * 4 + c] == expected[((y / 2) * width + x / 2) * 4 + c],
                                  "Nearest scaling changed compositor pixels");
                ++compared;
                if (name.find("compositor/") == 0) ++compositor;
            } catch (const std::exception& error) { throw std::runtime_error(name + ": " + error.what()); }
        }
        Check(corpus.Done() && compared == 2368 && compositor == 144 && unsupported == 0, "Incomplete raster/vector compositor coverage");
        const auto empty = mcoimg::ParseV4Document({0x14, 0, 0, 0, 0});
        auto invalid = empty; invalid.header.size.width = 0;
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = empty; invalid.header.size.height = 257;
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = empty; invalid.header.background = std::uint16_t{65535};
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = empty; invalid.header.mode = mcoimg::V4Mode::mixed;
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = empty;
        invalid.figures.push_back({mcoimg::V4FigureKind::text, {std::nullopt, std::uint16_t{1}, 1}, {{0, 0}}, false, 0});
        // Missing text payload is malformed; valid text requires a platform adapter.
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid.figures[0].text = mcoimg::V4Text{std::nullopt, 1, 0, "A"};
        Reject([&] { mcoimg::RenderV4(invalid); }, true);
        auto layer = empty; layer.header.mode = mcoimg::V4Mode::mixed;
        mcoimg::V4Figure raster{mcoimg::V4FigureKind::raster, {std::nullopt, std::nullopt, 1}, {{0, 0}}, false, 0};
        raster.raster = mcoimg::V3Raster{1, 1, 0, std::nullopt, {0}};
        layer.figures.push_back(raster);
        Check(mcoimg::RenderV4(layer).rgba == std::vector<std::uint8_t>({255, 255, 255, 255}), "Literal white layer pixels");
        invalid = layer; invalid.figures[0].raster->pixels[0] = 65535;
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = layer; invalid.figures[0].raster->transparent = std::uint16_t{65535};
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = layer; invalid.figures[0].raster->pixels.clear();
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = layer; invalid.figures[0].raster->profile = 1;
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = layer; invalid.figures[0].points[0].x = 2;
        Reject([&] { mcoimg::RenderV4(invalid); });
        auto maximum = empty; maximum.header.size = {256, 256};
        const auto white = mcoimg::RenderV4(maximum);
        Check(white.rgba.size() == 256u * 256u * 4u && std::all_of(white.rgba.begin(), white.rgba.end(), [](auto byte) { return byte == 255; }),
              "Maximum canvas background buffer");
        maximum.header.background.reset();
        const auto clear = mcoimg::RenderV4(maximum);
        Check(std::all_of(clear.rgba.begin(), clear.rgba.end(), [](auto byte) { return byte == 0; }), "Transparent RGB was not zeroed");
        auto axis = empty;
        axis.header.size = {3, 3}; axis.header.background.reset();
        axis.figures.push_back({mcoimg::V4FigureKind::line, {std::nullopt, std::uint16_t{1}, 1}, {{0, 1}, {2, 1}}, false, 0});
        std::vector<std::uint8_t> axis_pixels(36, 0);
        axis_pixels[15] = axis_pixels[19] = axis_pixels[23] = 255;
        Check(mcoimg::RenderV4(axis, 3).rgba == axis_pixels, "Literal horizontal line pixels and budget");
        Reject([&] { mcoimg::RenderV4(axis, 2); });
        invalid = axis; invalid.figures[0].points.pop_back();
        Reject([&] { mcoimg::RenderV4(invalid); });
        auto invisible_line = axis; invisible_line.figures[0].style.stroke.reset();
        Check(mcoimg::RenderV4(invisible_line, 0).rgba == std::vector<std::uint8_t>(36, 0), "Unstroked axis line is invisible and consumes no paint visits");
        invisible_line.figures[0].points = {{0, 0}, {2, 2}};
        Check(mcoimg::RenderV4(invisible_line, 0).rgba == std::vector<std::uint8_t>(36, 0), "Unstroked oblique line is invisible");
        invisible_line.figures[0].points.pop_back();
        Reject([&] { mcoimg::RenderV4(invisible_line); });
        auto diagonal = axis; diagonal.figures[0].points = {{0, 0}, {2, 2}};
        std::vector<std::uint8_t> diagonal_pixels(36, 0);
        diagonal_pixels[3] = diagonal_pixels[19] = diagonal_pixels[35] = 255;
        Check(mcoimg::RenderV4(diagonal, 3).rgba == diagonal_pixels, "Literal diagonal pixels and budget");
        Reject([&] { mcoimg::RenderV4(diagonal, 2); });
        auto clipped_axis = axis; clipped_axis.figures[0].points = {{-16, -16}, {-15, -16}};
        Reject([&] { mcoimg::RenderV4(clipped_axis); });
        clipped_axis.figures[0].style.stroke.reset();
        Reject([&] { mcoimg::RenderV4(clipped_axis); });
        // A 3x3 canvas permits one pixel of overscan, not the 256x256 margin.
        clipped_axis = axis; clipped_axis.figures[0].points = {{0, -1}, {2, -1}};
        Check(mcoimg::RenderV4(clipped_axis, 0).rgba == std::vector<std::uint8_t>(36, 0), "Clipped line consumes no paint visits");
        auto rectangle = axis;
        rectangle.figures[0] = {mcoimg::V4FigureKind::rectangle, {std::uint16_t{0}, std::uint16_t{1}, 1}, {{0, 0}, {2, 2}, {2, 0}}, false, 0};
        std::vector<std::uint8_t> rectangle_pixels(36, 0);
        for (unsigned pixel = 0; pixel < 9; ++pixel) rectangle_pixels[pixel * 4 + 3] = 255;
        rectangle_pixels[16] = rectangle_pixels[17] = rectangle_pixels[18] = 255;
        Check(mcoimg::RenderV4(rectangle, 12).rgba == rectangle_pixels, "Literal closed rectangle fill/stroke order and hole");
        Reject([&] { mcoimg::RenderV4(rectangle, 11); });
        invalid = rectangle; invalid.figures[0].points.pop_back();
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = rectangle; invalid.figures[0].points[2] = invalid.figures[0].points[0];
        Reject([&] { mcoimg::RenderV4(invalid); });
        auto no_paint_rectangle = rectangle;
        no_paint_rectangle.figures[0].style.fill.reset(); no_paint_rectangle.figures[0].style.stroke.reset();
        no_paint_rectangle.figures[0].points = {{1, 0}, {1, 2}, {2, 1}};
        Check(mcoimg::RenderV4(no_paint_rectangle, 0).rgba == std::vector<std::uint8_t>(36, 0), "No-paint rotated rectangle consumes no visits");
        no_paint_rectangle.figures[0].style.stroke = std::uint16_t{1};
        std::vector<std::uint8_t> diamond_pixels(36, 0);
        diamond_pixels[7] = diamond_pixels[15] = diamond_pixels[23] = diamond_pixels[31] = 255;
        Check(mcoimg::RenderV4(no_paint_rectangle, 4).rgba == diamond_pixels, "Literal rotated stroke hole and budget");
        Reject([&] { mcoimg::RenderV4(no_paint_rectangle, 3); });
        std::swap(no_paint_rectangle.figures[0].points[0], no_paint_rectangle.figures[0].points[1]);
        Check(mcoimg::RenderV4(no_paint_rectangle, 4).rgba == diamond_pixels, "Reversed rotated stroke preserves hole");
        auto path = axis;
        path.figures[0] = {mcoimg::V4FigureKind::path, {std::uint16_t{1}, std::nullopt, 1}, {{0, 0}, {2, 0}, {0, 2}}, false, 0};
        std::vector<std::uint8_t> triangle_pixels(36, 0); triangle_pixels[19] = 255;
        Check(mcoimg::RenderV4(path, 1).rgba == triangle_pixels, "Open path fill closes implicitly");
        Reject([&] { mcoimg::RenderV4(path, 0); });
        path.figures[0].closed = true;
        Check(mcoimg::RenderV4(path, 1).rgba == triangle_pixels, "Closed path fill matches open fill");
        path.figures[0].closed = false; path.figures[0].points = {{0, 0}, {2, 2}};
        Check(mcoimg::RenderV4(path, 0).rgba == std::vector<std::uint8_t>(36, 0), "Two-point fill is empty");
        path.figures[0].closed = true;
        Reject([&] { mcoimg::RenderV4(path); });
        path.figures[0].closed = false; path.figures[0].points.pop_back();
        Reject([&] { mcoimg::RenderV4(path); });
        path.figures[0].points = {{0, 0}, {2, 0}, {0, 2}}; path.figures[0].style.stroke = std::uint16_t{1};
        Reject([&] { mcoimg::RenderV4(path, 0); });
        path.figures[0].style.fill.reset(); path.figures[0].style.stroke.reset();
        Check(mcoimg::RenderV4(path, 0).rgba == std::vector<std::uint8_t>(36, 0), "No-paint path consumes no visits");
        path.figures[0].points[0].y = -2;
        Reject([&] { mcoimg::RenderV4(path); });
        const std::array<std::vector<mcoimg::V4RasterPoint>, 2> contour{{{{0.5f, 0.5f}, {2.5f, 0.5f}, {2.5f, 2.5f}, {0.5f, 2.5f}}, {}}};
        const auto winding = mcoimg::ScanV4WindingContours(contour, {3, 3}, {4, 4});
        Check(winding[0].empty() && winding[1] == std::vector<std::pair<int, int>>{{1, 3}} && winding[2] == winding[1],
              "Exact winding point/intersection budget retains literal coverage");
        Reject([&] { mcoimg::ScanV4WindingContours(contour, {3, 3}, {3, 4}); });
        Reject([&] { mcoimg::ScanV4WindingContours(contour, {3, 3}, {4, 3}); });
        Reject([&] { mcoimg::ScanV4WindingContours(contour, {3, 3}, {262145, 4}); });
        Reject([&] { mcoimg::ScanV4WindingContours(contour, {3, 3}, {4, 1048577}); });
        auto stroked_path = axis;
        stroked_path.figures[0].kind = mcoimg::V4FigureKind::path;
        Check(mcoimg::RenderV4(stroked_path, 3).rgba == axis_pixels, "Two-point open path stroke matches line");
        Reject([&] { mcoimg::RenderV4(stroked_path, 2); });
        std::reverse(stroked_path.figures[0].points.begin(), stroked_path.figures[0].points.end());
        Check(mcoimg::RenderV4(stroked_path, 3).rgba == axis_pixels, "Reversed open stroke retains square caps");
        stroked_path.figures[0].points = {{1, 1}, {1, 1}, {1, 1}};
        Check(mcoimg::RenderV4(stroked_path, 1).rgba == triangle_pixels, "Coincident open vertices retain square cap");
        stroked_path.figures[0].closed = true;
        Check(mcoimg::RenderV4(stroked_path, 1).rgba == triangle_pixels, "Coincident closed vertices also retain square cap");
        const std::vector<mcoimg::V4RasterPoint> segment{{0.5f, 1.5f}, {2.5f, 1.5f}};
        const auto square_caps = mcoimg::StrokeV4Polyline(segment, false, 1, {3, 3}, {5, 2});
        Check(square_caps[0].empty() && square_caps[1] == std::vector<std::pair<int, int>>{{0, 3}} && square_caps[2].empty(),
              "Exact expanded stroke/intersection limits preserve literal caps");
        Reject([&] { mcoimg::StrokeV4Polyline(segment, false, 1, {3, 3}, {4, 2}); });
        Reject([&] { mcoimg::StrokeV4Polyline(segment, false, 1, {3, 3}, {5, 1}); });
        auto ellipse = axis;
        ellipse.figures[0].kind = mcoimg::V4FigureKind::ellipse;
        ellipse.figures[0].points = {{0, 1}, {2, 1}, {1, 1}};
        ellipse.figures[0].style.fill = std::uint16_t{0};
        Check(mcoimg::RenderV4(ellipse, 3).rgba == axis_pixels, "Thin ellipse uses square-cap line, fill is empty");
        Reject([&] { mcoimg::RenderV4(ellipse, 2); });
        ellipse.figures[0].style.stroke.reset();
        Check(mcoimg::RenderV4(ellipse, 0).rgba == std::vector<std::uint8_t>(36, 0), "Thin ellipse fill is empty");
        ellipse.header.size = {256, 256};
        ellipse.figures[0].points = {{64, 128}, {192, 128}, {128, 192}};
        // Frozen circle-closed-fill-w1-d0-bgclear contains 12835 filled pixels.
        const auto ellipse_pixels = mcoimg::RenderV4(ellipse, 12835).rgba;
        Check(ellipse_pixels[(128 * 256 + 128) * 4 + 3] == 255 && ellipse_pixels[3] == 0, "Ellipse interior/exterior");
        Reject([&] { mcoimg::RenderV4(ellipse, 12834); });
        auto ellipse_group = ellipse;
        mcoimg::V4Figure group;
        group.kind = mcoimg::V4FigureKind::group;
        group.children = ellipse.figures;
        ellipse_group.figures = {group};
        Check(mcoimg::RenderV4(ellipse_group, 12835).rgba == ellipse_pixels, "Ellipse fill retains group drawing");
        ellipse.figures[0].style.stroke = std::uint16_t{1};
        // Frozen circle stroke has 404 pixels, charged after 12835 fill visits.
        const auto filled_ellipse_stroke = mcoimg::RenderV4(ellipse, 13239).rgba;
        Check(filled_ellipse_stroke[(128 * 256 + 128) * 4] == 255 &&
              filled_ellipse_stroke[(128 * 256 + 192) * 4] == 0, "Ellipse stroke overlays its fill");
        Reject([&] { mcoimg::RenderV4(ellipse, 13238); });
        ellipse.figures[0].style.fill.reset();
        const auto ellipse_stroke = mcoimg::RenderV4(ellipse, 404).rgba;
        Check(ellipse_stroke[(128 * 256 + 128) * 4 + 3] == 0 &&
              ellipse_stroke[(128 * 256 + 192) * 4 + 3] == 255, "Ellipse stroke retains its inner hole");
        Reject([&] { mcoimg::RenderV4(ellipse, 403); });
        ellipse.figures[0].style.stroke_width = 128;
        Check(mcoimg::RenderV4(ellipse, 51395).rgba[(128 * 256 + 128) * 4 + 3] == 255,
              "Frozen diameter-wide circle stroke fills its center");
        ellipse.figures[0].style.stroke_width = 256;
        // Preserve the frozen winding result for an inward offset beyond center.
        Check(mcoimg::RenderV4(ellipse, 52653).rgba[(128 * 256 + 128) * 4 + 3] == 0,
              "Frozen oversized circle stroke retains its reversed inner contour");
        ellipse.figures[0].style.stroke_width = 1;
        ellipse.figures[0].style.stroke.reset(); ellipse.figures[0].style.fill.reset();
        Check(mcoimg::RenderV4(ellipse, 0).rgba == std::vector<std::uint8_t>(256 * 256 * 4, 0), "No-paint ellipse consumes no visits");
        invalid = ellipse; invalid.figures[0].points[2] = invalid.figures[0].points[0];
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = ellipse; invalid.figures[0].points.pop_back();
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = ellipse; invalid.figures[0].points[2].x = -17;
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = ellipse; invalid.figures[0].style.fill = std::uint16_t{2};
        Reject([&] { mcoimg::RenderV4(invalid); });
        auto wave = path;
        wave.header.size = {256, 256};
        wave.figures[0].kind = mcoimg::V4FigureKind::wave;
        wave.figures[0].points = {{32, 128}, {224, 128}};
        wave.figures[0].style = {std::uint16_t{1}, std::nullopt, 1};
        wave.figures[0].closed = false;
        wave.figures[0].depth = 64;
        // 8074 opaque pixels in the frozen horizontal-open-fill-w1-d64-bgclear
        // reference, measured independently from the unchanged Dart capture.
        const auto wave_pixels = mcoimg::RenderV4(wave, 8074).rgba;
        Check(wave_pixels[(160 * 256 + 128) * 4 + 3] == 255 &&
              wave_pixels[(96 * 256 + 128) * 4 + 3] == 0, "Signed wave fill direction");
        Reject([&] { mcoimg::RenderV4(wave, 8073); });
        wave.figures[0].closed = true;
        Check(mcoimg::RenderV4(wave, 8074).rgba == wave_pixels, "Wave fill always closes its chord");
        wave.figures[0].style.stroke = std::uint16_t{1};
        // Frozen closed-wave stroke contains 428 pixels; fill visits add 8074.
        const auto closed_wave = mcoimg::RenderV4(wave, 8502).rgba;
        Check(closed_wave[(128 * 256 + 128) * 4 + 3] == 255, "Closed wave draws its chord");
        Reject([&] { mcoimg::RenderV4(wave, 8501); });
        wave.figures[0].style.fill.reset();
        const auto closed_stroke_wave = mcoimg::RenderV4(wave, 428).rgba;
        Check(closed_stroke_wave[(128 * 256 + 128) * 4 + 3] == 255 &&
              closed_stroke_wave[(160 * 256 + 128) * 4 + 3] == 0, "Closed wave keeps its interior hole");
        Reject([&] { mcoimg::RenderV4(wave, 427); });
        wave.figures[0].style.fill = std::uint16_t{1};
        wave.figures[0].closed = false;
        const auto open_wave = mcoimg::RenderV4(wave, 8311).rgba;
        Check(open_wave[(192 * 256 + 128) * 4 + 3] == 255, "Open quadratic stroke reaches its visible midpoint");
        Reject([&] { mcoimg::RenderV4(wave, 8310); });
        wave.figures[0].style.fill.reset();
        // Frozen horizontal-open-stroke-w1-d64-bgclear has 237 opaque pixels.
        const auto stroke_wave = mcoimg::RenderV4(wave, 237).rgba;
        Check(stroke_wave[(160 * 256 + 128) * 4 + 3] == 0, "Stroke alone keeps the interior transparent");
        Reject([&] { mcoimg::RenderV4(wave, 236); });
        wave.figures[0].points[1] = wave.figures[0].points[0];
        Check(mcoimg::RenderV4(wave, 0).rgba == std::vector<std::uint8_t>(256 * 256 * 4, 0), "Coincident stroked wave is empty");
        wave.figures[0].depth = 0;
        Reject([&] { mcoimg::RenderV4(wave); });
        wave.figures[0].depth = -2147483647 - 1;
        Reject([&] { mcoimg::RenderV4(wave); });
        wave.figures[0].depth = 1;
        wave.figures[0].points[0].y = -17;
        Reject([&] { mcoimg::RenderV4(wave); });
        wave.figures[0].points.clear();
        Reject([&] { mcoimg::RenderV4(wave); });
        wave.figures[0].points = {{0, 1}, {2, 1}};
        wave.figures[0].style.fill.reset(); wave.figures[0].style.stroke.reset();
        Check(mcoimg::RenderV4(wave, 0).rgba == std::vector<std::uint8_t>(256 * 256 * 4, 0), "No-paint wave consumes no work");
        const std::vector<mcoimg::V4CurveEdge> square{{{{{0.5f, 0.5f}, {0.5f, 0.5f}, {2.5f, 0.5f}}}, false},
                                                    {{{{2.5f, 0.5f}, {2.5f, 0.5f}, {2.5f, 2.5f}}}, false},
                                                    {{{{2.5f, 2.5f}, {2.5f, 2.5f}, {0.5f, 2.5f}}}, false},
                                                    {{{{0.5f, 2.5f}, {0.5f, 2.5f}, {0.5f, 0.5f}}}, false}};
        const auto curve_square = mcoimg::ScanV4CurveContour(square, {3, 3}, {12, 4});
        Check(curve_square[0].empty() && curve_square[1] == std::vector<std::pair<int, int>>{{1, 3}} &&
              curve_square[2] == curve_square[1], "Directed curve scanner preserves literal polygon coverage");
        auto reversed_square = square;
        std::reverse(reversed_square.begin(), reversed_square.end());
        for (auto& edge : reversed_square) std::swap(edge.points[0], edge.points[2]);
        Check(mcoimg::ScanV4CurveContour(reversed_square, {3, 3}, {12, 4}) == curve_square, "Directed contour reversal preserves fill");
        const std::array<std::vector<mcoimg::V4CurveEdge>, 2> opposite_squares{{square, reversed_square}};
        const auto canceled = mcoimg::ScanV4CurveContours(opposite_squares, {3, 3}, {24, 8});
        Check(std::all_of(canceled.begin(), canceled.end(), [](const auto& row) { return row.empty(); }),
              "Opposite contours cancel by winding");
        const std::array<std::vector<mcoimg::V4CurveEdge>, 2> same_squares{{square, square}};
        Check(mcoimg::ScanV4CurveContours(same_squares, {3, 3}, {24, 8}) == curve_square,
              "Same-direction overlapping contours retain one filled region");
        Reject([&] { mcoimg::ScanV4CurveContours(opposite_squares, {3, 3}, {23, 8}); });
        Reject([&] { mcoimg::ScanV4CurveContours(opposite_squares, {3, 3}, {24, 7}); });
        Reject([&] { mcoimg::ScanV4CurveContour(square, {3, 3}, {11, 4}); });
        Reject([&] { mcoimg::ScanV4CurveContour(square, {3, 3}, {12, 3}); });
        auto broken_curve = square; broken_curve[0].points[2].x = 1.5f;
        Reject([&] { mcoimg::ScanV4CurveContour(broken_curve, {3, 3}); });
        const std::array<mcoimg::V4RasterPoint, 3> quadratic{{{32.5f, 128.5f}, {128.5f, 256.5f}, {224.5f, 128.5f}}};
        const std::vector<mcoimg::V4CurveEdge> closed_quad{{quadratic, true},
            {{{quadratic[2], quadratic[2], quadratic[0]}}, false}};
        const auto quadratic_runs = mcoimg::ScanV4CurveContour(closed_quad, {256, 256});
        const auto convex_quad = mcoimg::ScanV4QuadraticFill(quadratic, {256, 256});
        for (unsigned y = 0; y < 256; ++y) {
            const auto row = convex_quad[y];
            Check(quadratic_runs[y] == (row.first < row.second ? std::vector<std::pair<int, int>>{row} :
                  std::vector<std::pair<int, int>>{}), "Directed quadratic fill matches accepted convex fill");
        }
        Reject([&] { mcoimg::StrokeV4OpenQuadratic(quadratic, 1, {256, 256}, {0, 1048576}); });
        Reject([&] { mcoimg::StrokeV4OpenQuadratic(quadratic, 1, {256, 256}, {262144, 0}); });
        Reject([&] { mcoimg::StrokeV4OpenQuadratic(quadratic, 0, {256, 256}); });
        Reject([&] { mcoimg::StrokeV4OpenQuadratic(quadratic, 1, {0, 256}); });
        Reject([&] { mcoimg::StrokeV4ClosedQuadratic(quadratic, 1, {256, 256}, {0, 1048576}); });
        Reject([&] { mcoimg::StrokeV4ClosedQuadratic(quadratic, 1, {256, 256}, {262144, 0}); });
        const std::array<mcoimg::V4RasterPoint, 4> oval_ends{{{64, 0}, {0, 64}, {-64, 0}, {0, -64}}};
        const std::array<mcoimg::V4RasterPoint, 4> oval_controls{{{64, 64}, {-64, 64}, {-64, -64}, {64, -64}}};
        Reject([&] { mcoimg::StrokeV4Oval(oval_ends, oval_controls, 1, {256, 256}, {}, {0, 1048576}); });
        Reject([&] { mcoimg::StrokeV4Oval(oval_ends, oval_controls, 1, {256, 256}, {}, {262144, 0}); });
        Reject([&] { mcoimg::StrokeV4Oval(oval_ends, oval_controls, 0, {256, 256}); });
        Reject([&] { mcoimg::StrokeV4Oval(oval_ends, oval_controls, 1, {256, 256}, {2, 0, 0, 0}); });
        auto invalid_oval = oval_controls; invalid_oval[0].x = std::numeric_limits<float>::quiet_NaN();
        Reject([&] { mcoimg::StrokeV4Oval(oval_ends, invalid_oval, 1, {256, 256}); });
        auto dot = empty;
        dot.figures.push_back({mcoimg::V4FigureKind::dot, {std::nullopt, std::uint16_t{1}, 1}, {{0, 0}}, false, 0});
        Check(mcoimg::RenderV4(dot).rgba == std::vector<std::uint8_t>({0, 0, 0, 255}), "Minimum dot coverage");
        invalid = dot; invalid.figures[0].points.clear();
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = dot; invalid.figures[0].style.stroke.reset();
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = dot; invalid.figures[0].style.stroke = std::uint16_t{2};
        Reject([&] { mcoimg::RenderV4(invalid); });
        invalid = dot; invalid.figures[0].style.stroke_width = 0;
        Reject([&] { mcoimg::RenderV4(invalid); });
        Check(mcoimg::RenderV4(dot, 2).rgba == std::vector<std::uint8_t>({0, 0, 0, 255}), "Exact background plus dot work cap");
        Reject([&] { mcoimg::RenderV4(dot, 1); });
        Reject([&] { mcoimg::RenderV4(empty, 16777217); });
        auto no_background = empty; no_background.header.background.reset();
        Check(mcoimg::RenderV4(no_background, 0).rgba == std::vector<std::uint8_t>({0, 0, 0, 0}), "Empty transparent canvas needs paint budget");
        auto busy = no_background; busy.header.size = {256, 256};
        const mcoimg::V4Figure large_dot{mcoimg::V4FigureKind::dot, {std::nullopt, std::uint16_t{1}, 256}, {{128, 128}}, false, 0};
        busy.figures.assign(4096, large_dot);
        Reject([&] { mcoimg::RenderV4(busy); });
        std::cout << "Compared " << compared << " background/raster/dot/group RGBA cases, including " << compositor
                  << " compositor cases; explicitly rejected " << unsupported << " vector cases.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
