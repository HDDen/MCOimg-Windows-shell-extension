#pragma once
#include "input/bounded_stream.h"
#include <objidl.h>

namespace mcoimg {
// The caller retains the IStream reference for the entire synchronous read.
class IStreamSource final : public ByteStream {
public:
    explicit IStreamSource(IStream& stream) : stream_(stream) {}
    bool Size(std::uint64_t& size) override;
    bool Rewind() override;
    bool Read(std::uint8_t* output, std::size_t capacity,
              std::size_t& received) override;
private:
    IStream& stream_;
};
}
