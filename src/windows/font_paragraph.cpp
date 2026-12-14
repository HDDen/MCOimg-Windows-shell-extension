#include "windows/font_paragraph.h"
#include "windows/font_paragraph_internal.h"
#include "windows/font_line_internal.h"
#include "windows/font_words.h"
#include "windows/font_text_input.h"
#include "windows/font_color.h"
#include "decoder/bit_reader.h"
#include <algorithm>
#include <utility>

namespace mcoimg {
namespace {
using font_detail::TextWork;
using font_detail::PreparedTextLayer;
using font_detail::PreparedTextRun;
bool NeedsLineBoundaries(const std::u16string& text) {
    for (const auto c : text) {
        const bool alnum = (c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z') || (c >= u'0' && c <= u'9');
        if ((c >= 0x21 && c <= 0x7e && !alnum) || c == 0xa0 || c == 0xab || c == 0xbb || (c >= 0x2010 && c <= 0x2027))
            return true;
    }
    return false;
}
void Fill(Image& image, int x0, int y0, int x1, int y1, std::uint32_t argb) {
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        const auto offset = (static_cast<std::size_t>(y) * image.width + static_cast<unsigned>(x)) * 4;
        image.rgba[offset] = static_cast<std::uint8_t>(argb >> 16);
        image.rgba[offset + 1] = static_cast<std::uint8_t>(argb >> 8);
        image.rgba[offset + 2] = static_cast<std::uint8_t>(argb);
        image.rgba[offset + 3] = 255;
    }
}
PreparedTextLayer PrepareParagraph(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextParagraphLimits limits, TextLineLayout layout,
    bool wrap, bool clusters, TextPanelPaint paint) {
    const auto available = font_detail::ValidateCanvas(canvas, origin_x, origin_y, limits.painting, layout);
    if (text.size() > 4096) throw UnsupportedDecode("Paragraph text limit exceeded");
    if (limits.lines > kTextParagraphLines || limits.glyphs > kNativeGlyphLimit)
        throw DecodeError("Invalid paragraph line/glyph budget");
    if (limits.panel_pixels > 2 * kTextLineCanvasPixels || (paint.fill && (*paint.fill >> 24) != 255) ||
        (paint.background && (*paint.background >> 24) != 255) || (paint.color >> 24) != 255)
        throw DecodeError("Invalid text panel color/budget");
    std::u16string normalized;
    const bool normalize = clusters && text.find_first_of(u"\r\t") != std::u16string::npos;
    if (normalize) normalized = font_detail::NormalizeParagraphInput(text);
    const auto& content = normalize ? normalized : text;
    const auto strut = font.TextStrut(font_size);
    BlackTextParagraph result{};
    std::vector<PreparedTextRun> plans;
    std::size_t glyphs = 0;
    bool trim_after_forced = false;
    if (!content.empty()) for (std::size_t start = 0;;) {
        const auto end = content.find(u'\n', start);
        const auto line = content.substr(start, end == std::u16string::npos ? content.size() - start : end - start);
        const bool skip_blank = trim_after_forced && line.find_first_not_of(u" \r") == std::u16string::npos;
        if (!skip_blank && plans.size() >= limits.lines) throw DecodeError("Paragraph line budget exceeded");
        if (!clusters && (line.find(u'\0') != std::u16string::npos || line.find(u'\r') != std::u16string::npos))
            throw UnsupportedDecode("Literal control requires cluster paragraph handling");
        if (!clusters && layout.align && !line.empty() && (line.back() == u' ' || line.back() == u'\u00a0'))
            throw UnsupportedDecode("Aligned trailing whitespace requires paragraph whitespace handling");
        auto run = font.ShapeLtr(line, static_cast<float>(font_size), limits.glyphs - glyphs);
        glyphs += run.glyphs.size();
        float width = 0;
        for (const auto& glyph : run.glyphs) width += glyph.advance;
        std::vector<font_detail::TextRow> rows;
        // TextWrapper trims whitespace after a forced cluster break as after
        // a soft break, including LF clusters. Shape skipped spaces anyway so
        // they still consume the shared glyph budget.
        if (skip_blank) {
            if (end == std::u16string::npos) break;
            start = end + 1;
            continue;
        }
        std::vector<std::uint8_t> boundaries;
        if (clusters && NeedsLineBoundaries(line)) {
            auto boundary_text = line;
            std::replace(boundary_text.begin(), boundary_text.end(), u'\r', u' ');
            boundaries = font.LineBreaks(boundary_text);
        }
        if (wrap) rows = font_detail::WrapWords(line, run, available, limits.lines - plans.size(), clusters, trim_after_forced,
                                               boundaries.empty() ? nullptr : &boundaries);
        else rows.push_back({std::move(run), width});
        trim_after_forced = clusters && !rows.empty() && rows.back().forced_break;
        for (auto& row : rows) {
            if (plans.size() >= limits.lines) throw DecodeError("Paragraph line budget exceeded");
            float shift;
            if (wrap) {
                const float delta = std::max(0.f, static_cast<float>(available) - row.width);
                shift = layout.align == 1 ? delta / 2 : layout.align == 2 ? delta : 0;
            } else shift = font_detail::LineShift(row.width, available, layout.align);
            const float top = static_cast<float>(plans.size() * strut.line_height);
            const float baseline_y = static_cast<float>(origin_y) + 0.5f + (top + strut.paint_baseline);
            if (baseline_y > 4095.5f) throw DecodeError("Paragraph coordinate budget exceeded");
            // TextLine::getMetrics computes (offset + rounded height) - descent.
            result.lines.push_back({row.width, shift, (top + static_cast<float>(strut.line_height)) - strut.descent});
            plans.push_back({std::move(row.run), shift, baseline_y});
        }
        if (end == std::u16string::npos) break;
        start = end + 1;
    }
    result.height = static_cast<unsigned>(plans.empty() ? strut.line_height : plans.size() * strut.line_height);
    // Non-AA rectangle edges at origin + 0.5 round to origin + 1, just as
    // the canonical painter's drawRect. Clip work before output allocation.
    const int left = std::clamp(origin_x + 1, 0, static_cast<int>(canvas.width));
    const int right = std::clamp(origin_x + 1 + static_cast<int>(available), 0, static_cast<int>(canvas.width));
    const int top = std::clamp(origin_y + 1, 0, static_cast<int>(canvas.height));
    const int bottom = std::clamp(origin_y + 1 + static_cast<int>(result.height), 0, static_cast<int>(canvas.height));
    const auto panel_work = (paint.background ? static_cast<std::size_t>(canvas.width) * canvas.height : 0) +
        (paint.fill ? static_cast<std::size_t>(right - left) * static_cast<std::size_t>(bottom - top) : 0);
    if (panel_work > limits.panel_pixels) throw DecodeError("Text panel pixel work budget exceeded");
    const TextWork work{glyphs, plans.size(), panel_work, 0};
    return {std::move(result), std::move(plans), font_size, origin_x, left, top, right, bottom, paint, work};
}
BlackTextParagraph RenderParagraph(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextParagraphLimits limits, TextLineLayout layout,
    bool wrap, bool clusters, TextPanelPaint paint = {}, Image* destination = nullptr,
    TextWork* consumed = nullptr, bool finalize = true) {
    if (destination && (destination->width != canvas.width || destination->height != canvas.height ||
        destination->rgba.size() != static_cast<std::size_t>(canvas.width) * canvas.height * 4))
        throw DecodeError("Invalid text scene working image");
    auto plan = PrepareParagraph(font, text, font_size, canvas, origin_x, origin_y, limits, layout, wrap, clusters, paint);
    if (destination) plan.paragraph.image = std::move(*destination);
    else plan.paragraph.image = {canvas.width, canvas.height, 4,
        std::vector<std::uint8_t>(static_cast<std::size_t>(canvas.width) * canvas.height * 4)};
    std::size_t mask_work = 0;
    font_detail::PaintPreparedTextLayer(font, plan, plan.paragraph.image, limits.painting, mask_work);
    if (finalize && paint.text && paint.color != 0xff000000u) font_detail::StraightenTextPixels(plan.paragraph.image);
    if (consumed) { *consumed = plan.work; consumed->masks = mask_work; }
    if (destination) *destination = std::move(plan.paragraph.image);
    return std::move(plan.paragraph);
}
}
namespace font_detail {
PreparedTextLayer PrepareTextLayer(const NativeFont& font, const TextSceneLayer& layer,
                                  Size canvas, TextParagraphLimits limits) {
    if (layer.paint.background) throw DecodeError("Text layer background must be supplied by the scene");
    return PrepareParagraph(font, layer.text, layer.font_size, canvas, layer.origin_x, layer.origin_y,
                            limits, layer.layout, true, true, layer.paint);
}
void PaintPreparedTextLayer(const NativeFont& font, const PreparedTextLayer& layer,
                           Image& image, TextLineLimits limits, std::size_t& mask_work) {
    if (layer.paint.background) Fill(image, 0, 0, static_cast<int>(image.width), static_cast<int>(image.height), *layer.paint.background);
    if (layer.paint.fill) Fill(image, layer.left, layer.top, layer.right, layer.bottom, *layer.paint.fill);
    if (layer.paint.text) for (const auto& run : layer.runs)
        PaintRun(font, run.run, layer.font_size, layer.origin_x, run.baseline_y, run.shift,
                 limits, mask_work, image, true, layer.paint.color);
}
}
BlackTextParagraph RenderBlackLtrParagraph(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextParagraphLimits limits, TextLineLayout layout) {
    return RenderParagraph(font, text, font_size, canvas, origin_x, origin_y, limits, layout, false, false);
}
BlackTextParagraph RenderBlackWordParagraph(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextParagraphLimits limits, TextLineLayout layout) {
    return RenderParagraph(font, text, font_size, canvas, origin_x, origin_y, limits, layout, true, false);
}
BlackTextParagraph RenderBlackClusterParagraph(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextParagraphLimits limits, TextLineLayout layout) {
    return RenderParagraph(font, text, font_size, canvas, origin_x, origin_y, limits, layout, true, true);
}
BlackTextParagraph RenderBlackTextPanel(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextPanelPaint paint,
    TextParagraphLimits limits, TextLineLayout layout) {
    if (paint.color != 0xff000000u) throw UnsupportedDecode("Black text panel requires black glyph color");
    return RenderParagraph(font, text, font_size, canvas, origin_x, origin_y, limits, layout, true, true, paint);
}
BlackTextParagraph RenderColorTextPanel(const NativeFont& font, const std::u16string& text,
    unsigned font_size, Size canvas, int origin_x, int origin_y, TextPanelPaint paint,
    TextParagraphLimits limits, TextLineLayout layout) {
    return RenderParagraph(font, text, font_size, canvas, origin_x, origin_y, limits, layout, true, true, paint);
}
TextScene RenderColorTextScene(const NativeFont& font, const std::vector<TextSceneLayer>& layers,
    Size canvas, std::optional<std::uint32_t> background, TextParagraphLimits limits) {
    font_detail::ValidateCanvas(canvas, 0, 0, limits.painting, {});
    if (layers.size() > kTextSceneLayers || limits.lines > kTextParagraphLines || limits.glyphs > kNativeGlyphLimit ||
        limits.panel_pixels > 2 * kTextLineCanvasPixels || (background && (*background >> 24) != 255))
        throw DecodeError("Invalid text scene limits/background");
    TextWork total;
    total.panels = background ? static_cast<std::size_t>(canvas.width) * canvas.height : 0;
    if (total.panels > limits.panel_pixels) throw DecodeError("Text scene background pixel budget exceeded");
    TextScene result{{canvas.width, canvas.height, 4, std::vector<std::uint8_t>(static_cast<std::size_t>(canvas.width) * canvas.height * 4)}, {}};
    if (background) Fill(result.image, 0, 0, static_cast<int>(canvas.width), static_cast<int>(canvas.height), *background);
    result.layers.reserve(layers.size());
    bool colored = false;
    for (const auto& layer : layers) {
        if (layer.paint.background) throw DecodeError("Text layer background must be supplied by the scene");
        auto remaining = limits;
        remaining.glyphs -= total.glyphs; remaining.lines -= total.lines;
        remaining.panel_pixels -= total.panels; remaining.painting.glyph_pixels -= total.masks;
        TextWork used;
        auto metrics = RenderParagraph(font, layer.text, layer.font_size, canvas, layer.origin_x, layer.origin_y,
            remaining, layer.layout, true, true, layer.paint, &result.image, &used, false);
        total.glyphs += used.glyphs; total.lines += used.lines;
        total.panels += used.panels; total.masks += used.masks;
        colored = colored || (layer.paint.text && layer.paint.color != 0xff000000u);
        result.layers.push_back({metrics.height, std::move(metrics.lines)});
    }
    if (colored) font_detail::StraightenTextPixels(result.image);
    return result;
}
}
