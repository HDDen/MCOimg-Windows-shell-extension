#include "windows/thumbnail_provider.h"
#include "windows/preview_provider.h"
#include "windows/module_state.h"
#include "windows/shell_ids.h"
#include "windows/com_boundary.h"
#include <atomic>

namespace mcoimg {
namespace {
class ClassFactory final : public IClassFactory {
public:
    ClassFactory(InputKind kind, bool preview) : kind_(kind), preview_(preview) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) noexcept override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IClassFactory)) return E_NOINTERFACE;
        *output = static_cast<IClassFactory*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() noexcept override {
        const auto remaining = --references_;
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID iid, void** output) noexcept override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        return preview_ ? CreatePreviewProvider(kind_, iid, output) : CreateThumbnailProvider(kind_, iid, output);
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) noexcept override { return LockShellServer(lock); }
private:
    ~ClassFactory() = default;
    ComObjectLifetime lifetime_;
    std::atomic<ULONG> references_{1};
    InputKind kind_;
    bool preview_;
};
}
HRESULT ShellClassFactory(REFCLSID clsid, REFIID iid, void** output) noexcept {
    if (!output) return E_POINTER;
    *output = nullptr;
    if (clsid != kThumbnailBin && clsid != kThumbnailImage && clsid != kPreviewBin && clsid != kPreviewImage)
        return CLASS_E_CLASSNOTAVAILABLE;
    return ComBoundary([&]() -> HRESULT {
        auto* factory = new (std::nothrow) ClassFactory(
            clsid == kThumbnailBin || clsid == kPreviewBin ? InputKind::bin : InputKind::image,
            clsid == kPreviewBin || clsid == kPreviewImage);
        if (!factory) return E_OUTOFMEMORY;
        const auto result = factory->QueryInterface(iid, output);
        factory->Release();
        return result;
    });
}
}
