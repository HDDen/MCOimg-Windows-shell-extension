#include "windows/preview_window.h"
#include "windows/bitmap.h"
#include "windows/com_boundary.h"
#include "windows/module_state.h"
#include "rendering/scaling.h"
#include <commctrl.h>
#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

namespace mcoimg {
namespace {
constexpr UINT_PTR kSubclass = 1;
struct Context {
    ComObjectLifetime lifetime;
    std::shared_ptr<PreviewJob> job;
    PreviewVisuals visuals;
    HRESULT status = E_PENDING;
    Image image;
    std::shared_ptr<Image> display;
    HBITMAP bitmap = nullptr;
    HFONT font = nullptr;
    Size bitmap_size{};
    COLORREF bitmap_background = CLR_INVALID;
    ~Context() { Clear(); }
    void Clear() {
        if (bitmap) DeleteObject(bitmap);
        if (font) DeleteObject(font);
        bitmap = nullptr; font = nullptr;
    }
};
struct WindowSlot { std::shared_ptr<Context> context; };
UINT WindowDpi(HWND window) {
    using Function = UINT (WINAPI*)(HWND);
    const auto address = GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (!address) return 96;
    Function function;
    static_assert(sizeof(function) == sizeof(address));
    std::memcpy(&function, &address, sizeof(function));
    const auto dpi = function(window);
    return dpi ? dpi : 96;
}
void Label(HWND window, HDC dc, RECT rect, Context& context, const wchar_t* text, COLORREF foreground) {
    if (!context.font) {
        LOGFONTW font{};
        if (context.visuals.font) font = *context.visuals.font;
        else {
            GetObjectW(GetStockObject(DEFAULT_GUI_FONT), static_cast<int>(sizeof(font)), &font);
            font.lfHeight = -MulDiv(12, static_cast<int>(std::min(WindowDpi(window), 768u)), 96);
        }
        context.font = CreateFontIndirectW(&font);
    }
    const auto previous = context.font ? SelectObject(dc, context.font) : nullptr;
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, foreground);
    DrawTextW(dc, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (previous && previous != HGDI_ERROR) SelectObject(dc, previous);
}
HRESULT Paint(HWND window, HDC dc, Context& context) {
    RECT rect{}; GetClientRect(window, &rect);
    const auto background = context.visuals.background.value_or(GetSysColor(COLOR_WINDOW));
    SetDCBrushColor(dc, background);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    if (rect.right <= 0 || rect.bottom <= 0) return S_OK;
    if (context.status == E_PENDING || FAILED(context.status)) {
        Label(window, dc, rect, context, context.status == E_PENDING ? L"Loading preview..." : L"Preview unavailable",
              context.visuals.foreground.value_or(GetSysColor(COLOR_WINDOWTEXT)));
        return S_OK;
    }
    const Size bounds{std::min(static_cast<unsigned>(rect.right), kMaximumPreviewSide),
                      std::min(static_cast<unsigned>(rect.bottom), kMaximumPreviewSide)};
    const Size source{context.image.width, context.image.height};
    const auto fit = context.display ? FitDisplaySize(source, bounds) : FitSize(source, bounds);
    const bool enlarged = fit.width >= source.width && fit.height >= source.height;
    const bool display = context.display && (fit.width != source.width || fit.height != source.height);
    const bool stretch_display = display && fit.width >= context.display->width && fit.height >= context.display->height;
    const auto bitmap_size = stretch_display ? Size{context.display->width, context.display->height} : display ? fit : enlarged ? source : fit;
    if (!context.bitmap || context.bitmap_size.width != bitmap_size.width || context.bitmap_size.height != bitmap_size.height ||
        context.bitmap_background != background) {
        auto flat = display ? *context.display : context.image;
        const unsigned channels[]{GetRValue(background), GetGValue(background), GetBValue(background)};
        for (std::size_t p = 0; p < flat.rgba.size(); p += 4) {
            const unsigned alpha = flat.rgba[p + 3];
            for (unsigned c = 0; c < 3; ++c)
                flat.rgba[p + c] = static_cast<std::uint8_t>((flat.rgba[p + c] * alpha + channels[c] * (255 - alpha) + 127) / 255);
            flat.rgba[p + 3] = 255;
        }
        HBITMAP next = nullptr; WTS_ALPHATYPE alpha;
        const auto status = display ? CreateBgraBitmapExact(flat, bitmap_size, &next, &alpha) :
            CreateBgraBitmap(flat, enlarged ? source : bounds, &next, &alpha);
        if (FAILED(status)) return status;
        if (context.bitmap) DeleteObject(context.bitmap);
        context.bitmap = next; context.bitmap_size = bitmap_size; context.bitmap_background = background;
    }
    const auto source_dc = CreateCompatibleDC(dc);
    if (!source_dc) return E_OUTOFMEMORY;
    const auto previous = SelectObject(source_dc, context.bitmap);
    if (!previous || previous == HGDI_ERROR) { DeleteDC(source_dc); return E_FAIL; }
    const auto mode = SetStretchBltMode(dc, COLORONCOLOR);
    const auto drawn = StretchBlt(dc, (rect.right - static_cast<int>(fit.width)) / 2, (rect.bottom - static_cast<int>(fit.height)) / 2,
        static_cast<int>(fit.width), static_cast<int>(fit.height), source_dc, 0, 0,
        static_cast<int>(bitmap_size.width), static_cast<int>(bitmap_size.height), SRCCOPY);
    if (mode) SetStretchBltMode(dc, mode);
    SelectObject(source_dc, previous); DeleteDC(source_dc);
    return drawn ? S_OK : E_FAIL;
}
LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR data) noexcept {
    auto* slot = reinterpret_cast<WindowSlot*>(data);
    const auto context = slot->context; // Survives host reentry that destroys this HWND.
    if (message == WM_NCDESTROY) {
        context->job->window = nullptr;
        CancelPreviewJob(context->job);
        RemoveWindowSubclass(window, WindowProc, kSubclass);
        const auto result = DefSubclassProc(window, message, wparam, lparam);
        delete slot;
        return result;
    }
    if (message == kPreviewReady) {
        if (wparam != context->job->ticket || context->job->cancelled) return 0;
        ComBoundary([&] {
            ReleasePreviewPacket(context->job);
            if (context->job->cancelled || context->job->window != window) return S_OK;
            {
                std::lock_guard<std::mutex> lock(context->job->mutex);
                context->status = context->job->status;
                context->image = std::move(context->job->image);
                context->display = std::move(context->job->display);
            }
            context->Clear();
            SetWindowTextW(window, SUCCEEDED(context->status) ? L"MCOimg preview" : L"Preview unavailable");
            InvalidateRect(window, nullptr, FALSE);
            return S_OK;
        });
        return 0;
    }
    if (message == WM_PAINT) {
        PAINTSTRUCT paint{}; const auto dc = BeginPaint(window, &paint);
        if (dc) ComBoundary([&] { return Paint(window, dc, *context); });
        EndPaint(window, &paint); return 0;
    }
    if (message == WM_PRINTCLIENT) {
        if (wparam) ComBoundary([&] { return Paint(window, reinterpret_cast<HDC>(wparam), *context); });
        return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_SIZE || message == WM_SYSCOLORCHANGE || message == WM_DPICHANGED || message == WM_DPICHANGED_AFTERPARENT) {
        if (message != WM_SIZE) context->Clear();
        InvalidateRect(window, nullptr, FALSE);
    }
    return DefSubclassProc(window, message, wparam, lparam);
}
}
bool ValidPreviewRect(const RECT& rect) noexcept {
    const auto width = static_cast<std::int64_t>(rect.right) - rect.left;
    const auto height = static_cast<std::int64_t>(rect.bottom) - rect.top;
    return width >= 0 && height >= 0 && width <= (std::numeric_limits<int>::max)() && height <= (std::numeric_limits<int>::max)();
}
HRESULT CreatePreviewWindow(HWND parent, const RECT& rect, const std::shared_ptr<PreviewJob>& job,
                            const PreviewVisuals& visuals) noexcept {
    return ComBoundary([&]() -> HRESULT {
        auto slot = std::make_unique<WindowSlot>();
        slot->context = std::make_shared<Context>(); slot->context->job = job; slot->context->visuals = visuals;
        const auto window = CreateWindowExW(0, L"STATIC", L"Loading preview...", WS_CHILD | WS_VISIBLE | WS_TABSTOP | SS_NOTIFY,
            rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, parent, nullptr, ShellModule(), nullptr);
        if (!window) { const auto error = GetLastError(); return error ? HRESULT_FROM_WIN32(error) : E_FAIL; }
        if (!SetWindowSubclass(window, WindowProc, kSubclass, reinterpret_cast<DWORD_PTR>(slot.get()))) {
            DestroyWindow(window); return E_FAIL;
        }
        job->window = window;
        slot.release();
        return S_OK;
    });
}
void DestroyPreviewWindow(const std::shared_ptr<PreviewJob>& job) noexcept {
    if (!job) return;
    CancelPreviewJob(job);
    const auto window = job->window.load();
    if (window) DestroyWindow(window);
}
void UpdatePreviewVisuals(HWND window, const PreviewVisuals& visuals) noexcept {
    DWORD_PTR data = 0;
    if (window && GetWindowSubclass(window, WindowProc, kSubclass, &data)) {
        const auto context = reinterpret_cast<WindowSlot*>(data)->context;
        context->visuals = visuals; context->Clear(); InvalidateRect(window, nullptr, FALSE);
    }
}
}
