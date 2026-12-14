#include "windows/image_loader.h"
#include "windows/font_resource.h"
#include "windows/resource_ids.h"
#include "font_reference_cases.h"
#include <objbase.h>
#include <algorithm>
#include <iostream>
#include <limits>
#include <new>

namespace {
using namespace font_reference;
using mcoimg::InputKind;
void Failure(const mcoimg::ShellImageResult& result, HRESULT expected) {
    Check(result.status == expected, "Unexpected image loader HRESULT");
    Check(result.image.width == 0 && result.image.height == 0 && result.image.format_version == 0 && result.image.rgba.empty(),
          "Failure leaked partial image data");
}
class Source final : public mcoimg::ByteStream {
public:
    explicit Source(std::vector<std::uint8_t> data) : bytes(std::move(data)), declared(bytes.size()), final_size(declared) {}
    std::vector<std::uint8_t> bytes;
    std::uint64_t declared, final_size;
    std::size_t position = 0, reads = 0, sizes = 0, seeks = 0, received_total = 0, chunk = 4096;
    bool size_ok = true, final_ok = true, seek_ok = true, read_ok = true, overreport = false;
    bool Size(std::uint64_t& size) override {
        ++sizes; size = sizes == 1 ? declared : final_size;
        return sizes == 1 ? size_ok : final_ok;
    }
    bool Rewind() override { ++seeks; position = 0; return seek_ok; }
    bool Read(std::uint8_t* output, std::size_t capacity, std::size_t& received) override {
        ++reads; received = 0;
        Check(capacity <= 4096, "Unbounded stream read");
        if (!read_ok) return false;
        if (overreport) { received = capacity + 1; return true; }
        received = std::min({capacity, chunk, bytes.size() - position});
        std::copy_n(bytes.data() + position, received, output);
        position += received; received_total += received;
        return true;
    }
};
void StreamErrors(const mcoimg::FontBytesLoader& forbidden) {
    const std::vector<std::uint8_t> good{0x13, 0, 0, 0, 0xc1};
    for (const auto kind : {InputKind::bin, InputKind::image}) {
        const auto limit = kind == InputKind::bin ? mcoimg::kBinInputLimit : mcoimg::kImageInputLimit;
        for (const auto size : {limit + 1, (std::numeric_limits<std::uint64_t>::max)()}) {
            Source source(std::vector<std::uint8_t>{}); source.declared = size;
            Failure(mcoimg::LoadWindowsImage(source, kind, forbidden), HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE));
            Check(source.sizes == 1 && source.seeks == 0 && source.reads == 0, "Oversize source touched after size check");
        }
        Source exact(std::vector<std::uint8_t>(static_cast<std::size_t>(limit), 0x7f));
        Failure(mcoimg::LoadWindowsImage(exact, kind, forbidden), WINCODEC_ERR_UNKNOWNIMAGEFORMAT);
        Check(exact.received_total == limit && exact.sizes == 2, "Inclusive input boundary was not admitted");
    }
    Source source(good); source.size_ok = false;
    Failure(mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden), STG_E_INVALIDFUNCTION);
    Check(source.reads == 0 && source.seeks == 0, "Unavailable size was followed by I/O");
    source = Source(std::vector<std::uint8_t>{});
    Failure(mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden), WINCODEC_ERR_BADIMAGE);
    source = Source(good); source.seek_ok = false;
    Failure(mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden), STG_E_SEEKERROR);
    source = Source(good); source.read_ok = false;
    Failure(mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden), STG_E_READFAULT);
    source = Source(good); source.declared++; source.final_size++;
    Failure(mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden), HRESULT_FROM_WIN32(ERROR_HANDLE_EOF));
    source = Source(good); source.final_size++;
    Failure(mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden), HRESULT_FROM_WIN32(ERROR_FILE_INVALID));
    source = Source(good); source.final_ok = false;
    Failure(mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden), STG_E_INVALIDFUNCTION);
    source = Source(good); source.overreport = true;
    Failure(mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden), STG_E_READFAULT);
    source = Source(good);
    Failure(mcoimg::LoadWindowsImage(source, static_cast<InputKind>(99), forbidden), E_INVALIDARG);
    Check(source.sizes == 0 && source.reads == 0 && source.seeks == 0, "Invalid input kind accessed source");
    source = Source(good); source.chunk = 1; source.position = 2;
    const auto loaded = mcoimg::LoadWindowsImage(source, InputKind::bin, forbidden);
    Check(loaded.status == S_OK && loaded.image.rgba == std::vector<std::uint8_t>({0, 0, 0, 255}) &&
          source.reads == good.size() && source.sizes == 2 && source.seeks == 1, "Short-read assembly or rewind failed");
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        const auto module = GetModuleHandleW(nullptr);
        const auto font_bytes = mcoimg::ReadEmbeddedFont(module);
        Check(font_bytes == Read(std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE), mcoimg::kFontResourceLimit),
              "Embedded Inter differs from accepted font");
        Check(FindResourceW(module, MAKEINTRESOURCEW(MCOIMG_INTER_LICENSE_RESOURCE), MAKEINTRESOURCEW(10)) != nullptr,
              "Embedded font license missing");
        const auto license_resource = FindResourceW(module, MAKEINTRESOURCEW(MCOIMG_INTER_LICENSE_RESOURCE), MAKEINTRESOURCEW(10));
        const auto license_size = SizeofResource(module, license_resource);
        Check(license_size > 0 && license_size <= 65536, "Invalid font license size");
        const auto license_handle = LoadResource(module, license_resource);
        const auto license_bytes = license_handle ? static_cast<const std::uint8_t*>(LockResource(license_handle)) : nullptr;
        Check(license_bytes != nullptr && std::vector<std::uint8_t>(license_bytes, license_bytes + license_size) ==
              Read(std::filesystem::u8path(MCOIMG_FONT_LICENSE_FILE), 65536), "Embedded font license differs from original");
        unsigned font_calls = 0;
        const mcoimg::FontBytesLoader forbidden = [&]() -> std::vector<std::uint8_t> {
            ++font_calls; throw std::runtime_error("Font should not be requested");
        };
        StreamErrors(forbidden);
        Check(mcoimg::DecodeWindowsImage({0x14, 0, 0, 0, 0}, InputKind::bin, forbidden).status == S_OK,
              "Non-text V4 unexpectedly requested a font");
        Failure(mcoimg::DecodeWindowsImage({0x15, 0}, InputKind::bin, forbidden), WINCODEC_ERR_UNKNOWNIMAGEFORMAT);
        Failure(mcoimg::DecodeWindowsImage({0x14}, InputKind::bin, forbidden), WINCODEC_ERR_BADIMAGE);
        Failure(mcoimg::DecodeWindowsImage(std::vector<std::uint8_t>(501), InputKind::bin, forbidden),
                HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE));
        Check(font_calls == 0, "Bad or oversized input requested a font");
        const auto root = std::filesystem::u8path(MCOIMG_REFERENCE_DIR);
        unsigned matched = 0;
        for (const auto& entry : std::filesystem::directory_iterator(root)) {
            if (entry.path().extension() != ".bin") continue;
            const auto input = Read(entry.path(), mcoimg::kImageInputLimit);
            Source source(input);
            const auto loaded = mcoimg::LoadWindowsImage(source, InputKind::image, module);
            auto path = entry.path(); path.replace_extension(".rgba");
            Check(loaded.status == S_OK && loaded.image.rgba == Read(path, 256 * 256 * 4), "Windows loader differs from unchanged seed");
            ++matched;
        }
        Check(matched == 74, "Incomplete Windows seed coverage");
        const auto text = Read(root / "0071-v4-mono-vector-71.bin", mcoimg::kImageInputLimit);
        const auto loaded = mcoimg::DecodeWindowsImage(text, InputKind::image, [&] { ++font_calls; return font_bytes; });
        Check(loaded.status == S_OK && font_calls == 1, "Text did not acquire exactly one font");
        Microsoft::WRL::ComPtr<IStream> stream;
        Check(CreateStreamOnHGlobal(nullptr, TRUE, &stream) == S_OK, "Cannot create COM memory stream");
        ULONG written = 0;
        Check(stream->Write(text.data(), static_cast<ULONG>(text.size()), &written) == S_OK && written == text.size(),
              "Cannot populate COM memory stream");
        const auto from_com = mcoimg::LoadWindowsImage(*stream.Get(), InputKind::image, module);
        Check(from_com.status == S_OK && from_com.image.rgba == loaded.image.rgba, "COM stream resource path differs");
        Failure(mcoimg::DecodeWindowsImage(text, InputKind::image, {}), WINCODEC_ERR_UNSUPPORTEDOPERATION);
        Failure(mcoimg::DecodeWindowsImage(text, InputKind::image, []() -> std::vector<std::uint8_t> { throw std::bad_alloc(); }), E_OUTOFMEMORY);
        Failure(mcoimg::DecodeWindowsImage(text, InputKind::image, []() -> std::vector<std::uint8_t> { throw std::runtime_error("synthetic"); }), E_FAIL);
        Failure(mcoimg::DecodeWindowsImage(text, InputKind::image, []() -> std::vector<std::uint8_t> { throw 7; }), E_UNEXPECTED);
        Failure(mcoimg::DecodeWindowsImage(text, InputKind::image, [] { return std::vector<std::uint8_t>{1, 2, 3}; }), WINCODEC_ERR_BADIMAGE);
        Source resource_failure(text);
        Failure(mcoimg::LoadWindowsImage(resource_failure, InputKind::image, static_cast<HMODULE>(nullptr)), WINCODEC_ERR_BADIMAGE);
        Source retry(text);
        Check(mcoimg::LoadWindowsImage(retry, InputKind::image, module).image.rgba == loaded.image.rgba, "Failure contaminated a later load");
        std::cout << "74 frozen seeds match; embedded font, lazy acquisition, stream bounds and HRESULT containment passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize();
    return result;
}
