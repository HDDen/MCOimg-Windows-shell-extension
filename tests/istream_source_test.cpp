#include "windows/istream_source.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
// Stack-owned, synchronous COM test double. No registration is needed.
class Stream final : public IStream {
public:
    explicit Stream(ULONGLONG size) : length(size) {}
    ULONGLONG length, position = 0;
    ULONG reads = 0, stats = 0, seeks = 0;
    HRESULT stat_result = S_OK, read_result = S_OK;
    bool grow = false, short_reads = false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE Stat(STATSTG* stat, DWORD flags) override {
        ++stats;
        Check(flags == STATFLAG_NONAME, "Stat requested a stream name");
        *stat = {};
        stat->cbSize.QuadPart = length + (grow && stats > 1 ? 1 : 0);
        return stat_result;
    }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER offset, DWORD origin, ULARGE_INTEGER* result) override {
        ++seeks;
        Check(origin == STREAM_SEEK_SET && offset.QuadPart == 0, "unexpected seek");
        position = 0;
        result->QuadPart = 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Read(void* output, ULONG capacity, ULONG* received) override {
        ++reads;
        *received = 0;
        if (FAILED(read_result)) return read_result;
        const auto count = static_cast<ULONG>(std::min<ULONGLONG>(capacity, length - position));
        *received = short_reads ? std::min<ULONG>(count, 7) : count;
        auto* bytes = static_cast<std::uint8_t*>(output);
        for (ULONG i = 0; i < *received; ++i)
            bytes[i] = static_cast<std::uint8_t>((position + i) % 251);
        position += *received;
        return *received < capacity ? S_FALSE : S_OK;
    }
    HRESULT STDMETHODCALLTYPE Write(const void*, ULONG, ULONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Clone(IStream**) override { return E_NOTIMPL; }
};
}
int main() {
    try {
        using mcoimg::InputKind;
        using mcoimg::InputError;
        for (const auto kind : {InputKind::bin, InputKind::image}) {
            const auto limit = kind == InputKind::bin ? mcoimg::kBinInputLimit : mcoimg::kImageInputLimit;
            Stream oversize(limit + 1);
            mcoimg::IStreamSource rejected(oversize);
            const auto bad = mcoimg::ReadBounded(rejected, kind);
            Check(bad.error == InputError::too_large && bad.bytes.empty(), "oversize accepted");
            Check(oversize.reads == 0 && oversize.seeks == 0 && oversize.stats == 1,
                  "oversize COM stream accessed after Stat");
            Stream exact(limit);
            exact.short_reads = true;
            exact.position = 2;
            mcoimg::IStreamSource source(exact);
            const auto good = mcoimg::ReadBounded(source, kind);
            Check(good.error == InputError::none && good.bytes.size() == limit,
                  "S_FALSE short reads or inclusive boundary mishandled");
            Check(exact.position == limit && exact.stats == 2 && exact.seeks == 1,
                  "incorrect COM read lifecycle");
            for (std::size_t i = 0; i < good.bytes.size(); ++i)
                Check(good.bytes[i] == i % 251, "COM payload changed");
        }
        Stream unknown(20);
        unknown.stat_result = E_FAIL;
        mcoimg::IStreamSource unknown_source(unknown);
        Check(mcoimg::ReadBounded(unknown_source, InputKind::bin).error == InputError::size_unavailable,
              "Stat failure ignored");
        Check(unknown.reads == 0 && unknown.seeks == 0, "unknown-size COM stream read");
        Stream failed(20);
        failed.read_result = STG_E_READFAULT;
        mcoimg::IStreamSource failed_source(failed);
        Check(mcoimg::ReadBounded(failed_source, InputKind::bin).error == InputError::read_failed,
              "Read failure ignored");
        Stream changed(20);
        changed.grow = true;
        mcoimg::IStreamSource changed_source(changed);
        Check(mcoimg::ReadBounded(changed_source, InputKind::bin).error == InputError::size_changed,
              "COM stream size change ignored");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
