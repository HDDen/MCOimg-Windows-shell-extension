#include "windows/font_line.h"
#include "windows/font_paragraph.h"
#include "windows/font_words.h"
#include "windows/font_color.h"
#include "decoder/v3_palette.h"
#include "font_reference_cases.h"
#include <objbase.h>
#include <iomanip>
#include <iostream>
#include <map>
#include <utility>

namespace {
using namespace font_reference;
std::u16string Utf16(const std::vector<std::uint8_t>& bytes) {
    if (bytes.empty()) return {};
    Check(bytes.size() <= mcoimg::kImageInputLimit, "Invalid test UTF-8 length");
    const auto* source = reinterpret_cast<const char*>(bytes.data());
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source, static_cast<int>(bytes.size()), nullptr, 0);
    Check(count > 0, "Invalid frozen UTF-8 text");
    std::wstring wide(static_cast<std::size_t>(count), L'\0');
    Check(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source, static_cast<int>(bytes.size()), wide.data(), count) == count,
          "Cannot convert frozen UTF-8 text");
    return {wide.begin(), wide.end()};
}
template<class Function> void Reject(Function action, bool unsupported = false) {
    try { action(); }
    catch (const mcoimg::UnsupportedDecode&) { Check(unsupported, "Invalid LTR input classified as unsupported"); return; }
    catch (const mcoimg::DecodeError&) { Check(!unsupported, "Unsupported LTR input classified as damaged"); return; }
    throw std::runtime_error("Invalid/unsupported LTR input accepted");
}
std::string LayoutRecord(const std::string& layout, const std::string& name) {
    const auto marker = "\"name\": \"" + name + '"';
    const auto begin = layout.find(marker);
    Check(begin != std::string::npos && layout.find(marker, begin + marker.size()) == std::string::npos, "Missing/duplicate LTR layout record");
    auto end = layout.find("\"name\"", begin + marker.size());
    if (end == std::string::npos) end = layout.size();
    return layout.substr(begin, end - begin);
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        mcoimg::NativeFont font(Read(std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE), mcoimg::kFontResourceLimit));
        const auto root = std::filesystem::u8path(MCOIMG_GLYPH_REFERENCE_DIR);
        const auto layout_bytes = Read(root / "layout.json", 4 * 1024 * 1024);
        const std::string layout(layout_bytes.begin(), layout_bytes.end());
        const std::u16string samples[] = {u"MeshCore 123", u"АБВГД абвгд Ёё", u"Привіт ї ґ Є І", u"Прывітанне Ўў Іі",
                                         u"Été Straße città", u"e\u0301 a\u0308 Й", u"AV fi ffi office", u"", u"Abg Й", u"A\nB\n\nC",
                                         u"one two three four five six", u"AgjpWQ 09", u"  A  B  ", std::u16string(u"A\r\nB\tC\0D", 8), u"Abg\nТест"};
        struct Selection {
            unsigned sample, size, align = 0;
            std::optional<unsigned> width;
            int x = 8, y = 0;
            bool seen = false;
            unsigned panel_style = 4;
            std::optional<std::uint16_t> background;
            unsigned profile = 0;
            bool palette_case = false;
        };
        std::map<std::string, Selection> selected;
#if defined(MCOIMG_FONT_CLUSTERS) || defined(MCOIMG_FONT_OVERFLOW) || defined(MCOIMG_FONT_SPACES) || defined(MCOIMG_FONT_CONTROLS)
#ifdef MCOIMG_FONT_PROFILES
        constexpr unsigned expected_count = 932;
        constexpr unsigned last_dense_size = 256;
#elif defined(MCOIMG_FONT_PANELS)
        constexpr unsigned expected_count = 916;
        constexpr unsigned last_dense_size = 256;
#elif defined(MCOIMG_FONT_HARD_BREAKS)
        constexpr unsigned expected_count = 880;
        constexpr unsigned last_dense_size = 256;
#elif defined(MCOIMG_FONT_CLIPPING)
        constexpr unsigned expected_count = 832;
        constexpr unsigned last_dense_size = 256;
#elif defined(MCOIMG_FONT_CONTROLS)
        constexpr unsigned expected_count = 736;
        constexpr unsigned last_dense_size = 256;
#elif defined(MCOIMG_FONT_SPACES)
        constexpr unsigned expected_count = 688;
        constexpr unsigned last_dense_size = 256;
#elif defined(MCOIMG_FONT_OVERFLOW)
        constexpr unsigned expected_count = 640;
        constexpr unsigned last_dense_size = 256;
#else
        constexpr unsigned expected_count = 539;
        constexpr unsigned last_dense_size = 251;
#endif
        for (unsigned size = 1; size <= last_dense_size; ++size)
            selected.emplace("font-" + std::to_string(size), Selection{11, size});
        for (unsigned sample = 0; sample < 8; ++sample) for (const unsigned size : {3u, 8u, 16u, 31u}) {
            for (unsigned align = 0; align < 3; ++align) for (const unsigned raw : {0u, 1u, 37u, 240u}) {
#if !defined(MCOIMG_FONT_OVERFLOW) && !defined(MCOIMG_FONT_SPACES) && !defined(MCOIMG_FONT_CONTROLS)
                if (raw == 1) continue;
#endif
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-" + std::to_string(sample) + "-f" + std::to_string(size) + "-a" + std::to_string(align) +
                                 "-w" + (raw ? std::to_string(raw) : "default"), Selection{sample == 7 ? 10u : sample, size, align, width});
            }
        }
#if defined(MCOIMG_FONT_SPACES) || defined(MCOIMG_FONT_CONTROLS)
        for (const unsigned size : {3u, 8u, 16u, 31u}) for (unsigned align = 0; align < 3; ++align) {
            for (const unsigned raw : {0u, 1u, 37u, 240u}) {
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-9-f" + std::to_string(size) + "-a" + std::to_string(align) + "-w" +
                                 (raw ? std::to_string(raw) : "default"), Selection{12, size, align, width});
            }
        }
#endif
#ifdef MCOIMG_FONT_CONTROLS
        for (const unsigned size : {3u, 8u, 16u, 31u}) for (unsigned align = 0; align < 3; ++align) {
            for (const unsigned raw : {0u, 1u, 37u, 240u}) {
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-11-f" + std::to_string(size) + "-a" + std::to_string(align) + "-w" +
                                 (raw ? std::to_string(raw) : "default"), Selection{13, size, align, width});
            }
        }
#endif
#ifdef MCOIMG_FONT_CLIPPING
        for (const unsigned size : {3u, 8u, 16u, 31u}) for (unsigned align = 0; align < 3; ++align) {
            for (const unsigned raw : {0u, 1u, 37u, 240u}) {
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-10-f" + std::to_string(size) + "-a" + std::to_string(align) + "-w" +
                                 (raw ? std::to_string(raw) : "default"), Selection{7, size, align, width});
            }
        }
        for (const auto origin : {mcoimg::V4Point{-16, -16}, mcoimg::V4Point{0, 0}, mcoimg::V4Point{255, 127}, mcoimg::V4Point{271, 143}}) {
            for (const unsigned size : {8u, 32u}) for (unsigned align = 0; align < 3; ++align) for (const unsigned raw : {0u, 48u}) {
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("clip-" + std::to_string(origin.x) + '-' + std::to_string(origin.y) + "-f" + std::to_string(size) +
                                 "-a" + std::to_string(align) + "-w" + (raw ? std::to_string(raw) : "default"),
                                 Selection{8, size, align, width, origin.x, origin.y});
            }
        }
#endif
#ifdef MCOIMG_FONT_HARD_BREAKS
        for (const unsigned size : {3u, 8u, 16u, 31u}) for (unsigned align = 0; align < 3; ++align) {
            for (const unsigned raw : {0u, 1u, 37u, 240u}) {
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-8-f" + std::to_string(size) + "-a" + std::to_string(align) + "-w" +
                                 (raw ? std::to_string(raw) : "default"), Selection{9, size, align, width});
            }
        }
#endif
#ifdef MCOIMG_FONT_PANELS
        for (unsigned style = 0; style < 4; ++style) for (const int background : {-1, 0, 1}) for (unsigned align = 0; align < 3; ++align) {
            Selection selection{14, 16, align, 96u};
            selection.panel_style = style;
            if (background >= 0) selection.background = static_cast<std::uint16_t>(background);
            selected.emplace("style-" + std::to_string(style) + "-bg" + (background < 0 ? "clear" : std::to_string(background)) +
                             "-a" + std::to_string(align), selection);
        }
#endif
#ifdef MCOIMG_FONT_PROFILES
        for (unsigned profile = 0; profile < 16; ++profile) {
            Selection selection{8, 16, 1, 96u};
            selection.panel_style = 2;
            selection.profile = profile;
            selection.palette_case = true;
            selected.emplace("profile-" + std::to_string(profile), selection);
        }
#endif
#elif defined(MCOIMG_FONT_WORDS)
        constexpr unsigned expected_count = 30;
        for (const unsigned size : {3u, 8u, 16u, 31u}) for (unsigned align = 0; align < 3; ++align) {
            for (const unsigned raw : {0u, 37u, 240u}) {
                if (raw == 37 && size > 8) continue; // Overlong-word handling is a separate checkpoint.
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-7-f" + std::to_string(size) + "-a" + std::to_string(align) + "-w" +
                                 (raw ? std::to_string(raw) : "default"), Selection{10, size, align, width});
            }
        }
#elif defined(MCOIMG_FONT_PARAGRAPH)
        constexpr unsigned expected_count = 36;
        for (const unsigned size : {3u, 8u, 16u, 31u}) for (unsigned align = 0; align < 3; ++align) {
            for (const unsigned raw : {0u, 37u, 240u}) {
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-8-f" + std::to_string(size) + "-a" + std::to_string(align) + "-w" +
                                 (raw ? std::to_string(raw) : "default"), Selection{9, size, align, width});
            }
        }
#elif defined(MCOIMG_FONT_LAYOUT)
        constexpr unsigned expected_count = 258;
        for (unsigned sample = 0; sample < 7; ++sample) for (const unsigned size : {3u, 8u, 16u, 31u}) {
            for (unsigned align = 0; align < 3; ++align) for (const unsigned raw : {0u, 37u, 240u}) {
                // Explicit selection from the accepted corpus: these cases fit
                // one line. Wrapping cases remain outside this checkpoint.
                if (raw == 37 && !(size == 3 || (sample == 5 && size == 8))) continue;
                if (raw == 240 && size == 31 && (sample == 1 || sample == 3)) continue;
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-" + std::to_string(sample) + "-f" + std::to_string(size) + "-a" + std::to_string(align) +
                                 "-w" + (raw ? std::to_string(raw) : "default"), Selection{sample, size, align, width});
            }
        }
        for (const unsigned size : {3u, 8u, 16u, 31u}) for (unsigned align = 0; align < 3; ++align) {
            for (const unsigned raw : {0u, 1u, 37u, 240u}) {
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("layout-10-f" + std::to_string(size) + "-a" + std::to_string(align) + "-w" +
                                 (raw ? std::to_string(raw) : "default"), Selection{7, size, align, width});
            }
        }
        for (const auto origin : {mcoimg::V4Point{-16, -16}, mcoimg::V4Point{0, 0}, mcoimg::V4Point{255, 127}, mcoimg::V4Point{271, 143}}) {
            for (const unsigned size : {8u, 32u}) for (unsigned align = 0; align < 3; ++align) for (const unsigned raw : {0u, 48u}) {
                if ((!raw && origin.x >= 255) || (raw == 48 && size == 32)) continue;
                std::optional<unsigned> width;
                if (raw) width = raw;
                selected.emplace("clip-" + std::to_string(origin.x) + '-' + std::to_string(origin.y) + "-f" + std::to_string(size) +
                                 "-a" + std::to_string(align) + "-w" + (raw ? std::to_string(raw) : "default"),
                                 Selection{8, size, align, width, origin.x, origin.y});
            }
        }
#else
        constexpr unsigned expected_count = 28;
        for (unsigned sample = 0; sample < 7; ++sample) for (const unsigned size : {3u, 8u, 16u, 31u})
            selected.emplace("layout-" + std::to_string(sample) + "-f" + std::to_string(size) + "-a0-wdefault", Selection{sample, size});
#endif
        Check(selected.size() == expected_count, "Wrong frozen LTR selection count");
        Corpus corpus(root / "cases.bin");
        Check(corpus.String(8) == "MCOV4Y01" && corpus.Integer(4) == 947, "Wrong frozen LTR corpus");
        unsigned matched = 0;
        for (unsigned record = 0; record < 947; ++record) {
            const auto name_size = corpus.Integer(2);
            Check(name_size > 0 && name_size <= 256, "Invalid LTR case name");
            const auto name = corpus.String(name_size);
            const auto input_size = corpus.Integer(4);
            Check(input_size >= 3 && input_size <= mcoimg::kImageInputLimit, "Invalid LTR wire length");
            const auto input = corpus.Take(input_size);
            Check(corpus.Integer(2) == 256 && corpus.Integer(2) == 128, "Unexpected LTR canvas");
            const auto found = selected.find(name);
            const bool wanted = found != selected.end();
            std::vector<std::uint8_t> expected;
#ifdef MCOIMG_FONT_PANELS
            if (wanted) expected.reserve(256 * 128 * 4);
#else
            if (wanted) expected.reserve(256 * 128);
#endif
            for (unsigned y = 0; y < 128; ++y) {
                const auto runs = corpus.Integer(2);
                Check(runs >= 1 && runs <= 256, "Invalid LTR row run count");
                unsigned x = 0, previous = 0;
                for (unsigned run = 0; run < runs; ++run) {
                    const auto length = corpus.Integer(2), rgba = corpus.Integer(4);
                    Check(length >= 1 && length <= 256 - x && (!run || rgba != previous), "Invalid LTR row run");
                    x += length; previous = rgba;
                    if (wanted) {
#ifdef MCOIMG_FONT_PANELS
                        for (unsigned p = 0; p < length; ++p) for (unsigned c = 0; c < 4; ++c)
                            expected.push_back(static_cast<std::uint8_t>(rgba >> (c * 8)));
#else
                        Check((rgba & 0x00ffffffu) == 0, "LTR case is not black on transparent");
                        expected.insert(expected.end(), length, static_cast<std::uint8_t>(rgba >> 24));
#endif
                    }
                }
                Check(x == 256, "Incomplete LTR row");
            }
            if (!wanted) continue;
            auto& selection = found->second;
            Check(!selection.seen, "Duplicate LTR fixture"); selection.seen = true;
            const auto document = mcoimg::ParseV4Document(input);
            Check(document.header.profile == selection.profile && document.header.background == selection.background && document.figures.size() == 1, "LTR document differs");
            const auto& figure = document.figures.front();
            std::optional<std::uint16_t> expected_fill;
            std::optional<std::uint16_t> expected_stroke = std::uint16_t{1};
            if (selection.panel_style < 4) {
                if (selection.panel_style == 1 || selection.panel_style == 2) expected_fill = std::uint16_t{0};
                if (selection.panel_style == 1 || selection.panel_style == 3) expected_stroke.reset();
            }
            Check(figure.kind == mcoimg::V4FigureKind::text && figure.text && figure.points.size() == 1 &&
                  figure.points[0].x == selection.x && figure.points[0].y == selection.y && figure.style.fill == expected_fill && figure.style.stroke == expected_stroke &&
                  figure.text->width == selection.width && figure.text->align == selection.align && figure.text->font_size == selection.size,
                  "LTR text/style differs");
            const std::vector<std::uint8_t> text_bytes(figure.text->utf8.begin(), figure.text->utf8.end());
            const auto text = Utf16(text_bytes);
            Check(text == samples[selection.sample], "LTR fixture text differs from named case");
            const auto metrics = LayoutRecord(layout, name);
            const auto lines = metrics.find("\"lines\"");
            mcoimg::Image image;
#if defined(MCOIMG_FONT_PARAGRAPH) || defined(MCOIMG_FONT_WORDS) || defined(MCOIMG_FONT_CLUSTERS) || defined(MCOIMG_FONT_OVERFLOW) || defined(MCOIMG_FONT_SPACES) || defined(MCOIMG_FONT_CONTROLS)
#if defined(MCOIMG_FONT_CLUSTERS) || defined(MCOIMG_FONT_OVERFLOW) || defined(MCOIMG_FONT_SPACES) || defined(MCOIMG_FONT_CONTROLS)
            auto paragraph = [&] {
                if (selection.panel_style < 4) {
                    const auto palette = mcoimg::V3Palette(selection.profile);
                    mcoimg::TextPanelPaint paint;
                    if (expected_fill) paint.fill = palette.at(*expected_fill);
                    if (selection.background) paint.background = palette.at(*selection.background);
                    paint.text = expected_stroke.has_value();
                    if (expected_stroke) paint.color = palette.at(*expected_stroke);
                    if (selection.palette_case)
                        return mcoimg::RenderColorTextPanel(font, text, selection.size, {256, 128}, selection.x, selection.y,
                                                           paint, {}, {selection.width, selection.align});
                    return mcoimg::RenderBlackTextPanel(font, text, selection.size, {256, 128}, selection.x, selection.y,
                                                       paint, {}, {selection.width, selection.align});
                }
                return mcoimg::RenderBlackClusterParagraph(font, text, selection.size, {256, 128}, selection.x, selection.y,
                                                           {}, {selection.width, selection.align});
            }();
#elif defined(MCOIMG_FONT_WORDS)
            auto paragraph = mcoimg::RenderBlackWordParagraph(font, text, selection.size, {256, 128}, selection.x, selection.y,
                                                               {}, {selection.width, selection.align});
#else
            auto paragraph = mcoimg::RenderBlackLtrParagraph(font, text, selection.size, {256, 128}, selection.x, selection.y,
                                                                  {}, {selection.width, selection.align});
#endif
            const auto available = selection.width.value_or(static_cast<unsigned>(std::clamp(256 - selection.x, 1, 256)));
            if (Number(metrics, "width") != available || Number(metrics, "height") != paragraph.height || paragraph.lines.empty() != text.empty()) {
                std::cerr << std::setprecision(17) << name << " paragraph dimensions: expected width=" << Number(metrics, "width")
                          << " height=" << Number(metrics, "height") << "; actual width=" << available << " height=" << paragraph.height
                          << " lines=" << paragraph.lines.size() << " font=" << selection.size << " align=" << selection.align << '\n';
                std::cerr << "frozen line widths:";
                const auto close = metrics.find(']', lines);
                auto position = lines;
                for (unsigned count = 0; count < 64; ++count) {
                    const auto begin = metrics.find('{', position);
                    if (begin == std::string::npos || close == std::string::npos || begin > close) break;
                    const auto end = metrics.find('}', begin);
                    Check(end != std::string::npos && end < close, "Malformed frozen paragraph metric");
                    std::cerr << ' ' << Number(metrics.substr(begin, end - begin + 1), "width");
                    position = end + 1;
                }
                std::cerr << "\nnative line widths:";
                for (const auto& row : paragraph.lines) std::cerr << ' ' << row.width;
                std::cerr << '\n';
                if (text.find(u'\n') == std::u16string::npos) {
                    const auto shaped = font.ShapeLtr(text, static_cast<float>(selection.size));
                    std::cerr << "native glyph advances:";
                    for (std::size_t i = 0; i < shaped.glyphs.size() && i < 64; ++i) std::cerr << ' ' << shaped.glyphs[i].advance;
                    std::cerr << "\nnative clusters:";
                    for (std::size_t i = 0; i < shaped.clusters.size() && i < 64; ++i) std::cerr << ' ' << shaped.clusters[i];
                    std::cerr << '\n';
                }
                throw std::runtime_error("Frozen paragraph dimensions differ (zero tolerance)");
            }
#ifdef MCOIMG_FONT_PARAGRAPH
            Check(paragraph.lines.size() == 4, "Missing frozen hard-break paragraph lines");
#endif
            Check(lines != std::string::npos, "Missing paragraph lines");
            auto position = lines;
            for (std::size_t index = 0; index < paragraph.lines.size(); ++index) {
                const auto begin = metrics.find('{', position), end = metrics.find('}', begin);
                Check(begin != std::string::npos && end != std::string::npos, "Missing frozen hard-break line");
                const auto record_metrics = metrics.substr(begin, end - begin + 1);
                const auto& actual = paragraph.lines[index];
                if (Number(record_metrics, "width") != actual.width || Number(record_metrics, "left") != actual.left ||
                    Number(record_metrics, "baseline") != actual.baseline || Number(record_metrics, "lineNumber") != index) {
                    std::cerr << std::setprecision(17) << name << " line=" << index
                              << " expected width=" << Number(record_metrics, "width") << " actual=" << actual.width
                              << " expected left=" << Number(record_metrics, "left") << " actual=" << actual.left
                              << " expected baseline=" << Number(record_metrics, "baseline") << " actual=" << actual.baseline << '\n';
                    throw std::runtime_error("Paragraph line metrics differ from unchanged Dart layout");
                }
                position = end + 1;
            }
            const auto extra = metrics.find('{', position), close = metrics.find(']', lines);
            Check(close != std::string::npos && (extra == std::string::npos || extra > close), "Extra frozen hard-break line");
            image = std::move(paragraph.image);
#else
            const auto line = metrics.find("\"lineNumber\"", lines);
            Check(lines != std::string::npos && (text.empty() ? line == std::string::npos :
                  line != std::string::npos && metrics.find("\"lineNumber\"", line + 1) == std::string::npos), "Unexpected LTR line count");
            const auto strut = font.TextStrut(selection.size);
            const auto available = selection.width.value_or(static_cast<unsigned>(std::clamp(256 - selection.x, 1, 256)));
            Check(Number(metrics, "width") == available && Number(metrics, "height") == strut.line_height,
                  "LTR frozen paragraph bounds differ");
            const auto shaped = font.ShapeLtr(text, static_cast<float>(selection.size));
            float width = 0;
            for (const auto& glyph : shaped.glyphs) width += glyph.advance;
            if (!text.empty() && width != Number(metrics, "width", lines)) {
                std::cerr << std::setprecision(17) << name << " expected width=" << Number(metrics, "width", lines) << " actual=" << width << '\n';
                throw std::runtime_error("LTR shaped width differs from frozen layout");
            }
            const float delta = static_cast<float>(available) - width;
            const float left = selection.align == 1 ? delta / 2 : selection.align == 2 ? delta : 0;
            Check(text.empty() || (Number(metrics, "baseline", lines) == strut.baseline && Number(metrics, "left", lines) == left),
                  "LTR frozen baseline/alignment differs");
            image = mcoimg::RenderBlackLtrLine(font, text, selection.size, {256, 128}, selection.x, selection.y,
                                             {}, {selection.width, selection.align});
#endif
#ifdef MCOIMG_FONT_PANELS
            Check(image.width == 256 && image.height == 128 && image.format_version == 4 && image.rgba.size() == expected.size(),
                  "Text panel rendered dimensions/version differ");
            for (std::size_t p = 0; p < expected.size(); ++p) if (image.rgba[p] != expected[p]) {
                std::cerr << name << " first differing pixel " << (p / 4) % 256 << ',' << p / (4 * 256)
                          << " channel=" << p % 4 << " expected=" << static_cast<unsigned>(expected[p])
                          << " actual=" << static_cast<unsigned>(image.rgba[p]) << '\n';
                throw std::runtime_error("Text panel RGBA differs from unchanged Dart reference (zero tolerance)");
            }
#else
            Check(image.width == 256 && image.height == 128 && image.format_version == 4 && image.rgba.size() == expected.size() * 4,
                  "LTR rendered dimensions/version differ");
            for (std::size_t p = 0; p < expected.size(); ++p) {
                if (image.rgba[4 * p] || image.rgba[4 * p + 1] || image.rgba[4 * p + 2] || image.rgba[4 * p + 3] != expected[p]) {
                    std::cerr << name << " first differing pixel " << p % 256 << ',' << p / 256
                              << " expected alpha=" << static_cast<unsigned>(expected[p])
                              << " actual=" << static_cast<unsigned>(image.rgba[4 * p + 3]) << '\n';
                    throw std::runtime_error("LTR RGBA differs from unchanged Dart reference (zero tolerance)");
                }
            }
#endif
            ++matched;
        }
        Check(corpus.Done() && matched == expected_count, "Missing/trailing LTR fixtures");
        const auto mixed = font.ShapeLtr(u"e\u0301Й", 16);
        Check(mixed.clusters.size() == 3 && mixed.clusters[0] == mixed.clusters[1] && mixed.clusters[2] > mixed.clusters[1] &&
              mixed.clusters[2] < mixed.glyphs.size(), "Cross-script cluster offsets or combining cluster changed");
        Check(font.ShapeLtr(u"", 16, 0).glyphs.empty(), "Empty LTR text allocates glyphs");
        Reject([&] { font.ShapeLtr(u"AЯ", 16, 1); });
        Reject([&] { font.ShapeLtr(u"A", 0); });
        Reject([&] { font.ShapeLtr(u"Я", 16, mcoimg::kNativeGlyphLimit + 1); });
        Reject([&] { font.ShapeLtr(std::u16string(4097, u'Я'), 16); }, true);
        for (const auto& text : {u"\n", u"\u202e", u"\u05d0", u"\u0627", u"\u03a9", u"\U0001f600"})
            Reject([&] { font.ShapeLtr(text, 16); }, true);
        Reject([&] { font.ShapeLatin(u"Я", 16); }, true);
        Reject([&] { mcoimg::RenderBlackLtrLine(font, u"Я", 16, {64, 64}, 0, 0, {4096, 1}); });
        Reject([&] { mcoimg::RenderBlackLtrLine(font, std::u16string(50, u'Я'), 16, {64, 64}, 0, 0); }, true);
        Reject([&] { mcoimg::RenderBlackLtrLine(font, u"A", 16, {64, 64}, 0, 0, {}, {0u, 0}); });
        Reject([&] { mcoimg::RenderBlackLtrLine(font, u"A", 16, {64, 64}, 0, 0, {}, {65u, 0}); });
        Reject([&] { mcoimg::RenderBlackLtrLine(font, u"A", 16, {64, 64}, 0, 0, {}, {64u, 3}); });
        Reject([&] { mcoimg::RenderBlackLtrLine(font, u"A", 16, {64, 64}, 0, 0, {}, {1u, 1}); }, true);
        Reject([&] { mcoimg::RenderBlackLtrLine(font, u"A ", 16, {64, 64}, 0, 0, {}, {64u, 1}); }, true);
#ifdef MCOIMG_FONT_PARAGRAPH
        const auto empty = mcoimg::RenderBlackLtrParagraph(font, u"", 16, {64, 64}, 8, 0, {{4096, 0}, 0, 0});
        Check(empty.height == 20 && empty.lines.empty() && std::all_of(empty.image.rgba.begin(), empty.image.rgba.end(), [](auto value) { return !value; }),
              "Empty paragraph lost height or paints coverage");
        const auto blanks = mcoimg::RenderBlackLtrParagraph(font, u"\n", 16, {64, 64}, 8, 0, {{4096, 0}, 2, 0});
        Check(blanks.height == 40 && blanks.lines.size() == 2 && blanks.lines[0].width == 0 && blanks.lines[1].width == 0,
              "Blank/trailing hard-break line discarded");
        const auto mask = font.RasterizeGlyph(font.GlyphFor(0x41), 16, 8.5f, 17.f, {true, true});
        Check(!mask.alpha.empty(), "Missing paragraph budget probe glyph");
        mcoimg::TextParagraphLimits exact;
        exact.painting.glyph_pixels = 2 * mask.alpha.size();
        const auto two = mcoimg::RenderBlackLtrParagraph(font, u"A\nA", 16, {64, 64}, 8, 0, exact);
        Check(two.lines.size() == 2, "Exact shared glyph-mask budget rejected");
        --exact.painting.glyph_pixels;
        Reject([&] { mcoimg::RenderBlackLtrParagraph(font, u"A\nA", 16, {64, 64}, 8, 0, exact); });
        Reject([&] { mcoimg::RenderBlackLtrParagraph(font, u"A\nЯ", 16, {64, 64}, 8, 0, {{}, 2, 1}); });
        Reject([&] { mcoimg::RenderBlackLtrParagraph(font, u"A\nB\n\nC", 16, {64, 64}, 8, 0, {{}, 3}); });
        Reject([&] { mcoimg::RenderBlackLtrParagraph(font, u"A", 16, {64, 64}, 8, 0, {{}, mcoimg::kTextParagraphLines + 1}); });
        Reject([&] { mcoimg::RenderBlackLtrParagraph(font, std::u16string(64, u'\n'), 16, {64, 64}, 8, 0); });
        Reject([&] { mcoimg::RenderBlackLtrParagraph(font, u"A\r\nB", 16, {64, 64}, 8, 0); }, true);
        Reject([&] { mcoimg::RenderBlackLtrParagraph(font, u"AAAA", 16, {64, 64}, 8, 0, {}, {1u, 0}); }, true);
        Reject([&] { mcoimg::RenderBlackLtrLine(font, u"A\nB", 16, {64, 64}, 8, 0); }, true);
#endif
#ifdef MCOIMG_FONT_WORDS
        const auto mask = font.RasterizeGlyph(font.GlyphFor(0x41), 16, 8.5f, 17.f, {true, true});
        Check(!mask.alpha.empty(), "Missing word-wrap budget glyph");
        mcoimg::TextParagraphLimits exact;
        exact.painting.glyph_pixels = 2 * mask.alpha.size();
        const auto wrapped = mcoimg::RenderBlackWordParagraph(font, u"A A", 16, {64, 64}, 8, 0, exact, {12u, 0});
        const auto hard = mcoimg::RenderBlackLtrParagraph(font, u"A\nA", 16, {64, 64}, 8, 0, exact, {12u, 0});
        Check(wrapped.lines.size() == 2 && wrapped.image.rgba == hard.image.rgba && wrapped.height == hard.height,
              "Word wrapping changed retained glyph coverage or line spacing");
        --exact.painting.glyph_pixels;
        Reject([&] { mcoimg::RenderBlackWordParagraph(font, u"A A", 16, {64, 64}, 8, 0, exact, {12u, 0}); });
        Reject([&] { mcoimg::RenderBlackWordParagraph(font, u"A A", 16, {64, 64}, 8, 0, {{}, 1}, {12u, 0}); });
        Reject([&] { mcoimg::RenderBlackWordParagraph(font, u"one two", 8, {64, 64}, 8, 0, {{}, 64, 6}, {20u, 0}); });
        Reject([&] { mcoimg::RenderBlackWordParagraph(font, u"AAAA", 16, {64, 64}, 8, 0, {}, {1u, 0}); }, true);
        for (const auto& text : {u"Я Я", u"one-two", u"one  two", u" one", u"one "})
            Reject([&] { mcoimg::RenderBlackWordParagraph(font, text, 8, {64, 64}, 8, 0); }, true);
#endif
#if defined(MCOIMG_FONT_CLUSTERS) || defined(MCOIMG_FONT_OVERFLOW) || defined(MCOIMG_FONT_SPACES) || defined(MCOIMG_FONT_CONTROLS)
        const auto accent = font.ShapeLtr(u"e\u0301", 16);
        Check(accent.clusters.size() == 2 && accent.clusters[0] == accent.clusters[1], "Combining cluster unexpectedly split");
        float accent_width = 0;
        for (const auto& glyph : accent.glyphs) accent_width += glyph.advance;
        const auto fitting = static_cast<unsigned>(std::ceil(accent_width));
        Check(fitting > 1 && fitting <= 64, "Unexpected combining cluster width");
        const auto one = mcoimg::RenderBlackClusterParagraph(font, u"e\u0301", 16, {64, 64}, 8, 0, {}, {fitting, 0});
        Check(one.lines.size() == 1 && one.lines[0].width == accent_width, "Combining cluster lost its advance");
        const auto narrow_accent = mcoimg::RenderBlackClusterParagraph(font, u"e\u0301", 16, {64, 64}, 8, 0, {}, {fitting - 1, 0});
        Check(narrow_accent.lines.size() == 1 && narrow_accent.lines[0].width == accent_width && narrow_accent.image.rgba == one.image.rgba,
              "Oversized combining cluster was split, resized or clipped to text width");
        mcoimg::NativeShapedRun atomic{{{1, 20.f, 0.f, 0.f}}, {0, 0, 0}};
        const std::vector<std::uint8_t> interior_breaks{0, 1, 1, 1};
        const auto guarded = mcoimg::font_detail::WrapWords(u"ffi", atomic, 19, 1, true, false, &interior_breaks);
        Check(guarded.size() == 1 && guarded[0].run.glyphs.size() == 1 && guarded[0].width == 20,
              "Unicode break analysis split an indivisible shaping cluster");
        const auto row = mcoimg::font_detail::WrapWords(u"ffi", atomic, 20, 1, true);
        Check(row.size() == 1 && row.front().run.glyphs.size() == 1 && row.front().width == 20,
              "Ligature cluster was duplicated or split");
        const auto narrow_atomic = mcoimg::font_detail::WrapWords(u"ffi", atomic, 19, 1, true);
        Check(narrow_atomic.size() == 1 && narrow_atomic.front().width == 20 && narrow_atomic.front().run.glyphs.size() == 1,
              "Oversized ligature cluster lost natural width or atomicity");
        mcoimg::NativeShapedRun overflow_prefix{{{1, 0.5f, 0.f, 0.f}, {2, 0.5f, 0.f, 0.f},
                                               {3, 2.f, 0.f, 0.f}, {4, 2.f, 0.f, 0.f}}, {0, 1, 2, 3}};
        const auto joined = mcoimg::font_detail::WrapWords(u"i WW", overflow_prefix, 1, 2, true);
        Check(joined.size() == 2 && joined[0].width == 3 && joined[1].width == 2 &&
              joined[0].run.glyphs.size() == 3 && joined[1].run.glyphs.size() == 1 && joined[0].run.glyphs[1].glyph == 2,
              "Oversized first cluster discarded the pending row or separator");
        Reject([&] { mcoimg::font_detail::WrapWords(u"i WW", overflow_prefix, 1, 1, true); });
        // Independent, synthetic analogue of the frozen "... ffi office"
        // failure: two clusters of the overlong word fit the old row, but its
        // splitting must begin on a fresh row. Preserve all original glyphs.
        mcoimg::NativeShapedRun prefix{{{1, 5.f, 0.f, 0.f}, {2, 1.f, 0.f, 0.f},
                                      {3, 2.f, 0.f, 0.f}, {4, 2.f, 0.f, 0.f},
                                      {5, 6.f, 0.f, 0.f}, {6, 2.f, 0.f, 0.f}}, {0, 1, 2, 3, 4, 5}};
        const auto fresh = mcoimg::font_detail::WrapWords(u"X abcd", prefix, 10, 3, true);
        Check(fresh.size() == 3 && fresh[0].width == 5 && fresh[1].width == 10 && fresh[2].width == 2 &&
              fresh[0].run.glyphs.size() == 1 && fresh[1].run.glyphs.size() == 3 && fresh[2].run.glyphs.size() == 1 &&
              fresh[1].run.glyphs.front().glyph == 3 && fresh[2].run.glyphs.front().glyph == 6,
              "Overlong word borrowed preceding row space or lost glyphs");
        mcoimg::NativeShapedRun followed{{{1, 5.f, 0.f, 0.f}, {2, 1.f, 0.f, 0.f}, {3, 2.f, 0.f, 0.f},
                                        {4, 2.f, 0.f, 0.f}, {5, 6.f, 0.f, 0.f}, {6, 2.f, 0.f, 0.f},
                                        {7, 1.f, 0.f, 0.f}, {8, 1.f, 0.f, 0.f}}, {0, 1, 2, 3, 4, 5, 6, 7}};
        const auto borrowed = mcoimg::font_detail::WrapWords(u"X abcd Z", followed, 10, 2, true);
        Check(borrowed.size() == 2 && borrowed[0].width == 10 && borrowed[1].width == 10 &&
              borrowed[0].run.glyphs.size() == 4 && borrowed[1].run.glyphs.size() == 4,
              "Long lookahead failed to consume the available row prefix");
        mcoimg::NativeShapedRun leading{{{1, 1.f, 0.f, 0.f}, {2, 2.f, 0.f, 0.f}, {3, 2.f, 0.f, 0.f},
                                       {4, 6.f, 0.f, 0.f}, {5, 2.f, 0.f, 0.f}, {6, 1.f, 0.f, 0.f},
                                       {7, 1.f, 0.f, 0.f}}, {0, 1, 2, 3, 4, 5, 6}};
        const auto leading_rows = mcoimg::font_detail::WrapWords(u" abcd Z", leading, 10, 2, true);
        Check(leading_rows.size() == 2 && leading_rows[0].width == 5 && leading_rows[1].width == 10,
              "Leading spaces created a phantom row before an overlong word");
        const auto narrow_wide = mcoimg::RenderBlackClusterParagraph(font, u"WW", 16, {64, 64}, 8, 0, {}, {1u, 0});
        const auto hard_wide = mcoimg::RenderBlackLtrParagraph(font, u"W\nW", 16, {64, 64}, 8, 0);
        Check(narrow_wide.lines.size() == 2 && narrow_wide.image.rgba == hard_wide.image.rgba && narrow_wide.height == hard_wide.height,
              "Oversized-cluster wrapping lost glyphs, added empty rows or changed clipping");
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"WW", 16, {64, 64}, 8, 0, {{}, 1}, {1u, 0}); });
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"AAAA", 16, {64, 64}, 8, 0, {{}, 1}, {12u, 0}); });
        const auto trimmed = mcoimg::RenderBlackClusterParagraph(font, u"A  ", 16, {64, 64}, 0, 0, {}, {64u, 1});
        const auto bare = mcoimg::RenderBlackClusterParagraph(font, u"A", 16, {64, 64}, 0, 0, {}, {64u, 1});
        Check(trimmed.image.rgba == bare.image.rgba && trimmed.lines.size() == 1 && trimmed.lines[0].width == bare.lines[0].width &&
              trimmed.lines[0].left == bare.lines[0].left && trimmed.height == bare.height,
              "Trailing spaces changed visible centered text or paragraph dimensions");
        const auto spaces_only = mcoimg::RenderBlackClusterParagraph(font, u"  ", 16, {64, 64}, 0, 0, {{4096, 0}, 1, 2});
        Check(spaces_only.lines.size() == 1 && spaces_only.lines[0].width == 0 && spaces_only.height == 20 &&
              std::all_of(spaces_only.image.rgba.begin(), spaces_only.image.rgba.end(), [](auto value) { return !value; }),
              "Whitespace-only paragraph lost its blank line or paints coverage");
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"  ", 16, {64, 64}, 0, 0, {{4096, 0}, 1, 1}); });
        mcoimg::NativeShapedRun padded{{{1, 2.f, 0.f, 0.f}, {2, 2.f, 0.f, 0.f}, {3, 3.f, 0.f, 0.f},
                                      {4, 2.f, 0.f, 0.f}, {5, 3.f, 0.f, 0.f}, {6, 2.f, 0.f, 0.f}, {7, 2.f, 0.f, 0.f}},
                                     {0, 1, 2, 3, 4, 5, 6}};
        const auto padded_rows = mcoimg::font_detail::WrapWords(u"  A B  ", padded, 6, 3, true);
        Check(padded_rows.size() == 3 && padded_rows[0].width == 0 && padded_rows[0].run.glyphs.empty() &&
              padded_rows[1].width == 3 && padded_rows[1].run.glyphs.size() == 1 && padded_rows[1].run.glyphs[0].glyph == 3 &&
              padded_rows[2].width == 3 && padded_rows[2].run.glyphs.size() == 1 && padded_rows[2].run.glyphs[0].glyph == 5,
              "Leading blank row, soft-break trimming or trailing trimming differs");
        Reject([&] { mcoimg::font_detail::WrapWords(u"  A B  ", padded, 6, 2, true); });
        for (const auto& text : {u"one\u2028two", u"\u4e00"})
            Reject([&] { mcoimg::RenderBlackClusterParagraph(font, text, 8, {64, 64}, 8, 0); }, true);
#endif
#ifdef MCOIMG_FONT_CONTROLS
        const std::u16string nul(1, u'\0');
        const auto nul_run = font.ShapeLtr(nul, 16, 1);
        Check(font.GlyphFor(0) != 0 && nul_run.glyphs.size() == 1 && nul_run.glyphs[0].glyph == font.GlyphFor(0) &&
              nul_run.glyphs[0].advance == 9.375f && nul_run.clusters.size() == 1 && nul_run.clusters[0] == 0,
              "NUL lost its nominal cmap glyph or natural advance");
        Check(font.AdvanceFor(font.GlyphFor(0)) != font.AdvanceFor(0), "NUL fixture no longer distinguishes cmap from .notdef");
        const auto nul_only = mcoimg::RenderBlackClusterParagraph(font, nul, 16, {64, 64}, 0, 0, {{4096, 0}, 1, 1});
        Check(nul_only.lines.size() == 1 && nul_only.lines[0].width == 9.375f && nul_only.height == 20 &&
              std::all_of(nul_only.image.rgba.begin(), nul_only.image.rgba.end(), [](auto value) { return !value; }),
              "NUL paints a missing-glyph box or loses its blank advance/line");
        Reject([&] { font.ShapeLtr(nul, 16, 0); });
        Reject([&] { font.ShapeLatin(nul, 16); }, true);
        Reject([&] { mcoimg::RenderBlackLtrParagraph(font, nul, 16, {64, 64}, 0, 0); }, true);
        const auto raw = samples[13];
        const auto original = raw;
        const std::u16string normalized(u"A\nB C\0D", 7);
        const auto controls = mcoimg::RenderBlackClusterParagraph(font, raw, 16, {64, 64}, 0, 0);
        const auto plain = mcoimg::RenderBlackClusterParagraph(font, normalized, 16, {64, 64}, 0, 0);
        Check(raw == original && controls.image.rgba == plain.image.rgba && controls.height == plain.height &&
              controls.lines.size() == plain.lines.size(), "Control normalization changed source text or rendering");
        const auto cr = mcoimg::RenderBlackClusterParagraph(font, u"A\rB", 16, {64, 64}, 0, 0);
        const auto lf = mcoimg::RenderBlackClusterParagraph(font, u"A\nB", 16, {64, 64}, 0, 0);
        Check(cr.lines.size() == 1 && cr.height == 20 && cr.lines[0].width == 32.0078125f,
              "Standalone CR lost its frozen control-glyph advance or became a hard break");
        const auto narrow_cr = mcoimg::RenderBlackClusterParagraph(font, u"A\rB", 16, {64, 64}, 0, 0, {}, {12u, 0});
        Check(narrow_cr.image.rgba == lf.image.rgba && narrow_cr.height == lf.height,
              "Standalone CR was not trimmed at a soft line boundary");
        const auto blank = mcoimg::RenderBlackClusterParagraph(font, u"A\r\n\r\nB", 16, {64, 64}, 0, 0);
        Check(blank.lines.size() == 3 && blank.height == 60, "CRLF created extra lines or lost a blank hard line");
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"A\r\nB", 16, {64, 64}, 0, 0, {{}, 1}); });
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, std::u16string(u"A\0B", 3), 16, {64, 64}, 0, 0, {{}, 64, 2}); });
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, std::u16string(4097, u'\r'), 16, {64, 64}, 0, 0); }, true);
        for (const auto* control : {u"A\vB", u"A\fB"})
            Reject([&] { mcoimg::RenderBlackClusterParagraph(font, control, 16, {64, 64}, 0, 0); }, true);
#endif
#ifdef MCOIMG_FONT_CLIPPING
        const auto empty_cluster = mcoimg::RenderBlackClusterParagraph(font, u"", 16, {64, 64}, -16, -16, {{4096, 0}, 0, 0}, {1u, 2});
        Check(empty_cluster.height == 20 && empty_cluster.lines.empty() &&
              std::all_of(empty_cluster.image.rgba.begin(), empty_cluster.image.rgba.end(), [](auto value) { return !value; }),
              "Empty cluster paragraph needs glyph/line budgets, paints pixels or loses height");
        const auto visible = mcoimg::RenderBlackClusterParagraph(font, u"Abg Й", 16, {256, 128}, 0, 0, {}, {48u, 1});
        const auto clipped = mcoimg::RenderBlackClusterParagraph(font, u"Abg Й", 16, {256, 128}, -16, -16, {}, {48u, 1});
        Check(visible.height == clipped.height && visible.lines.size() == clipped.lines.size(), "Canvas clipping changed wrapping");
        for (std::size_t y = 0; y < 128; ++y) for (std::size_t x = 0; x < 256; ++x) for (std::size_t c = 0; c < 4; ++c) {
            const auto expected_pixel = x + 16 < 256 && y + 16 < 128 ? visible.image.rgba[((y + 16) * 256 + x + 16) * 4 + c] : 0;
            Check(clipped.image.rgba[(y * 256 + x) * 4 + c] == expected_pixel, "Negative-origin clipping changed translated coverage");
        }
        const auto outside = mcoimg::RenderBlackClusterParagraph(font, u"Abg Й", 16, {256, 128}, 271, 143, {}, {48u, 1});
        Check(outside.height == visible.height && outside.lines.size() == visible.lines.size() &&
              std::all_of(outside.image.rgba.begin(), outside.image.rgba.end(), [](auto value) { return !value; }),
              "Off-canvas paragraph paints or loses logical layout");
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"A", 16, {256, 128}, 272, 0); });
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"A", 16, {256, 128}, 0, 144); });
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"A", 16, {256, 128}, -17, 0); });
#endif
#ifdef MCOIMG_FONT_HARD_BREAKS
        const auto forced_lines = mcoimg::RenderBlackClusterParagraph(font, u"W\n\nA", 16, {64, 64}, 0, 0, {{}, 2}, {1u, 0});
        const auto forced_glyphs = mcoimg::RenderBlackLtrParagraph(font, u"W\nA", 16, {64, 64}, 0, 0);
        Check(forced_lines.lines.size() == 2 && forced_lines.height == 40 && forced_lines.image.rgba == forced_glyphs.image.rgba,
              "Forced cluster break failed to trim following hard-break whitespace");
        const auto preserved = mcoimg::RenderBlackClusterParagraph(font, u"W\n\nA", 16, {64, 64}, 0, 0);
        Check(preserved.lines.size() == 3 && preserved.height == 60, "Fitting hard-break blank row was discarded");
        const auto forced_tail = mcoimg::RenderBlackClusterParagraph(font, u"W\n\n", 16, {64, 64}, 0, 0, {{}, 1}, {1u, 0});
        Check(forced_tail.lines.size() == 1 && forced_tail.height == 20, "Forced trailing break creates phantom blank rows");
        const auto natural_tail = mcoimg::RenderBlackClusterParagraph(font, u"W\n\n", 16, {64, 64}, 0, 0);
        Check(natural_tail.lines.size() == 3 && natural_tail.height == 60, "Natural trailing hard breaks lost blank rows");
        const auto trimmed_across = mcoimg::RenderBlackClusterParagraph(font, u"W\n  \n A", 16, {64, 64}, 0, 0, {{}, 2, 5}, {1u, 0});
        Check(trimmed_across.image.rgba == forced_lines.image.rgba && trimmed_across.height == forced_lines.height,
              "Forced-break whitespace trimming stopped at a hard span or kept leading spaces");
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"W\n  \n A", 16, {64, 64}, 0, 0, {{}, 2, 4}, {1u, 0}); });
        Reject([&] { mcoimg::RenderBlackClusterParagraph(font, u"W\n\nA", 16, {64, 64}, 0, 0, {{}, 1}, {1u, 0}); });
        const auto leading_break = mcoimg::RenderBlackClusterParagraph(font, u"\nW", 16, {64, 64}, 0, 0, {}, {1u, 0});
        Check(leading_break.lines.size() == 2 && leading_break.lines.front().width == 0, "Leading hard break incorrectly trimmed");
#endif
#ifdef MCOIMG_FONT_PANELS
        mcoimg::TextParagraphLimits panel_limit{{4096, 0}, 1, 1, 320};
        const mcoimg::TextPanelPaint fill_only{0xffffffffu, std::nullopt, false};
        const auto panel = mcoimg::RenderBlackTextPanel(font, u"A", 16, {64, 64}, 0, 0, fill_only, panel_limit, {16u, 0});
        Check(panel.height == 20 && panel.lines.size() == 1, "Fill-only panel lost paragraph layout");
        for (unsigned y = 0; y < 64; ++y) for (unsigned x = 0; x < 64; ++x) for (unsigned c = 0; c < 4; ++c)
            Check(panel.image.rgba[(y * 64 + x) * 4 + c] == (x >= 1 && x < 17 && y >= 1 && y < 21 ? 255 : 0),
                  "Fill-only panel paints glyphs or rounds its half-pixel rectangle incorrectly");
        --panel_limit.panel_pixels;
        Reject([&] { mcoimg::RenderBlackTextPanel(font, u"A", 16, {64, 64}, 0, 0, fill_only, panel_limit, {16u, 0}); });
        Reject([&] { mcoimg::RenderBlackTextPanel(font, u"A", 16, {64, 64}, 0, 0, {0x80ffffffu, std::nullopt, false}); });
        Reject([&] { mcoimg::RenderBlackTextPanel(font, u"A", 16, {64, 64}, 0, 0, {std::nullopt, 0x80ffffffu, false}); });
        const auto hidden_text = mcoimg::RenderBlackTextPanel(font, u"A", 16, {64, 64}, 0, 0,
                                                             {std::nullopt, std::nullopt, false}, {{4096, 0}, 1, 1, 0});
        Check(std::all_of(hidden_text.image.rgba.begin(), hidden_text.image.rgba.end(), [](auto value) { return !value; }),
              "Absent fill and stroke still paints text");
        Reject([&] { mcoimg::RenderBlackTextPanel(font, u"A", 16, {64, 64}, 0, 0,
                                                {std::nullopt, 0xffffffffu, false}, {{4096, 0}, 1, 1, 4095}); });
#endif
#ifdef MCOIMG_FONT_PROFILES
        for (const unsigned gray : {0u, 36u, 73u, 109u, 146u, 182u, 219u, 255u}) {
            const auto argb = 0xff000000u | (gray << 16) | (gray << 8) | gray;
            const auto& coverage = mcoimg::font_detail::ColorCoverage(argb);
            Check(coverage.front() == 0 && coverage.back() == 255 && std::is_sorted(coverage.begin(), coverage.end()),
                  "Color coverage lost endpoints or monotonicity");
        }
        Check(mcoimg::font_detail::ColorCoverage(0xffc0c0c0u) == mcoimg::font_detail::ColorCoverage(0xffdfdfdfu),
              "Same canonical paint luminance selects different coverage");
        Check(mcoimg::font_detail::ColorCoverage(0xffff0000u) != mcoimg::font_detail::ColorCoverage(0xff0000ffu),
              "Color coverage ignored weighted luminance");
        const mcoimg::TextPanelPaint red{std::nullopt, std::nullopt, true, 0xffff0000u};
        Reject([&] { mcoimg::RenderBlackTextPanel(font, u"A", 16, {64, 64}, 0, 0, red); }, true);
        const auto transparent_red = mcoimg::RenderColorTextPanel(font, u"A", 16, {64, 64}, 0, 0, red);
        for (std::size_t p = 0; p < transparent_red.image.rgba.size(); p += 4)
            Check(transparent_red.image.rgba[p] == (transparent_red.image.rgba[p + 3] ? 255 : 0) &&
                  transparent_red.image.rgba[p + 1] == 0 && transparent_red.image.rgba[p + 2] == 0,
                  "Transparent red glyph output is not normalized straight RGBA");
        Reject([&] { mcoimg::RenderColorTextPanel(font, u"A", 16, {64, 64}, 0, 0,
                                                {std::nullopt, 0xffffffffu, true, 0x80ff0000u}); });
        const auto opaque_red = mcoimg::RenderColorTextPanel(font, u"A", 16, {64, 64}, 0, 0,
                                                           {std::nullopt, 0xffffffffu, true, 0xffff0000u});
        for (std::size_t p = 0; p < opaque_red.image.rgba.size(); p += 4) {
            Check(opaque_red.image.rgba[p] == 255 && opaque_red.image.rgba[p + 3] == 255 &&
                  opaque_red.image.rgba[p + 1] == opaque_red.image.rgba[p + 2], "Opaque red text changed channel order or output opacity");
        }
#endif
        const auto hyphen_breaks = font.LineBreaks(u"one-two");
        const std::u16string caps_punctuation = u"А-Б, В.Г: Д; Е?!";
        const auto contextual = font.ShapeLtr(caps_punctuation, 8);
        const auto colon = caps_punctuation.find(u':');
        Check(colon != std::u16string::npos && colon > 0 && contextual.clusters.size() == caps_punctuation.size(),
              "Missing contextual punctuation fixture clusters");
        Check(contextual.glyphs[contextual.clusters[colon]].glyph != font.GlyphFor(0x3a) &&
              contextual.glyphs[contextual.clusters[colon - 1]].advance == 4.3125f,
              "Contextual punctuation alternates or their frozen kerning are missing");
        Check(hyphen_breaks.size() == 8 && hyphen_breaks[4], "Missing Unicode break after hyphen");
        const auto nonbreaking = font.LineBreaks(u"one\u00a0two");
        Check(nonbreaking.size() == 8 && !nonbreaking[3] && !nonbreaking[4], "NBSP acquired an ordinary-space break");
        const auto reverse_solidus = font.LineBreaks(u"four\\five");
        Check(reverse_solidus.size() == 10 && !reverse_solidus[4] && !reverse_solidus[5],
              "Unicode boundaries split the frozen reverse-solidus word");
        const auto hyphenated = mcoimg::RenderBlackClusterParagraph(font, u"one-two", 16, {64, 64}, 0, 0, {}, {37u, 0});
        const auto shaped_hyphen = font.ShapeLtr(u"one-two", 16);
        float full_advance = 0;
        for (const auto& glyph : shaped_hyphen.glyphs) full_advance += glyph.advance;
        Check(hyphenated.lines.size() == 2 && hyphenated.lines[0].width + hyphenated.lines[1].width == full_advance,
              "Hyphen break lost or duplicated shaped advances");
        const auto nbsp_text = mcoimg::RenderBlackClusterParagraph(font, u"one\u00a0two", 16, {128, 64}, 0, 0);
        const auto nbsp_hard = mcoimg::RenderBlackLtrParagraph(font, u"one\u00a0two", 16, {128, 64}, 0, 0);
        Check(nbsp_text.lines.size() == 1 && nbsp_text.image.rgba == nbsp_hard.image.rgba &&
              nbsp_text.lines[0].width == nbsp_hard.lines[0].width, "NBSP lost natural advance or rendering");
        std::cout << matched << " unchanged LTR RGBA/layout cases, clusters, budgets and input restrictions checked.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize(); return result;
}
