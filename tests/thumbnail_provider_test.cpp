#include "windows/shell_ids.h"
#include "font_reference_cases.h"
#include "gdi_bitmap_view.h"
#include <thumbcache.h>
#include <propsys.h>
#include <objbase.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <utility>
#ifdef MCOIMG_SCALED_DIR
#include "scaled_reference.h"
#endif

namespace {
using namespace font_reference;
using Microsoft::WRL::ComPtr;
struct Module {
    HMODULE value = nullptr;
    ~Module() { if (value) FreeLibrary(value); }
};
struct Bitmap {
    HBITMAP value = nullptr;
    ~Bitmap() { if (value) DeleteObject(value); }
};
template<class Function> Function Export(HMODULE module, const char* name) {
    const auto address = GetProcAddress(module, name);
    Check(address != nullptr, "Missing COM export");
    Function result;
    static_assert(sizeof(result) == sizeof(address));
    std::memcpy(&result, &address, sizeof(result));
    return result;
}
using ClassObject = HRESULT (WINAPI*)(REFCLSID, REFIID, void**);
using CanUnload = HRESULT (WINAPI*)();
using Install = HRESULT (WINAPI*)(BOOL, LPCWSTR);
struct Probe {
    ULONG alive = 0, stats = 0, reads = 0, seeks = 0, writes = 0;
    bool named = false;
};
class Stream final : public IStream {
public:
    Stream(std::vector<std::uint8_t> bytes, std::shared_ptr<Probe> probe)
        : bytes_(std::move(bytes)), probe_(std::move(probe)), declared_(bytes_.size()) { ++probe_->alive; }
    void Declared(std::uint64_t size) { declared_ = size; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(ISequentialStream) && iid != __uuidof(IStream)) return E_NOINTERFACE;
        *output = static_cast<IStream*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto count = --references_; if (!count) delete this; return count;
    }
    HRESULT STDMETHODCALLTYPE Read(void* output, ULONG capacity, ULONG* received) override {
        ++probe_->reads;
        if (!received || (!output && capacity)) return E_POINTER;
        *received = static_cast<ULONG>(std::min<std::size_t>({capacity, 3, bytes_.size() - position_}));
        if (*received) std::copy_n(bytes_.data() + position_, *received, static_cast<std::uint8_t*>(output));
        position_ += *received;
        return *received < capacity ? S_FALSE : S_OK;
    }
    HRESULT STDMETHODCALLTYPE Write(const void*, ULONG, ULONG*) override { ++probe_->writes; return STG_E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER offset, DWORD origin, ULARGE_INTEGER* result) override {
        ++probe_->seeks;
        if (origin != STREAM_SEEK_SET || offset.QuadPart != 0) return STG_E_INVALIDFUNCTION;
        position_ = 0; if (result) result->QuadPart = 0; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Stat(STATSTG* stat, DWORD flags) override {
        ++probe_->stats; probe_->named = probe_->named || flags != STATFLAG_NONAME;
        if (!stat) return E_POINTER;
        *stat = {}; stat->type = STGTY_STREAM; stat->cbSize.QuadPart = declared_; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER) override { return STG_E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Clone(IStream**) override { return E_NOTIMPL; }
private:
    ~Stream() { --probe_->alive; }
    std::atomic<ULONG> references_{1};
    std::vector<std::uint8_t> bytes_;
    std::shared_ptr<Probe> probe_;
    std::uint64_t declared_;
    std::size_t position_ = 0;
};
ComPtr<IClassFactory> Factory(ClassObject get, REFCLSID clsid) {
    ComPtr<IClassFactory> factory;
    Check(get(clsid, __uuidof(IClassFactory), reinterpret_cast<void**>(factory.GetAddressOf())) == S_OK, "Class factory unavailable");
    return factory;
}
ComPtr<IThumbnailProvider> Provider(IClassFactory& factory) {
    ComPtr<IThumbnailProvider> provider;
    Check(factory.CreateInstance(nullptr, __uuidof(IThumbnailProvider), reinterpret_cast<void**>(provider.GetAddressOf())) == S_OK,
          "Thumbnail provider unavailable");
    return provider;
}
ComPtr<IInitializeWithStream> Initializer(IThumbnailProvider& provider) {
    ComPtr<IInitializeWithStream> initialize;
    Check(provider.QueryInterface(__uuidof(IInitializeWithStream), reinterpret_cast<void**>(initialize.GetAddressOf())) == S_OK,
          "Stream initialization interface missing");
    return initialize;
}
void Compare(HBITMAP bitmap, unsigned width, unsigned height, const std::vector<std::uint8_t>& straight) {
    DIBSECTION section{};
    Check(GetObjectW(bitmap, static_cast<int>(sizeof(section)), &section) == static_cast<int>(sizeof(section)), "Thumbnail is not a DIB section");
    Check(section.dsBm.bmWidth == static_cast<LONG>(width) && section.dsBm.bmHeight == static_cast<LONG>(height) &&
          section.dsBm.bmBitsPixel == 32 && section.dsBm.bmPlanes == 1 && section.dsBm.bmBits &&
          section.dsBm.bmWidthBytes == static_cast<LONG>(width * 4), "Thumbnail dimensions/stride/format differ");
    Check(straight.size() == static_cast<std::size_t>(width) * height * 4, "Invalid expected thumbnail buffer");
    const auto* pixels = static_cast<const std::uint8_t*>(section.dsBm.bmBits);
    for (std::size_t p = 0; p < straight.size(); p += 4) {
        const unsigned alpha = straight[p + 3];
        Check(pixels[p] == (straight[p + 2] * alpha + 127) / 255 &&
              pixels[p + 1] == (straight[p + 1] * alpha + 127) / 255 &&
              pixels[p + 2] == (straight[p] * alpha + 127) / 255 && pixels[p + 3] == alpha,
              "DLL thumbnail differs from frozen straight RGBA");
    }
    const auto color = [&](unsigned x, unsigned y) {
        const auto p = (static_cast<std::size_t>(y) * width + x) * 4;
        const unsigned a = straight[p + 3];
        return RGB((straight[p] * a + 127) / 255, (straight[p + 1] * a + 127) / 255,
                   (straight[p + 2] * a + 127) / 255);
    };
    bitmap_test::View view(bitmap);
    for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x) {
        const auto reflected = height - 1 - y;
        if (color(x, y) == color(x, reflected)) continue;
        Check(view.Pixel(static_cast<int>(x), static_cast<int>(y)) == color(x, y) &&
              view.Pixel(static_cast<int>(x), static_cast<int>(reflected)) == color(x, reflected),
              "GDI sees vertically reversed DLL thumbnail rows");
        return;
    }
}
void Ownership(ClassObject get, CanUnload unload, REFCLSID clsid) {
    auto factory = Factory(get, clsid);
    void* output = reinterpret_cast<void*>(static_cast<UINT_PTR>(1));
    Check(factory->CreateInstance(factory.Get(), __uuidof(IUnknown), &output) == CLASS_E_NOAGGREGATION && !output,
          "Aggregation accepted or failure output leaked");
    Check(factory->CreateInstance(nullptr, __uuidof(IStream), &output) == E_NOINTERFACE && !output, "Unsupported provider interface accepted");
    auto provider = Provider(*factory.Get());
    auto initialize = Initializer(*provider.Get());
    ComPtr<IUnknown> first, second;
    Check(provider.As(&first) == S_OK && initialize.As(&second) == S_OK && first.Get() == second.Get(), "COM identity differs by interface");
    Check(provider->QueryInterface(__uuidof(IUnknown), nullptr) == E_POINTER, "Null QI output accepted");
    Bitmap bitmap;
    WTS_ALPHATYPE alpha = WTSAT_RGB;
    Check(provider->GetThumbnail(2, &bitmap.value, &alpha) == CO_E_NOTINITIALIZED && !bitmap.value && alpha == WTSAT_UNKNOWN,
          "Uninitialized request escaped outputs");
    Check(initialize->Initialize(nullptr, STGM_READ) == E_POINTER, "Null stream accepted");
    auto probe = std::make_shared<Probe>();
    ComPtr<Stream> source; source.Attach(new Stream({0x13, 0, 0, 0, 0xc1}, probe));
    Check(initialize->Initialize(source.Get(), STGM_WRITE) == STG_E_ACCESSDENIED, "Write-only mode accepted");
    Check(initialize->Initialize(source.Get(), STGM_READWRITE) == S_OK && probe->stats == 0 && probe->reads == 0,
          "Initialize performed eager I/O");
    Check(initialize->Initialize(source.Get(), STGM_READ) == HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED), "Reinitialization accepted");
    for (const auto side : {0u, 4097u, (std::numeric_limits<UINT>::max)()})
        Check(provider->GetThumbnail(side, &bitmap.value, &alpha) == E_INVALIDARG && !bitmap.value && alpha == WTSAT_UNKNOWN,
              "Invalid thumbnail size accepted");
    Check(provider->GetThumbnail(2, nullptr, &alpha) == E_POINTER && alpha == WTSAT_UNKNOWN, "Null bitmap output accepted");
    Check(provider->GetThumbnail(2, &bitmap.value, nullptr) == E_POINTER && !bitmap.value, "Null alpha output accepted");
    Check(probe->stats == 0 && probe->reads == 0, "Invalid output/size triggered I/O");
    source.Reset();
    Check(probe->alive == 1, "Provider did not retain its stream");
    Check(provider->GetThumbnail(2, &bitmap.value, &alpha) == S_OK && alpha == WTSAT_RGB, "Opaque thumbnail failed");
    Compare(bitmap.value, 2, 2, {0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255});
    const auto reads = probe->reads;
    Bitmap again;
    Check(provider->GetThumbnail(3, &again.value, &alpha) == S_OK && again.value != bitmap.value, "Second thumbnail did not transfer independent ownership");
    Check(probe->reads == reads && probe->stats == 2 && probe->seeks == 1 && probe->writes == 0 && !probe->named,
          "Cached thumbnail reread source, wrote to it or requested its name");
    factory.Reset(); first.Reset(); second.Reset(); initialize.Reset();
    Check(unload() == S_FALSE, "DLL could unload while a provider was alive");
    provider.Reset();
    Check(probe->alive == 0 && unload() == S_OK, "Provider leaked stream or DLL reference");
}
void Limits(ClassObject get, REFCLSID clsid, std::uint64_t limit) {
    auto factory = Factory(get, clsid);
    auto probe = std::make_shared<Probe>();
    ComPtr<Stream> source; source.Attach(new Stream({}, probe)); source.Get()->Declared(limit + 1);
    auto provider = Provider(*factory.Get()); auto initialize = Initializer(*provider.Get());
    Check(initialize->Initialize(source.Get(), STGM_READ) == S_OK, "Oversize source initialization failed");
    Bitmap bitmap; WTS_ALPHATYPE alpha = WTSAT_RGB;
    Check(provider->GetThumbnail(32, &bitmap.value, &alpha) == HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE) &&
          !bitmap.value && alpha == WTSAT_UNKNOWN, "Oversize thumbnail returned wrong error/output");
    Check(probe->stats == 1 && probe->reads == 0 && probe->seeks == 0, "Oversize COM source was read");
}
void FrozenText(ClassObject get) {
    const auto root = std::filesystem::u8path(MCOIMG_REFERENCE_DIR);
    auto factory = Factory(get, mcoimg::kThumbnailImage);
    auto provider = Provider(*factory.Get()); auto initialize = Initializer(*provider.Get());
    auto probe = std::make_shared<Probe>();
    ComPtr<Stream> source; source.Attach(new Stream(Read(root / "0071-v4-mono-vector-71.bin", 1048576), probe));
    Check(initialize->Initialize(source.Get(), STGM_READ) == S_OK, "Text seed initialization failed");
    Bitmap bitmap; WTS_ALPHATYPE alpha = WTSAT_UNKNOWN;
    Check(provider->GetThumbnail(32, &bitmap.value, &alpha) == S_OK && alpha == WTSAT_ARGB, "Embedded-font thumbnail failed");
    Compare(bitmap.value, 32, 24, Read(root / "0071-v4-mono-vector-71.rgba", 262144));
}
void FrozenComposition(ClassObject get) {
    Corpus corpus(std::filesystem::u8path(MCOIMG_COMPOSITION_DIR) / "cases.bin");
    Check(corpus.String(8) == "MCOV4C01" && corpus.Integer(4) == 144, "Unexpected frozen composition corpus");
    unsigned matched = 0;
    auto factory = Factory(get, mcoimg::kThumbnailImage);
    for (unsigned index = 0; index < 144; ++index) {
        const auto name_size = corpus.Integer(2);
        Check(name_size > 0 && name_size <= 256, "Invalid composition name size");
        const auto name = corpus.String(name_size);
        const bool wanted = name == "compose-p0-bgclear-a0-s0" || name == "compose-p2-bgclear-a0-s0" || name == "compose-p15-bgclear-a0-s0";
        const auto input_size = corpus.Integer(4);
        Check(input_size >= 3 && input_size <= 1048576, "Invalid composition input size");
        auto input = corpus.Take(input_size);
        Check(corpus.Integer(2) == 256 && corpus.Integer(2) == 128, "Unexpected composition dimensions");
        std::vector<std::uint8_t> expected;
        for (unsigned y = 0; y < 128; ++y) {
            const auto runs = corpus.Integer(2);
            Check(runs > 0 && runs <= 256, "Invalid composition row");
            unsigned x = 0;
            for (unsigned run = 0; run < runs; ++run) {
                const auto length = corpus.Integer(2), rgba = corpus.Integer(4);
                Check(length > 0 && length <= 256 - x, "Invalid composition run");
                if (wanted) for (unsigned p = 0; p < length; ++p) for (unsigned c = 0; c < 4; ++c)
                    expected.push_back(static_cast<std::uint8_t>(rgba >> (8 * c)));
                x += length;
            }
            Check(x == 256, "Incomplete composition row");
        }
        if (!wanted) continue;
        auto provider = Provider(*factory.Get()); auto initialize = Initializer(*provider.Get());
        auto probe = std::make_shared<Probe>(); ComPtr<Stream> source; source.Attach(new Stream(std::move(input), probe));
        Check(initialize->Initialize(source.Get(), STGM_READ) == S_OK, "Composition initialization failed");
        Bitmap bitmap; WTS_ALPHATYPE alpha = WTSAT_UNKNOWN;
        Check(provider->GetThumbnail(256, &bitmap.value, &alpha) == S_OK && alpha == WTSAT_ARGB, "Composition thumbnail failed");
        Compare(bitmap.value, 256, 128, expected);
        ++matched;
    }
    Check(corpus.Done() && matched == 3, "Incomplete embedded glyph/color composition coverage");
}
void LargeImageClass(ClassObject get) {
    for (const auto clsid : {mcoimg::kThumbnailBin, mcoimg::kThumbnailImage}) {
        auto factory = Factory(get, clsid); auto provider = Provider(*factory.Get()); auto initialize = Initializer(*provider.Get());
        auto probe = std::make_shared<Probe>(); ComPtr<Stream> source;
        source.Attach(new Stream(std::vector<std::uint8_t>(501, 0x7f), probe));
        Check(initialize->Initialize(source.Get(), STGM_READ) == S_OK, "501-byte initialization failed");
        Bitmap bitmap; WTS_ALPHATYPE alpha = WTSAT_RGB;
        const auto status = provider->GetThumbnail(32, &bitmap.value, &alpha);
        Check(status == (clsid == mcoimg::kThumbnailBin ? HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE) : WINCODEC_ERR_UNKNOWNIMAGEFORMAT) &&
              !bitmap.value && alpha == WTSAT_UNKNOWN, "Class-specific file limit was lost");
        Check((probe->reads > 0) == (clsid == mcoimg::kThumbnailImage), "Class limit did not control stream access");
    }
}
}
int wmain(int argc, wchar_t** argv) {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        Check(argc == 2, "Pass the absolute built DLL path");
        Module module{LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)};
        Check(module.value != nullptr, "Cannot load MCOimgShell.dll");
        const auto get = Export<ClassObject>(module.value, "DllGetClassObject");
        const auto unload = Export<CanUnload>(module.value, "DllCanUnloadNow");
        Check(GetProcAddress(module.value, "DllRegisterServer") != nullptr && GetProcAddress(module.value, "DllUnregisterServer") != nullptr &&
              GetProcAddress(module.value, "MCOimgRegistrationInfo") != nullptr,
              "Registration exports missing (not invoked by this test)");
        Check(Export<Install>(module.value, "DllInstall")(TRUE, L"invalid-selector") == E_INVALIDARG,
              "Invalid registration selector accepted"); // Rejected before all registry access.
        Check(unload() == S_OK, "Fresh DLL cannot unload");
        void* output = reinterpret_cast<void*>(static_cast<UINT_PTR>(1));
        Check(get(CLSID{}, __uuidof(IClassFactory), &output) == CLASS_E_CLASSNOTAVAILABLE && !output, "Unknown CLSID accepted");
        Check(get(mcoimg::kThumbnailBin, __uuidof(IStream), &output) == E_NOINTERFACE && !output && unload() == S_OK,
              "Rejected factory leaked a DLL reference");
        Check(get(mcoimg::kThumbnailBin, __uuidof(IClassFactory), nullptr) == E_POINTER, "Null class factory output accepted");
        {
            auto factory = Factory(get, mcoimg::kThumbnailBin);
            Check(unload() == S_FALSE && factory->LockServer(TRUE) == S_OK, "Factory/server lock was not tracked");
            factory.Reset(); Check(unload() == S_FALSE, "Locked DLL could unload");
            factory = Factory(get, mcoimg::kThumbnailImage);
            Check(factory->LockServer(FALSE) == S_OK && factory->LockServer(FALSE) == E_UNEXPECTED, "Server lock imbalance was not rejected");
        }
        Check(unload() == S_OK, "Server lock leaked");
        Ownership(get, unload, mcoimg::kThumbnailBin);
        Ownership(get, unload, mcoimg::kThumbnailImage);
        Limits(get, mcoimg::kThumbnailBin, 500);
        Limits(get, mcoimg::kThumbnailImage, 1048576);
        LargeImageClass(get);
        FrozenText(get);
        FrozenComposition(get);
#ifdef MCOIMG_SCALED_DIR
        {
            const auto records = scaled_reference::Read(MCOIMG_SCALED_DIR);
            const auto record = std::find_if(records.begin(), records.end(), [](const auto& r) { return r.name == "text-512x384"; });
            Check(record != records.end(), "Scaled text fixture missing");
            auto factory = Factory(get, mcoimg::kThumbnailImage);
            auto provider = Provider(*factory.Get()); auto initialize = Initializer(*provider.Get());
            auto probe = std::make_shared<Probe>(); ComPtr<Stream> source; source.Attach(new Stream(record->input, probe));
            Check(initialize->Initialize(source.Get(), STGM_READ) == S_OK, "Scaled thumbnail initialization failed");
            Bitmap bitmap; WTS_ALPHATYPE alpha;
            Check(provider->GetThumbnail(512, &bitmap.value, &alpha) == S_OK, "Scaled thumbnail failed");
            DIBSECTION section{};
            Check(GetObjectW(bitmap.value, sizeof(section), &section) == sizeof(section) && section.dsBm.bmWidth == 512 && section.dsBm.bmHeight == 384,
                  "Scaled thumbnail dimensions differ");
            Check(scaled_reference::SubcellDetail(static_cast<const std::uint8_t*>(section.dsBm.bmBits), 512, 384),
                  "Thumbnail still enlarges logical text pixels");
        }
#endif
        const auto before = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        for (unsigned repeat = 0; repeat < 32; ++repeat) Ownership(get, unload, mcoimg::kThumbnailBin);
        Check(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) <= before && unload() == S_OK, "Thumbnail repetition leaked GDI or COM objects");
        std::cout << "DLL activation, COM lifetime, stream isolation, file limits, frozen pixels and GDI ownership passed; no registry changes\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize();
    return result;
}
