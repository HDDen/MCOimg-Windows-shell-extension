#include "windows/display_renderer.h"
#include "windows/memory_font_internal.h"
#include "windows/font_emoji.h"
#include "decoder/v3_palette.h"
#include "decoder/v4_figures.h"
#include "rendering/scaling.h"
#include <d2d1.h>
#include <wincodec.h>
#include <algorithm>
#include <cmath>
#include <map>

namespace mcoimg {
namespace {
using Microsoft::WRL::ComPtr;
void Check(HRESULT hr, const char* message) { if (FAILED(hr)) throw DecodeError(message); }
D2D1_POINT_2F Point(V4Point p) { return D2D1::Point2F(static_cast<float>(p.x) + 0.5f, static_cast<float>(p.y) + 0.5f); }
D2D1_COLOR_F Color(std::uint32_t argb) {
    return D2D1::ColorF(float((argb >> 16) & 255) / 255, float((argb >> 8) & 255) / 255,
                        float(argb & 255) / 255, float(argb >> 24) / 255);
}
}
class DisplayPainter {
public:
    DisplayPainter(const V4Document& document, const NativeFont* font) : doc_(document), font_(font), colors_(V3Palette(document.header.profile)) {
        const auto logical = Size{doc_.header.size.width, doc_.header.size.height};
        if (!logical.width || !logical.height || logical.width > kMaximumCanvasSide || logical.height > kMaximumCanvasSide)
            throw DecodeError("Invalid display logical canvas");
        if (doc_.header.mode != V4Mode::vector && doc_.header.mode != V4Mode::mixed)
            throw DecodeError("Invalid display document mode");
        output_ = FitSize(logical, {kMaximumDisplaySide, kMaximumDisplaySide});
        area_ = static_cast<std::size_t>(output_.width) * output_.height;
        const auto scale = static_cast<float>(output_.width) / logical.width;
        transform_ = D2D1::Matrix3x2F::Scale(scale, scale);
        if (doc_.header.background && *doc_.header.background >= colors_.size()) throw DecodeError("Invalid display background");
        for (const auto& figure : doc_.figures) Prepare(figure, 0);
        if (doc_.header.mode == V4Mode::mixed && !raster_pixels_) throw DecodeError("Display mixed document lacks raster");
    }
    Image Render() {
        ComPtr<IWICImagingFactory> wic; ComPtr<IWICBitmap> bitmap;
        Check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.GetAddressOf())), "Display bitmap factory unavailable");
        Check(wic->CreateBitmap(output_.width, output_.height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, bitmap.GetAddressOf()), "Cannot allocate display bitmap");
        Check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf()), "Display drawing factory unavailable");
        const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        Check(factory_->CreateWicBitmapRenderTarget(bitmap.Get(), properties, target_.GetAddressOf()), "Cannot create display drawing target");
        D2D1_STROKE_STYLE_PROPERTIES stroke{};
        stroke.startCap = stroke.endCap = stroke.dashCap = D2D1_CAP_STYLE_SQUARE;
        stroke.lineJoin = D2D1_LINE_JOIN_MITER; stroke.miterLimit = 4;
        Check(factory_->CreateStrokeStyle(stroke, nullptr, 0, stroke_.GetAddressOf()), "Cannot create display stroke style");
        target_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target_->SetTransform(transform_);
        target_->BeginDraw();
        target_->Clear(doc_.header.background ? Color(colors_[*doc_.header.background]) : D2D1::ColorF(0, 0.f));
        for (const auto& figure : doc_.figures) Draw(figure);
        Check(target_->EndDraw(), "Display composition failed");
        std::vector<std::uint8_t> bgra(area_ * 4);
        Check(bitmap->CopyPixels(nullptr, output_.width * 4, static_cast<UINT>(bgra.size()), bgra.data()), "Cannot read display composition");
        Image image{output_.width, output_.height, 4, std::vector<std::uint8_t>(area_ * 4)};
        for (std::size_t p = 0; p < bgra.size(); p += 4) {
            const unsigned a = bgra[p + 3];
            image.rgba[p + 3] = static_cast<std::uint8_t>(a);
            for (unsigned c = 0; c < 3; ++c)
                image.rgba[p + c] = a ? static_cast<std::uint8_t>(std::min(255u, (unsigned(bgra[p + 2 - c]) * 255 + a / 2) / a)) : 0;
        }
        return image;
    }
private:
    const V4Document& doc_;
    const NativeFont* font_;
    std::vector<std::uint32_t> colors_;
    Size output_{};
    std::size_t area_ = 0, nodes_ = 0, points_ = 0, raster_pixels_ = 0, work_ = 0;
    font_detail::TextWork text_work_{};
    D2D1::Matrix3x2F transform_{};
    ComPtr<ID2D1Factory> factory_;
    ComPtr<ID2D1RenderTarget> target_;
    ComPtr<ID2D1StrokeStyle> stroke_;
    std::map<const V4Figure*, font_detail::PreparedTextLayer> text_;
    std::map<const V4Figure*, std::unique_ptr<EmojiTextPlan>> emoji_;
    void Prepare(const V4Figure& f, unsigned depth) {
        if (depth > 32 || ++nodes_ > 65536 || (points_ += f.points.size()) > 262144) throw DecodeError("Display scene budget exceeded");
        const auto count = f.points.size();
        if (static_cast<unsigned>(f.kind) > static_cast<unsigned>(V4FigureKind::text)) throw DecodeError("Invalid display figure kind");
        if (((f.kind == V4FigureKind::dot || f.kind == V4FigureKind::text || f.kind == V4FigureKind::raster) && count != 1) ||
            ((f.kind == V4FigureKind::line || f.kind == V4FigureKind::wave) && count != 2) ||
            ((f.kind == V4FigureKind::rectangle || f.kind == V4FigureKind::ellipse) && count != 3) ||
            (f.kind == V4FigureKind::path && (count < 2 || count > 4096))) throw DecodeError("Invalid display figure points");
        if ((f.style.fill && *f.style.fill >= colors_.size()) || (f.style.stroke && *f.style.stroke >= colors_.size()))
            throw DecodeError("Invalid display color reference");
        if (!f.style.stroke_width || f.style.stroke_width > std::max(doc_.header.size.width, doc_.header.size.height))
            throw DecodeError("Invalid display stroke width");
        if (f.kind == V4FigureKind::group) {
            if (f.children.empty()) throw DecodeError("Empty display group");
            for (const auto& child : f.children) {
                if (child.kind == V4FigureKind::raster) throw DecodeError("Nested display raster");
                Prepare(child, depth + 1);
            }
            return;
        }
        ValidateV4Figure(f, doc_.header);
        if (f.kind == V4FigureKind::raster) {
            if (!f.raster || (raster_pixels_ += f.raster->pixels.size()) > 1048576) throw DecodeError("Display raster budget exceeded");
            if (f.raster->transparent && *f.raster->transparent >= colors_.size()) throw DecodeError("Invalid display raster transparency");
            for (const auto ref : f.raster->pixels) if (ref >= colors_.size()) throw DecodeError("Invalid display raster color");
        } else if (!f.style.fill && !f.style.stroke) return;
        const auto cost = Cost(f);
        if (cost > 67108864 - work_) throw DecodeError("Display pixel work budget exceeded");
        work_ += cost;
        if (f.kind != V4FigureKind::text) return;
        if (!font_ || !f.text) throw DecodeError("Missing display text font");
        const auto& utf8 = f.text->utf8;
        if (utf8.size() > 16384) throw DecodeError("Display text budget exceeded");
        const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        if ((!utf8.empty() && length <= 0) || length > 4096) throw DecodeError("Invalid display text");
        std::wstring wide(static_cast<std::size_t>(length), L'\0');
        if (length && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length) != length)
            throw DecodeError("Cannot decode display text");
        TextSceneLayer layer;
        layer.text = {wide.begin(), wide.end()}; layer.font_size = f.text->font_size;
        layer.origin_x = f.points[0].x; layer.origin_y = f.points[0].y; layer.layout = {f.text->width, f.text->align};
        layer.paint.text = f.style.stroke.has_value();
        if (f.style.stroke) layer.paint.color = colors_.at(*f.style.stroke);
        if (f.style.fill) layer.paint.fill = colors_.at(*f.style.fill);
        TextParagraphLimits limits; limits.lines -= text_work_.lines; limits.glyphs -= text_work_.glyphs;
        limits.panel_pixels -= text_work_.panels;
        font_detail::TextWork used;
        try {
            auto plan = font_detail::PrepareTextLayer(*font_, layer, {doc_.header.size.width, doc_.header.size.height}, limits);
            used = plan.work; text_.emplace(&f, std::move(plan));
        } catch (const UnsupportedDecode&) {
            if (!ContainsEmojiText(layer.text)) throw;
            auto plan = EmojiTextPlan::Prepare(*font_, layer, {doc_.header.size.width, doc_.header.size.height}, limits);
            used = plan->Work(); emoji_.emplace(&f, std::move(plan));
        }
        text_work_.glyphs += used.glyphs; text_work_.lines += used.lines; text_work_.panels += used.panels;
    }
    std::size_t Cost(const V4Figure& f) const {
        if (f.kind == V4FigureKind::text || f.kind == V4FigureKind::ellipse || f.kind == V4FigureKind::wave) return area_;
        double left = f.points[0].x, right = left, top = f.points[0].y, bottom = top;
        const auto include = [&](double x, double y) {
            left = std::min(left, x); right = std::max(right, x);
            top = std::min(top, y); bottom = std::max(bottom, y);
        };
        for (const auto p : f.points) include(p.x, p.y);
        if (f.kind == V4FigureKind::rectangle) include(f.points[0].x + f.points[1].x - f.points[2].x,
                                                                     f.points[0].y + f.points[1].y - f.points[2].y);
        if (f.kind == V4FigureKind::raster) include(left + f.raster->width, top + f.raster->height);
        const double border = f.style.stroke ? f.style.stroke_width * 4.0 : 1.0;
        const double scale = static_cast<double>(output_.width) / doc_.header.size.width;
        const auto x0 = std::clamp(std::floor((left - border) * scale), 0.0, double(output_.width));
        const auto x1 = std::clamp(std::ceil((right + border) * scale), 0.0, double(output_.width));
        const auto y0 = std::clamp(std::floor((top - border) * scale), 0.0, double(output_.height));
        const auto y1 = std::clamp(std::ceil((bottom + border) * scale), 0.0, double(output_.height));
        return static_cast<std::size_t>((x1 - x0) * (y1 - y0));
    }
    ComPtr<ID2D1SolidColorBrush> Brush(unsigned ref) {
        ComPtr<ID2D1SolidColorBrush> brush;
        Check(target_->CreateSolidColorBrush(Color(colors_.at(ref)), brush.GetAddressOf()), "Cannot create display brush");
        return brush;
    }
    template<class Build> void Path(const V4Figure& f, Build build) {
        ComPtr<ID2D1PathGeometry> path; ComPtr<ID2D1GeometrySink> sink;
        Check(factory_->CreatePathGeometry(path.GetAddressOf()), "Cannot create display path");
        Check(path->Open(sink.GetAddressOf()), "Cannot open display path");
        sink->SetFillMode(D2D1_FILL_MODE_WINDING); build(*sink.Get());
        Check(sink->Close(), "Cannot finish display path");
        if (f.style.fill) target_->FillGeometry(path.Get(), Brush(*f.style.fill).Get());
        if (f.style.stroke) target_->DrawGeometry(path.Get(), Brush(*f.style.stroke).Get(), static_cast<float>(f.style.stroke_width), stroke_.Get());
    }
    void Line(const V4Figure& f, D2D1_POINT_2F a, D2D1_POINT_2F b) {
        if (!f.style.stroke) return;
        const auto brush = Brush(*f.style.stroke);
        const auto width = static_cast<float>(f.style.stroke_width);
        if (a.x == b.x && a.y == b.y) target_->FillRectangle(D2D1::RectF(a.x - width / 2, a.y - width / 2, a.x + width / 2, a.y + width / 2), brush.Get());
        else target_->DrawLine(a, b, brush.Get(), width, stroke_.Get());
    }
    void Draw(const V4Figure& f) {
        if (f.kind == V4FigureKind::group) { for (const auto& child : f.children) Draw(child); return; }
        if (f.kind == V4FigureKind::raster) {
            const auto& r = *f.raster;
            std::vector<std::uint8_t> bgra(r.pixels.size() * 4);
            for (std::size_t i = 0; i < r.pixels.size(); ++i) {
                if (r.transparent && r.pixels[i] == *r.transparent) continue;
                const auto color = colors_.at(r.pixels[i]);
                bgra[i * 4] = static_cast<std::uint8_t>(color); bgra[i * 4 + 1] = static_cast<std::uint8_t>(color >> 8);
                bgra[i * 4 + 2] = static_cast<std::uint8_t>(color >> 16); bgra[i * 4 + 3] = 255;
            }
            ComPtr<ID2D1Bitmap> bitmap;
            const auto properties = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
            Check(target_->CreateBitmap(D2D1::SizeU(r.width, r.height), bgra.data(), r.width * 4, properties, bitmap.GetAddressOf()), "Cannot create display raster layer");
            const auto p = f.points[0];
            target_->DrawBitmap(bitmap.Get(), D2D1::RectF(static_cast<float>(p.x), static_cast<float>(p.y),
                static_cast<float>(p.x + static_cast<int>(r.width)), static_cast<float>(p.y + static_cast<int>(r.height))), 1,
                D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            return;
        }
        if (!f.style.fill && !f.style.stroke) return;
        if (f.kind == V4FigureKind::text) { DrawTextLayer(f); return; }
        if (f.kind == V4FigureKind::dot) {
            if (f.style.stroke) target_->FillEllipse(D2D1::Ellipse(Point(f.points[0]), f.style.stroke_width / 2.f, f.style.stroke_width / 2.f), Brush(*f.style.stroke).Get());
        } else if (f.kind == V4FigureKind::line) Line(f, Point(f.points[0]), Point(f.points[1]));
        else if (f.kind == V4FigureKind::rectangle || f.kind == V4FigureKind::path) {
            auto points = f.points;
            if (f.kind == V4FigureKind::rectangle) points = {f.points[0], f.points[2], f.points[1],
                {f.points[0].x + f.points[1].x - f.points[2].x, f.points[0].y + f.points[1].y - f.points[2].y}};
            if (points.empty()) return;
            if (std::all_of(points.begin(), points.end(), [&](V4Point p) { return p.x == points[0].x && p.y == points[0].y; })) {
                Line(f, Point(points[0]), Point(points[0])); return;
            }
            Path(f, [&](ID2D1GeometrySink& sink) {
                sink.BeginFigure(Point(points[0]), D2D1_FIGURE_BEGIN_FILLED);
                for (std::size_t i = 1; i < points.size(); ++i) sink.AddLine(Point(points[i]));
                sink.EndFigure(f.kind == V4FigureKind::rectangle || f.closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
            });
        } else if (f.kind == V4FigureKind::wave) {
            const auto a = Point(f.points[0]), b = Point(f.points[1]);
            const double dx = b.x - a.x, dy = b.y - a.y, length = std::sqrt(dx * dx + dy * dy);
            if (!length) return;
            const auto control = D2D1::Point2F(static_cast<float>((a.x + b.x) / 2 + (-dy / length) * f.depth * 2),
                static_cast<float>((a.y + b.y) / 2 + (dx / length) * f.depth * 2));
            Path(f, [&](ID2D1GeometrySink& sink) { sink.BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
                sink.AddQuadraticBezier(D2D1::QuadraticBezierSegment(control, b));
                sink.EndFigure(f.closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN); });
        } else if (f.kind == V4FigureKind::ellipse) {
            const auto a = Point(f.points[0]), b = Point(f.points[1]), c = Point(f.points[2]);
            const double dx = b.x - a.x, dy = b.y - a.y, length = std::sqrt(dx * dx + dy * dy);
            if (!length) return;
            const auto x = (a.x + b.x) / 2, y = (a.y + b.y) / 2;
            const double ux = dx / length, uy = dy / length;
            const auto minor = std::abs((c.x - x) * (-uy) + (c.y - y) * ux);
            if (minor < 0.5) { Line(f, a, b); return; }
            const D2D1::Matrix3x2F local(static_cast<float>(ux), static_cast<float>(uy), static_cast<float>(-uy), static_cast<float>(ux), x, y);
            target_->SetTransform(local * transform_);
            const auto ellipse = D2D1::Ellipse(D2D1::Point2F(0, 0), static_cast<float>(length / 2), static_cast<float>(minor));
            if (f.style.fill) target_->FillEllipse(ellipse, Brush(*f.style.fill).Get());
            if (f.style.stroke) target_->DrawEllipse(ellipse, Brush(*f.style.stroke).Get(), static_cast<float>(f.style.stroke_width), stroke_.Get());
            target_->SetTransform(transform_);
        } else throw UnsupportedDecode("Unsupported display figure");
    }
    void DrawTextLayer(const V4Figure& f) {
        const auto emoji = emoji_.find(&f);
        if (emoji != emoji_.end()) { emoji->second->Draw(target_.Get()); return; }
        const auto& plan = text_.at(&f);
        if (f.style.fill) {
            const float x = static_cast<float>(f.points[0].x) + 0.5f, y = static_cast<float>(f.points[0].y) + 0.5f;
            const auto width = f.text->width.value_or(static_cast<unsigned>(std::clamp(
                static_cast<int>(doc_.header.size.width) - f.points[0].x, 1, static_cast<int>(doc_.header.size.width))));
            target_->FillRectangle(D2D1::RectF(x, y, x + width, y + plan.paragraph.height), Brush(*f.style.fill).Get());
        }
        if (!f.style.stroke) return;
        const auto brush = Brush(*f.style.stroke);
        for (const auto& line : plan.runs) {
            if (line.run.glyphs.empty()) continue;
            std::vector<UINT16> indices; std::vector<FLOAT> advances; std::vector<DWRITE_GLYPH_OFFSET> offsets;
            for (const auto& glyph : line.run.glyphs) {
                indices.push_back(glyph.glyph); advances.push_back(glyph.advance);
                offsets.push_back({glyph.advance_offset, glyph.ascender_offset});
            }
            const DWRITE_GLYPH_RUN run{font_->state_->face.Get(), static_cast<FLOAT>(plan.font_size),
                static_cast<UINT32>(indices.size()), indices.data(), advances.data(), offsets.data(), FALSE, 0};
            target_->DrawGlyphRun(D2D1::Point2F(static_cast<float>(plan.origin_x) + 0.5f + line.shift, line.baseline_y),
                                  &run, brush.Get(), DWRITE_MEASURING_MODE_NATURAL);
        }
    }
};
Image RenderV4Display(const V4Document& document, const NativeFont* font) { return DisplayPainter(document, font).Render(); }
}
