#include "decoder/bit_reader.h"

namespace mcoimg {
namespace {
unsigned BitLength(std::uint32_t value) {
    unsigned count = 0;
    while (value != 0) { ++count; value >>= 1; }
    return count;
}
std::size_t FullBitLimit(std::size_t size) {
    if (size > kImageInputLimit) throw DecodeError("Bit input exceeds limit");
    return size * 8;
}
}

BitReader::BitReader(const std::uint8_t* bytes, std::size_t size)
    : BitReader(bytes, size, FullBitLimit(size)) {}

BitReader::BitReader(const std::uint8_t* bytes, std::size_t size, std::size_t bit_limit)
    : bytes_(bytes), size_(size), bit_limit_(bit_limit) {
    if ((bytes == nullptr && size != 0) || bit_limit > FullBitLimit(size))
        throw DecodeError("Invalid bit input range");
}

std::uint32_t BitReader::ReadBits(unsigned count) {
    if (count > 32 || count > Remaining()) throw DecodeError("Truncated bit input");
    std::uint32_t value = 0;
    for (unsigned shift = 0; shift < count; ++shift) {
        const auto bit = (bytes_[bit_index_ / 8] >> (bit_index_ % 8)) & 1u;
        value |= static_cast<std::uint32_t>(bit) << shift;
        ++bit_index_;
    }
    return value;
}

std::uint64_t BitReader::ReadVarUint(bool canonical) {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < 5; ++i) {
        const auto byte = ReadBits(8);
        value |= static_cast<std::uint64_t>(byte & 0x7f) << (7 * i);
        if ((byte & 0x80) == 0) {
            if (canonical && i != 0 && (byte & 0x7f) == 0)
                throw DecodeError("Non-canonical varuint");
            return value;
        }
    }
    throw DecodeError("Varuint exceeds five bytes");
}
std::uint64_t BitReader::ReadVarUintV3() { return ReadVarUint(false); }
std::uint64_t BitReader::ReadVarUintV4() { return ReadVarUint(true); }

std::uint64_t BitReader::ReadCompact(bool canonical) {
    if (ReadBits(1) == 0) return ReadBits(2);
    if (ReadBits(1) == 0) return ReadBits(4) + 4;
    if (ReadBits(1) == 0) return ReadBits(8) + 20;
    const auto value = ReadVarUint(canonical);
    if (canonical && value <= 275) throw DecodeError("Non-canonical compact uint");
    return value;
}
std::uint64_t BitReader::ReadCompactV3() { return ReadCompact(false); }
std::uint64_t BitReader::ReadCompactV4() { return ReadCompact(true); }

std::uint64_t BitReader::ReadRangeCompactV3(std::uint32_t maximum) {
    const auto value = maximum <= 7 ? ReadBits(BitLength(maximum)) : ReadCompactV3();
    if (value > maximum) throw DecodeError("Compact uint exceeds range");
    return value;
}
std::uint64_t BitReader::ReadBoundedCompactV3(std::uint32_t maximum) {
    // The v3 reference leaves the tiny-range validation to its callers.
    if (maximum <= 7) return ReadBits(BitLength(maximum));
    std::uint64_t value;
    if (ReadBits(1) == 0) value = ReadBits(2);
    else if (ReadBits(1) == 0) value = ReadBits(4) + 4;
    else if (ReadBits(1) == 0) value = ReadBits(8) + 20;
    else {
        if (maximum < 276) throw DecodeError("Invalid bounded compact escape");
        value = static_cast<std::uint64_t>(ReadBits(BitLength(maximum - 276))) + 276;
    }
    if (value > maximum) throw DecodeError("Bounded compact uint exceeds range");
    return value;
}

std::vector<std::uint8_t> BitReader::ReadBytes(std::size_t count) {
    if (count > Remaining() / 8) throw DecodeError("Truncated byte input");
    std::vector<std::uint8_t> bytes(count);
    for (auto& byte : bytes) byte = static_cast<std::uint8_t>(ReadBits(8));
    return bytes;
}

void BitReader::FinishByte() {
    const auto padding = (8 - bit_index_ % 8) % 8;
    if (ReadBits(static_cast<unsigned>(padding)) != 0)
        throw DecodeError("Nonzero padding");
}
void BitReader::FinishV3() {
    FinishByte();
    if (ByteOffset() != size_) throw DecodeError("Trailing payload bytes");
}
void BitReader::FinishV4() {
    while (Remaining() != 0) {
        const auto count = Remaining() >= 32 ? 32u : static_cast<unsigned>(Remaining());
        if (ReadBits(count) != 0) throw DecodeError("Nonzero padding");
    }
}
}
