#pragma once
#include "windows/memory_font.h"
#include "decoder/bit_reader.h"
#include "decoder/v4_document.h"
#include <array>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace font_reference {
constexpr unsigned kWidth = 256, kHeight = 128, kCases = 46;
inline void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
inline std::vector<std::uint8_t> Read(const std::filesystem::path& path, std::uintmax_t maximum) {
    const auto size = std::filesystem::file_size(path);
    Check(size > 0 && size <= maximum, "Audit input size outside bound");
    std::ifstream input(path, std::ios::binary);
    Check(input.is_open(), "Cannot open audit input");
    std::vector<std::uint8_t> result(static_cast<std::size_t>(size));
    input.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(size));
    Check(input.gcount() == static_cast<std::streamsize>(size) && input.peek() == std::char_traits<char>::eof(), "Audit input changed while reading");
    return result;
}
class Corpus {
public:
    explicit Corpus(const std::filesystem::path& path) : data_(Read(path, 96 * 1024 * 1024)) {}
    std::vector<std::uint8_t> Take(std::size_t count) {
        Check(count <= data_.size() - offset_, "Truncated glyph audit corpus");
        const auto first = data_.begin() + static_cast<std::ptrdiff_t>(offset_);
        offset_ += count;
        return {first, first + static_cast<std::ptrdiff_t>(count)};
    }
    unsigned Integer(unsigned bytes) {
        const auto data = Take(bytes);
        unsigned value = 0;
        for (unsigned i = 0; i < bytes; ++i) value |= static_cast<unsigned>(data[i]) << (8 * i);
        return value;
    }
    std::string String(std::size_t bytes) { const auto data = Take(bytes); return {data.begin(), data.end()}; }
    bool Done() const { return offset_ == data_.size(); }
private:
    std::vector<std::uint8_t> data_;
    std::size_t offset_ = 0;
};
struct Case {
    unsigned font_size = 0;
    double expected_baseline = 0, expected_height = 0;
    mcoimg::NativeTextStrut strut{};
    mcoimg::NativeShapedRun run;
    std::vector<std::uint8_t> alpha;
};
// Bounded extractor for the accepted, trusted layout manifest, not an input
// document JSON parser. Fields must remain within their named record boundary.
inline double Number(const std::string& record, const std::string& key, std::size_t start = 0) {
    auto position = record.find('"' + key + '"', start);
    Check(position != std::string::npos, "Missing frozen layout field");
    position = record.find(':', position);
    Check(position != std::string::npos, "Malformed frozen layout field");
    ++position;
    while (position < record.size() && (record[position] == ' ' || record[position] == '\n' || record[position] == '\r' || record[position] == '\t')) ++position;
    double value = 0;
    const auto parsed = std::from_chars(record.data() + position, record.data() + record.size(), value);
    Check(parsed.ec == std::errc{} && std::isfinite(value), "Invalid frozen layout number");
    return value;
}
inline void Layout(std::array<Case, kCases>& cases, const std::filesystem::path& path) {
    const auto bytes = Read(path, 4 * 1024 * 1024);
    const std::string json(bytes.begin(), bytes.end());
    for (unsigned size = 1; size <= kCases; ++size) {
        const auto marker = "\"name\": \"font-" + std::to_string(size) + "\"";
        const auto begin = json.find(marker);
        Check(begin != std::string::npos && json.find(marker, begin + marker.size()) == std::string::npos, "Missing/duplicate frozen layout case");
        auto end = json.find("\"name\"", begin + marker.size());
        if (end == std::string::npos) end = json.size();
        const auto record = json.substr(begin, end - begin);
        const auto lines = record.find("\"lines\"");
        Check(lines != std::string::npos, "Missing frozen line metrics");
        const auto line_number = record.find("\"lineNumber\"", lines);
        Check(line_number != std::string::npos && record.find("\"lineNumber\"", line_number + 1) == std::string::npos,
              "Audit requires a single frozen line");
        Check(Number(record, "width") == 248 && Number(record, "width", lines) == 5.38916015625 * size &&
              Number(record, "lineNumber", lines) == 0, "Frozen line scope differs");
        cases[size - 1].expected_baseline = Number(record, "baseline", lines);
        cases[size - 1].expected_height = Number(record, "height");
    }
}
inline std::array<Case, kCases> Inputs(const std::filesystem::path& root, const mcoimg::NativeFont& font) {
    Corpus corpus(root / "cases.bin");
    Check(corpus.String(8) == "MCOV4Y01" && corpus.Integer(4) == 947, "Wrong frozen glyph corpus");
    std::array<Case, kCases> result;
    for (unsigned record = 0; record < 947; ++record) {
        const auto name_size = corpus.Integer(2);
        Check(name_size > 0 && name_size <= 256, "Invalid glyph case name");
        const auto name = corpus.String(name_size);
        const auto input_size = corpus.Integer(4);
        Check(input_size >= 3 && input_size <= mcoimg::kImageInputLimit, "Invalid glyph wire length");
        const auto input = corpus.Take(input_size);
        Check(corpus.Integer(2) == kWidth && corpus.Integer(2) == kHeight, "Unexpected glyph dimensions");
        unsigned size = 0;
        if (name.compare(0, 5, "font-") == 0) {
            const auto parsed = std::from_chars(name.data() + 5, name.data() + name.size(), size);
            Check(parsed.ec == std::errc{} && parsed.ptr == name.data() + name.size(), "Invalid dense font case name");
        }
        Case* selected = size >= 1 && size <= kCases ? &result[size - 1] : nullptr;
        if (selected) {
            Check(!selected->font_size, "Duplicate dense font pixels");
            const auto document = mcoimg::ParseV4Document(input);
            Check(document.header.profile == 0 && !document.header.background && document.figures.size() == 1, "Dense font document differs");
            const auto& figure = document.figures[0];
            Check(figure.kind == mcoimg::V4FigureKind::text && figure.text && figure.points.size() == 1 &&
                  figure.points[0].x == 8 && figure.points[0].y == 0 && !figure.style.fill && figure.style.stroke == std::uint16_t{1} &&
                  figure.text->utf8 == "AgjpWQ 09" && !figure.text->width && figure.text->align == 0 && figure.text->font_size == size,
                  "Dense font text/style differs");
            selected->font_size = size;
            selected->strut = font.TextStrut(size);
            selected->run = font.ShapeLatin(u"AgjpWQ 09", static_cast<float>(size));
            selected->alpha.reserve(kWidth * kHeight);
        }
        for (unsigned y = 0; y < kHeight; ++y) {
            const auto count = corpus.Integer(2);
            Check(count >= 1 && count <= kWidth, "Invalid glyph row run count");
            unsigned x = 0, previous = 0;
            for (unsigned run = 0; run < count; ++run) {
                const auto length = corpus.Integer(2), rgba = corpus.Integer(4);
                Check(length >= 1 && length <= kWidth - x && (!run || previous != rgba), "Invalid glyph RGBA run");
                x += length; previous = rgba;
                if (selected) {
                    Check((rgba & 0x00ffffffu) == 0, "Dense font corpus is not black on transparent");
                    selected->alpha.insert(selected->alpha.end(), length, static_cast<std::uint8_t>(rgba >> 24));
                }
            }
            Check(x == kWidth, "Incomplete glyph row");
        }
    }
    Check(corpus.Done(), "Trailing glyph corpus data");
    for (const auto& item : result) Check(item.font_size && item.alpha.size() == kWidth * kHeight, "Incomplete dense font audit subset");
    Layout(result, root / "layout.json");
    return result;
}
}
