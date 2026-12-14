#pragma once
#include "decoder/image_decoder.h"
#include <windows.h>
#include <objidl.h>
#include <memory>

namespace mcoimg {
using FontBytesLoader = std::function<std::vector<std::uint8_t>()>;
struct ShellImageResult {
    HRESULT status = E_FAIL;
    Image image; // Empty on every failure, straight RGBA on success.
    std::shared_ptr<Image> display = {}; // Optional v4 composition, at most 512 per side.
};
// Exception containment for future COM entry points. Font acquisition is lazy:
// v3, non-text v4 and invalid/oversize input never invoke the font loader.
ShellImageResult DecodeWindowsImage(const std::vector<std::uint8_t>& input, InputKind kind,
                                   const FontBytesLoader& font_loader) noexcept;
ShellImageResult LoadWindowsImage(ByteStream& stream, InputKind kind,
                                 const FontBytesLoader& font_loader) noexcept;
// Production resource path. The module must remain loaded for this synchronous call.
ShellImageResult LoadWindowsImage(ByteStream& stream, InputKind kind, HMODULE module) noexcept;
ShellImageResult LoadWindowsImage(IStream& stream, InputKind kind, HMODULE module) noexcept;
ShellImageResult LoadWindowsDisplayImage(ByteStream& stream, InputKind kind, HMODULE module) noexcept;
ShellImageResult LoadWindowsDisplayImage(IStream& stream, InputKind kind, HMODULE module) noexcept;
}
