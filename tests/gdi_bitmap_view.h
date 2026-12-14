#pragma once
#include <windows.h>
#include <stdexcept>

namespace bitmap_test {
// Observe logical coordinates through GDI, independently of raw storage rows.
// GetObject normalizes the reported DIBSECTION height sign (Microsoft Q186586).
class View {
public:
    explicit View(HBITMAP bitmap) {
        dc_ = CreateCompatibleDC(nullptr);
        if (!dc_) throw std::runtime_error("Cannot create bitmap test DC");
        previous_ = SelectObject(dc_, bitmap);
        if (!previous_ || previous_ == HGDI_ERROR) {
            DeleteDC(dc_); dc_ = nullptr;
            throw std::runtime_error("Cannot select bitmap into test DC");
        }
    }
    ~View() { if (dc_) { SelectObject(dc_, previous_); DeleteDC(dc_); } }
    View(const View&) = delete;
    View& operator=(const View&) = delete;
    COLORREF Pixel(int x, int y) const {
        const auto color = GetPixel(dc_, x, y);
        if (color == CLR_INVALID) throw std::runtime_error("Cannot read logical bitmap pixel");
        return color;
    }
private:
    HDC dc_ = nullptr;
    HGDIOBJ previous_ = nullptr;
};
}
