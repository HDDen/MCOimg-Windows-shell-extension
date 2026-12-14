#include "windows/font_words.h"
#include "decoder/bit_reader.h"
#include <cmath>
#include <utility>

namespace mcoimg::font_detail {
namespace {
bool Space(char16_t c) { return c == u' ' || c == u'\r'; }
// Bounded form of SkParagraph's LineBreakerWithLittleRounding for widths <=256
// and the non-rounding-hack layout path. Skia BSD-3; see third_party/skia.
bool Fits(float value, unsigned width) {
    const float maximum = static_cast<float>(width);
    if (value < maximum - 0.25f) return true;
    if (value > maximum + 0.25f) return false;
    return std::floor(value * 100) * (1.f / 100) <= maximum;
}
}
std::vector<TextRow> WrapWords(const std::u16string& text, const NativeShapedRun& shaped,
                             unsigned width, std::size_t line_budget, bool split_clusters, bool trim_leading,
                             const std::vector<std::uint8_t>* breaks) {
    if (!line_budget) throw DecodeError("Word-wrap line budget exceeded");
    if (breaks && breaks->size() != text.size() + 1) throw DecodeError("Invalid word-wrap boundary map");
    if (text.empty()) return {{NativeShapedRun{}, 0}};
    if (shaped.clusters.size() != text.size()) throw DecodeError("Invalid word-wrap cluster map");
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = text[i];
        const bool letter_or_digit = (c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z') || (c >= u'0' && c <= u'9');
        const bool extended = split_clusters && (c == 0 || c == u'\r' || (c >= 0x21 && c <= 0x7e) || c == 0xa0 || c == 0xab || c == 0xbb ||
            (c >= 0x2010 && c <= 0x2027) || ((c >= 0xc0 && c <= 0x24f) && c != 0xd7 && c != 0xf7) ||
            (c >= 0x300 && c <= 0x36f) || (c >= 0x400 && c <= 0x52f) || (c >= 0x1e00 && c <= 0x1eff));
        if (!letter_or_digit && !extended && c != u' ') throw UnsupportedDecode("Text requires unsupported word-break rules");
        if (!split_clusters && c == u' ' && (!i || i + 1 == text.size() || text[i - 1] == u' '))
            throw UnsupportedDecode("Word wrapping requires single internal spaces");
    }
    struct Cluster { std::size_t begin, end; float width; };
    struct Word { std::size_t begin, end; float width, gap, lookahead; std::vector<Cluster> clusters; };
    std::vector<Word> words;
    std::vector<std::uint8_t> whitespace(shaped.glyphs.size());
    for (std::size_t position = 0; position < text.size();) {
        const auto first = shaped.clusters[position];
        auto next = position + 1;
        bool spaces = Space(text[position]);
        while (next < text.size() && shaped.clusters[next] == first) { spaces = spaces && Space(text[next]); ++next; }
        const auto finish = next == text.size() ? shaped.glyphs.size() : shaped.clusters[next];
        if (first >= finish || finish > shaped.glyphs.size()) throw DecodeError("Invalid whitespace cluster range");
        if (spaces) for (auto g = static_cast<std::size_t>(first); g < finish; ++g) whitespace[g] = 1;
        position = next;
    }
    auto measure = [&](std::size_t begin, std::size_t end) {
        if (begin > end || end > shaped.glyphs.size()) throw DecodeError("Invalid word-wrap glyph range");
        float advance = 0;
        for (auto i = begin; i < end; ++i) advance += shaped.glyphs[i].advance;
        return advance;
    };
    for (std::size_t start = 0; start < text.size();) {
        while (start < text.size() && Space(text[start])) ++start;
        if (start == text.size()) break;
        auto end = start + 1;
        while (end < text.size() && !Space(text[end])) {
            if (breaks && (*breaks)[end] && shaped.clusters[end] != shaped.clusters[end - 1]) break;
            ++end;
        }
        const auto first = static_cast<std::size_t>(shaped.clusters[start]);
        const auto last = end == text.size() ? shaped.glyphs.size() : static_cast<std::size_t>(shaped.clusters[end]);
        if (first >= last) throw DecodeError("Invalid word-wrap word cluster range");
        const float advance = measure(first, last);
        if (!split_clusters && advance > static_cast<float>(width)) throw UnsupportedDecode("Word requires cluster-level wrapping");
        const float gap = words.empty() ? 0 : measure(words.back().end, first);
        Word word{first, last, advance, gap, advance, {}};
        if (split_clusters) for (auto position = start; position < end;) {
            const auto begin = static_cast<std::size_t>(shaped.clusters[position]);
            auto next = position + 1;
            while (next < end && shaped.clusters[next] == begin) ++next;
            const auto finish = next == end ? last : static_cast<std::size_t>(shaped.clusters[next]);
            if (begin >= finish) throw DecodeError("Invalid word-wrap cluster boundary");
            const auto cluster_width = measure(begin, finish);
            if (cluster_width < 0) throw UnsupportedDecode("Negative cluster advance requires separate wrapping rules");
            word.clusters.push_back({begin, finish, cluster_width});
            position = next;
        }
        // The pinned TextWrapper's lookahead stops before a cluster carrying
        // a soft break, including the final cluster at end of text.
        if (!word.clusters.empty() && (end == text.size() || (breaks && (*breaks)[end])))
            word.lookahead -= word.clusters.back().width;
        words.push_back(std::move(word));
        start = end;
    }
    // Whitespace-only text still contributes one strut row but no visible run.
    if (words.empty()) return {{NativeShapedRun{}, 0}};
    std::vector<TextRow> rows;
    auto append = [&](std::size_t first, std::size_t last, float advance, bool forced) {
        if (rows.size() >= line_budget) throw DecodeError("Word-wrap line budget exceeded");
        TextRow row{};
        row.forced_break = forced;
        while (last > first && whitespace[last - 1]) { advance -= shaped.glyphs[last - 1].advance; --last; }
        // A leading-space row can wrap before its first word. Its trailing
        // spaces are all trimmed, retaining an empty row and zero line width.
        if (last > words.front().begin) {
            row.width = advance;
            row.run.glyphs.assign(shaped.glyphs.begin() + static_cast<std::ptrdiff_t>(first),
                                  shaped.glyphs.begin() + static_cast<std::ptrdiff_t>(last));
        }
        rows.push_back(std::move(row));
    };
    std::size_t begin = 0, end = 0;
    float advance = 0;
    bool active = false;
    if (words.front().begin && !trim_leading) {
        begin = 0; end = words.front().begin;
        advance = measure(begin, end); active = true;
    }
    auto flush = [&](bool forced = false) {
        if (active) append(begin, end, advance, forced);
        active = false; advance = 0;
    };
    for (const auto& word : words) {
        if (word.width <= static_cast<float>(width)) {
            const float candidate = active ? (advance + word.gap) + word.width : word.width;
            if (active && !Fits(candidate, width)) flush();
            if (!active) { begin = word.begin; advance = word.width; active = true; }
            else advance = candidate;
            end = word.end;
            continue;
        }
        // Preserve the pinned engine's lookahead distinction: a long enough
        // unbroken stretch can consume spare room if more than one glyph fits.
        // A short lookahead (e.g. the final word minus its last cluster) instead
        // starts fresh. This also handles leading spaces and split fragments.
        bool retain = active && word.clusters.front().width > static_cast<float>(width);
        if (active && !retain && word.lookahead > static_cast<float>(width)) {
            float candidate = advance + word.gap;
            std::size_t glyph_count = 0;
            for (const auto& cluster : word.clusters) {
                if (!Fits(candidate + cluster.width, width)) break;
                candidate += cluster.width;
                glyph_count += cluster.end - cluster.begin;
            }
            retain = glyph_count > 1;
        }
        if (retain) advance += word.gap;
        else flush();
        for (const auto& cluster : word.clusters) {
            // The frozen engine terminates the current same-word fragment with
            // an oversized cluster, preserving its natural advance. Do not
            // squeeze it or discard an already accumulated fragment.
            if (cluster.width > static_cast<float>(width)) {
                if (!active) { begin = cluster.begin; active = true; }
                advance += cluster.width;
                end = cluster.end;
                flush(true);
                continue;
            }
            if (active && !Fits(advance + cluster.width, width)) flush();
            if (!active) { begin = cluster.begin; active = true; }
            advance += cluster.width;
            end = cluster.end;
        }
    }
    flush();
    return rows;
}
}
