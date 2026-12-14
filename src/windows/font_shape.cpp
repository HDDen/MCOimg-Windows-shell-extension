#include "windows/memory_font_internal.h"
#include "decoder/bit_reader.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace mcoimg {
namespace {
void Check(HRESULT result, const char* message) { if (FAILED(result)) throw DecodeError(message); }
// Script analysis only; no bidi shaping or system fallback.
class Analysis final : public IDWriteTextAnalysisSource, public IDWriteTextAnalysisSink {
public:
    explicit Analysis(const std::wstring& text) : scripts(text.size()), text_(text) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IDWriteTextAnalysisSource))
            *output = static_cast<IDWriteTextAnalysisSource*>(this);
        else if (iid == __uuidof(IDWriteTextAnalysisSink)) *output = static_cast<IDWriteTextAnalysisSink*>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto remaining = --references_; if (!remaining) delete this; return remaining;
    }
    HRESULT STDMETHODCALLTYPE GetTextAtPosition(UINT32 position, const WCHAR** text, UINT32* length) override {
        if (!text || !length) return E_POINTER;
        *text = nullptr; *length = 0;
        if (position > text_.size()) return E_INVALIDARG;
        if (position < text_.size()) {
            *text = text_.data() + position;
            *length = static_cast<UINT32>(text_.size()) - position;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetTextBeforePosition(UINT32 position, const WCHAR** text, UINT32* length) override {
        if (!text || !length) return E_POINTER;
        *text = nullptr; *length = 0;
        if (position > text_.size()) return E_INVALIDARG;
        if (position) { *text = text_.data(); *length = position; }
        return S_OK;
    }
    DWRITE_READING_DIRECTION STDMETHODCALLTYPE GetParagraphReadingDirection() override { return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT; }
    HRESULT STDMETHODCALLTYPE GetLocaleName(UINT32 position, UINT32* length, const WCHAR** name) override {
        if (!length || !name) return E_POINTER;
        *length = 0; *name = nullptr;
        if (position > text_.size()) return E_INVALIDARG;
        *length = static_cast<UINT32>(text_.size()) - position; *name = L"en-us"; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetNumberSubstitution(UINT32 position, UINT32* length, IDWriteNumberSubstitution** substitution) override {
        if (!length || !substitution) return E_POINTER;
        *length = 0; *substitution = nullptr;
        if (position > text_.size()) return E_INVALIDARG;
        *length = static_cast<UINT32>(text_.size()) - position; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetScriptAnalysis(UINT32 position, UINT32 length, const DWRITE_SCRIPT_ANALYSIS* value) override {
        if (!value || position > scripts.size() || length > scripts.size() - position) return E_INVALIDARG;
        std::fill(scripts.begin() + position, scripts.begin() + position + length, *value);
        received += length; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetLineBreakpoints(UINT32, UINT32, const DWRITE_LINE_BREAKPOINT*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetBidiLevel(UINT32, UINT32, UINT8, UINT8) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetNumberSubstitution(UINT32, UINT32, IDWriteNumberSubstitution*) override { return E_NOTIMPL; }
    std::vector<DWRITE_SCRIPT_ANALYSIS> scripts;
    std::size_t received = 0;
private:
    std::atomic<ULONG> references_{1};
    const std::wstring& text_;
};
}
NativeShapedRun NativeFont::ShapeLatin(const std::u16string& text, float font_size, std::size_t glyph_budget) const {
    if (!std::isfinite(font_size) || font_size < 1 || font_size > 256 || glyph_budget > kNativeGlyphLimit)
        throw DecodeError("Invalid shaping size/budget");
    if (text.size() > 4096) throw UnsupportedDecode("Single-run shaping text limit exceeded");
    for (const auto c : text)
        if (c < 0x20 || c > 0x7e) throw UnsupportedDecode("Single-run shaping requires printable ASCII");
    return ShapeLtr(text, font_size, glyph_budget);
}
NativeShapedRun NativeFont::ShapeLtr(const std::u16string& text, float font_size, std::size_t glyph_budget) const {
    if (!std::isfinite(font_size) || font_size < 1 || font_size > 256 || glyph_budget > kNativeGlyphLimit)
        throw DecodeError("Invalid shaping size/budget");
    if (text.size() > 4096) throw UnsupportedDecode("LTR shaping text limit exceeded");
    for (const auto c : text) {
        const bool allowed = c == 0 || c == u'\r' || (c >= 0x20 && c <= 0x7e) || c == 0xa0 || c == 0xab || c == 0xbb || (c >= 0xc0 && c <= 0x24f) ||
            (c >= 0x300 && c <= 0x36f) || (c >= 0x400 && c <= 0x52f) || (c >= 0x1e00 && c <= 0x1eff) ||
            (c >= 0x2010 && c <= 0x2027) || (c >= 0x2030 && c <= 0x205e);
        if (!allowed) throw UnsupportedDecode("Text requires unsupported LTR itemization or fallback");
    }
    if (text.empty()) return {};
    if (!glyph_budget) throw DecodeError("Shaping glyph budget exceeded");
    // Preserve literal control glyphs/advances. NUL maps to an empty glyph;
    // standalone CR maps to .notdef and remains visible when not trimmed.
    if (text.find(u'\0') != std::u16string::npos || text.find(u'\r') != std::u16string::npos) {
        const auto metrics = Metrics();
        if (!metrics.units_per_em) throw DecodeError("Invalid font units for control glyph");
        const std::u16string controls{u'\0', u'\r'};
        NativeShapedRun result;
        result.clusters.resize(text.size());
        result.glyphs.reserve(std::min(glyph_budget, text.size() * 3 + 16));
        for (std::size_t start = 0; start < text.size();) {
            const auto base = result.glyphs.size();
            if (text[start] == 0 || text[start] == u'\r') {
                if (base >= glyph_budget) throw DecodeError("Control glyph exceeds shaping budget");
                const auto glyph = GlyphFor(text[start]);
                if (!glyph && text[start] == 0) throw UnsupportedDecode("NUL requires a fallback font");
                const float advance = static_cast<float>(AdvanceFor(glyph)) * font_size / static_cast<float>(metrics.units_per_em);
                result.clusters[start++] = static_cast<std::uint16_t>(base);
                result.glyphs.push_back({glyph, advance, 0, 0});
                continue;
            }
            auto end = text.find_first_of(controls, start);
            if (end == std::u16string::npos) end = text.size();
            const auto part = ShapeLtr(text.substr(start, end - start), font_size, glyph_budget - base);
            for (std::size_t i = 0; i < part.clusters.size(); ++i)
                result.clusters[start + i] = static_cast<std::uint16_t>(base + part.clusters[i]);
            result.glyphs.insert(result.glyphs.end(), part.glyphs.begin(), part.glyphs.end());
            start = end;
        }
        return result;
    }
    const std::wstring native_text(text.begin(), text.end());
    Microsoft::WRL::ComPtr<Analysis> analysis;
    analysis.Attach(new Analysis(native_text));
    const auto length = static_cast<UINT32>(text.size());
    Check(state_->analyzer->AnalyzeScript(analysis.Get(), 0, length, analysis.Get()), "Cannot analyze font script");
    if (analysis->received != text.size()) throw DecodeError("Incomplete font script analysis");
    NativeShapedRun result;
    result.clusters.resize(length);
    DWRITE_FONT_FEATURE feature_list[] = {{DWRITE_FONT_FEATURE_TAG_KERNING, 1},
        {DWRITE_FONT_FEATURE_TAG_STANDARD_LIGATURES, 1}, {DWRITE_FONT_FEATURE_TAG_CONTEXTUAL_LIGATURES, 1},
        {DWRITE_FONT_FEATURE_TAG_CONTEXTUAL_ALTERNATES, 1}};
    const DWRITE_TYPOGRAPHIC_FEATURES features{feature_list, static_cast<UINT32>(sizeof(feature_list) / sizeof(feature_list[0]))};
    const DWRITE_TYPOGRAPHIC_FEATURES* feature_ranges[] = {&features};
    for (UINT32 start = 0; start < length;) {
        const auto script = analysis->scripts[start];
        UINT32 end = start + 1;
        while (end < length && analysis->scripts[end].script == script.script && analysis->scripts[end].shapes == script.shapes) ++end;
        const UINT32 run_length = end - start;
        const auto base = result.glyphs.size();
        const auto capacity = static_cast<UINT32>(std::min(glyph_budget - base, static_cast<std::size_t>(run_length) * 3 + 16));
        if (!capacity) throw DecodeError("Shaping glyph budget exceeded across script runs");
        std::vector<UINT16> clusters(run_length), glyphs(capacity);
        std::vector<DWRITE_SHAPING_TEXT_PROPERTIES> text_properties(run_length);
        std::vector<DWRITE_SHAPING_GLYPH_PROPERTIES> glyph_properties(capacity);
        const UINT32 feature_lengths[] = {run_length};
        UINT32 count = 0;
        Check(state_->analyzer->GetGlyphs(native_text.data() + start, run_length, state_->face.Get(),
            FALSE, FALSE, &script, L"en-us", nullptr, feature_ranges, feature_lengths, 1, capacity, clusters.data(),
            text_properties.data(), glyphs.data(), glyph_properties.data(), &count), "Cannot shape within glyph budget");
        if (!count || count > capacity) throw DecodeError("Invalid shaping result count/budget");
        std::vector<FLOAT> advances(count);
        std::vector<DWRITE_GLYPH_OFFSET> offsets(count);
        Check(state_->analyzer->GetGlyphPlacements(native_text.data() + start, clusters.data(),
            text_properties.data(), run_length, glyphs.data(), glyph_properties.data(), count, state_->face.Get(), font_size,
            FALSE, FALSE, &script, L"en-us", feature_ranges, feature_lengths, 1, advances.data(), offsets.data()),
            "Cannot position shaped glyphs");
        for (UINT32 i = 0; i < count; ++i) {
            if (!glyphs[i]) throw UnsupportedDecode("Shaping requires a fallback font");
            if (!std::isfinite(advances[i]) || !std::isfinite(offsets[i].advanceOffset) || !std::isfinite(offsets[i].ascenderOffset))
                throw DecodeError("Nonfinite shaped glyph placement");
            result.glyphs.push_back({glyphs[i], advances[i], offsets[i].advanceOffset, offsets[i].ascenderOffset});
        }
        for (UINT32 i = 0; i < run_length; ++i) {
            if (clusters[i] >= count) throw DecodeError("Invalid shaped cluster");
            result.clusters[start + i] = static_cast<std::uint16_t>(base + clusters[i]);
        }
        start = end;
    }
    for (const auto cluster : result.clusters)
        if (static_cast<std::size_t>(cluster) >= result.glyphs.size()) throw DecodeError("Invalid shaped cluster");
    return result;
}
}
