#include "input/bounded_stream.h"
#include <algorithm>

namespace mcoimg {
InputResult ReadBounded(ByteStream& stream, InputKind kind) {
    const auto fail = [](InputError error) { return InputResult{error, {}}; };
    const auto limit = kind == InputKind::bin ? kBinInputLimit : kImageInputLimit;
    std::uint64_t initial_size = 0;
    if (!stream.Size(initial_size)) return fail(InputError::size_unavailable);
    if (initial_size == 0) return fail(InputError::empty);
    if (initial_size > limit) return fail(InputError::too_large);
    if (!stream.Rewind()) return fail(InputError::seek_failed);

    InputResult result;
    result.bytes.resize(static_cast<std::size_t>(initial_size));
    std::size_t offset = 0;
    while (offset < result.bytes.size()) {
        const auto capacity = std::min<std::size_t>(4096, result.bytes.size() - offset);
        std::size_t received = 0;
        if (!stream.Read(result.bytes.data() + offset, capacity, received)) {
            return fail(InputError::read_failed);
        }
        if (received > capacity) return fail(InputError::invalid_read);
        if (received == 0) return fail(InputError::truncated);
        offset += received;
    }
    std::uint64_t final_size = 0;
    if (!stream.Size(final_size)) return fail(InputError::size_unavailable);
    if (final_size != initial_size) return fail(InputError::size_changed);
    return result;
}
}
