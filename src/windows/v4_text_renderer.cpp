#include "windows/v4_text_renderer.h"
#include "windows/font_paragraph_internal.h"
#include "windows/font_line_internal.h"
#include "windows/font_color.h"
#include "windows/font_emoji.h"
#include "decoder/v3_palette.h"
#include <algorithm>
#include <map>
#include <utility>

namespace mcoimg {
namespace {
std::u16string Text(const std::string& value) {
    if (value.empty()) return {};
    if (value.size() > 4 * 4096) throw UnsupportedDecode("V4 text input limit exceeded");
    const auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (count <= 0 || count > 4096) throw UnsupportedDecode("Invalid or oversized V4 text UTF-8");
    std::wstring wide(static_cast<std::size_t>(count), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), wide.data(), count) != count)
        throw DecodeError("Cannot convert V4 text UTF-8");
    return {wide.begin(), wide.end()};
}
class TextPainter final : public V4TextPainter {
public:
    TextPainter(const V4Document& document, const NativeFont& font, TextParagraphLimits limits)
        : font_(font), limits_(limits), palette_(V3Palette(document.header.profile)) {
        font_detail::ValidateCanvas({document.header.size.width, document.header.size.height}, 0, 0, limits.painting, {});
        if (limits.lines > kTextParagraphLines || limits.glyphs > kNativeGlyphLimit || limits.panel_pixels > 2 * kTextLineCanvasPixels)
            throw DecodeError("Invalid V4 text document limits");
        work_.panels = document.header.background ? static_cast<std::size_t>(document.header.size.width) * document.header.size.height : 0;
        if (work_.panels > limits.panel_pixels) throw DecodeError("V4 text background budget exceeded");
    }
    std::uint64_t Prepare(const V4Figure& figure, const V4Header& header) override {
        if (++layers_ > kTextSceneLayers) throw DecodeError("V4 text layer budget exceeded");
        if (!figure.style.fill && !figure.style.stroke) return 0;
        auto remaining = limits_;
        remaining.glyphs -= work_.glyphs; remaining.lines -= work_.lines;
        remaining.panel_pixels -= work_.panels;
        TextSceneLayer layer;
        layer.text = Text(figure.text->utf8); layer.font_size = figure.text->font_size;
        layer.origin_x = figure.points[0].x; layer.origin_y = figure.points[0].y;
        layer.layout = {figure.text->width, figure.text->align};
        layer.paint.text = figure.style.stroke.has_value();
        if (figure.style.stroke) layer.paint.color = palette_.at(*figure.style.stroke);
        if (figure.style.fill) layer.paint.fill = palette_.at(*figure.style.fill);
        font_detail::PreparedTextLayer plan;
        try { plan = font_detail::PrepareTextLayer(font_, layer, {header.size.width, header.size.height}, remaining); }
        catch (const UnsupportedDecode&) {
            if (!ContainsEmojiText(layer.text)) throw;
            auto emoji = EmojiTextPlan::Prepare(font_, layer, {header.size.width, header.size.height}, remaining);
            const auto used = emoji->Work();
            work_.glyphs += used.glyphs; work_.lines += used.lines; work_.panels += used.panels;
            if (!emoji_plans_.emplace(&figure, std::move(emoji)).second) throw DecodeError("Repeated emoji text preparation");
            colored_ = true;
            return used.panels;
        }
        work_.glyphs += plan.work.glyphs; work_.lines += plan.work.lines;
        work_.panels += plan.work.panels;
        colored_ = colored_ || (layer.paint.text && layer.paint.color != 0xff000000u);
        const auto cost = plan.work.panels;
        if (!plans_.emplace(&figure, std::move(plan)).second) throw DecodeError("Repeated V4 text preparation");
        return cost;
    }
    void Paint(Image& image, const V4Figure& figure, std::uint64_t& remaining) override {
        if (!figure.style.fill && !figure.style.stroke) return;
        const auto emoji = emoji_plans_.find(&figure);
        if (emoji != emoji_plans_.end()) {
            const auto before = work_.masks;
            emoji->second->Paint(image, work_.masks,
                static_cast<std::size_t>(std::min<std::uint64_t>(limits_.painting.glyph_pixels, work_.masks + remaining)));
            remaining -= work_.masks - before;
            return;
        }
        const auto found = plans_.find(&figure);
        if (found == plans_.end()) throw DecodeError("Missing V4 text preparation");
        auto painting = limits_.painting;
        painting.glyph_pixels = static_cast<std::size_t>(std::min<std::uint64_t>(painting.glyph_pixels, work_.masks + remaining));
        const auto before = work_.masks;
        font_detail::PaintPreparedTextLayer(font_, found->second, image, painting, work_.masks);
        remaining -= work_.masks - before;
    }
    void Finish(Image& image) override {
        if (colored_) font_detail::StraightenTextPixels(image);
    }
private:
    const NativeFont& font_;
    TextParagraphLimits limits_;
    std::vector<std::uint32_t> palette_;
    font_detail::TextWork work_;
    std::size_t layers_ = 0;
    bool colored_ = false;
    std::map<const V4Figure*, font_detail::PreparedTextLayer> plans_;
    std::map<const V4Figure*, std::unique_ptr<EmojiTextPlan>> emoji_plans_;
};
}
Image RenderV4WithText(const V4Document& document, const NativeFont& font,
                       std::uint64_t pixel_budget, TextParagraphLimits limits) {
    TextPainter text(document, font, limits);
    return RenderV4(document, pixel_budget, &text);
}
}
