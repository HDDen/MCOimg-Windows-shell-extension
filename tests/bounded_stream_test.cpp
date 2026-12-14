#include "input/bounded_stream.h"
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

class Source final : public mcoimg::ByteStream {
public:
    explicit Source(std::uint64_t size) : declared(size), final_size(size) {}
    std::uint64_t declared;
    std::uint64_t final_size;
    std::size_t available = 1'048'576;
    std::size_t chunk = 4096;
    std::size_t read_calls = 0, size_calls = 0, seek_calls = 0;
    std::size_t offset = 0, total_read = 0;
    bool size_ok = true, final_size_ok = true, seek_ok = true, read_ok = true;
    bool overreport = false;
    bool Size(std::uint64_t& size) override {
        ++size_calls;
        size = size_calls == 1 ? declared : final_size;
        return size_calls == 1 ? size_ok : final_size_ok;
    }
    bool Rewind() override { ++seek_calls; offset = 0; return seek_ok; }
    bool Read(std::uint8_t* output, std::size_t capacity, std::size_t& received) override {
        ++read_calls;
        Check(capacity <= 4096, "unbounded read request");
        received = 0;
        if (!read_ok) return false;
        if (overreport) { received = capacity + 1; return true; }
        received = std::min({capacity, chunk, available - offset});
        for (std::size_t i = 0; i < received; ++i)
            output[i] = static_cast<std::uint8_t>((offset + i) % 251);
        offset += received;
        total_read += received;
        return true;
    }
};

void ExpectError(Source& source, mcoimg::InputKind kind, mcoimg::InputError error) {
    const auto result = mcoimg::ReadBounded(source, kind);
    Check(result.error == error, "wrong failure reason");
    Check(result.bytes.empty(), "partial payload escaped on failure");
}
}

int main() {
    try {
        using mcoimg::InputKind;
        using mcoimg::InputError;
        for (const auto kind : {InputKind::bin, InputKind::image}) {
            const auto limit = kind == InputKind::bin ? mcoimg::kBinInputLimit : mcoimg::kImageInputLimit;
            for (const auto size : {limit + 1, (std::numeric_limits<std::uint64_t>::max)()}) {
                Source source(size);
                ExpectError(source, kind, InputError::too_large);
                Check(source.size_calls == 1 && source.read_calls == 0 && source.seek_calls == 0,
                      "oversize stream accessed after Stat");
            }
            Source empty(0);
            ExpectError(empty, kind, InputError::empty);
            Check(empty.read_calls == 0 && empty.seek_calls == 0, "empty stream read");
            Source unknown(10);
            unknown.size_ok = false;
            ExpectError(unknown, kind, InputError::size_unavailable);
            Check(unknown.read_calls == 0 && unknown.seek_calls == 0, "unknown-size stream read");
            Source exact(limit);
            exact.offset = 100; // Always rewind, regardless of the incoming cursor.
            exact.chunk = 137;
            const auto result = mcoimg::ReadBounded(exact, kind);
            Check(result.error == InputError::none && result.bytes.size() == limit,
                  "inclusive size boundary rejected");
            Check(exact.total_read == limit && exact.size_calls == 2 && exact.seek_calls == 1,
                  "read beyond declared length or missing final Stat");
            for (std::size_t i = 0; i < result.bytes.size(); ++i)
                Check(result.bytes[i] == i % 251, "short-read assembly changed payload");
        }
        Source bad_seek(20);
        bad_seek.seek_ok = false;
        ExpectError(bad_seek, InputKind::bin, InputError::seek_failed);
        Check(bad_seek.read_calls == 0, "failed seek followed by read");
        Source bad_read(20);
        bad_read.read_ok = false;
        ExpectError(bad_read, InputKind::bin, InputError::read_failed);
        Source truncated(20);
        truncated.available = 19;
        ExpectError(truncated, InputKind::bin, InputError::truncated);
        Source stalled(20);
        stalled.chunk = 0;
        ExpectError(stalled, InputKind::bin, InputError::truncated);
        Check(stalled.read_calls == 1, "zero-read loop did not stop");
        Source invalid(20);
        invalid.overreport = true;
        ExpectError(invalid, InputKind::bin, InputError::invalid_read);
        for (const auto size : {19, 21}) {
            Source changed(20);
            changed.final_size = size;
            ExpectError(changed, InputKind::bin, InputError::size_changed);
            Check(changed.total_read == 20, "size change caused extra reads");
        }
        Source vanished(20);
        vanished.final_size_ok = false;
        ExpectError(vanished, InputKind::bin, InputError::size_unavailable);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
