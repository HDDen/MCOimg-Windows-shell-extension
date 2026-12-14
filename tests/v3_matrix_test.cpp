#include "decoder/v3_decoder.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void Check(bool valid, const std::string& message) {
    if (!valid) throw std::runtime_error(message);
}
class Corpus {
public:
    explicit Corpus(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        Check(file.is_open(), "Missing v3 matrix: run the documented Dart capture first");
        const auto size = std::filesystem::file_size(path);
        Check(size >= 12 && size <= 64 * 1024 * 1024, "Invalid matrix file size");
        bytes_.resize(static_cast<std::size_t>(size));
        file.read(reinterpret_cast<char*>(bytes_.data()), static_cast<std::streamsize>(size));
        Check(file.gcount() == static_cast<std::streamsize>(size) && file.peek() == std::char_traits<char>::eof(),
              "Matrix changed or was truncated during reading");
    }
    std::uint32_t Integer(unsigned count) {
        Check(count == 2 || count == 4, "Invalid matrix integer width");
        const auto bytes = Take(count);
        std::uint32_t value = 0;
        for (unsigned i = 0; i < count; ++i) value |= static_cast<std::uint32_t>(bytes[i]) << (8 * i);
        return value;
    }
    std::vector<std::uint8_t> Take(std::size_t count) {
        Check(count <= bytes_.size() - offset_, "Truncated matrix record");
        const auto start = bytes_.begin() + static_cast<std::ptrdiff_t>(offset_);
        offset_ += count;
        return {start, start + static_cast<std::ptrdiff_t>(count)};
    }
    bool Done() const { return offset_ == bytes_.size(); }
private:
    std::vector<std::uint8_t> bytes_;
    std::size_t offset_ = 0;
};
}

int main() {
    try {
        Corpus corpus(std::filesystem::path(MCOIMG_MATRIX_REFERENCE_DIR) / "cases.bin");
        const auto magic = corpus.Take(8);
        Check(std::string(magic.begin(), magic.end()) == "MCOV3A01", "Unsupported test corpus format");
        const auto count = corpus.Integer(4);
        Check(count > 0 && count <= 100000, "Invalid matrix case count");
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto name_length = corpus.Integer(2);
            Check(name_length > 0 && name_length <= 256, "Invalid matrix label length");
            const auto name = corpus.Take(name_length);
            const std::string label(name.begin(), name.end());
            try {
                const auto input_size = corpus.Integer(4);
                Check(input_size > 0 && input_size <= mcoimg::kImageInputLimit, "Invalid matrix input size");
                const auto input = corpus.Take(input_size);
                const auto width = corpus.Integer(2), height = corpus.Integer(2);
                const auto rgba_size = corpus.Integer(4);
                Check(width > 0 && width <= 256 && height > 0 && height <= 256 && rgba_size == width * height * 4,
                      "Invalid matrix dimensions/RGBA size");
                const auto expected = corpus.Take(rgba_size);
                const auto image = mcoimg::DecodeV3(input);
                Check(image.width == width && image.height == height && image.format_version == 3,
                      "Matrix dimensions/version mismatch");
                Check(image.rgba == expected, "Matrix RGBA differs from Dart-validated bytes");
                auto truncated = input;
                truncated.pop_back();
                bool rejected = false;
                try { mcoimg::DecodeV3(truncated); } catch (const mcoimg::DecodeError&) { rejected = true; }
                Check(rejected, "Truncated matrix input accepted");
            } catch (const std::exception& error) {
                throw std::runtime_error(label + ": " + error.what());
            }
        }
        Check(corpus.Done(), "Trailing matrix records/data");
        std::cout << "Compared " << count << " cross-profile v3 matrix records.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
