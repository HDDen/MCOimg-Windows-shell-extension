#pragma once
#include "decoder/image.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mcoimg {
enum class InputKind { bin, image };
enum class InputError {
    none, size_unavailable, empty, too_large, seek_failed,
    read_failed, truncated, size_changed, invalid_read
};

// Non-owning synchronous source. Read must not write beyond capacity.
class ByteStream {
public:
    virtual ~ByteStream() = default;
    virtual bool Size(std::uint64_t& size) = 0;
    virtual bool Rewind() = 0;
    virtual bool Read(std::uint8_t* output, std::size_t capacity,
                      std::size_t& received) = 0;
};

struct InputResult {
    InputError error = InputError::none;
    std::vector<std::uint8_t> bytes;
};

// Failure returns no partial payload. Allocation exceptions propagate to the
// caller; COM entry points must translate exceptions at the ABI boundary.
InputResult ReadBounded(ByteStream& stream, InputKind kind);
}
