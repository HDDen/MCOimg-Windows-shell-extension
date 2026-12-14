#include "windows/shell_ids.h"
#ifdef MCOIMG_SCALED_DIR
#include "scaled_reference.h"
#endif
#include "font_reference_cases.h"
#include "rendering/scaling.h"
#include <shobjidl.h>
#include <propsys.h>
#include <oleidl.h>
#include <ocidl.h>
#include <objbase.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <thread>
#include <utility>

namespace {
using namespace font_reference;
using Microsoft::WRL::ComPtr;
struct Module { HMODULE value; ~Module() { if (value) FreeLibrary(value); } };
struct Window { HWND value; ~Window() { if (IsWindow(value)) DestroyWindow(value); } };
struct Event { HANDLE value = CreateEventW(nullptr, TRUE, FALSE, nullptr); ~Event() { if (value) CloseHandle(value); } };
struct ResumeOnExit { HANDLE value; ~ResumeOnExit() { SetEvent(value); } };
struct Probe {
    std::atomic<ULONG> alive{0}, reads{0}, stats{0}, seeks{0};
    std::atomic<DWORD> reader_thread{0};
    Event entered, resume;
    bool block = false;
};
class Stream final : public IStream {
public:
    Stream(std::vector<std::uint8_t> bytes, std::shared_ptr<Probe> probe, std::uint64_t declared = 0)
        : bytes_(std::move(bytes)), probe_(std::move(probe)), declared_(declared ? declared : bytes_.size()) {
        Check(CoCreateFreeThreadedMarshaler(static_cast<IStream*>(this), &marshaller_) == S_OK, "Cannot create agile test stream");
        ++probe_->alive;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER; *output = nullptr;
        if (iid == __uuidof(IMarshal)) return marshaller_->QueryInterface(iid, output);
        if (iid != __uuidof(IUnknown) && iid != __uuidof(ISequentialStream) && iid != __uuidof(IStream)) return E_NOINTERFACE;
        *output = static_cast<IStream*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { const auto count = --refs_; if (!count) delete this; return count; }
    HRESULT STDMETHODCALLTYPE Read(void* output, ULONG capacity, ULONG* received) override {
        ++probe_->reads; probe_->reader_thread = GetCurrentThreadId();
        if (!received || (!output && capacity)) return E_POINTER;
        *received = 0;
        if (probe_->block) { SetEvent(probe_->entered.value); WaitForSingleObject(probe_->resume.value, INFINITE); }
        const auto count = std::min<std::size_t>(capacity, bytes_.size() - position_);
        if (count) std::copy_n(bytes_.data() + position_, count, static_cast<std::uint8_t*>(output));
        position_ += count; *received = static_cast<ULONG>(count); return count < capacity ? S_FALSE : S_OK;
    }
    HRESULT STDMETHODCALLTYPE Write(const void*, ULONG, ULONG*) override { return STG_E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER offset, DWORD origin, ULARGE_INTEGER* result) override {
        ++probe_->seeks;
        if (offset.QuadPart || origin != STREAM_SEEK_SET) return STG_E_INVALIDFUNCTION;
        position_ = 0; if (result) result->QuadPart = 0; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Stat(STATSTG* stat, DWORD flags) override {
        ++probe_->stats;
        if (!stat || flags != STATFLAG_NONAME) return E_INVALIDARG;
        *stat = {}; stat->type = STGTY_STREAM; stat->cbSize.QuadPart = declared_; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Clone(IStream**) override { return E_NOTIMPL; }
private:
    ~Stream() { --probe_->alive; }
    std::atomic<ULONG> refs_{1};
    std::vector<std::uint8_t> bytes_;
    std::shared_ptr<Probe> probe_;
    std::uint64_t declared_;
    std::size_t position_ = 0;
    ComPtr<IUnknown> marshaller_;
};
class Frame final : public IPreviewHandlerFrame {
public:
    ULONG calls = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER; *output = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IPreviewHandlerFrame)) return E_NOINTERFACE;
        *output = static_cast<IPreviewHandlerFrame*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { const auto count = --refs_; if (!count) delete this; return count; }
    HRESULT STDMETHODCALLTYPE GetWindowContext(PREVIEWHANDLERFRAMEINFO*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE TranslateAccelerator(MSG* message) override { ++calls; return message->wParam == VK_F1 ? S_OK : S_FALSE; }
private:
    std::atomic<ULONG> refs_{1};
};
template<class Function> Function Export(HMODULE module, const char* name) {
    const auto address = GetProcAddress(module, name); Check(address != nullptr, "Missing COM export");
    Function result; static_assert(sizeof(result) == sizeof(address)); std::memcpy(&result, &address, sizeof(result)); return result;
}
using ClassObject = HRESULT (WINAPI*)(REFCLSID, REFIID, void**);
using CanUnload = HRESULT (WINAPI*)();
template<class Interface> ComPtr<Interface> Query(IUnknown& object) {
    ComPtr<Interface> result;
    Check(object.QueryInterface(__uuidof(Interface), reinterpret_cast<void**>(result.GetAddressOf())) == S_OK, "Required preview interface missing");
    return result;
}
ComPtr<IPreviewHandler> Provider(ClassObject get, REFCLSID clsid) {
    ComPtr<IClassFactory> factory;
    Check(get(clsid, __uuidof(IClassFactory), reinterpret_cast<void**>(factory.GetAddressOf())) == S_OK, "Preview factory unavailable");
    ComPtr<IPreviewHandler> provider;
    Check(factory->CreateInstance(nullptr, __uuidof(IPreviewHandler), reinterpret_cast<void**>(provider.GetAddressOf())) == S_OK, "Preview instance unavailable");
    return provider;
}
template<class Condition> void Wait(Condition condition, const char* error) {
    const auto deadline = GetTickCount64() + 10000;
    while (!condition()) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        Check(GetTickCount64() < deadline, error);
        MsgWaitForMultipleObjectsEx(0, nullptr, 20, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}
void Ready(HWND window, const wchar_t* expected = L"MCOimg preview") {
    Wait([&] { wchar_t text[64]{}; GetWindowTextW(window, text, 64); return std::wstring(text) == expected; }, "Preview completion timed out");
}
HWND Child(IPreviewHandler& provider) {
    auto ole = Query<IOleWindow>(provider); HWND child = nullptr;
    Check(ole->GetWindow(&child) == S_OK && IsWindow(child), "Preview child window missing"); return child;
}
void Initialize(IPreviewHandler& provider, IStream& stream, HWND parent, unsigned width, unsigned height) {
    auto initialize = Query<IInitializeWithStream>(provider);
    Check(initialize->Initialize(&stream, STGM_READ) == S_OK, "Preview initialization failed");
    const RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    Check(provider.SetWindow(parent, &rect) == S_OK && provider.DoPreview() == S_OK, "Cannot start preview");
}
void Capture(HWND window, unsigned width, unsigned height, unsigned source_width, unsigned source_height,
             const std::vector<std::uint8_t>& rgba, COLORREF background) {
    BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = static_cast<LONG>(width); info.bmiHeader.biHeight = -static_cast<LONG>(height);
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr; const auto bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    Check(bitmap && pixels, "Cannot create preview capture");
    const auto dc = CreateCompatibleDC(nullptr);
    if (!dc) { DeleteObject(bitmap); throw std::runtime_error("Cannot create capture DC"); }
    const auto previous = SelectObject(dc, bitmap);
    SendMessageW(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
    GdiFlush();
    const auto size = mcoimg::FitSize({source_width, source_height}, {width, height});
    const auto left = (width - size.width) / 2, top = (height - size.height) / 2;
    const auto* bgra = static_cast<const std::uint8_t*>(pixels);
    const unsigned bg[]{GetRValue(background), GetGValue(background), GetBValue(background)};
    bool equal = true;
    for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x) {
        unsigned expected[]{bg[0], bg[1], bg[2]};
        if (x >= left && x < left + size.width && y >= top && y < top + size.height) {
            const auto sx = static_cast<std::uint64_t>(x - left) * source_width / size.width;
            const auto sy = static_cast<std::uint64_t>(y - top) * source_height / size.height;
            const auto p = static_cast<std::size_t>((sy * source_width + sx) * 4);
            const unsigned alpha = rgba[p + 3];
            for (unsigned c = 0; c < 3; ++c) expected[c] = (rgba[p + c] * alpha + bg[c] * (255 - alpha) + 127) / 255;
        }
        const auto p = (static_cast<std::size_t>(y) * width + x) * 4;
        equal = equal && bgra[p] == expected[2] && bgra[p + 1] == expected[1] && bgra[p + 2] == expected[0];
    }
    SelectObject(dc, previous); DeleteDC(dc); DeleteObject(bitmap);
    Check(equal, "Preview pixels/centering/nearest/transparency differ from frozen source");
}
void Raster(ClassObject get, HWND parent, CanUnload unload) {
    const auto root = std::filesystem::u8path(MCOIMG_REFERENCE_DIR);
    auto provider = Provider(get, mcoimg::kPreviewImage);
    auto initialize = Query<IInitializeWithStream>(*provider.Get()); auto ole = Query<IOleWindow>(*provider.Get());
    auto visuals = Query<IPreviewHandlerVisuals>(*provider.Get()); auto site = Query<IObjectWithSite>(*provider.Get());
    ComPtr<IUnknown> identity; Check(initialize.As(&identity) == S_OK, "Preview IUnknown missing");
    auto actual = Query<IUnknown>(*provider.Get()); Check(actual.Get() == identity.Get(), "Preview has multiple COM identities");
    HWND child = reinterpret_cast<HWND>(static_cast<UINT_PTR>(1));
    Check(ole->GetWindow(&child) == E_FAIL && !child && ole->ContextSensitiveHelp(FALSE) == E_NOTIMPL, "Empty IOleWindow contract differs");
    Check(provider->DoPreview() == CO_E_NOTINITIALIZED && provider->SetRect(nullptr) == E_POINTER, "Missing initialization/RECT accepted");
    Check(provider->QueryFocus(nullptr) == E_POINTER && visuals->SetFont(nullptr) == E_POINTER, "Missing outputs/font accepted");
    const RECT invalid{10, 0, 9, 1}; Check(provider->SetRect(&invalid) == E_INVALIDARG, "Inverted preview rect accepted");
    const RECT overflow{(std::numeric_limits<LONG>::min)(), 0, (std::numeric_limits<LONG>::max)(), 1};
    Check(provider->SetRect(&overflow) == E_INVALIDARG, "Overflowing preview rect accepted");
    ComPtr<Frame> frame; frame.Attach(new Frame()); Check(site->SetSite(frame.Get()) == S_OK, "Host site rejected");
    ComPtr<IUnknown> returned_site, frame_identity;
    Check(site->GetSite(__uuidof(IUnknown), reinterpret_cast<void**>(returned_site.GetAddressOf())) == S_OK &&
          frame.As(&frame_identity) == S_OK && returned_site.Get() == frame_identity.Get(), "Host site identity differs");
    MSG key{}; key.message = WM_KEYDOWN; key.wParam = VK_F1;
    Check(provider->TranslateAccelerator(&key) == S_OK, "Accelerator was not forwarded");
    key.wParam = VK_TAB; Check(provider->TranslateAccelerator(&key) == S_FALSE && frame.Get()->calls == 2, "Unhandled key was consumed");
    Check(site->SetSite(nullptr) == S_OK && provider->TranslateAccelerator(&key) == S_FALSE, "Host site was not released");
    void* absent_site = reinterpret_cast<void*>(static_cast<UINT_PTR>(1));
    Check(site->GetSite(__uuidof(IUnknown), &absent_site) == E_FAIL && !absent_site, "Missing host site escaped output");
    LOGFONTW label_font{}; label_font.lfHeight = -14;
    Check(visuals->SetFont(&label_font) == S_OK && visuals->SetTextColor(RGB(70, 80, 90)) == S_OK, "Host visual font/color rejected");
    auto probe = std::make_shared<Probe>(); ComPtr<Stream> source;
    source.Attach(new Stream(Read(root / "0030-v3-scanV.bin", 1048576), probe));
    Check(initialize->Initialize(source.Get(), STGM_WRITE) == STG_E_ACCESSDENIED && probe->reads == 0, "Write-only preview input accepted");
    const auto background = RGB(10, 20, 30); Check(visuals->SetBackgroundColor(background) == S_OK, "Preview background rejected");
    Initialize(*provider.Get(), *source.Get(), parent, 32, 24);
    child = Child(*provider.Get()); Ready(child); source.Reset();
    Check(initialize->Initialize(nullptr, STGM_READ) == HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED), "Preview reinitialized without Unload");
    const auto expected = Read(root / "0030-v3-scanV.rgba", 262144);
    Capture(child, 32, 24, 3, 2, expected, background);
    const auto reads = probe->reads.load();
    const RECT rect{2, 3, 9, 8}; Check(provider->SetRect(&rect) == S_OK, "Preview resize failed");
    Capture(child, 7, 5, 3, 2, expected, background);
    const RECT downscale{0, 0, 2, 1}; Check(provider->SetRect(&downscale) == S_OK, "Preview downscale failed");
    Capture(child, 2, 1, 3, 2, expected, background);
    Check(probe->reads == reads, "Preview resizing reread the source");
    std::atomic<HRESULT> wrong{S_OK};
    std::thread foreign([&] { wrong = provider.Get()->SetRect(&rect); }); foreign.join();
    Check(wrong == RPC_E_WRONG_THREAD, "Preview UI accepted a foreign thread call");
    Check(provider->Unload() == S_OK && !IsWindow(child) && provider->Unload() == S_OK, "Preview Unload is not safe/idempotent");
    Wait([&] { return probe->alive == 0; }, "Preview retained unloaded stream");
    Check(ole->GetWindow(&child) == E_FAIL && !child, "Unloaded preview window escaped");
    Check(unload() == S_FALSE, "Live preview COM object could unload");
}
void Text(ClassObject get, HWND parent) {
    Corpus corpus(std::filesystem::u8path(MCOIMG_COMPOSITION_DIR) / "cases.bin");
    Check(corpus.String(8) == "MCOV4C01" && corpus.Integer(4) == 144, "Unexpected frozen composition bundle");
    const auto name_size = corpus.Integer(2); corpus.String(name_size);
    const auto size = corpus.Integer(4); auto input = corpus.Take(size);
    Check(corpus.Integer(2) == 256 && corpus.Integer(2) == 128, "Unexpected frozen text size");
    std::vector<std::uint8_t> expected;
    for (unsigned y = 0; y < 128; ++y) {
        const auto runs = corpus.Integer(2); unsigned x = 0;
        Check(runs > 0 && runs <= 256, "Invalid text row");
        for (unsigned run = 0; run < runs; ++run) {
            const auto length = corpus.Integer(2), rgba = corpus.Integer(4); Check(length > 0 && length <= 256 - x, "Invalid text run");
            for (unsigned p = 0; p < length; ++p) for (unsigned c = 0; c < 4; ++c) expected.push_back(static_cast<std::uint8_t>(rgba >> (8 * c)));
            x += length;
        }
        Check(x == 256, "Incomplete text row");
    }
    auto provider = Provider(get, mcoimg::kPreviewImage); auto visuals = Query<IPreviewHandlerVisuals>(*provider.Get());
    auto probe = std::make_shared<Probe>(); ComPtr<Stream> source; source.Attach(new Stream(std::move(input), probe));
    Initialize(*provider.Get(), *source.Get(), parent, 256, 128); const auto child = Child(*provider.Get()); Ready(child);
    for (const auto background : {RGB(0, 0, 0), RGB(40, 100, 220)}) {
        Check(visuals->SetBackgroundColor(background) == S_OK, "Host background change failed");
        Capture(child, 256, 128, 256, 128, expected, background);
        SendMessageW(child, WM_DPICHANGED_AFTERPARENT, 0, 0);
        Capture(child, 256, 128, 256, 128, expected, background);
    }
    Check(provider->Unload() == S_OK, "Text preview did not unload");
}
void Errors(ClassObject get, HWND parent) {
    for (const auto clsid : {mcoimg::kPreviewBin, mcoimg::kPreviewImage}) {
        auto provider = Provider(get, clsid); auto probe = std::make_shared<Probe>(); ComPtr<Stream> source;
        source.Attach(new Stream({}, probe, clsid == mcoimg::kPreviewBin ? 501 : 1048577));
        Initialize(*provider.Get(), *source.Get(), parent, 20, 20); Ready(Child(*provider.Get()), L"Preview unavailable");
        Check(probe->stats == 1 && probe->reads == 0 && probe->seeks == 0, "Oversize preview performed payload I/O");
        Check(provider->Unload() == S_OK, "Failed preview cannot unload");
    }
}
void ParentDestroyed(ClassObject get) {
    Window parent{CreateWindowExW(0, L"STATIC", L"temporary preview host", WS_OVERLAPPED, 0, 0, 40, 40,
                                 nullptr, nullptr, GetModuleHandleW(nullptr), nullptr)};
    Check(parent.value != nullptr, "Cannot create temporary host");
    auto provider = Provider(get, mcoimg::kPreviewBin); auto probe = std::make_shared<Probe>();
    ComPtr<Stream> source; source.Attach(new Stream({0x14, 0, 0, 0, 0}, probe));
    Initialize(*provider.Get(), *source.Get(), parent.value, 4, 4); Ready(Child(*provider.Get()));
    Check(DestroyWindow(parent.value) != FALSE, "Cannot destroy host");
    HWND child = reinterpret_cast<HWND>(static_cast<UINT_PTR>(1)); auto ole = Query<IOleWindow>(*provider.Get());
    Check(ole->GetWindow(&child) == E_FAIL && !child && provider->Unload() == S_OK, "Host destruction left a stale child/context");
}
void Cancel(ClassObject get, HWND parent, CanUnload unload) {
    auto provider = Provider(get, mcoimg::kPreviewImage); auto old = std::make_shared<Probe>(); old->block = true;
    ResumeOnExit resume{old->resume.value};
    ComPtr<Stream> source; source.Attach(new Stream({0x13, 0, 0, 0, 0xc1}, old));
    Initialize(*provider.Get(), *source.Get(), parent, 8, 8);
    Wait([&] { return WaitForSingleObject(old->entered.value, 0) == WAIT_OBJECT_0; }, "Worker did not enter controlled read");
    Check(old->reader_thread != GetCurrentThreadId(), "Preview payload read ran on the UI thread");
    Event done; std::atomic<bool> forced{false};
    std::thread watchdog([&] { if (WaitForSingleObject(done.value, 3000) != WAIT_OBJECT_0) { forced = true; SetEvent(old->resume.value); } });
    const auto status = provider->Unload(); SetEvent(done.value); watchdog.join();
    Check(status == S_OK && !forced, "Unload waited for a blocked preview worker");
    source.Reset();
    auto next = std::make_shared<Probe>(); source.Attach(new Stream({0x14, 0, 0, 0, 0}, next));
    Initialize(*provider.Get(), *source.Get(), parent, 4, 4); const auto child = Child(*provider.Get()); Ready(child);
    SetEvent(old->resume.value);
    Wait([&] { return old->alive == 0; }, "Cancelled worker retained old source");
    Capture(child, 4, 4, 1, 1, {255, 255, 255, 255}, GetSysColor(COLOR_WINDOW));
    Check(provider->Unload() == S_OK, "Replacement preview did not unload");
    provider.Reset(); source.Reset();
    Wait([&] { return unload() == S_OK; }, "Preview worker/window pinned DLL after cleanup");
}
}
int wmain(int argc, wchar_t** argv) {
    const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized)) return 1;
    int result = 0;
    try {
        Check(argc == 2, "Pass the built DLL path");
        Module module{LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)};
        Check(module.value != nullptr, "Cannot load preview DLL");
        const auto get = Export<ClassObject>(module.value, "DllGetClassObject"); const auto unload = Export<CanUnload>(module.value, "DllCanUnloadNow");
        Window parent{CreateWindowExW(0, L"STATIC", L"preview test", WS_OVERLAPPED, 0, 0, 320, 240, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr)};
        Check(parent.value != nullptr, "Cannot create hidden preview host");
        Raster(get, parent.value, unload); Text(get, parent.value); Errors(get, parent.value); ParentDestroyed(get);
#ifdef MCOIMG_SCALED_DIR
        {
            const auto records = scaled_reference::Read(MCOIMG_SCALED_DIR);
            const auto record = std::find_if(records.begin(), records.end(), [](const auto& r) { return r.name == "text-512x384"; });
            Check(record != records.end(), "Scaled preview fixture missing");
            auto provider = Provider(get, mcoimg::kPreviewImage);
            auto probe = std::make_shared<Probe>(); ComPtr<Stream> source; source.Attach(new Stream(record->input, probe));
            Initialize(*provider.Get(), *source.Get(), parent.value, 512, 384);
            const auto child = Child(*provider.Get()); Ready(child);
            BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); info.bmiHeader.biWidth = 512;
            info.bmiHeader.biHeight = -384; info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
            void* pixels = nullptr;
            const auto bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
            Check(bitmap && pixels, "Cannot allocate scaled preview capture");
            const auto dc = CreateCompatibleDC(nullptr);
            if (!dc) { DeleteObject(bitmap); throw std::runtime_error("Cannot create scaled capture DC"); }
            const auto previous = SelectObject(dc, bitmap);
            SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT); GdiFlush();
            const bool detailed = scaled_reference::SubcellDetail(static_cast<const std::uint8_t*>(pixels), 512, 384);
            SelectObject(dc, previous); DeleteDC(dc); DeleteObject(bitmap);
            Check(provider->Unload() == S_OK, "Scaled preview did not unload");
            Check(detailed, "Preview still enlarges logical text pixels");
        }
#endif
        Wait([&] { return unload() == S_OK; }, "Preview tasks not released");
        Cancel(get, parent.value, unload);
        const auto gdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        for (unsigned i = 0; i < 8; ++i) { Errors(get, parent.value); Wait([&] { return unload() == S_OK; }, "Repeated preview leaked workers"); }
        Check(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) <= gdi && GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS) <= user,
              "Repeated preview leaked windows/GDI resources");
        std::cout << "Async preview, frozen pixels, host interfaces, resize/DPI, cancellation/reuse and cleanup passed; no registry changes\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize(); return result;
}
