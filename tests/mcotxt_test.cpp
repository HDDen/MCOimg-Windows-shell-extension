#include "decoder/mcotxt.h"
#include "decoder/v4_wire.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
template<class Function> void Reject(Function action, bool unsupported = false) {
    try { action(); }
    catch (const mcoimg::UnsupportedDecode&) { Check(unsupported, "Damage classified as unsupported"); return; }
    catch (const mcoimg::DecodeError&) { Check(!unsupported, "Unsupported classified as damage"); return; }
    throw std::runtime_error("Invalid MCOtxt accepted");
}
class Corpus {
public:
    explicit Corpus(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        Check(file.is_open(), "Missing accepted v4 text corpus");
        const auto size = std::filesystem::file_size(path);
        Check(size >= 12 && size <= 64 * 1024 * 1024, "Invalid text corpus size");
        data_.resize(static_cast<std::size_t>(size));
        file.read(reinterpret_cast<char*>(data_.data()), static_cast<std::streamsize>(size));
        Check(file.gcount() == static_cast<std::streamsize>(size) && file.peek() == std::char_traits<char>::eof(), "Text corpus changed");
    }
    std::vector<std::uint8_t> Take(std::size_t size) {
        Check(size <= data_.size() - offset_, "Truncated text corpus");
        const auto first = data_.begin() + static_cast<std::ptrdiff_t>(offset_);
        offset_ += size;
        return {first, first + static_cast<std::ptrdiff_t>(size)};
    }
    std::string String(std::size_t size) { const auto b = Take(size); return {b.begin(), b.end()}; }
    unsigned Integer(unsigned bytes) {
        const auto b = Take(bytes);
        unsigned value = 0;
        for (unsigned i = 0; i < bytes; ++i) value |= static_cast<unsigned>(b[i]) << (8 * i);
        return value;
    }
    bool Done() const { return offset_ == data_.size(); }
private:
    std::vector<std::uint8_t> data_;
    std::size_t offset_ = 0;
};
std::string Hex(const std::string& value) {
    const char* digits = "0123456789abcdef";
    std::string result;
    for (const unsigned char c : value) { result.push_back(digits[c >> 4]); result.push_back(digits[c & 15]); }
    return result;
}
class Bits {
public:
    void Put(unsigned value, unsigned count) {
        for (unsigned i = count; i > 0; --i) {
            if (bits % 8 == 0) data.push_back(0);
            data.back() |= static_cast<std::uint8_t>(((value >> (i - 1)) & 1u) << (7 - bits % 8));
            ++bits;
        }
    }
    void Header() { Put(1, 3); Put(0, 3); Put(0, 3); Put(7, 3); }
    std::vector<std::uint8_t> data;
    std::size_t bits = 0;
};
}

int main() {
    try {
        Corpus corpus(std::filesystem::path(MCOIMG_V4_TEXT_REFERENCE_DIR) / "cases.bin");
        Check(corpus.String(8) == "MCOV4T01" && corpus.Integer(4) == 464, "Wrong frozen text corpus");
        unsigned compared = 0;
        for (unsigned i = 0; i < 464; ++i) {
            const auto name = corpus.String(corpus.Integer(2));
            const auto input_size = corpus.Integer(4);
            Check(input_size >= 3 && input_size <= mcoimg::kImageInputLimit, "Invalid text fixture length");
            const auto input = corpus.Take(input_size);
            const auto snapshot_size = corpus.Integer(4);
            Check(snapshot_size <= 1048576, "Oversize text snapshot");
            const auto snapshot = corpus.String(snapshot_size);
            if (name.find("-model-") == std::string::npos && name.find("-raw-") == std::string::npos) continue;
            try {
                Check(input[0] == 0x14, "Wrong text fixture subtype");
                mcoimg::BitReader r(input.data() + 2, input.size() - 2);
                const auto header = mcoimg::ReadV4Header(r);
                for (unsigned op : {1u, 2u, 3u}) {
                    Check(r.ReadBits(4) == op, "Unexpected fixture style fields");
                    if (op == 3) r.ReadBits(header.scalar_bits);
                    else if (r.ReadBits(1) != 0) r.ReadBits(header.color_bits);
                }
                Check(r.ReadBits(4) == 15 && r.ReadBits(4) == 15 && r.ReadBits(4) == 0, "Missing TEXT command");
                mcoimg::ReadV4Coordinate(r, header.size.width); mcoimg::ReadV4Coordinate(r, header.size.height);
                Check(r.ReadBits(3) == 0, "Unexpected text sample mask");
                const auto bits = r.ReadCompactV4();
                Check(bits <= r.Remaining(), "Truncated embedded MCOtxt");
                std::vector<std::uint8_t> payload(static_cast<std::size_t>((bits + 7) / 8));
                for (std::size_t bit = 0; bit < bits; ++bit)
                    payload[bit / 8] |= static_cast<std::uint8_t>(r.ReadBits(1) << (7 - bit % 8));
                const auto text = mcoimg::DecodeMCOtxt(payload, static_cast<std::size_t>(bits));
                const auto start = snapshot.find("\nX:");
                Check(start != std::string::npos, "Missing frozen text output");
                const auto end = snapshot.find('\n', start + 1), colon = snapshot.rfind(':', end);
                Check(end != std::string::npos && colon > start && Hex(text) == snapshot.substr(colon + 1, end - colon - 1),
                      "MCOtxt text differs from frozen Dart");
                Check(mcoimg::DecodeMCOtxt(payload, static_cast<std::size_t>(bits), text.size()) == text, "Exact text budget rejected");
                if (!text.empty()) Reject([&] { mcoimg::DecodeMCOtxt(payload, static_cast<std::size_t>(bits), text.size() - 1); });
                ++compared;
            } catch (const std::exception& error) { throw std::runtime_error(name + ": " + error.what()); }
        }
        Check(corpus.Done() && compared == 272, "Incomplete MCOtxt sample comparison");
        Check(mcoimg::DecodeMCOtxt({0x23, 0x90, 65}, 24) == "A", "Literal RAW_UTF8");
        Check(mcoimg::DecodeMCOtxt({0x20, 0x70}, 12).empty(), "Empty compressed stream");
        Reject([] { mcoimg::DecodeMCOtxt({}, 0); });
        Reject([] { mcoimg::DecodeMCOtxt({0}, 9); });
        Reject([] { mcoimg::DecodeMCOtxt({0x40, 0x70}, 12); }, true);
        Reject([] { mcoimg::DecodeMCOtxt({0x24, 0x70}, 12); }, true);
        Reject([] { mcoimg::DecodeMCOtxt({0x23, 0x91}, 16); });
        Reject([] { mcoimg::DecodeMCOtxt({0x23, 0x90, 0xc0, 0x80}, 32); });
        Reject([] { mcoimg::DecodeMCOtxt({0x23, 0x90, 65}, 23); });
        Reject([] { mcoimg::DecodeMCOtxt({0x23, 0x90}, 16, 1048577); });
        for (unsigned control : {30u, 62u, 63u}) {
            Bits b; b.Header(); b.Put(control, control == 30 ? 5 : 6);
            if (control == 63) b.Put(4, 3);
            Reject([&] { mcoimg::DecodeMCOtxt(b.data, b.bits); });
        }
        std::cout << "Compared " << compared << " frozen MCOtxt strings and error/byte limits independently of v4 layout.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
