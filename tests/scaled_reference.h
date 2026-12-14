#pragma once
#include "font_reference_cases.h"

namespace scaled_reference {
struct Record { std::string name; std::vector<std::uint8_t> input; mcoimg::Image expected; };
inline std::vector<Record> Read(const char* root) {
    using font_reference::Check;
    font_reference::Corpus corpus(std::filesystem::u8path(root) / "cases.bin");
    Check(corpus.String(8) == "MCOSCL01" && corpus.Integer(4) == 21, "Invalid scaled corpus");
    std::vector<Record> records;
    for (unsigned index = 0; index < 21; ++index) {
        const auto label = corpus.Integer(2);
        Check(label && label <= 256, "Invalid scaled label");
        Record record; record.name = corpus.String(label);
        const auto size = corpus.Integer(4);
        Check(size && size <= mcoimg::kImageInputLimit, "Invalid scaled input length");
        record.input = corpus.Take(size);
        const auto width = corpus.Integer(2), height = corpus.Integer(2);
        Check(width && height && width <= 512 && height <= 512, "Invalid scaled output dimensions");
        record.expected = {width, height, 4, {}};
        for (unsigned y = 0; y < height; ++y) {
            const auto runs = corpus.Integer(2);
            Check(runs && runs <= width, "Invalid scaled row run count");
            unsigned x = 0;
            for (unsigned run = 0; run < runs; ++run) {
                const auto length = corpus.Integer(2), rgba = corpus.Integer(4);
                Check(length && length <= width - x, "Invalid scaled row length");
                for (unsigned p = 0; p < length; ++p) for (unsigned c = 0; c < 4; ++c)
                    record.expected.rgba.push_back(static_cast<std::uint8_t>(rgba >> (8 * c)));
                x += length;
            }
            Check(x == width, "Incomplete scaled row");
        }
        records.push_back(std::move(record));
    }
    Check(corpus.Done(), "Trailing scaled reference bytes");
    return records;
}
// For the 32x24 -> 512x384 test, a flattened original has constant 16x16
// cells. A freshly drawn text/vector layer must contain detail within a cell.
inline bool SubcellDetail(const std::uint8_t* pixels, unsigned width, unsigned height) {
    for (unsigned y = 0; y + 16 <= height; y += 16) for (unsigned x = 0; x + 16 <= width; x += 16) {
        const auto base = (static_cast<std::size_t>(y) * width + x) * 4;
        for (unsigned dy = 0; dy < 16; ++dy) for (unsigned dx = 0; dx < 16; ++dx) {
            const auto p = (static_cast<std::size_t>(y + dy) * width + x + dx) * 4;
            for (unsigned c = 0; c < 4; ++c) if (pixels[base + c] != pixels[p + c]) return true;
        }
    }
    return false;
}
}
