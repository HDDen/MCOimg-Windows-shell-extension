#pragma once
#include "decoder/image.h"
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace mcoimg {
class DecodeError : public std::runtime_error {
public:
    explicit DecodeError(const char* message) : std::runtime_error(message) {}
};
class UnsupportedDecode : public DecodeError {
public:
    explicit UnsupportedDecode(const char* message) : DecodeError(message) {}
};

// Non-owning LSB-first reader. The caller keeps the underlying bytes alive.
// Canonicality differs between v3 and v4; do not merge the named methods.
class BitReader {
public:
    BitReader(const std::uint8_t* bytes, std::size_t size);
    BitReader(const std::uint8_t* bytes, std::size_t size, std::size_t bit_limit);
    explicit BitReader(const std::vector<std::uint8_t>& bytes)
        : BitReader(bytes.data(), bytes.size()) {}
    BitReader(std::vector<std::uint8_t>&&) = delete;

    std::size_t Remaining() const { return bit_limit_ - bit_index_; }
    std::size_t Position() const { return bit_index_; }
    std::size_t ByteOffset() const { return (bit_index_ + 7) / 8; }
    std::uint32_t ReadBits(unsigned count);
    std::uint64_t ReadVarUintV3();
    std::uint64_t ReadVarUintV4();
    std::uint64_t ReadCompactV3();
    std::uint64_t ReadCompactV4();
    std::uint64_t ReadRangeCompactV3(std::uint32_t maximum);
    std::uint64_t ReadBoundedCompactV3(std::uint32_t maximum);
    std::vector<std::uint8_t> ReadBytes(std::size_t count);
    void FinishV3();
    void FinishV4();
    void FinishByte();
private:
    const std::uint8_t* bytes_;
    std::size_t size_, bit_limit_, bit_index_ = 0;
    std::uint64_t ReadVarUint(bool canonical);
    std::uint64_t ReadCompact(bool canonical);
};
}
