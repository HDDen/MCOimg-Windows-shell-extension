#include "windows/memory_font.h"
#include "decoder/bit_reader.h"
#include <objbase.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
template<class Function> void Reject(Function action) {
    try { action(); } catch (const mcoimg::DecodeError&) { return; }
    throw std::runtime_error("Invalid font input accepted");
}
std::vector<std::uint8_t> FontBytes() {
    const auto path = std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE);
    const auto size = std::filesystem::file_size(path);
    Check(size == 876576 && size <= mcoimg::kFontResourceLimit, "Reference font size changed");
    std::ifstream input(path, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    Check(input.gcount() == static_cast<std::streamsize>(size) && input.peek() == std::char_traits<char>::eof(), "Cannot read reference font");
    return bytes;
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        auto bytes = std::make_shared<const std::vector<std::uint8_t>>(std::vector<std::uint8_t>{1, 2, 3, 4});
        auto stream = mcoimg::MakeFontStream(bytes, 4);
        bytes.reset();
        UINT64 size = 0;
        Check(SUCCEEDED(stream->GetFileSize(&size)) && size == 4, "Font stream lifetime/size");
        const void* fragment = nullptr;
        void* context = nullptr;
        Check(SUCCEEDED(stream->ReadFileFragment(&fragment, 1, 3, &context)) && fragment && context == nullptr, "Exact final fragment");
        Check(static_cast<const std::uint8_t*>(fragment)[0] == 2 && static_cast<const std::uint8_t*>(fragment)[2] == 4, "Fragment bytes");
        stream->ReleaseFileFragment(context);
        Check(SUCCEEDED(stream->ReadFileFragment(&fragment, 4, 0, &context)), "Zero fragment at EOF");
        Check(FAILED(stream->ReadFileFragment(&fragment, 4, 1, &context)) && !fragment && !context, "Oversize fragment cleared outputs");
        Check(FAILED(stream->ReadFileFragment(&fragment, std::numeric_limits<UINT64>::max(), 2, &context)), "Overflow offset accepted");
        Check(FAILED(stream->ReadFileFragment(&fragment, 1, std::numeric_limits<UINT64>::max(), &context)), "Overflow length accepted");
        Check(stream->GetFileSize(nullptr) == E_POINTER && stream->ReadFileFragment(nullptr, 0, 1, &context) == E_POINTER, "Null outputs accepted");
        Microsoft::WRL::ComPtr<IUnknown> unknown;
        Check(SUCCEEDED(stream.As(&unknown)) && unknown.Get(), "Font stream IUnknown identity");
        void* unsupported = nullptr;
        Check(stream->QueryInterface(__uuidof(IDWriteFontFile), &unsupported) == E_NOINTERFACE && !unsupported,
              "Font stream accepted an unsupported interface");
        Reject([&] { mcoimg::MakeFontStream(nullptr); });
        Reject([&] { mcoimg::MakeFontStream(std::make_shared<const std::vector<std::uint8_t>>()); });
        Reject([&] { mcoimg::MakeFontStream(std::make_shared<const std::vector<std::uint8_t>>(4), 3); });
        Reject([&] { mcoimg::MakeFontStream(std::make_shared<const std::vector<std::uint8_t>>(4), mcoimg::kFontResourceLimit + 1); });
        Reject([&] { mcoimg::NativeFont font({0, 1, 2, 3}); });
        const auto reference = FontBytes();
        Reject([&] { mcoimg::NativeFont font(reference, reference.size() - 1); });
        for (unsigned pass = 0; pass < 3; ++pass) {
            mcoimg::NativeFont font(reference);
            const auto metrics = font.Metrics();
            Check(metrics.units_per_em == 2048 && metrics.ascent == 1984 && metrics.descent == 494 &&
                  metrics.cap_height == 1490 && metrics.line_gap == 0 && metrics.glyphs == 2933, "Pinned Inter design metrics differ");
            // Values inspected in the same pinned font's cmap/hmtx, independently of DirectWrite.
            for (const auto row : {std::array<unsigned, 3>{0x41, 2, 1413}, {0x67, 658, 1256},
                                   {0x30, 1341, 1292}, {0x42f, 1099, 1318}, {0x457, 716, 496}}) {
                const auto glyph = font.GlyphFor(row[0]);
                Check(static_cast<unsigned>(glyph) == row[1] && font.AdvanceFor(glyph) == row[2], "Pinned Inter glyph/advance differs");
            }
            Reject([&] { font.GlyphFor(0xd800); });
            Reject([&] { font.GlyphFor(0x110000); });
            Reject([&] { font.AdvanceFor(65535); });
        }
        std::cout << "Private Inter load, design metrics, glyph mapping and bounded stream passed. Text composition/layout remains pending.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize();
    return result;
}
