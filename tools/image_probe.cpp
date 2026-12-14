#include "windows/image_loader.h"
#include "windows/font_resource.h"
#include "windows/v4_text_renderer.h"
#include "windows/shell_ids.h"
#include <shlwapi.h>
#include <shobjidl.h>
#include <thumbcache.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <set>
#include <algorithm>

namespace {
using Microsoft::WRL::ComPtr;
struct Module { HMODULE value = nullptr; ~Module() { if (value) FreeLibrary(value); } };
struct Apartment { HRESULT status = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); } };
void Status(const char* stage, HRESULT status) {
    std::cout << stage << " HRESULT=0x" << std::hex << std::setw(8) << std::setfill('0')
              << static_cast<unsigned long>(status) << std::dec << '\n';
}
void Require(HRESULT status, const char* stage) {
    Status(stage, status);
    if (FAILED(status)) throw std::runtime_error(stage);
}
void TextSymbols(const std::vector<mcoimg::V4Figure>& figures, const mcoimg::NativeFont& font,
                 std::set<std::uint32_t>& reported) {
    for (const auto& figure : figures) {
        if (figure.text && (figure.style.stroke || figure.style.fill)) {
            const auto& text = figure.text->utf8;
            const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring wide(static_cast<std::size_t>(std::max(0, count)), L'\0');
            if (count > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), wide.data(), count);
            for (std::size_t i = 0; i < wide.size(); ++i) {
                std::u16string unit(1, static_cast<char16_t>(wide[i]));
                std::uint32_t scalar = static_cast<std::uint16_t>(wide[i]);
                if (scalar >= 0xd800 && scalar <= 0xdbff && i + 1 < wide.size()) {
                    const auto low = static_cast<std::uint16_t>(wide[++i]);
                    unit.push_back(static_cast<char16_t>(low));
                    scalar = 0x10000u + ((scalar - 0xd800u) << 10) + (low - 0xdc00u);
                }
                if (scalar == '\n' || scalar == '\t' || !reported.insert(scalar).second) continue;
                try { font.ShapeLtr(unit, static_cast<float>(figure.text->font_size)); }
                catch (const std::exception& error) {
                    std::cout << "primary font U+" << std::hex << std::uppercase << scalar << std::nouppercase << std::dec
                              << " embeddedGlyph=" << font.GlyphFor(scalar) << " requires fallback: " << error.what() << '\n';
                }
            }
        }
        TextSymbols(figure.children, font, reported);
    }
}
}

// Read-only diagnostic: no registration, image export or fixture writes.
int wmain(int argc, wchar_t** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Usage: image_probe.exe <MCOimgShell.dll> <image.bin|image.mcoimg>");
        Apartment apartment;
        Require(apartment.status, "COM initialization");
        const auto dll = std::filesystem::absolute(argv[1]);
        const auto file = std::filesystem::absolute(argv[2]);
        const auto size = std::filesystem::file_size(file);
        if (size > mcoimg::kImageInputLimit) throw std::runtime_error("File exceeds diagnostic read limit");
        const auto kind = _wcsicmp(file.extension().c_str(), L".bin") == 0 ? mcoimg::InputKind::bin : mcoimg::InputKind::image;
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
        std::ifstream input(file, std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
            throw std::runtime_error("Cannot read complete image");
        std::cout << "bytes=" << size << " versionByte=" << (bytes.empty() ? 0u : unsigned(bytes[0])) << '\n';
        Module module{LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)};
        if (!module.value) { Require(HRESULT_FROM_WIN32(GetLastError()), "DLL load"); }
        bool decoded = false;
        try {
            const auto image = mcoimg::DecodeImage(bytes, kind, [&](const mcoimg::V4Document& document) {
                std::cout << "V4 parse OK figures=" << document.figures.size() << '\n';
                auto fontBytes = mcoimg::ReadEmbeddedFont(module.value);
                std::cout << "embedded font OK bytes=" << fontBytes.size() << '\n';
                mcoimg::NativeFont font(std::move(fontBytes));
                std::cout << "font initialization OK\n";
                std::set<std::uint32_t> reported;
                TextSymbols(document.figures, font, reported);
                return mcoimg::RenderV4WithText(document, font);
            });
            std::cout << "direct render OK " << image.width << 'x' << image.height << '\n';
            decoded = true;
        } catch (const std::exception& error) { std::cout << "direct render error: " << error.what() << '\n'; }
        ComPtr<IStream> stream;
        Require(SHCreateStreamOnFileEx(file.c_str(), STGM_READ | STGM_SHARE_DENY_NONE, FILE_ATTRIBUTE_NORMAL,
                                      FALSE, nullptr, stream.GetAddressOf()), "File stream");
        const auto loaded = mcoimg::LoadWindowsImage(*stream.Get(), kind, module.value);
        Status("File stream decode", loaded.status);
        using FactoryFunction = HRESULT (WINAPI*)(REFCLSID, REFIID, void**);
        const auto address = GetProcAddress(module.value, "DllGetClassObject");
        if (!address) throw std::runtime_error("DLL class factory export missing");
        FactoryFunction factoryFunction;
        static_assert(sizeof(factoryFunction) == sizeof(address));
        std::memcpy(&factoryFunction, &address, sizeof(address));
        ComPtr<IClassFactory> factory;
        Require(factoryFunction(kind == mcoimg::InputKind::bin ? mcoimg::kThumbnailBin : mcoimg::kThumbnailImage,
                                IID_PPV_ARGS(factory.GetAddressOf())), "DLL class factory");
        ComPtr<IInitializeWithStream> initializer;
        Require(factory->CreateInstance(nullptr, IID_PPV_ARGS(initializer.GetAddressOf())), "DLL thumbnail instance");
        Require(initializer->Initialize(stream.Get(), STGM_READ), "DLL thumbnail initialization");
        ComPtr<IThumbnailProvider> thumbnail;
        Require(initializer.As(&thumbnail), "DLL thumbnail interface");
        HBITMAP bitmap = nullptr; WTS_ALPHATYPE alpha = WTSAT_UNKNOWN;
        const auto result = thumbnail->GetThumbnail(256, &bitmap, &alpha);
        if (bitmap) DeleteObject(bitmap);
        Status("DLL thumbnail decode", result);
        return decoded && SUCCEEDED(loaded.status) && SUCCEEDED(result) ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << "probe error: " << error.what() << '\n'; return 1; }
}
