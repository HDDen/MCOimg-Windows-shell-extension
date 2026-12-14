// Expose the SDK's ICU declarations only. All ICU calls are resolved at runtime,
// so an absent service does not prevent the Shell DLL itself from loading.
#if !defined(NTDDI_VERSION) || NTDDI_VERSION < 0x0A000004
#undef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000004
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include "windows/memory_font.h"
#include "decoder/bit_reader.h"
#include <icu.h>
#include <cstring>

namespace mcoimg {
namespace {
struct Module {
    HMODULE handle = nullptr;
    ~Module() { if (handle) FreeLibrary(handle); }
};
template<class Function> Function Resolve(HMODULE module, const char* name) {
    const auto address = GetProcAddress(module, name);
    if (!address) throw UnsupportedDecode("System Unicode line-break API unavailable");
    Function result;
    static_assert(sizeof(result) == sizeof(address));
    std::memcpy(&result, &address, sizeof(result));
    return result;
}
struct UnicodeApi {
    Module module;
    decltype(&ubrk_open) open_iterator;
    decltype(&ubrk_first) first_boundary;
    decltype(&ubrk_next) next_boundary;
    decltype(&ubrk_close) close_iterator;
    UnicodeApi() {
        module.handle = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module.handle) module.handle = LoadLibraryExW(L"icuin.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module.handle) throw UnsupportedDecode("System Unicode line-break library unavailable");
        open_iterator = Resolve<decltype(open_iterator)>(module.handle, "ubrk_open");
        first_boundary = Resolve<decltype(first_boundary)>(module.handle, "ubrk_first");
        next_boundary = Resolve<decltype(next_boundary)>(module.handle, "ubrk_next");
        close_iterator = Resolve<decltype(close_iterator)>(module.handle, "ubrk_close");
    }
};
}
std::vector<std::uint8_t> NativeFont::LineBreaks(const std::u16string& text) const {
    if (text.size() > 4096) throw UnsupportedDecode("Line-break text limit exceeded");
    std::vector<std::uint8_t> result(text.size() + 1);
    if (text.empty()) return result;
    UnicodeApi api;
    UErrorCode status = U_ZERO_ERROR;
    std::unique_ptr<UBreakIterator, decltype(api.close_iterator)> iterator(
        api.open_iterator(UBRK_LINE, "en", reinterpret_cast<const UChar*>(text.data()), static_cast<int32_t>(text.size()), &status),
        api.close_iterator);
    if (U_FAILURE(status) || !iterator) throw DecodeError("Cannot create Unicode line-break iterator");
    if (api.first_boundary(iterator.get()) != 0) throw DecodeError("Invalid Unicode line-break origin");
    int32_t previous = 0;
    for (auto boundary = api.next_boundary(iterator.get()); boundary != UBRK_DONE; boundary = api.next_boundary(iterator.get())) {
        if (boundary <= previous || static_cast<std::size_t>(boundary) > text.size()) throw DecodeError("Invalid Unicode line-break boundary");
        result[static_cast<std::size_t>(boundary)] = 1;
        previous = boundary;
    }
    if (static_cast<std::size_t>(previous) != text.size()) throw DecodeError("Incomplete Unicode line-break iteration");
    return result;
}
}
