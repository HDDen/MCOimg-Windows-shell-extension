#include "rendering/v4_renderer.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
#if defined(MCOIMG_V4_ELLIPSE_FILL_CASES)
constexpr unsigned kCases = 1516, kCompared = 1516, kUnsupported = 0;
constexpr auto kKind = mcoimg::V4FigureKind::ellipse;
constexpr const char* kMagic = "MCOV4O01";
#elif defined(MCOIMG_V4_WAVE_FILL_CASES)
constexpr unsigned kCases = 3552, kCompared = 3552, kUnsupported = 0;
constexpr auto kKind = mcoimg::V4FigureKind::wave;
constexpr const char* kMagic = "MCOV4W01";
#elif defined(MCOIMG_V4_PATH_CASES)
constexpr unsigned kCases = 3072, kCompared = 3072, kUnsupported = 0;
constexpr auto kKind = mcoimg::V4FigureKind::path;
constexpr const char* kMagic = "MCOV4J01";
#else
constexpr unsigned kCases = 1516, kCompared = 1516, kUnsupported = 0;
constexpr auto kKind = mcoimg::V4FigureKind::rectangle;
constexpr const char* kMagic = "MCOV4Q01";
#endif
void Check(bool valid, const std::string& message) { if (!valid) throw std::runtime_error(message); }
class Corpus {
public:
    explicit Corpus(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        Check(file.is_open(), "Missing accepted row-run corpus");
        const auto size = std::filesystem::file_size(path);
        Check(size >= 12 && size <= 96 * 1024 * 1024, "Invalid rectangle corpus size");
        data_.resize(static_cast<std::size_t>(size));
        file.read(reinterpret_cast<char*>(data_.data()), static_cast<std::streamsize>(size));
        Check(file.gcount() == static_cast<std::streamsize>(size) && file.peek() == std::char_traits<char>::eof(), "Rectangle corpus changed");
    }
    std::vector<std::uint8_t> Take(std::size_t size) {
        Check(size <= data_.size() - offset_, "Truncated rectangle corpus");
        const auto begin = data_.begin() + static_cast<std::ptrdiff_t>(offset_);
        offset_ += size;
        return {begin, begin + static_cast<std::ptrdiff_t>(size)};
    }
    unsigned Integer(unsigned bytes) {
        const auto data = Take(bytes);
        unsigned value = 0;
        for (unsigned i = 0; i < bytes; ++i) value |= static_cast<unsigned>(data[i]) << (8 * i);
        return value;
    }
    std::string String(std::size_t size) { const auto data = Take(size); return {data.begin(), data.end()}; }
    bool Done() const { return offset_ == data_.size(); }
private:
    std::vector<std::uint8_t> data_;
    std::size_t offset_ = 0;
};
}
int main() {
    try {
        Corpus corpus(std::filesystem::path(MCOIMG_V4_ROW_REFERENCE_DIR) / "cases.bin");
        Check(corpus.String(8) == kMagic && corpus.Integer(4) == kCases, "Wrong frozen row-run corpus");
        unsigned compared = 0, unsupported = 0, differing_masks = 0;
        std::uint64_t differing_pixels = 0;
        for (unsigned index = 0; index < kCases; ++index) {
            const auto name_size = corpus.Integer(2);
            Check(name_size > 0 && name_size <= 256, "Invalid rectangle case name");
            const auto name = corpus.String(name_size);
            try {
                const auto input_size = corpus.Integer(4);
                Check(input_size >= 3 && input_size <= mcoimg::kImageInputLimit, "Invalid rectangle input size");
                const auto input = corpus.Take(input_size);
                const auto width = corpus.Integer(2), height = corpus.Integer(2);
                Check(width == 256 && height == 256, "Unexpected rectangle canvas");
                std::vector<std::uint8_t> tags;
                for (unsigned y = 0; y < height; ++y) {
                    const auto run_count = corpus.Integer(2);
                    Check(run_count >= 1 && run_count <= width, "Invalid rectangle run count");
                    unsigned sum = 0, previous_tag = 3;
                    for (unsigned run = 0; run < run_count; ++run) {
                        const auto length = corpus.Integer(2), tag = corpus.Integer(1);
                        Check(length >= 1 && length <= width - sum && tag <= 2 && tag != previous_tag, "Invalid rectangle run");
                        sum += length; previous_tag = tag;
                        tags.insert(tags.end(), length, static_cast<std::uint8_t>(tag));
                    }
                    Check(sum == width, "Incomplete rectangle row");
                }
                const auto document = mcoimg::ParseV4Document(input);
                Check(document.figures.size() == 1 && document.figures[0].kind == kKind, "Unexpected row-run fixture kind");
#if defined(MCOIMG_V4_ELLIPSE_FILL_CASES)
                const auto& ellipse = document.figures[0];
                Check(ellipse.points.size() == 3, "Unexpected ellipse geometry");
#elif defined(MCOIMG_V4_WAVE_FILL_CASES)
                const auto& wave = document.figures[0];
                Check(wave.points.size() == 2, "Unexpected wave geometry");
#elif defined(MCOIMG_V4_PATH_CASES)
                Check(document.figures[0].points.size() >= (document.figures[0].closed ? 3u : 2u), "Unexpected path geometry");
#else
                Check(document.figures[0].points.size() == 3, "Unexpected rectangle geometry");
#endif
                const auto rendered = mcoimg::RenderV4(document);
                Check(rendered.width == width && rendered.height == height && rendered.rgba.size() == tags.size() * 4,
                      "Rectangle output dimensions");
                bool differs = false;
                for (unsigned y = 0; y < height; ++y) {
                    for (unsigned x = 0; x < width; ++x) {
                        const auto pixel = y * width + x, offset = pixel * 4;
                        const auto tag = tags[pixel];
                        const unsigned color = tag == 1 ? 255u : 0u, alpha = tag == 0 ? 0u : 255u;
                        if (rendered.rgba[offset] != color || rendered.rgba[offset + 1] != color ||
                            rendered.rgba[offset + 2] != color || rendered.rgba[offset + 3] != alpha) {
                            if (!differs && differing_masks < 16)
                                std::cerr << name << ": first differing pixel " << x << ',' << y << '\n';
                            differs = true; ++differing_pixels;
                        }
                    }
                }
                ++compared;
                if (differs) ++differing_masks;
            } catch (const std::exception& error) { throw std::runtime_error(name + ": " + error.what()); }
        }
        Check(corpus.Done() && compared == kCompared && unsupported == kUnsupported, "Incomplete row-run subset coverage");
        Check(differing_masks == 0, "Coverage differs in " + std::to_string(differing_masks) +
              " of " + std::to_string(kCompared) + " masks; " + std::to_string(differing_pixels) + " pixels differ (zero tolerance)");
        std::cout << "Compared " << compared << " exact masks; explicitly rejected " << unsupported << " deferred stroke cases.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
