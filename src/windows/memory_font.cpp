#include "windows/memory_font.h"
#include "windows/memory_font_internal.h"
#include "decoder/bit_reader.h"
#include <atomic>
#include <cstring>
#include <utility>

// Windows headers may define the GDI A/W macro with the same method name.
#undef GetGlyphIndices

namespace mcoimg {
namespace {
using Microsoft::WRL::ComPtr;
constexpr std::uint32_t kResourceKey = 0x464f434d;
void Check(HRESULT result, const char* message) { if (FAILED(result)) throw DecodeError(message); }
void CheckBytes(std::size_t size, std::size_t limit) {
    if (limit > kFontResourceLimit || size == 0 || size > limit) throw DecodeError("Invalid font resource size/budget");
}
class MemoryStream final : public IDWriteFontFileStream {
public:
    explicit MemoryStream(std::shared_ptr<const std::vector<std::uint8_t>> bytes) : bytes_(std::move(bytes)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWriteFontFileStream)) return E_NOINTERFACE;
        *output = static_cast<IDWriteFontFileStream*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto remaining = --references_;
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE ReadFileFragment(const void** start, UINT64 offset, UINT64 size, void** context) override {
        if (start) *start = nullptr;
        if (context) *context = nullptr;
        if (!start || !context) return E_POINTER;
        if (offset > bytes_->size() || size > bytes_->size() - offset) return E_FAIL;
        *start = bytes_->data() + static_cast<std::size_t>(offset);
        return S_OK;
    }
    void STDMETHODCALLTYPE ReleaseFileFragment(void*) override {}
    HRESULT STDMETHODCALLTYPE GetFileSize(UINT64* size) override {
        if (!size) return E_POINTER;
        *size = bytes_->size(); return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLastWriteTime(UINT64* time) override {
        if (!time) return E_POINTER;
        *time = 0; return E_NOTIMPL;
    }
private:
    std::atomic<ULONG> references_{1};
    std::shared_ptr<const std::vector<std::uint8_t>> bytes_;
};
class FontLoader final : public IDWriteFontFileLoader {
public:
    explicit FontLoader(ComPtr<IDWriteFontFileStream> stream) : stream_(std::move(stream)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWriteFontFileLoader)) return E_NOINTERFACE;
        *output = static_cast<IDWriteFontFileLoader*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto remaining = --references_;
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE CreateStreamFromKey(const void* key, UINT32 size, IDWriteFontFileStream** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (!key || size != sizeof(kResourceKey) || std::memcmp(key, &kResourceKey, sizeof(kResourceKey)) != 0) return E_INVALIDARG;
        return stream_.CopyTo(output);
    }
private:
    std::atomic<ULONG> references_{1};
    ComPtr<IDWriteFontFileStream> stream_;
};
}
Microsoft::WRL::ComPtr<IDWriteFontFileStream> MakeFontStream(
    std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::size_t limit) {
    if (!bytes) throw DecodeError("Missing font resource");
    CheckBytes(bytes->size(), limit);
    ComPtr<IDWriteFontFileStream> result;
    result.Attach(new MemoryStream(std::move(bytes)));
    return result;
}
NativeFont::State::~State() {
    face.Reset(); file.Reset(); analyzer.Reset();
    if (registered) factory->UnregisterFontFileLoader(loader.Get());
    loader.Reset(); factory2.Reset(); factory.Reset();
}
NativeFont::NativeFont(std::vector<std::uint8_t> bytes, std::size_t limit) {
    CheckBytes(bytes.size(), limit);
    auto state = std::make_unique<State>();
    Check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(state->factory.GetAddressOf())), "Cannot create isolated font factory");
    Check(state->factory.As(&state->factory2), "DirectWrite grayscale factory unavailable");
    Check(state->factory->CreateTextAnalyzer(state->analyzer.GetAddressOf()), "Cannot create font text analyzer");
    auto stream = MakeFontStream(std::make_shared<const std::vector<std::uint8_t>>(std::move(bytes)), limit);
    state->loader.Attach(new FontLoader(std::move(stream)));
    Check(state->factory->RegisterFontFileLoader(state->loader.Get()), "Cannot register private font loader");
    state->registered = true;
    Check(state->factory->CreateCustomFontFileReference(&kResourceKey, sizeof(kResourceKey), state->loader.Get(),
                                                       state->file.GetAddressOf()), "Cannot reference font resource");
    BOOL supported = FALSE;
    DWRITE_FONT_FILE_TYPE file_type;
    DWRITE_FONT_FACE_TYPE face_type;
    UINT32 faces = 0;
    Check(state->file->Analyze(&supported, &file_type, &face_type, &faces), "Cannot analyze font resource");
    if (!supported || faces != 1 || face_type != DWRITE_FONT_FACE_TYPE_TRUETYPE)
        throw DecodeError("Unsupported font resource face");
    auto* file = state->file.Get();
    Check(state->factory->CreateFontFace(face_type, 1, &file, 0, DWRITE_FONT_SIMULATIONS_NONE,
                                         state->face.GetAddressOf()), "Cannot create private font face");
    state_ = std::move(state);
}
NativeFont::~NativeFont() = default;
NativeFontMetrics NativeFont::Metrics() const {
    DWRITE_FONT_METRICS metrics{};
    state_->face->GetMetrics(&metrics);
    return {metrics.designUnitsPerEm, metrics.ascent, metrics.descent, metrics.capHeight,
            state_->face->GetGlyphCount(), metrics.lineGap};
}
std::uint16_t NativeFont::GlyphFor(std::uint32_t scalar) const {
    if (scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff)) throw DecodeError("Invalid glyph Unicode scalar");
    const UINT32 code = scalar;
    UINT16 glyph = 0;
    Check(state_->face->GetGlyphIndices(&code, 1, &glyph), "Cannot map private font glyph");
    return glyph;
}
unsigned NativeFont::AdvanceFor(std::uint16_t glyph) const {
    if (glyph >= state_->face->GetGlyphCount()) throw DecodeError("Invalid font glyph index");
    const UINT16 index = glyph;
    DWRITE_GLYPH_METRICS metrics{};
    Check(state_->face->GetDesignGlyphMetrics(&index, 1, &metrics, FALSE), "Cannot measure private font glyph");
    return metrics.advanceWidth;
}
}
