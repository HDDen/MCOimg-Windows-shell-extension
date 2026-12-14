#include "decoder/v3_rows.h"

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) {
    if (!valid) throw DecodeError(message);
}
unsigned Bits(unsigned value) {
    unsigned count = 0;
    while (value != 0) { ++count; value >>= 1; }
    return count;
}
struct Rows {
    BitReader& reader;
    unsigned width, bits, maximum;
    bool virtual_base;
    std::vector<std::uint16_t> pixels;
    std::uint16_t Value() {
        const auto value = reader.ReadBits(bits);
        Require(value <= maximum, "Row-delta value out of range");
        return static_cast<std::uint16_t>(value);
    }
    unsigned Predictor(unsigned row) {
        unsigned predictor = 0;
        if (reader.ReadBits(1) != 0) predictor = reader.ReadBits(1) == 0 ? 1 : 2;
        Require(row != 0 || !virtual_base || predictor == 0, "Shifted predictor on virtual row");
        return predictor;
    }
    std::uint16_t Predicted(unsigned row, unsigned x, unsigned predictor) const {
        if (row == 0) {
            Require(virtual_base && predictor == 0, "Missing previous row");
            return 0;
        }
        if (predictor == 1) x = x == 0 ? width - 1 : x - 1;
        else if (predictor == 2) x = x + 1 == width ? 0 : x + 1;
        return pixels[(row - 1) * width + x];
    }
    void Copy(unsigned row, unsigned predictor) {
        for (unsigned x = 0; x < width; ++x) pixels[row * width + x] = Predicted(row, x, predictor);
    }
    std::uint16_t Changed(unsigned row, unsigned x, unsigned predictor, bool residual) {
        if (!residual) return Value();
        const auto code = reader.ReadCompactV3() + 1;
        const auto delta = code % 2 != 0 ? static_cast<std::int64_t>((code + 1) / 2) :
                                         -static_cast<std::int64_t>(code / 2);
        const auto value = static_cast<std::int64_t>(Predicted(row, x, predictor)) + delta;
        Require(value >= 0 && value <= maximum, "Row-delta residual out of range");
        return static_cast<std::uint16_t>(value);
    }
    std::vector<unsigned> Positions(unsigned count) {
        Require(count > 0 && count <= width, "Invalid row-delta change count");
        std::vector<unsigned> positions;
        std::int64_t previous = -1;
        for (unsigned i = 0; i < count; ++i) {
            const auto max_gap = static_cast<std::int64_t>(width) - previous - (count - i - 1) - 2;
            Require(max_gap >= 0, "Invalid row-delta position residual");
            const auto x = previous + 1 + static_cast<std::int64_t>(reader.ReadRangeCompactV3(static_cast<unsigned>(max_gap)));
            Require(x < width, "Row-delta position out of range");
            positions.push_back(static_cast<unsigned>(x));
            previous = x;
        }
        return positions;
    }
};

void Classic(Rows& s, unsigned row_count, unsigned row, bool shifts) {
    auto& r = s.reader;
    while (row < row_count) {
        const auto op = r.ReadBits(2);
        const auto start = row * s.width;
        if (op == 0) {
            for (unsigned x = 0; x < s.width; ++x) s.pixels[start + x] = s.Value();
            ++row; continue;
        }
        if (op == 1) { s.Copy(row++, 0); continue; }
        if (op == 2) {
            const auto predictor = shifts ? s.Predictor(row) : 0;
            s.Copy(row, predictor);
            const auto count = r.ReadBits(Bits(s.width));
            Require(count <= s.width, "Row-delta change count exceeds row length");
            std::int64_t previous = -1;
            for (unsigned i = 0; i < count; ++i) {
                const auto x = r.ReadBits(Bits(s.width - 1));
                Require(x < s.width && x > previous, "Invalid row-delta change position");
                s.pixels[start + x] = s.Value(); previous = x;
            }
            ++row; continue;
        }
        const auto extended = r.ReadBits(2);
        if (extended == 3) {
            Require(row_count - row >= 2, "Row repeat run exceeds row count");
            const auto count = r.ReadRangeCompactV3(row_count - row - 2) + 2;
            for (std::uint64_t i = 0; i < count; ++i) s.Copy(row++, 0);
            continue;
        }
        const auto predictor = shifts ? s.Predictor(row) : 0;
        s.Copy(row, predictor);
        if (extended == 1) {
            const auto count = r.ReadBits(Bits(s.width - 1)) + 1;
            std::int64_t previous_end = -1;
            for (unsigned i = 0; i < count; ++i) {
                const auto x = r.ReadBits(Bits(s.width - 1));
                const auto length = r.ReadBits(Bits(s.width - 1)) + 1;
                Require(x > previous_end && x < s.width && length <= s.width - x, "Invalid row-delta segment");
                for (unsigned j = 0; j < length; ++j) s.pixels[start + x + j] = s.Value();
                previous_end = x + length - 1;
            }
        } else {
            std::vector<unsigned> positions;
            for (unsigned x = 0; x < s.width; ++x) {
                if (r.ReadBits(1) != 0) positions.push_back(x);
            }
            Require(!positions.empty(), "Empty row-delta mask");
            if (extended == 2) {
                const auto value = s.Value();
                for (const auto x : positions) s.pixels[start + x] = value;
            } else {
                for (const auto x : positions) s.pixels[start + x] = s.Value();
            }
        }
        ++row;
    }
}

void Compact(Rows& s, unsigned row_count, unsigned row, bool direct_grayscale) {
    auto& r = s.reader;
    while (row < row_count) {
        const auto start = row * s.width;
        const auto op = r.ReadBits(3);
        if (op == 0 || op == 6) {
            Require(op == 0 || row_count - row >= 2, "Compact repeat run exceeds row count");
            const auto count = op == 0 ? 1 : r.ReadRangeCompactV3(row_count - row - 2) + 2;
            for (std::uint64_t i = 0; i < count; ++i) s.Copy(row++, 0);
            continue;
        }
        if (op == 1) {
            for (unsigned x = 0; x < s.width; ++x) s.pixels[start + x] = s.Value();
            ++row; continue;
        }
        const auto predictor = s.Predictor(row);
        s.Copy(row, predictor);
        if (op == 7) { ++row; continue; }
        const bool residual = direct_grayscale && r.ReadBits(1) != 0;
        std::vector<unsigned> positions;
        if (op == 2 || op == 3) {
            const auto count = r.ReadRangeCompactV3(s.width - 1) + 1;
            positions = s.Positions(static_cast<unsigned>(count));
        } else if (op == 4) {
            const auto count = r.ReadRangeCompactV3(s.width - 1) + 1;
            unsigned previous_end = 0;
            for (std::uint64_t i = 0; i < count; ++i) {
                const auto remaining = static_cast<unsigned>(count - i - 1);
                Require(previous_end + remaining < s.width, "Invalid compact segment residual");
                const auto gap = r.ReadRangeCompactV3(s.width - previous_end - remaining - 1);
                const auto x = previous_end + static_cast<unsigned>(gap);
                const auto length = r.ReadRangeCompactV3(s.width - x - remaining - 1) + 1;
                Require(length <= s.width - x, "Compact segment exceeds row");
                for (std::uint64_t j = 0; j < length; ++j) positions.push_back(x + static_cast<unsigned>(j));
                previous_end = x + static_cast<unsigned>(length);
            }
        } else {
            Require(op == 5, "Unknown compact row op");
            const auto x = static_cast<unsigned>(r.ReadRangeCompactV3(s.width - 1));
            const auto span = r.ReadRangeCompactV3(s.width - x - 1) + 1;
            for (std::uint64_t j = 0; j < span; ++j) {
                if (r.ReadBits(1) != 0) positions.push_back(x + static_cast<unsigned>(j));
            }
            Require(!positions.empty(), "Empty compact row mask");
        }
        if (op == 3) {
            const auto value = s.Changed(row, positions.front(), predictor, residual);
            for (const auto x : positions) s.pixels[start + x] = value;
        } else {
            for (const auto x : positions) s.pixels[start + x] = s.Changed(row, x, predictor, residual);
        }
        ++row;
    }
}
}

std::vector<std::uint16_t> DecodeRows(BitReader& reader, unsigned pixel_count,
    unsigned row_length, unsigned value_bits, unsigned maximum,
    bool compact, bool direct_grayscale) {
    Require(pixel_count != 0 && pixel_count <= 65536 && row_length != 0 && row_length <= 256 &&
            pixel_count % row_length == 0 && value_bits <= 9 && maximum <= 511,
            "Invalid row-delta geometry/value range");
    const bool virtual_base = reader.ReadBits(1) != 0;
    const bool shifts = !compact && reader.ReadBits(1) != 0;
    Rows state{reader, row_length, value_bits, maximum, virtual_base,
               std::vector<std::uint16_t>(pixel_count, 0)};
    if (!virtual_base) {
        for (unsigned x = 0; x < row_length; ++x) state.pixels[x] = state.Value();
    }
    const auto row = virtual_base ? 0u : 1u;
    if (compact) Compact(state, pixel_count / row_length, row, direct_grayscale);
    else Classic(state, pixel_count / row_length, row, shifts);
    return state.pixels;
}
}
