#include "windows/istream_source.h"
#include <limits>

namespace mcoimg {
bool IStreamSource::Size(std::uint64_t& size) {
    STATSTG stat{};
    // Never request a file name or allocate a COM string.
    if (stream_.Stat(&stat, STATFLAG_NONAME) != S_OK) return false;
    size = stat.cbSize.QuadPart;
    return true;
}

bool IStreamSource::Rewind() {
    LARGE_INTEGER start{};
    ULARGE_INTEGER position{};
    return stream_.Seek(start, STREAM_SEEK_SET, &position) == S_OK &&
           position.QuadPart == 0;
}

bool IStreamSource::Read(std::uint8_t* output, std::size_t capacity,
                         std::size_t& received) {
    received = 0;
    if (capacity > (std::numeric_limits<ULONG>::max)()) return false;
    ULONG count = 0;
    const auto status = stream_.Read(output, static_cast<ULONG>(capacity), &count);
    received = count;
    return status == S_OK || status == S_FALSE;
}
}
