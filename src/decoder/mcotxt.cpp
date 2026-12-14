#include "decoder/mcotxt.h"
#include "decoder/generated/mcotxt_tables.h"
#include <optional>

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) { if (!valid) throw DecodeError(message); }
class Reader {
public:
    Reader(const std::vector<std::uint8_t>& input, std::size_t bits) : input_(input), bits_(bits) {
        Require(input.size() <= kImageInputLimit && bits <= input.size() * 8, "Invalid MCOtxt bit length");
    }
    std::size_t Remaining() const { return bits_ - offset_; }
    unsigned Read(unsigned count) {
        Require(count <= 32 && count <= Remaining(), "Truncated MCOtxt bits");
        unsigned value = 0;
        for (unsigned i = 0; i < count; ++i, ++offset_)
            value = (value << 1) | ((input_[offset_ / 8] >> (7 - offset_ % 8)) & 1u);
        return value;
    }
    unsigned Field() { const auto v = Read(3); return v == 7 ? 7 + Read(8) : v; }
private:
    const std::vector<std::uint8_t>& input_;
    std::size_t bits_, offset_ = 0;
};
void Rune(std::string& out, std::uint32_t rune, std::size_t budget) {
    Require(rune <= 0x10ffff && !(rune >= 0xd800 && rune <= 0xdfff), "Invalid MCOtxt scalar");
    const auto count = rune < 0x80 ? 1u : rune < 0x800 ? 2u : rune < 0x10000 ? 3u : 4u;
    Require(count <= budget - out.size(), "MCOtxt text byte budget exceeded");
    if (count == 1) out.push_back(static_cast<char>(rune));
    else {
        out.push_back(static_cast<char>((count == 2 ? 0xc0u : count == 3 ? 0xe0u : 0xf0u) | (rune >> (6 * (count - 1)))));
        for (unsigned i = count - 1; i > 0; --i) out.push_back(static_cast<char>(0x80u | ((rune >> (6 * (i - 1))) & 63)));
    }
}
void Utf8(Reader& reader, std::size_t count, std::string& out, std::size_t budget) {
    Require(count <= reader.Remaining() / 8, "Truncated MCOtxt UTF-8 run");
    bool first_scalar = true;
    while (count != 0) {
        const auto first = reader.Read(8); --count;
        unsigned extra = 0, minimum = 0, code = first;
        if (first < 0x80) {}
        else if (first >= 0xc2 && first <= 0xdf) { extra = 1; minimum = 0x80; code = first & 31; }
        else if (first >= 0xe0 && first <= 0xef) { extra = 2; minimum = 0x800; code = first & 15; }
        else if (first >= 0xf0 && first <= 0xf4) { extra = 3; minimum = 0x10000; code = first & 7; }
        else throw DecodeError("Invalid MCOtxt UTF-8 lead byte");
        Require(extra <= count, "Truncated MCOtxt UTF-8 scalar");
        for (unsigned i = 0; i < extra; ++i) {
            const auto next = reader.Read(8); --count;
            Require((next & 0xc0) == 0x80, "Invalid MCOtxt UTF-8 continuation");
            code = (code << 6) | (next & 63);
        }
        Require(code >= minimum && code <= 0x10ffff && !(code >= 0xd800 && code <= 0xdfff), "Invalid MCOtxt UTF-8 scalar");
        if (!(first_scalar && code == 0xfeff)) Rune(out, code, budget);
        first_scalar = false;
    }
}
std::optional<std::size_t> Symbol(const mct_tables::Model& model, unsigned rune) {
    for (std::size_t i = 0; i < model.primary_count; ++i) if (model.primary[i] == rune) return i;
    for (std::size_t i = 0; i < model.extension_count; ++i) if (model.extension[i] == rune) return model.primary_count + i;
    return std::nullopt;
}
}

std::string DecodeMCOtxt(const std::vector<std::uint8_t>& input, std::size_t bits, std::size_t budget) {
    Require(budget <= 1048576, "MCOtxt byte budget may only be lowered");
    Reader r(input, bits);
    if (r.Field() != 1) throw UnsupportedDecode("Unsupported MCOtxt version");
    const auto generation = r.Field();
    auto a = r.Read(3), b = r.Read(3);
    std::string output;
    if (a == 7 && b == 1) {
        Require(r.Read(4) == 0 && r.Remaining() % 8 == 0, "Invalid MCOtxt RAW_UTF8 padding/alignment");
        Utf8(r, r.Remaining() / 8, output, budget);
        return output; // RAW_UTF8 is independent of model generation.
    }
    if (a == 7) {
        Require(b == 0, "Unsupported MCOtxt extended language header");
        a = r.Read(8); b = r.Read(8);
        Require(a < 7 && (b < 7 || b == 255), "Unknown MCOtxt global language");
    } else if (b == 7) b = 255;
    if (generation != 0) throw UnsupportedDecode("Unsupported MCOtxt model generation");
    if (a >= mct_tables::models.size() || (b != 255 && b >= mct_tables::models.size()))
        throw UnsupportedDecode("Unavailable MCOtxt language model");
    auto language = a;
    unsigned context = 0, previous = 0;
    bool shift = false, caps = false;
    const auto no_shift = [&] { Require(!shift, "MCOtxt SHIFT before control"); };
    const auto emit = [&](const mct_tables::Model& model, unsigned rune) {
        std::optional<unsigned> upper;
        for (std::size_t i = 0; i < model.upper_count; ++i)
            if (model.upper[i * 2] == rune) { upper = model.upper[i * 2 + 1]; break; }
        Require(!shift || upper.has_value(), "MCOtxt SHIFT on noncaseable symbol");
        Rune(output, upper && (caps != shift) ? *upper : rune, budget);
        previous = rune; context = 2; shift = false;
    };
    while (r.Remaining() != 0) {
        const auto& model = mct_tables::models[language];
        if (r.Read(1) == 0) {
            const auto rank = r.Read(1) == 0 ? 0u : r.Read(1) == 0 ? 1u : r.Read(1) == 0 ? 2u : 3u;
            const std::uint32_t* row = context == 0 ? model.start : model.punct;
            if (context == 2) {
                const auto index = Symbol(model, previous);
                Require(index.has_value(), "Invalid MCOtxt prediction context");
                row = model.top + *index * 4;
            }
            emit(model, row[rank]);
        } else if (r.Read(1) == 0) {
            const auto id = r.Read(5);
            Require(id < model.primary_count, "Invalid MCOtxt primary ID");
            emit(model, model.primary[id]);
        } else if (r.Read(1) == 0) {
            no_shift();
            const auto id = r.Read(5);
            Require(id < mct_tables::punctuation.size(), "Invalid MCOtxt punctuation ID");
            const auto rune = mct_tables::punctuation[id];
            Rune(output, rune, budget);
            if (rune == 32) { if (context != 2) context = 0; }
            else context = rune == 10 ? 0 : 1;
        } else if (r.Read(1) == 0) {
            const auto id = r.Read(5);
            Require(id < model.extension_count, "Invalid MCOtxt extension ID");
            emit(model, model.extension[id]);
        } else if (r.Read(1) == 0) {
            Require(!shift, "Duplicate MCOtxt SHIFT"); shift = true;
        } else if (r.Read(1) == 0) {
            no_shift();
            Require(b != 255 && (language == a || language == b), "MCOtxt toggle outside A/B pair");
            language = language == a ? b : a; context = 0;
        } else {
            no_shift();
            const auto control = r.Read(3);
            if (control == 0) {
                language = r.Read(8);
                Require(language < mct_tables::models.size(), "Invalid MCOtxt other language"); context = 0;
            } else if (control == 1) context = 0;
            else if (control == 2) {
                const auto count = r.Read(5) + 1;
                Utf8(r, count, output, budget); context = 0;
            } else if (control == 3) caps = !caps;
            else throw DecodeError("Unknown MCOtxt extended control");
        }
    }
    Require(!shift, "MCOtxt stream ends after SHIFT");
    return output;
}
}
