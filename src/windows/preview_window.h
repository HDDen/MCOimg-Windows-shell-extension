#pragma once
#include "windows/preview_job.h"
#include <optional>

namespace mcoimg {
struct PreviewVisuals {
    std::optional<COLORREF> background, foreground;
    std::optional<LOGFONTW> font;
};
HRESULT CreatePreviewWindow(HWND parent, const RECT& rect, const std::shared_ptr<PreviewJob>& job,
                            const PreviewVisuals& visuals) noexcept;
void DestroyPreviewWindow(const std::shared_ptr<PreviewJob>& job) noexcept;
void UpdatePreviewVisuals(HWND window, const PreviewVisuals& visuals) noexcept;
bool ValidPreviewRect(const RECT& rect) noexcept;
}
