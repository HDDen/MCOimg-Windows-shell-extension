#include "windows/preview_job.h"
#include "windows/com_boundary.h"
#include "windows/istream_source.h"
#include "windows/module_state.h"
#include <objbase.h>
#include <utility>

namespace mcoimg {
namespace {
std::atomic<UINT_PTR> tickets{1};
struct Task {
    ComObjectLifetime lifetime;
    std::shared_ptr<PreviewJob> job;
    InputKind kind;
    HMODULE pin = nullptr;
};
class Source final : public ByteStream {
public:
    Source(IStream& stream, const std::atomic<bool>& cancelled) : source_(stream), cancelled_(cancelled) {}
    bool Size(std::uint64_t& size) override { return !cancelled_ && source_.Size(size); }
    bool Rewind() override { return !cancelled_ && source_.Rewind(); }
    bool Read(std::uint8_t* output, std::size_t capacity, std::size_t& received) override {
        received = 0;
        return !cancelled_ && source_.Read(output, capacity, received);
    }
private:
    IStreamSource source_;
    const std::atomic<bool>& cancelled_;
};
void Complete(const std::shared_ptr<PreviewJob>& job, ShellImageResult result) {
    if (job->cancelled) return;
    {
        std::lock_guard<std::mutex> lock(job->mutex);
        if (job->cancelled) return;
        job->status = result.status;
        job->image = std::move(result.image);
        job->display = std::move(result.display);
    }
    const auto window = job->window.load();
    if (window) PostMessageW(window, kPreviewReady, job->ticket, 0);
}
void CALLBACK Work(PTP_CALLBACK_INSTANCE callback, void* context) noexcept {
    std::unique_ptr<Task> task(static_cast<Task*>(context));
    // The threadpool drops the real loader reference only after returning from
    // this callback, including CRT cleanup; object counts alone are insufficient.
    FreeLibraryWhenCallbackReturns(callback, task->pin);
    CallbackMayRunLong(callback);
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) {
        ComBoundary([&] { Complete(task->job, {initialized, {}}); return S_OK; });
        return; // The originating apartment releases the still-owned packet.
    }
    const auto completed = ComBoundary([&]() -> HRESULT {
        Microsoft::WRL::ComPtr<IStream> packet;
        {
            std::lock_guard<std::mutex> lock(task->job->mutex);
            packet = std::move(task->job->packet);
        }
        if (!packet) return S_OK;
        Microsoft::WRL::ComPtr<IStream> stream;
        const auto status = CoGetInterfaceAndReleaseStream(packet.Detach(), __uuidof(IStream),
                                                          reinterpret_cast<void**>(stream.GetAddressOf()));
        if (FAILED(status)) { Complete(task->job, {status, {}}); return S_OK; }
        if (!task->job->cancelled) {
            Source source(*stream.Get(), task->job->cancelled);
            Complete(task->job, LoadWindowsDisplayImage(source, task->kind, ShellModule()));
        }
        return S_OK;
    });
    if (FAILED(completed)) ComBoundary([&] { Complete(task->job, {completed, {}}); return S_OK; });
    CoUninitialize();
}
}
PreviewJob::PreviewJob() : ticket(tickets.fetch_add(1)) {}
void ReleasePreviewPacket(const std::shared_ptr<PreviewJob>& job) noexcept {
    if (!job) return;
    ComBoundary([&] {
        Microsoft::WRL::ComPtr<IStream> packet;
        {
            std::lock_guard<std::mutex> lock(job->mutex);
            packet = std::move(job->packet);
        }
        if (packet) CoReleaseMarshalData(packet.Get());
        return S_OK;
    });
}
void CancelPreviewJob(const std::shared_ptr<PreviewJob>& job) noexcept {
    if (!job) return;
    job->cancelled = true;
    ReleasePreviewPacket(job);
}
HRESULT StartPreviewJob(IStream& stream, InputKind kind, const std::shared_ptr<PreviewJob>& job) noexcept {
    return ComBoundary([&]() -> HRESULT {
        Microsoft::WRL::ComPtr<IStream> packet;
        const auto status = CoMarshalInterThreadInterfaceInStream(__uuidof(IStream), &stream, &packet);
        if (FAILED(status)) return status;
        {
            std::lock_guard<std::mutex> lock(job->mutex);
            job->packet = std::move(packet);
        }
        auto task = std::make_unique<Task>();
        task->job = job; task->kind = kind;
        // Use the module's actual path-free identity, not a filename search.
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&tickets), &task->pin)) {
            const auto error = GetLastError(); return error ? HRESULT_FROM_WIN32(error) : E_FAIL;
        }
        if (!TrySubmitThreadpoolCallback(Work, task.get(), nullptr)) {
            const auto error = GetLastError();
            FreeLibrary(task->pin); task->pin = nullptr;
            return error ? HRESULT_FROM_WIN32(error) : E_FAIL;
        }
        task.release();
        return S_OK;
    });
}
}
