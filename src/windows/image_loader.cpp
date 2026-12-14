#include "windows/image_loader.h"
#include "windows/font_resource.h"
#include "windows/istream_source.h"
#include "windows/v4_text_renderer.h"
#include "windows/display_renderer.h"
#include <new>
#include <stdexcept>

namespace mcoimg {
namespace {
template<class Action> ShellImageResult Attempt(Action action) noexcept {
    try { return action(); }
    catch (const std::bad_alloc&) { return {E_OUTOFMEMORY, {}}; }
    catch (const ImageTooLarge&) { return {HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE), {}}; }
    catch (const UnknownImageFormat&) { return {WINCODEC_ERR_UNKNOWNIMAGEFORMAT, {}}; }
    catch (const UnsupportedDecode&) { return {WINCODEC_ERR_UNSUPPORTEDOPERATION, {}}; }
    catch (const DecodeError&) { return {WINCODEC_ERR_BADIMAGE, {}}; }
    catch (const std::invalid_argument&) { return {E_INVALIDARG, {}}; }
    catch (const std::exception&) { return {E_FAIL, {}}; }
    catch (...) { return {E_UNEXPECTED, {}}; }
}
bool ContainsText(const std::vector<V4Figure>& figures) {
    for (const auto& figure : figures)
        if (figure.kind == V4FigureKind::text || ContainsText(figure.children)) return true;
    return false;
}
HRESULT InputStatus(InputError error) {
    switch (error) {
    case InputError::none: return S_OK;
    case InputError::empty: return WINCODEC_ERR_BADIMAGE;
    case InputError::too_large: return HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
    case InputError::size_unavailable: return STG_E_INVALIDFUNCTION;
    case InputError::seek_failed: return STG_E_SEEKERROR;
    case InputError::truncated: return HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);
    case InputError::size_changed: return HRESULT_FROM_WIN32(ERROR_FILE_INVALID);
    case InputError::read_failed: case InputError::invalid_read: return STG_E_READFAULT;
    }
    return E_UNEXPECTED;
}
Image Decode(const std::vector<std::uint8_t>& input, InputKind kind, const FontBytesLoader& font_loader,
             std::shared_ptr<Image>* display = nullptr) {
    return DecodeImage(input, kind, [&](const V4Document& document) {
        std::unique_ptr<NativeFont> font;
        if (ContainsText(document.figures)) {
            if (!font_loader) throw UnsupportedDecode("Text font provider unavailable");
            font = std::make_unique<NativeFont>(font_loader());
        }
        auto image = font ? RenderV4WithText(document, *font) : RenderV4(document);
        if (display) *display = std::make_shared<Image>(RenderV4Display(document, font.get()));
        return image;
    });
}
}
ShellImageResult DecodeWindowsImage(const std::vector<std::uint8_t>& input, InputKind kind,
                                   const FontBytesLoader& font_loader) noexcept {
    return Attempt([&] { return ShellImageResult{S_OK, Decode(input, kind, font_loader)}; });
}
ShellImageResult LoadWindowsImage(ByteStream& stream, InputKind kind, const FontBytesLoader& font_loader) noexcept {
    return Attempt([&] {
        if (kind != InputKind::bin && kind != InputKind::image) return ShellImageResult{E_INVALIDARG, {}};
        const auto input = ReadBounded(stream, kind);
        if (input.error != InputError::none) return ShellImageResult{InputStatus(input.error), {}};
        return ShellImageResult{S_OK, Decode(input.bytes, kind, font_loader)};
    });
}
ShellImageResult LoadWindowsImage(ByteStream& stream, InputKind kind, HMODULE module) noexcept {
    return Attempt([&] {
        return LoadWindowsImage(stream, kind, FontBytesLoader([module] { return ReadEmbeddedFont(module); }));
    });
}
ShellImageResult LoadWindowsImage(IStream& stream, InputKind kind, HMODULE module) noexcept {
    IStreamSource source(stream);
    return LoadWindowsImage(source, kind, module);
}
ShellImageResult LoadWindowsDisplayImage(ByteStream& stream, InputKind kind, HMODULE module) noexcept {
    return Attempt([&] {
        if (kind != InputKind::bin && kind != InputKind::image) return ShellImageResult{E_INVALIDARG, {}};
        const auto input = ReadBounded(stream, kind);
        if (input.error != InputError::none) return ShellImageResult{InputStatus(input.error), {}};
        ShellImageResult result;
        result.image = Decode(input.bytes, kind, [module] { return ReadEmbeddedFont(module); }, &result.display);
        result.status = S_OK;
        return result;
    });
}
ShellImageResult LoadWindowsDisplayImage(IStream& stream, InputKind kind, HMODULE module) noexcept {
    IStreamSource source(stream);
    return LoadWindowsDisplayImage(source, kind, module);
}
}
