#include "windows/preview_provider.h"
#include "windows/preview_window.h"
#include "windows/module_state.h"
#include "windows/com_boundary.h"
#include <shobjidl.h>
#include <propsys.h>
#include <oleidl.h>
#include <ocidl.h>
#include <wrl/client.h>
#include <atomic>

namespace mcoimg {
namespace {
using Microsoft::WRL::ComPtr;
class PreviewProvider final : public IPreviewHandler, public IInitializeWithStream,
    public IObjectWithSite, public IOleWindow, public IPreviewHandlerVisuals {
public:
    explicit PreviewProvider(InputKind kind) : kind_(kind), thread_(GetCurrentThreadId()) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) noexcept override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IPreviewHandler)) *output = static_cast<IPreviewHandler*>(this);
        else if (iid == __uuidof(IInitializeWithStream)) *output = static_cast<IInitializeWithStream*>(this);
        else if (iid == __uuidof(IObjectWithSite)) *output = static_cast<IObjectWithSite*>(this);
        else if (iid == __uuidof(IOleWindow)) *output = static_cast<IOleWindow*>(this);
        else if (iid == __uuidof(IPreviewHandlerVisuals)) *output = static_cast<IPreviewHandlerVisuals*>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() noexcept override {
        const auto count = --references_; if (!count) delete this; return count;
    }
    HRESULT STDMETHODCALLTYPE Initialize(IStream* stream, DWORD mode) noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        if (stream_) return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
        if (!stream) return E_POINTER;
        if ((mode & 3u) == STGM_WRITE || (mode & 3u) == 3u) return STG_E_ACCESSDENIED;
        stream_ = stream; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetWindow(HWND parent, const RECT* rect) noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        if (!rect) return E_POINTER;
        if (!ValidPreviewRect(*rect)) return E_INVALIDARG;
        if (!parent || !IsWindow(parent)) return HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE);
        const auto child = Window();
        if (child) {
            SetLastError(ERROR_SUCCESS);
            if (!SetParent(child, parent) && GetLastError()) return HRESULT_FROM_WIN32(GetLastError());
            if (!MoveWindow(child, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, FALSE)) return E_FAIL;
        }
        parent_ = parent; rect_ = *rect; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetRect(const RECT* rect) noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        if (!rect) return E_POINTER;
        if (!ValidPreviewRect(*rect)) return E_INVALIDARG;
        const auto child = Window();
        if (child && !MoveWindow(child, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, FALSE)) return E_FAIL;
        rect_ = *rect; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DoPreview() noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        if (!stream_) return CO_E_NOTINITIALIZED;
        if (!parent_ || !IsWindow(parent_)) return HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE);
        if (Window()) return S_OK;
        const auto status = ComBoundary([&]() -> HRESULT {
            job_ = std::make_shared<PreviewJob>();
            const auto created = CreatePreviewWindow(parent_, rect_, job_, visuals_);
            if (FAILED(created)) return created;
            return StartPreviewJob(*stream_.Get(), kind_, job_);
        });
        if (FAILED(status)) { DestroyPreviewWindow(job_); job_.reset(); }
        return status;
    }
    HRESULT STDMETHODCALLTYPE Unload() noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        DestroyPreviewWindow(job_); job_.reset(); stream_.Reset(); parent_ = nullptr; rect_ = {};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        const auto child = Window(); if (!child) return E_FAIL;
        ::SetFocus(child); return ::GetFocus() == child ? S_OK : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE QueryFocus(HWND* window) noexcept override {
        if (!window) return E_POINTER;
        *window = nullptr;
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        *window = ::GetFocus(); return S_OK;
    }
    HRESULT STDMETHODCALLTYPE TranslateAccelerator(MSG* message) noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        if (!message) return E_POINTER;
        return frame_ ? frame_->TranslateAccelerator(message) : S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE GetWindow(HWND* window) noexcept override {
        if (!window) return E_POINTER;
        *window = nullptr;
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        *window = Window(); return *window ? S_OK : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE ContextSensitiveHelp(BOOL) noexcept override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        frame_.Reset(); site_ = site;
        if (site_) site_.As(&frame_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID iid, void** output) noexcept override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        return site_ ? site_->QueryInterface(iid, output) : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE SetBackgroundColor(COLORREF color) noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        visuals_.background = color & 0x00ffffff; UpdatePreviewVisuals(Window(), visuals_); return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetTextColor(COLORREF color) noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        visuals_.foreground = color & 0x00ffffff; UpdatePreviewVisuals(Window(), visuals_); return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFont(const LOGFONTW* font) noexcept override {
        if (!OnThread()) return RPC_E_WRONG_THREAD;
        if (!font) return E_POINTER;
        visuals_.font = *font;
        visuals_.font->lfFaceName[LF_FACESIZE - 1] = L'\0';
        UpdatePreviewVisuals(Window(), visuals_); return S_OK;
    }
private:
    ~PreviewProvider() { DestroyPreviewWindow(job_); }
    bool OnThread() const { return GetCurrentThreadId() == thread_; }
    HWND Window() const { return job_ ? job_->window.load() : nullptr; }
    ComObjectLifetime lifetime_;
    std::atomic<ULONG> references_{1};
    InputKind kind_;
    DWORD thread_;
    HWND parent_ = nullptr;
    RECT rect_{};
    ComPtr<IStream> stream_;
    ComPtr<IUnknown> site_;
    ComPtr<IPreviewHandlerFrame> frame_;
    PreviewVisuals visuals_;
    std::shared_ptr<PreviewJob> job_;
};
}
HRESULT CreatePreviewProvider(InputKind kind, REFIID iid, void** output) noexcept {
    if (!output) return E_POINTER;
    *output = nullptr;
    return ComBoundary([&]() -> HRESULT {
        auto* provider = new (std::nothrow) PreviewProvider(kind);
        if (!provider) return E_OUTOFMEMORY;
        const auto status = provider->QueryInterface(iid, output); provider->Release(); return status;
    });
}
}
