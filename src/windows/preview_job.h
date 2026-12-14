#pragma once
#include "windows/image_loader.h"
#include <wrl/client.h>
#include <atomic>
#include <memory>
#include <mutex>

namespace mcoimg {
constexpr UINT kPreviewReady = WM_APP + 0x341;
struct PreviewJob {
    PreviewJob();
    std::mutex mutex;
    Microsoft::WRL::ComPtr<IStream> packet;
    std::atomic<bool> cancelled{false};
    std::atomic<HWND> window{nullptr};
    const UINT_PTR ticket;
    HRESULT status = E_PENDING;
    Image image;
    std::shared_ptr<Image> display;
};
HRESULT StartPreviewJob(IStream& stream, InputKind kind, const std::shared_ptr<PreviewJob>& job) noexcept;
// Called on the initializing apartment, never waits for a running decoder.
void ReleasePreviewPacket(const std::shared_ptr<PreviewJob>& job) noexcept;
void CancelPreviewJob(const std::shared_ptr<PreviewJob>& job) noexcept;
}
