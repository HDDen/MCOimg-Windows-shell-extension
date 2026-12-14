#include "rendering/v4_renderer.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool valid, const std::string& message) { if (!valid) throw std::runtime_error(message); }
class Corpus {
public:
    explicit Corpus(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        Check(file.is_open(), "Missing accepted v4-strokes corpus");
        const auto size = std::filesystem::file_size(path);
        Check(size >= 12 && size <= 64 * 1024 * 1024, "Invalid stroke corpus size");
        data_.resize(static_cast<std::size_t>(size));
        file.read(reinterpret_cast<char*>(data_.data()), static_cast<std::streamsize>(size));
        Check(file.gcount() == static_cast<std::streamsize>(size) && file.peek() == std::char_traits<char>::eof(), "Stroke corpus changed");
    }
    std::vector<std::uint8_t> Take(std::size_t size) {
        Check(size <= data_.size() - offset_, "Truncated stroke corpus");
        const auto first = data_.begin() + static_cast<std::ptrdiff_t>(offset_);
        offset_ += size;
        return {first, first + static_cast<std::ptrdiff_t>(size)};
    }
    unsigned Integer(unsigned bytes) {
        const auto b = Take(bytes);
        unsigned value = 0;
        for (unsigned i = 0; i < bytes; ++i) value |= static_cast<unsigned>(b[i]) << (8 * i);
        return value;
    }
    std::string String(std::size_t size) { const auto b = Take(size); return {b.begin(), b.end()}; }
    bool Done() const { return offset_ == data_.size(); }
private:
    std::vector<std::uint8_t> data_;
    std::size_t offset_ = 0;
};
}

int main() {
    try {
        Corpus corpus(std::filesystem::path(MCOIMG_V4_STROKE_REFERENCE_DIR) / "cases.bin");
        Check(corpus.String(8) == "MCOV4L01" && corpus.Integer(4) == 3840, "Wrong frozen stroke corpus");
        unsigned dots = 0, axis_lines = 0, oblique_lines = 0, differing_masks = 0;
        std::uint64_t differing_pixels = 0;
        for (unsigned i = 0; i < 3840; ++i) {
            const auto name_size = corpus.Integer(2);
            Check(name_size > 0 && name_size <= 256, "Invalid stroke case name");
            const auto name = corpus.String(name_size);
            try {
                const auto length = corpus.Integer(4);
                Check(length >= 3 && length <= mcoimg::kImageInputLimit, "Invalid stroke input length");
                const auto input = corpus.Take(length);
                const auto width = corpus.Integer(2), height = corpus.Integer(2);
                Check(width == 256 && height == 256, "Unexpected stroke canvas");
                std::vector<unsigned> spans;
                bool differs = false;
                for (unsigned y = 0; y < height; ++y) {
                    const auto left = corpus.Integer(2), right = corpus.Integer(2);
                    Check(left <= right && right <= width && (left != right || left == 0), "Invalid golden stroke span");
                    spans.push_back(left); spans.push_back(right);
                }
                const auto document = mcoimg::ParseV4Document(input);
                Check(document.figures.size() == 1, "Unexpected stroke figures");
                const auto& figure = document.figures[0];
                const bool line = figure.kind == mcoimg::V4FigureKind::line;
                Check(line || figure.kind == mcoimg::V4FigureKind::dot, "Unknown stroke primitive");
                const bool oblique = line && figure.points[0].x != figure.points[1].x && figure.points[0].y != figure.points[1].y;
                const auto rendered = mcoimg::RenderV4(document);
                Check(rendered.width == width && rendered.height == height && rendered.rgba.size() == width * height * 4,
                      "Stroke output dimensions");
                for (unsigned y = 0; y < height; ++y) {
                    for (unsigned x = 0; x < width; ++x) {
                        const auto offset = (y * width + x) * 4;
                        const auto alpha = x >= spans[y * 2] && x < spans[y * 2 + 1] ? 255u : 0u;
                        if (rendered.rgba[offset] != 0 || rendered.rgba[offset + 1] != 0 || rendered.rgba[offset + 2] != 0 ||
                            rendered.rgba[offset + 3] != alpha) {
                            if (!differs && differing_masks < 16)
                                std::cerr << name << ": first differing pixel " << x << ',' << y
                                          << " expected alpha=" << alpha << " actual="
                                          << static_cast<unsigned>(rendered.rgba[offset + 3]) << '\n';
                            differs = true; ++differing_pixels;
                        }
                    }
                }
                if (oblique) ++oblique_lines; else if (line) ++axis_lines; else ++dots;
                if (differs) ++differing_masks;
            } catch (const std::exception& error) { throw std::runtime_error(name + ": " + error.what()); }
        }
        Check(corpus.Done() && dots == 1024 && axis_lines == 1280 && oblique_lines == 1536, "Incomplete stroke coverage");
        Check(differing_masks == 0, "Stroke coverage differs in " + std::to_string(differing_masks) +
              " of 3840 masks; " + std::to_string(differing_pixels) + " pixels differ (zero tolerance)");
        std::cout << "Compared " << dots << " dot masks and " << axis_lines << " axis/zero-length line masks; "
                  << oblique_lines << " oblique line masks.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
