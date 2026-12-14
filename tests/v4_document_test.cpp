#include "decoder/v4_document.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

#ifndef MCOIMG_V4_CORPUS_MAGIC
#define MCOIMG_V4_CORPUS_MAGIC "MCOV4C01"
#endif
#ifdef MCOIMG_V4_EXTENDED_CASES
void ExtendedRegressions();
#endif
#ifdef MCOIMG_V4_GROUP_CASES
void GroupRegressions();
#endif
#ifdef MCOIMG_V4_RASTER_CASES
void RasterRegressions();
#endif
#ifdef MCOIMG_V4_TEXT_CASES
void TextRegressions();
#endif

namespace {
void Check(bool valid, const std::string& message) {
    if (!valid) throw std::runtime_error(message);
}
template<class Function> void Reject(Function action) {
    bool rejected = false;
    try { action(); } catch (const mcoimg::DecodeError&) { rejected = true; }
    Check(rejected, "Invalid/budget-exceeding v4 command input accepted");
}
int Color(std::optional<std::uint16_t> value) { return value ? static_cast<int>(*value) : -1; }
void FigureSnapshot(std::ostringstream& out, const mcoimg::V4Figure& figure) {
    if (figure.kind == mcoimg::V4FigureKind::text) {
        Check(figure.text.has_value() && figure.points.size() == 1, "Missing text data/origin");
        const auto& text = *figure.text;
        out << "X:" << Color(figure.style.fill) << ':' << Color(figure.style.stroke) << ':' << figure.style.stroke_width
            << ':' << figure.points[0].x << ':' << figure.points[0].y << ':';
        if (text.width) out << *text.width; else out << -1;
        out << ':' << text.font_size << ':' << text.align << ':';
        const char* hex = "0123456789abcdef";
        for (const unsigned char byte : text.utf8) { out << hex[byte >> 4] << hex[byte & 15]; }
        out << '\n';
        return;
    }
    if (figure.kind == mcoimg::V4FigureKind::raster) {
        Check(figure.raster.has_value() && figure.points.size() == 1, "Missing raster data/origin");
        Check(!figure.style.fill && !figure.style.stroke && figure.style.stroke_width == 1, "Raster inherited vector style");
        const auto& raster = *figure.raster;
        out << "R:" << figure.points[0].x << ':' << figure.points[0].y << ':'
            << raster.width << ':' << raster.height << ':' << Color(raster.transparent) << ':';
        for (std::size_t i = 0; i < raster.pixels.size(); ++i) {
            if (i != 0) out << ',';
            out << raster.pixels[i];
        }
        out << '\n';
        return;
    }
    if (figure.kind == mcoimg::V4FigureKind::group) {
        out << "G:" << Color(figure.style.fill) << ':' << Color(figure.style.stroke) << ':'
            << figure.style.stroke_width << ':' << figure.children.size() << '\n';
        for (const auto& child : figure.children) FigureSnapshot(out, child);
        out << "E\n";
        return;
    }
    out << "F:" << static_cast<unsigned>(figure.kind) << ':' << Color(figure.style.fill) << ':'
        << Color(figure.style.stroke) << ':' << figure.style.stroke_width << ':'
        << (figure.closed ? 1 : 0) << ':' << figure.depth << ':';
    for (std::size_t i = 0; i < figure.points.size(); ++i) {
        if (i != 0) out << ';';
        out << figure.points[i].x << ',' << figure.points[i].y;
    }
    out << '\n';
}
void Count(const mcoimg::V4Figure& figure, unsigned& nodes, unsigned& points) {
    ++nodes;
    points += static_cast<unsigned>(figure.points.size());
    for (const auto& child : figure.children) Count(child, nodes, points);
}
unsigned TextBytes(const mcoimg::V4Figure& figure) {
    unsigned bytes = figure.text ? static_cast<unsigned>(figure.text->utf8.size()) : 0;
    for (const auto& child : figure.children) bytes += TextBytes(child);
    return bytes;
}
std::string Snapshot(const mcoimg::V4Document& doc) {
    std::ostringstream out;
    out << "H:" << static_cast<unsigned>(doc.header.mode) << ':' << doc.header.profile << ':'
        << doc.header.size.width << ':' << doc.header.size.height << ':' << static_cast<unsigned>(doc.nonce)
        << ':' << doc.canonical_bytes << ':' << Color(doc.header.background) << '\n';
    for (const auto& figure : doc.figures) FigureSnapshot(out, figure);
    std::string name = "-";
    if (doc.transport.target_name) {
        name.clear();
        const char* hex = "0123456789abcdef";
        for (const unsigned char byte : *doc.transport.target_name) {
            name.push_back(hex[byte >> 4]); name.push_back(hex[byte & 15]);
        }
    }
    out << "T:" << name << ':';
    if (doc.transport.reply_timestamp) out << *doc.transport.reply_timestamp;
    else out << -1;
    out << '\n';
    return out.str();
}
class Corpus {
public:
    explicit Corpus(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        Check(file.is_open(), "Missing v4 command corpus; run the documented Dart capture first");
        const auto size = std::filesystem::file_size(path);
        Check(size >= 12 && size <= 64 * 1024 * 1024, "Invalid v4 corpus size");
        data_.resize(static_cast<std::size_t>(size));
        file.read(reinterpret_cast<char*>(data_.data()), static_cast<std::streamsize>(size));
        Check(file.gcount() == static_cast<std::streamsize>(size) && file.peek() == std::char_traits<char>::eof(),
              "V4 corpus changed or was truncated");
    }
    std::vector<std::uint8_t> Take(std::size_t size) {
        Check(size <= data_.size() - offset_, "Truncated v4 corpus record");
        const auto start = data_.begin() + static_cast<std::ptrdiff_t>(offset_);
        offset_ += size;
        return {start, start + static_cast<std::ptrdiff_t>(size)};
    }
    std::uint32_t Integer(unsigned count) {
        Check(count == 2 || count == 4, "Invalid v4 corpus integer width");
        const auto bytes = Take(count);
        std::uint32_t value = 0;
        for (unsigned i = 0; i < count; ++i) value |= static_cast<std::uint32_t>(bytes[i]) << (8 * i);
        return value;
    }
    bool Done() const { return offset_ == data_.size(); }
private:
    std::vector<std::uint8_t> data_;
    std::size_t offset_ = 0;
};
}
int main() {
    try {
        Corpus corpus(std::filesystem::path(MCOIMG_V4_COMMAND_REFERENCE_DIR) / "cases.bin");
        const auto magic = corpus.Take(8);
        Check(std::string(magic.begin(), magic.end()) == MCOIMG_V4_CORPUS_MAGIC, "Unsupported v4 test corpus framing");
        const auto count = corpus.Integer(4);
        Check(count > 0 && count <= 100000, "Invalid v4 corpus count");
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto name_size = corpus.Integer(2);
            Check(name_size > 0 && name_size <= 256, "Invalid v4 case name");
            const auto name_bytes = corpus.Take(name_size);
            const std::string name(name_bytes.begin(), name_bytes.end());
            try {
                const auto input_size = corpus.Integer(4);
                Check(input_size > 0 && input_size <= mcoimg::kImageInputLimit, "Invalid v4 fixture input size");
                const auto input = corpus.Take(input_size);
                const auto snapshot_size = corpus.Integer(4);
                Check(snapshot_size > 0 && snapshot_size <= 1048576, "Invalid v4 fixture snapshot size");
                const auto bytes = corpus.Take(snapshot_size);
                const std::string expected(bytes.begin(), bytes.end());
                const auto document = mcoimg::ParseV4Document(input);
                Check(Snapshot(document) == expected, "Structure differs from Dart: " + Snapshot(document));
                mcoimg::V4Limits low;
                low.commands = 0;
                Reject([&] { mcoimg::ParseV4Document(input, low); });
                if (!document.figures.empty()) {
                    unsigned nodes = 0, points = 0;
                    for (const auto& figure : document.figures) Count(figure, nodes, points);
                    low = {}; low.figures = nodes - 1;
                    Reject([&] { mcoimg::ParseV4Document(input, low); });
                    low = {}; low.points = 0;
                    Reject([&] { mcoimg::ParseV4Document(input, low); });
                    low.points = points - 1;
                    Reject([&] { mcoimg::ParseV4Document(input, low); });
                    low.figures = nodes;
                    low.points = points;
                    Check(Snapshot(mcoimg::ParseV4Document(input, low)) == expected, "Exact expanded budgets rejected");
                    unsigned pixels = 0;
                    for (const auto& figure : document.figures)
                        if (figure.raster) pixels += static_cast<unsigned>(figure.raster->pixels.size());
                    if (pixels != 0) {
                        low.raster_pixels = pixels;
                        Check(Snapshot(mcoimg::ParseV4Document(input, low)) == expected, "Exact raster pixel budget rejected");
                        low.raster_pixels = pixels - 1;
                        Reject([&] { mcoimg::ParseV4Document(input, low); });
                        low.raster_pixels = pixels;
                    }
                    unsigned text = 0;
                    for (const auto& figure : document.figures) text += TextBytes(figure);
                    if (text != 0) {
                        low.text_bytes = text;
                        Check(Snapshot(mcoimg::ParseV4Document(input, low)) == expected, "Exact aggregate text budget rejected");
                        low.text_bytes = text - 1;
                        Reject([&] { mcoimg::ParseV4Document(input, low); });
                    }
                }
                const std::vector<std::uint8_t> truncated(input.begin(),
                    input.begin() + static_cast<std::ptrdiff_t>(2 + document.canonical_bytes - 1));
                Reject([&] { mcoimg::ParseV4Document(truncated); });
            } catch (const std::exception& error) { throw std::runtime_error(name + ": " + error.what()); }
        }
        Check(corpus.Done(), "Trailing v4 corpus records");
        const auto empty = mcoimg::ParseV4Document({0x14, 0, 0, 0, 0});
        Check(empty.figures.empty() && empty.header.size.width == 1 && empty.canonical_bytes == 3,
              "Literal empty v4 document");
        mcoimg::V4Limits no_figures;
        no_figures.figures = 0; no_figures.points = 0;
        Check(mcoimg::ParseV4Document({0x14, 0, 0, 0, 0}, no_figures).figures.empty(), "Empty document consumed figure/point budget");
        Check(mcoimg::ParseV4Document({0x14, 0, 0, 0, 0, 0}).canonical_bytes == 3, "Zero flags tail misidentified as canonical bytes");
        Reject([] { mcoimg::ParseV4Document({0x14, 0, 0, 0, 0, 0, 0}); }); // trailing tail bytes
        Reject([] { mcoimg::ParseV4Document({0x14, 0, 0, 0, 0x80}); }); // nonzero END padding
        Reject([] { mcoimg::ParseV4Document({0x14, 0, 0, 0, 0x41, 0x05}); }); // dot with cleared stroke
        Reject([] { mcoimg::ParseV4Document({0x14, 0, 0, 0, 0xab, 0x2a, 0}); }); // duplicate area points
        Reject([] { mcoimg::ParseV4Document({0x14, 0, 0, 0, 6, 0}); }); // repeat without previous figure
        Reject([] {
            mcoimg::V4Limits invalid;
            invalid.points = 262145;
            mcoimg::ParseV4Document({0x14, 0, 0, 0, 0}, invalid);
        });
        bool unported = false;
        try { mcoimg::ParseV4Document({0x14, 0, 0, 0x80, 0xff, 0}); }
        catch (const mcoimg::UnsupportedDecode&) { unported = true; }
        Check(unported, "Unknown second escape command must not be silently skipped");
#ifdef MCOIMG_V4_EXTENDED_CASES
        Check(count == 1360, "Extended corpus is incomplete");
        ExtendedRegressions();
#endif
#ifdef MCOIMG_V4_GROUP_CASES
        Check(count == 192, "Group corpus is incomplete");
        GroupRegressions();
#endif
#ifdef MCOIMG_V4_RASTER_CASES
        Check(count == 400, "Raster corpus is incomplete");
        RasterRegressions();
#endif
#ifdef MCOIMG_V4_TEXT_CASES
        Check(count == 464, "Text corpus is incomplete");
        TextRegressions();
#endif
        std::cout << "Compared " << count << " v4 document structures, including limits; no rendering claim.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
