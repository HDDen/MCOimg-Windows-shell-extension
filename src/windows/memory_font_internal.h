#pragma once
#include "windows/memory_font.h"
#include <dwrite_2.h>

namespace mcoimg {
struct NativeFont::State {
    Microsoft::WRL::ComPtr<IDWriteFactory> factory;
    Microsoft::WRL::ComPtr<IDWriteFactory2> factory2;
    Microsoft::WRL::ComPtr<IDWriteTextAnalyzer> analyzer;
    Microsoft::WRL::ComPtr<IDWriteFontFileLoader> loader;
    Microsoft::WRL::ComPtr<IDWriteFontFile> file;
    Microsoft::WRL::ComPtr<IDWriteFontFace> face;
    bool registered = false;
    ~State();
};
}
