#include "windows/font_paragraph.h"
#include "windows/font_color.h"
#include "decoder/v3_palette.h"
#include "font_reference_cases.h"
#include <objbase.h>
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <set>
#include <map>
#include <utility>

namespace {
using namespace font_reference;
#ifdef MCOIMG_TEXT_EDGES
constexpr bool kSceneMode = true;
constexpr unsigned kExpectedCases = 514;
#elif defined(MCOIMG_TEXT_OVERLAP)
constexpr bool kSceneMode = true;
constexpr unsigned kExpectedCases = 258;
#else
constexpr bool kSceneMode = false;
constexpr unsigned kExpectedCases = 222;
#endif
std::u16string Text(const std::string& value) {
    Check(!value.empty() && value.size() <= 4096, "Invalid transparency fixture text length");
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    Check(count > 0, "Invalid transparency fixture UTF-8");
    std::wstring wide(static_cast<std::size_t>(count), L'\0');
    Check(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), wide.data(), count) == count,
          "Cannot convert transparency fixture text");
    return {wide.begin(), wide.end()};
}
std::string Record(const std::string& layout, const std::string& name) {
    const auto marker = "\"name\": \"" + name + '"';
    const auto begin = layout.find(marker);
    Check(begin != std::string::npos && layout.find(marker, begin + marker.size()) == std::string::npos,
          "Missing/duplicate transparency layout record");
    auto end = layout.find("\"name\"", begin + marker.size());
    if (end == std::string::npos) end = layout.size();
    return layout.substr(begin, end - begin);
}
std::vector<std::string> FigureRecords(const std::string& record) {
    const auto key = record.find("\"figures\"");
    Check(key != std::string::npos, "Missing frozen figure metrics");
    auto cursor = record.find('[', key);
    Check(cursor != std::string::npos, "Missing frozen figure metrics array");
    ++cursor;
    std::vector<std::string> result;
    while (cursor < record.size()) {
        const auto c = record[cursor];
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == ',') { ++cursor; continue; }
        if (c == ']') return result;
        Check(c == '{', "Malformed frozen figure metrics");
        const auto begin = cursor;
        unsigned depth = 0;
        // Trusted numeric layout records contain no braces inside string values.
        do {
            if (record[cursor] == '{') ++depth;
            else if (record[cursor] == '}') --depth;
            ++cursor;
        } while (cursor < record.size() && depth);
        Check(!depth && result.size() < 2, "Unbounded/incomplete frozen figure metrics");
        result.push_back(record.substr(begin, cursor - begin));
    }
    throw std::runtime_error("Missing frozen figure metrics array end");
}
std::string FailureGroup(const std::string& name) {
    const auto font = name.find("-f"), width = name.find("-w");
    return font == std::string::npos ? name : name.substr(0, font) + (width == std::string::npos ? "" : name.substr(width));
}
void Details(const std::string& name, std::size_t figure, const std::string& frozen,
             const mcoimg::TextSceneLayerMetrics& actual, const mcoimg::TextSceneLayer& layer, const mcoimg::NativeFont& font) {
    std::cerr << std::setprecision(17) << name << " figure=" << figure
              << " expected width=" << Number(frozen, "width") << " height=" << Number(frozen, "height")
              << "; actual width=" << layer.layout.width.value_or(248u) << " height=" << actual.height
              << " lines=" << actual.lines.size() << " font=" << layer.font_size << " align=" << layer.layout.align << '\n';
    const auto start = frozen.find("\"lines\""), close = frozen.find(']', start);
    Check(start != std::string::npos && close != std::string::npos, "Missing frozen diagnostic lines");
    std::cerr << "frozen widths:";
    auto cursor = start;
    for (unsigned count = 0; count < 64; ++count) {
        const auto begin = frozen.find('{', cursor), end = frozen.find('}', begin);
        if (begin == std::string::npos || begin > close) break;
        Check(end != std::string::npos && end < close, "Malformed frozen diagnostic line");
        std::cerr << ' ' << Number(frozen.substr(begin, end - begin + 1), "width"); cursor = end + 1;
    }
    std::cerr << "\nnative widths:";
    for (const auto& line : actual.lines) std::cerr << ' ' << line.width;
    std::cerr << "\nUTF16:" << std::hex;
    for (std::size_t i = 0; i < layer.text.size() && i < 64; ++i) std::cerr << ' ' << static_cast<unsigned>(layer.text[i]);
    std::cerr << std::dec;
    try {
        const auto breaks = font.LineBreaks(layer.text);
        std::cerr << "\nbreak boundaries:";
        for (std::size_t i = 1; i < breaks.size() && i < 65; ++i) if (breaks[i]) std::cerr << ' ' << i;
        if (layer.text.find_first_of(u"\r\n\t") == std::u16string::npos) {
            const auto run = font.ShapeLtr(layer.text, static_cast<float>(layer.font_size));
            std::cerr << "\nglyphs(id,advance,xOffset):";
            for (std::size_t i = 0; i < run.glyphs.size() && i < 64; ++i) {
                const auto& g = run.glyphs[i]; std::cerr << ' ' << g.glyph << ',' << g.advance << ',' << g.advance_offset;
            }
            std::cerr << "\nclusters:";
            for (std::size_t i = 0; i < run.clusters.size() && i < 64; ++i) std::cerr << ' ' << run.clusters[i];
        }
    } catch (const std::exception& error) { std::cerr << "\nadditional analysis unavailable: " << error.what(); }
    std::cerr << '\n';
}
template<class Function> void Reject(Function action) {
    try { action(); }
    catch (const mcoimg::DecodeError&) { return; }
    throw std::runtime_error("Invalid premultiplied text buffer accepted");
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        mcoimg::NativeFont font(Read(std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE), mcoimg::kFontResourceLimit));
        const auto root = std::filesystem::u8path(MCOIMG_TEXT_EDGES_DIR);
        const auto layout_bytes = Read(root / "layout.json", 4 * 1024 * 1024);
        const std::string layout(layout_bytes.begin(), layout_bytes.end());
        Corpus corpus(root / "cases.bin");
        Check(corpus.String(8) == "MCOV4E01" && corpus.Integer(4) == 514, "Unexpected immutable text-edge corpus");
        unsigned matched = 0, profiles = 0, failures = 0;
        std::map<std::string, unsigned> failure_groups;
        std::set<std::string> detailed_groups;
        bool colored_transparency = false;
        std::set<std::string> names;
        for (unsigned index = 0; index < 514; ++index) {
            const auto name_size = corpus.Integer(2);
            Check(name_size > 0 && name_size <= 256, "Invalid text-edge case name");
            const auto name = corpus.String(name_size);
            Check(names.insert(name).second, "Duplicate text-edge case");
            const auto input_size = corpus.Integer(4);
            Check(input_size >= 3 && input_size <= 500, "Invalid text-edge wire size");
            const auto input = corpus.Take(input_size);
            Check(corpus.Integer(2) == 256 && corpus.Integer(2) == 128, "Unexpected text-edge canvas");
            const bool overlap = name.rfind("overlap-", 0) == 0;
            const bool wanted = kExpectedCases == 514 || name.rfind("color-", 0) == 0 || name.rfind("scale-", 0) == 0 || (kSceneMode && overlap);
            std::vector<std::uint8_t> expected;
            if (wanted) expected.reserve(256 * 128 * 4);
            for (unsigned y = 0; y < 128; ++y) {
                const auto runs = corpus.Integer(2);
                Check(runs > 0 && runs <= 256, "Invalid text-edge row runs");
                unsigned x = 0, previous = 0;
                for (unsigned run = 0; run < runs; ++run) {
                    const auto length = corpus.Integer(2), rgba = corpus.Integer(4);
                    Check(length > 0 && length <= 256 - x && (!run || rgba != previous), "Invalid text-edge run");
                    Check((rgba >> 24) != 0 || rgba == 0, "Noncanonical transparent fixture RGB");
                    if (wanted) for (unsigned p = 0; p < length; ++p) for (unsigned c = 0; c < 4; ++c)
                        expected.push_back(static_cast<std::uint8_t>(rgba >> (8 * c)));
                    x += length; previous = rgba;
                }
                Check(x == 256, "Incomplete text-edge row");
            }
            if (!wanted) continue;
            const auto group = FailureGroup(name);
            const bool verbose = detailed_groups.size() < 32 && !detailed_groups.count(group);
            try {
                const auto document = mcoimg::ParseV4Document(input);
                Check(document.header.profile < 16 && document.figures.size() == (overlap ? 2u : 1u), "Unexpected transparency document");
                profiles |= 1u << document.header.profile;
                const auto palette = mcoimg::V3Palette(document.header.profile);
                std::optional<std::uint32_t> background;
                if (document.header.background) background = palette.at(*document.header.background);
                std::vector<mcoimg::TextSceneLayer> layers;
                for (const auto& figure : document.figures) {
                    Check(figure.kind == mcoimg::V4FigureKind::text && figure.text && figure.points.size() == 1 &&
                          !figure.style.fill && figure.style.stroke && figure.text->width, "Unexpected transparency figure/style");
                    mcoimg::TextSceneLayer layer;
                    layer.text = Text(figure.text->utf8); layer.font_size = figure.text->font_size;
                    layer.origin_x = figure.points[0].x; layer.origin_y = figure.points[0].y;
                    layer.layout = {figure.text->width, figure.text->align};
                    layer.paint.color = palette.at(*figure.style.stroke);
                    layers.push_back(std::move(layer));
                }
                mcoimg::Image image;
                std::vector<mcoimg::TextSceneLayerMetrics> native_metrics;
                if (kSceneMode) {
                    auto scene = mcoimg::RenderColorTextScene(font, layers, {256, 128}, background);
                    image = std::move(scene.image); native_metrics = std::move(scene.layers);
                } else {
                    auto paint = layers.front().paint; paint.background = background;
                    auto paragraph = mcoimg::RenderColorTextPanel(font, layers.front().text, layers.front().font_size,
                        {256, 128}, layers.front().origin_x, layers.front().origin_y, paint, {}, layers.front().layout);
                    image = std::move(paragraph.image);
                    native_metrics.push_back({paragraph.height, std::move(paragraph.lines)});
                }
                const auto frozen_figures = FigureRecords(Record(layout, name));
                Check(frozen_figures.size() == native_metrics.size() && native_metrics.size() == layers.size(), "Frozen scene layer count differs");
                for (std::size_t figure_index = 0; figure_index < native_metrics.size(); ++figure_index) {
                    const auto& metrics = frozen_figures[figure_index];
                    if (Number(metrics, "width") != *layers[figure_index].layout.width || Number(metrics, "height") != native_metrics[figure_index].height) {
                        if (verbose) Details(name, figure_index, metrics, native_metrics[figure_index], layers[figure_index], font);
                        throw std::runtime_error("Frozen transparency paragraph dimensions differ");
                    }
                    const auto lines = metrics.find("\"lines\"");
                    Check(lines != std::string::npos && !native_metrics[figure_index].lines.empty(), "Missing transparency line metrics");
                    auto position = lines;
                    for (std::size_t line = 0; line < native_metrics[figure_index].lines.size(); ++line) {
                        const auto begin = metrics.find('{', position), end = metrics.find('}', begin);
                        Check(begin != std::string::npos && end != std::string::npos, "Missing frozen transparency line");
                        const auto frozen = metrics.substr(begin, end - begin + 1);
                        const auto& actual = native_metrics[figure_index].lines[line];
                        if (Number(frozen, "width") != actual.width || Number(frozen, "left") != actual.left ||
                            Number(frozen, "baseline") != actual.baseline || Number(frozen, "lineNumber") != line) {
                            if (verbose) Details(name, figure_index, metrics, native_metrics[figure_index], layers[figure_index], font);
                            if (verbose) std::cerr << std::setprecision(17) << name << " figure=" << figure_index << " line=" << line
                                      << " expected width=" << Number(frozen, "width") << " actual=" << actual.width
                                      << " expected left=" << Number(frozen, "left") << " actual=" << actual.left
                                      << " expected baseline=" << Number(frozen, "baseline") << " actual=" << actual.baseline << '\n';
                            throw std::runtime_error("Frozen transparency line metrics differ");
                        }
                        position = end + 1;
                    }
                    const auto extra = metrics.find('{', position), close = metrics.find(']', lines);
                    Check(close != std::string::npos && (extra == std::string::npos || extra > close), "Extra frozen transparency line");
                }
                Check(image.width == 256 && image.height == 128 && image.format_version == 4 && image.rgba.size() == expected.size(),
                      "Transparency image dimensions/version differ");
                for (std::size_t p = 0; p < expected.size(); ++p) if (image.rgba[p] != expected[p]) {
                    if (verbose) std::cerr << name << " first differing pixel " << (p / 4) % 256 << ',' << p / (4 * 256)
                              << " channel=" << p % 4 << " expected=" << static_cast<unsigned>(expected[p])
                              << " actual=" << static_cast<unsigned>(image.rgba[p]) << '\n';
                    throw std::runtime_error("Transparent text RGBA differs from unchanged Dart reference (zero tolerance)");
                }
                for (std::size_t p = 0; p < expected.size(); p += 4)
                    if (expected[p + 3] && expected[p + 3] < 255 && (expected[p] != expected[p + 1] || expected[p + 1] != expected[p + 2]))
                        colored_transparency = true;
                ++matched;
            } catch (const std::exception& error) {
                ++failures; ++failure_groups[group];
                if (verbose) { detailed_groups.insert(group); std::cerr << name << ": " << error.what() << '\n'; }
            }
        }
        if (failures) {
            std::cerr << "Exact cases passed=" << matched << " failed=" << failures << " selected=" << kExpectedCases << '\n';
            unsigned printed = 0;
            for (const auto& entry : failure_groups) {
                if (printed++ >= 64) { std::cerr << "Further failure groups omitted from output.\n"; break; }
                std::cerr << entry.first << ": " << entry.second << " failed cases\n";
            }
            throw std::runtime_error("Text-edge conformance failed; all selected cases were attempted, zero tolerance retained");
        }
        Check(corpus.Done() && matched == kExpectedCases && profiles == 0xffffu && colored_transparency,
              "Missing transparency cases, palette profiles or fractional color coverage");
        // Literal frozen tan-pixel witness plus independent clear/opaque invariants.
        mcoimg::Image conversion{3, 1, 4, {44, 39, 33, 47, 255, 255, 255, 0, 241, 211, 179, 255}};
        mcoimg::font_detail::StraightenTextPixels(conversion);
        Check(conversion.rgba == std::vector<std::uint8_t>({239, 212, 179, 47, 0, 0, 0, 0, 241, 211, 179, 255}),
              "Straight text conversion changed quantization, zero-alpha RGB or opaque RGB");
        Reject([&] { mcoimg::Image bad{1, 1, 4, {2, 0, 0, 1}}; mcoimg::font_detail::StraightenTextPixels(bad); });
        Reject([&] { mcoimg::Image bad{1, 1, 4, {0, 0, 0}}; mcoimg::font_detail::StraightenTextPixels(bad); });
#ifdef MCOIMG_TEXT_OVERLAP
        const auto empty_scene = mcoimg::RenderColorTextScene(font, {}, {64, 64}, 0xffffffffu, {{4096, 0}, 0, 0, 4096});
        Check(empty_scene.layers.empty() && std::all_of(empty_scene.image.rgba.begin(), empty_scene.image.rgba.end(),
              [](auto value) { return value == 255; }), "Empty text scene lost its background or requires glyph budgets");
        mcoimg::TextSceneLayer red;
        red.text = u"A"; red.layout = {16u, 0}; red.paint.color = 0xffff0000u;
        auto blue = red; blue.paint.color = 0xff0000ffu;
        const auto mask = font.RasterizeGlyph(font.GlyphFor(0x41), 16, 0.5f, 17.f, {true, true});
        Check(!mask.alpha.empty(), "Missing shared scene mask-budget probe");
        mcoimg::TextParagraphLimits exact{{4096, 2 * mask.alpha.size()}, 2, 2, 0};
        const auto forward = mcoimg::RenderColorTextScene(font, {red, blue}, {64, 64}, std::nullopt, exact);
        const auto backward = mcoimg::RenderColorTextScene(font, {blue, red}, {64, 64}, std::nullopt, exact);
        Check(forward.layers.size() == 2 && forward.layers[0].height == 20 && forward.layers[1].height == 20 &&
              forward.image.rgba != backward.image.rgba, "Scene lost layer metrics or color paint order");
        --exact.painting.glyph_pixels;
        Reject([&] { mcoimg::RenderColorTextScene(font, {red, blue}, {64, 64}, std::nullopt, exact); });
        exact = {{4096, 2 * mask.alpha.size()}, 2, 1, 0};
        Reject([&] { mcoimg::RenderColorTextScene(font, {red, blue}, {64, 64}, std::nullopt, exact); });
        exact = {{4096, 2 * mask.alpha.size()}, 1, 2, 0};
        Reject([&] { mcoimg::RenderColorTextScene(font, {red, blue}, {64, 64}, std::nullopt, exact); });
        auto fill_only = red; fill_only.paint.text = false; fill_only.paint.fill = 0xffffffffu;
        exact = {{4096, 0}, 2, 2, 4096 + 2 * 320};
        const auto filled = mcoimg::RenderColorTextScene(font, {fill_only, fill_only}, {64, 64}, 0xff000000u, exact);
        Check(filled.layers.size() == 2, "Exact shared background/fill budget rejected");
        --exact.panel_pixels;
        Reject([&] { mcoimg::RenderColorTextScene(font, {fill_only, fill_only}, {64, 64}, 0xff000000u, exact); });
        auto bad_background = red; bad_background.paint.background = 0xffffffffu;
        Reject([&] { mcoimg::RenderColorTextScene(font, {bad_background}, {64, 64}); });
        Reject([&] { mcoimg::RenderColorTextScene(font, {}, {64, 64}, 0x80ffffffu); });
        Reject([&] { mcoimg::RenderColorTextScene(font, std::vector<mcoimg::TextSceneLayer>(mcoimg::kTextSceneLayers + 1), {64, 64}); });
#endif
        std::cout << kExpectedCases << " unchanged color/transparency/scene RGBA/layout cases and invariants checked.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize(); return result;
}
