#include "windows/thumbnail_provider.h"
#include "windows/bitmap.h"
#include "windows/com_boundary.h"
#include "windows/image_loader.h"
#include "windows/module_state.h"
#include "rendering/scaling.h"
#include <propsys.h>
#include <wrl/client.h>
#include <atomic>
#include <optional>
#include <utility>
#include <algorithm>

namespace mcoimg {
namespace {
struct ExclusiveLock {
    SRWLOCK& value;
    explicit ExclusiveLock(SRWLOCK& lock) : value(lock) { AcquireSRWLockExclusive(&value); }
    ~ExclusiveLock() { ReleaseSRWLockExclusive(&value); }
};
class ThumbnailProvider final : public IThumbnailProvider, public IInitializeWithStream {
public:
    explicit ThumbnailProvider(InputKind kind) : kind_(kind) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) noexcept override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IThumbnailProvider)) *output = static_cast<IThumbnailProvider*>(this);
        else if (iid == __uuidof(IInitializeWithStream)) *output = static_cast<IInitializeWithStream*>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() noexcept override {
        const auto remaining = --references_;
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE Initialize(IStream* stream, DWORD mode) noexcept override {
        return ComBoundary([&]() -> HRESULT {
            ExclusiveLock lock(lock_);
            if (stream_) return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
            if (!stream) return E_POINTER;
            if ((mode & 3u) == STGM_WRITE || (mode & 3u) == 3u) return STG_E_ACCESSDENIED;
            stream_ = stream;
            return S_OK;
        });
    }
    HRESULT STDMETHODCALLTYPE GetThumbnail(UINT side, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept override {
        if (bitmap) *bitmap = nullptr;
        if (alpha) *alpha = WTSAT_UNKNOWN;
        if (!bitmap || !alpha) return E_POINTER;
        if (!side || side > kMaximumPreviewSide) return E_INVALIDARG;
        return ComBoundary([&]() -> HRESULT {
            ExclusiveLock lock(lock_);
            if (!stream_) return CO_E_NOTINITIALIZED;
            if (!image_) {
                auto decoded = LoadWindowsDisplayImage(*stream_.Get(), kind_, ShellModule());
                if (FAILED(decoded.status)) return decoded.status;
                image_ = std::move(decoded.image);
                display_ = std::move(decoded.display);
            }
            const auto fit = display_ ? FitDisplaySize({image_->width, image_->height}, {side, side}) :
                FitSize({image_->width, image_->height}, {side, side});
            if (display_ && (fit.width != image_->width || fit.height != image_->height))
                return CreateBgraBitmapExact(*display_, fit, bitmap, alpha);
            return CreateBgraBitmap(*image_, {side, side}, bitmap, alpha);
        });
    }
private:
    ~ThumbnailProvider() = default;
    ComObjectLifetime lifetime_;
    std::atomic<ULONG> references_{1};
    InputKind kind_;
    SRWLOCK lock_ = SRWLOCK_INIT;
    Microsoft::WRL::ComPtr<IStream> stream_;
    std::optional<Image> image_;
    std::shared_ptr<Image> display_;
};
}
HRESULT CreateThumbnailProvider(InputKind kind, REFIID iid, void** output) noexcept {
    if (!output) return E_POINTER;
    *output = nullptr;
    return ComBoundary([&]() -> HRESULT {
        auto* object = new (std::nothrow) ThumbnailProvider(kind);
        if (!object) return E_OUTOFMEMORY;
        const auto result = object->QueryInterface(iid, output);
        object->Release();
        return result;
    });
}
}
