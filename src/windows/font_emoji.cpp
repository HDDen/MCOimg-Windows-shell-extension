#include "windows/font_emoji.h"
#include "windows/memory_font_internal.h"
#include "windows/font_line_internal.h"
#include "windows/font_text_input.h"
#include "decoder/bit_reader.h"
#include <d2d1.h>
#include <wincodec.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <new>
#include <utility>

namespace mcoimg {
namespace {
using Microsoft::WRL::ComPtr;
constexpr std::uint32_t kCollectionKey = 0x454f434d;
void Check(HRESULT hr, const char* message) { if (FAILED(hr)) throw DecodeError(message); }
class Enumerator final : public IDWriteFontFileEnumerator {
public:
    explicit Enumerator(IDWriteFontFile* file) : file_(file) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWriteFontFileEnumerator)) return E_NOINTERFACE;
        *output = static_cast<IDWriteFontFileEnumerator*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { const auto n = --refs_; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE MoveNext(BOOL* current) override {
        if (!current) return E_POINTER;
        *current = next_++ == 0; current_ = *current != FALSE; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentFontFile(IDWriteFontFile** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        return current_ ? file_.CopyTo(output) : E_FAIL;
    }
private:
    std::atomic<ULONG> refs_{1};
    ComPtr<IDWriteFontFile> file_;
    unsigned next_ = 0;
    bool current_ = false;
};
class CollectionLoader final : public IDWriteFontCollectionLoader {
public:
    explicit CollectionLoader(IDWriteFontFile* file) : file_(file) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWriteFontCollectionLoader)) return E_NOINTERFACE;
        *output = static_cast<IDWriteFontCollectionLoader*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { const auto n = --refs_; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE CreateEnumeratorFromKey(IDWriteFactory*, const void* key, UINT32 size,
                                                       IDWriteFontFileEnumerator** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (!key || size != sizeof(kCollectionKey) || std::memcmp(key, &kCollectionKey, size)) return E_INVALIDARG;
        auto* result = new (std::nothrow) Enumerator(file_.Get());
        if (!result) return E_OUTOFMEMORY;
        *output = result; return S_OK;
    }
private:
    std::atomic<ULONG> refs_{1};
    ComPtr<IDWriteFontFile> file_;
};
class GlyphCounter final : public IDWriteTextRenderer {
public:
    explicit GlyphCounter(std::size_t limit) : limit_(limit) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWritePixelSnapping) && iid != __uuidof(IDWriteTextRenderer)) return E_NOINTERFACE;
        *output = static_cast<IDWriteTextRenderer*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { const auto n = --refs_; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* value) override { if (!value) return E_POINTER; *value = TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* value) override {
        if (!value) return E_POINTER; *value = {1, 0, 0, 1, 0, 0}; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* value) override { if (!value) return E_POINTER; *value = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT, FLOAT, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* run,
                                           const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override {
        if (!run || run->glyphCount > limit_ - count) return E_INVALIDARG;
        for (UINT32 i = 0; i < run->glyphCount; ++i) if (!run->glyphIndices[i]) return DWRITE_E_NOFONT;
        count += run->glyphCount; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return E_NOTIMPL; }
    std::size_t count = 0;
private:
    std::atomic<ULONG> refs_{1};
    std::size_t limit_;
};
}
struct EmojiTextPlan::State {
    ComPtr<IDWriteFactory> factory;
    ComPtr<CollectionLoader> loader;
    ComPtr<IDWriteFontCollection> collection;
    ComPtr<IDWriteTextLayout> layout;
    TextSceneLayer layer;
    Size canvas{};
    font_detail::TextWork work{};
    int left = 0, top = 0, right = 0, bottom = 0;
    bool registered = false;
    float paragraph_height = 0;
    ~State() {
        layout.Reset(); collection.Reset();
        if (registered) factory->UnregisterFontCollectionLoader(loader.Get());
    }
};
bool ContainsEmojiText(const std::u16string& text) {
    for (const auto c : text)
        if ((c >= 0xd83c && c <= 0xd83e) || (c >= 0x2600 && c <= 0x27bf) || c == 0xfe0f || c == 0x20e3) return true;
    return false;
}
EmojiTextPlan::EmojiTextPlan(std::unique_ptr<State> state) : state_(std::move(state)) {}
EmojiTextPlan::~EmojiTextPlan() = default;
font_detail::TextWork EmojiTextPlan::Work() const { return state_->work; }
std::unique_ptr<EmojiTextPlan> EmojiTextPlan::Prepare(const NativeFont& font, const TextSceneLayer& layer,
                                                   Size canvas, TextParagraphLimits limits) {
    const auto width = font_detail::ValidateCanvas(canvas, layer.origin_x, layer.origin_y, limits.painting, layer.layout);
    if (layer.text.size() > 4096 || layer.font_size < 1 || layer.font_size > 256 ||
        limits.glyphs > kNativeGlyphLimit || limits.lines > kTextParagraphLines || !limits.lines || !limits.glyphs)
        throw DecodeError("Invalid emoji paragraph budget");
    auto state = std::make_unique<State>();
    state->factory = font.state_->factory;
    state->layer = layer; state->canvas = canvas;
    state->loader.Attach(new CollectionLoader(font.state_->file.Get()));
    Check(state->factory->RegisterFontCollectionLoader(state->loader.Get()), "Cannot register emoji layout collection");
    state->registered = true;
    Check(state->factory->CreateCustomFontCollection(state->loader.Get(), &kCollectionKey, sizeof(kCollectionKey),
          state->collection.GetAddressOf()), "Cannot create private emoji layout collection");
    if (state->collection->GetFontFamilyCount() != 1) throw DecodeError("Invalid private emoji layout family");
    ComPtr<IDWriteFontFamily> family; ComPtr<IDWriteLocalizedStrings> names;
    Check(state->collection->GetFontFamily(0, family.GetAddressOf()), "Cannot obtain private layout family");
    Check(family->GetFamilyNames(names.GetAddressOf()), "Cannot obtain private layout family name");
    UINT32 length = 0;
    Check(names->GetStringLength(0, &length), "Cannot read private family name length");
    if (length > 256) throw DecodeError("Private family name exceeds budget");
    std::wstring name(length + 1, L'\0');
    Check(names->GetString(0, name.data(), length + 1), "Cannot read private family name");
    ComPtr<IDWriteTextFormat> format;
    Check(state->factory->CreateTextFormat(name.c_str(), state->collection.Get(), DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(layer.font_size), L"en-us",
        format.GetAddressOf()), "Cannot create emoji text format");
    ComPtr<IDWriteTextFormat1> format1; ComPtr<IDWriteFontFallback> fallback;
    Check(format.As(&format1), "Emoji text format interface unavailable");
    Check(font.state_->factory2->GetSystemFontFallback(fallback.GetAddressOf()), "System emoji fallback unavailable");
    Check(format1->SetFontFallback(fallback.Get()), "Cannot set system emoji fallback");
    const auto strut = font.TextStrut(layer.font_size);
    Check(format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, static_cast<float>(strut.line_height), strut.paint_baseline),
          "Cannot set emoji line spacing");
    Check(format->SetTextAlignment(layer.layout.align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER :
                                  layer.layout.align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING),
          "Cannot set emoji text alignment");
    const auto text = font_detail::NormalizeParagraphInput(layer.text);
    const std::wstring wide(text.begin(), text.end());
    Check(state->factory->CreateTextLayout(wide.data(), static_cast<UINT32>(wide.size()), format.Get(),
          static_cast<float>(width), static_cast<float>(limits.lines * strut.line_height), state->layout.GetAddressOf()),
          "Cannot create emoji paragraph");
    UINT32 lines = 0;
    const auto queried = state->layout->GetLineMetrics(nullptr, 0, &lines);
    if (queried != HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)) Check(queried, "Cannot count emoji paragraph lines");
    if (lines > limits.lines) throw DecodeError("Emoji paragraph line budget exceeded");
    ComPtr<GlyphCounter> counter; counter.Attach(new GlyphCounter(limits.glyphs));
    Check(state->layout->Draw(nullptr, counter.Get(), 0, 0), "Emoji glyphs unavailable or budget exceeded");
    state->work.glyphs = counter->count; state->work.lines = lines;
    DWRITE_TEXT_METRICS metrics{};
    Check(state->layout->GetMetrics(&metrics), "Cannot read emoji paragraph metrics");
    if (!std::isfinite(metrics.height) || metrics.height < 0 || metrics.height > 32768) throw DecodeError("Invalid emoji paragraph height");
    state->paragraph_height = metrics.height;
    state->left = std::clamp(layer.origin_x + 1, 0, static_cast<int>(canvas.width));
    state->right = std::clamp(layer.origin_x + 1 + static_cast<int>(width), 0, static_cast<int>(canvas.width));
    state->top = std::clamp(layer.origin_y + 1, 0, static_cast<int>(canvas.height));
    state->bottom = std::clamp(layer.origin_y + 1 + static_cast<int>(std::ceil(metrics.height)), 0, static_cast<int>(canvas.height));
    state->work.panels = layer.paint.fill ? static_cast<std::size_t>(state->right - state->left) * (state->bottom - state->top) : 0;
    if (state->work.panels > limits.panel_pixels) throw DecodeError("Emoji panel budget exceeded");
    return std::unique_ptr<EmojiTextPlan>(new EmojiTextPlan(std::move(state)));
}
void EmojiTextPlan::Draw(ID2D1RenderTarget* target) {
    if (!target) throw DecodeError("Missing display text target");
    const auto& s = *state_;
    const float x = static_cast<float>(s.layer.origin_x) + 0.5f;
    const float y = static_cast<float>(s.layer.origin_y) + 0.5f;
    ComPtr<ID2D1SolidColorBrush> brush;
    const auto color = [](std::uint32_t argb) { return D2D1::ColorF(float((argb >> 16) & 255) / 255,
        float((argb >> 8) & 255) / 255, float(argb & 255) / 255, float(argb >> 24) / 255); };
    if (s.layer.paint.fill) {
        Check(target->CreateSolidColorBrush(color(*s.layer.paint.fill), brush.GetAddressOf()), "Cannot create display text fill");
        const auto width = s.layer.layout.width.value_or(static_cast<unsigned>(std::clamp(
            static_cast<int>(s.canvas.width) - s.layer.origin_x, 1, static_cast<int>(s.canvas.width))));
        target->FillRectangle(D2D1::RectF(x, y, x + width, y + s.paragraph_height), brush.Get());
    }
    if (s.layer.paint.text) {
        brush.Reset();
        Check(target->CreateSolidColorBrush(color(s.layer.paint.color), brush.GetAddressOf()), "Cannot create display text brush");
        target->DrawTextLayout(D2D1::Point2F(x, y), s.layout.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    }
}
void EmojiTextPlan::Paint(Image& image, std::size_t& masks, std::size_t mask_limit) {
    const auto& s = *state_;
    const auto area = static_cast<std::size_t>(s.canvas.width) * s.canvas.height;
    if (image.width != s.canvas.width || image.height != s.canvas.height || image.rgba.size() != area * 4)
        throw DecodeError("Invalid emoji destination");
    if (s.layer.paint.fill) for (int y = s.top; y < s.bottom; ++y) for (int x = s.left; x < s.right; ++x) {
        const auto p = (static_cast<std::size_t>(y) * image.width + x) * 4;
        const auto color = *s.layer.paint.fill;
        image.rgba[p] = static_cast<std::uint8_t>(color >> 16); image.rgba[p + 1] = static_cast<std::uint8_t>(color >> 8);
        image.rgba[p + 2] = static_cast<std::uint8_t>(color); image.rgba[p + 3] = 255;
    }
    if (!s.layer.paint.text) return;
    if (masks > mask_limit || area > mask_limit - masks) throw DecodeError("Emoji mask pixel budget exceeded");
    ComPtr<IWICImagingFactory> wic; ComPtr<IWICBitmap> bitmap;
    Check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.GetAddressOf())),
          "Cannot create emoji bitmap factory");
    Check(wic->CreateBitmap(s.canvas.width, s.canvas.height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
          bitmap.GetAddressOf()), "Cannot allocate emoji bitmap");
    ComPtr<ID2D1Factory> d2d; ComPtr<ID2D1RenderTarget> target; ComPtr<ID2D1SolidColorBrush> brush;
    Check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf()), "Cannot create software emoji renderer");
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    Check(d2d->CreateWicBitmapRenderTarget(bitmap.Get(), properties, target.GetAddressOf()), "Cannot create emoji render target");
    const auto color = s.layer.paint.color;
    Check(target->CreateSolidColorBrush(D2D1::ColorF(float((color >> 16) & 255) / 255, float((color >> 8) & 255) / 255,
        float(color & 255) / 255, 1), brush.GetAddressOf()), "Cannot create emoji glyph brush");
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->BeginDraw(); target->Clear(D2D1::ColorF(0, 0.f));
    target->DrawTextLayout(D2D1::Point2F(static_cast<float>(s.layer.origin_x) + 0.5f, static_cast<float>(s.layer.origin_y) + 0.5f),
                          s.layout.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    Check(target->EndDraw(), "Cannot draw color emoji paragraph");
    std::vector<std::uint8_t> bgra(area * 4);
    Check(bitmap->CopyPixels(nullptr, s.canvas.width * 4, static_cast<UINT>(bgra.size()), bgra.data()), "Cannot read emoji pixels");
    masks += area;
    for (std::size_t p = 0; p < bgra.size(); p += 4) {
        const auto alpha = bgra[p + 3];
        if (!alpha) continue;
        for (unsigned c = 0; c < 3; ++c)
            image.rgba[p + c] = static_cast<std::uint8_t>(std::min(255u, unsigned(bgra[p + 2 - c]) +
                (unsigned(image.rgba[p + c]) * (255 - alpha) + 127) / 255));
        image.rgba[p + 3] = static_cast<std::uint8_t>(alpha + (unsigned(image.rgba[p + 3]) * (255 - alpha) + 127) / 255);
    }
}
}
