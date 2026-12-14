#include "decoder/v4_document.h"
#include <stdexcept>
#include <string>

namespace {
void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
class Wire {
public:
    Wire() { Put(0, 2); Put(0, 4); Put(1, 2); Put(19, 5); Put(9, 5); Put(0, 1); }
    void Put(unsigned value, unsigned bits) {
        for (unsigned i = 0; i < bits; ++i) {
            if (used_ == 0) bytes_.push_back(0);
            bytes_.back() |= static_cast<std::uint8_t>(((value >> i) & 1u) << used_);
            used_ = (used_ + 1) % 8;
        }
    }
    void Compact(unsigned value) {
        if (value <= 3) { Put(0, 1); Put(value, 2); }
        else if (value <= 19) { Put(1, 1); Put(0, 1); Put(value - 4, 4); }
        else if (value <= 275) { Put(3, 2); Put(0, 1); Put(value - 20, 8); }
        else {
            Put(7, 3);
            do { const auto next = value >> 7; Put((value & 127) | (next == 0 ? 0u : 128u), 8); value = next; } while (value != 0);
        }
    }
    void Ext(unsigned code) { Put(15, 4); Put(code, 4); }
    void Group() { Ext(13); Compact(0); }
    void Start(unsigned mask = 0, unsigned width = 4, unsigned font = 6, unsigned align = 2) {
        Ext(15); Put(0, 4); Put(4, 5); Put(4, 4); Put(mask, 3); // origin 1,2
        if ((mask & 1) != 0) Put(width - 1, 5);
        if ((mask & 2) != 0) Put(align, 2);
        if ((mask & 4) != 0) Put(font - 1, 5);
    }
    void Payload(const std::vector<std::uint8_t>& bytes, unsigned bits) {
        Compact(bits);
        for (unsigned i = 0; i < bits; ++i) Put((bytes[i / 8] >> (7 - i % 8)) & 1u, 1);
    }
    void Text(const std::string& value, unsigned mask = 0, unsigned width = 4, unsigned font = 6, unsigned align = 2) {
        Start(mask, width, font, align);
        std::vector<std::uint8_t> bytes{0x23, 0x90};
        for (const unsigned char byte : value) bytes.push_back(byte);
        Payload(bytes, static_cast<unsigned>(bytes.size()) * 8);
    }
    void Repeat(unsigned opcode = 14) {
        Put(opcode, 4);
        if (opcode == 14) Put(0, 2);
        Put(0, opcode == 14 ? 3 : 6); Put(0, opcode == 14 ? 3 : 5);
    }
    std::vector<std::uint8_t> Finish() {
        Put(0, 4);
        std::vector<std::uint8_t> input{0x14, 0};
        input.insert(input.end(), bytes_.begin(), bytes_.end());
        return input;
    }
private:
    std::vector<std::uint8_t> bytes_;
    unsigned used_ = 0;
};
void Reject(const std::vector<std::uint8_t>& input, mcoimg::V4Limits limits = {},
            bool unsupported = false, const char* reason = nullptr) {
    try { mcoimg::ParseV4Document(input, limits); }
    catch (const mcoimg::UnsupportedDecode&) { Check(unsupported, "Text damage classified as unsupported"); return; }
    catch (const mcoimg::DecodeError& error) {
        Check(!unsupported, "Unsupported text classified as damage");
        if (reason != nullptr) Check(error.what() == std::string(reason), "Unexpected text rejection reason");
        return;
    }
    throw std::runtime_error("Invalid/budget-exceeding text accepted");
}
}

void TextRegressions() {
    Wire align; align.Text("Hi", 2, 4, 6, 3);
    Reject(align.Finish(), {}, false, "Invalid v4 text alignment");
    Wire width; width.Text("Hi", 1, 25);
    Reject(width.Finish(), {}, false, "Invalid v4 text width");
    Wire font; font.Text("Hi", 4, 4, 25);
    Reject(font.Finish(), {}, false, "Invalid v4 text font size");
    Wire empty_bits; empty_bits.Start(); empty_bits.Payload({}, 0);
    Reject(empty_bits.Finish());
    Wire truncated; truncated.Start(); truncated.Compact(10000);
    Reject(truncated.Finish(), {}, false, "Truncated v4 MCOtxt bits");
    Wire version; version.Start(); version.Payload({0x40, 0x70}, 12);
    Reject(version.Finish(), {}, true);
    Wire generation; generation.Start(); generation.Payload({0x24, 0x70}, 12);
    Reject(generation.Finish(), {}, true);
    Wire reserved; reserved.Ext(15); reserved.Put(1, 4);
    Reject(reserved.Finish(), {}, true);

    Wire empty; empty.Text("");
    mcoimg::V4Limits limits;
    limits.text_bytes = 0;
    Check(mcoimg::ParseV4Document(empty.Finish(), limits).figures[0].text->utf8.empty(), "Empty text needs byte budget");
    Wire raw; raw.Text("A");
    const auto letter = raw.Finish();
    Reject(letter, limits, false, "MCOtxt text byte budget exceeded");
    limits.text_bytes = 1048577;
    Reject(letter, limits, false, "V4 limits may only lower the decoder budgets");

    // UTF-8 bytes, not runes: each repeated e-acute occupies two bytes.
    for (const unsigned opcode : {12u, 14u}) {
        Wire repeated; repeated.Text(std::string("\xc3\xa9", 2)); repeated.Repeat(opcode);
        const auto input = repeated.Finish();
        limits = {}; limits.text_bytes = 4;
        Check(mcoimg::ParseV4Document(input, limits).figures.size() == 2, "Exact repeated text byte cap rejected");
        limits.text_bytes = 3;
        Reject(input, limits, false, "V4 text byte budget exceeded");
    }
    Wire grouped; grouped.Group(); grouped.Text("AB"); grouped.Repeat();
    const auto group = grouped.Finish();
    limits = {}; limits.text_bytes = 4;
    Check(mcoimg::ParseV4Document(group, limits).figures[1].children[0].text->utf8 == "AB", "Repeated group lost text");
    limits.text_bytes = 3;
    Reject(group, limits, false, "V4 text byte budget exceeded");

    Wire restyled; restyled.Group(); restyled.Text("AB", 7);
    restyled.Put(2, 4); restyled.Put(1, 1); restyled.Put(0, 1); // Stroke changes to profile ref 0.
    restyled.Repeat(); restyled.Text("C");
    const auto styled = mcoimg::ParseV4Document(restyled.Finish());
    const auto& child = styled.figures[1].children[0];
    Check(child.style.stroke == 0 && child.text->utf8 == "AB" && child.text->width == 4u &&
          child.text->font_size == 6 && child.text->align == 2,
          "Restyled group repeat changed text/layout");
    Check(styled.figures[2].text->font_size == 2 && styled.figures[2].text->align == 0 &&
          !styled.figures[2].text->width, "Group repeat leaked text layout state");

    Wire colors; colors.Text("AB"); colors.Ext(12);
    colors.Put(1, 1); colors.Put(1, 1); colors.Put(0, 2); colors.Put(0, 3); colors.Put(0, 3);
    colors.Compact(0); colors.Put(0, 1); // Two copies without color changes.
    const auto run = colors.Finish();
    limits = {}; limits.text_bytes = 6;
    Check(mcoimg::ParseV4Document(run, limits).figures.size() == 3, "Text color run failed");
    limits.text_bytes = 5;
    Reject(run, limits, false, "V4 text byte budget exceeded");

    Wire before_copy; before_copy.Text("AB"); before_copy.Ext(12);
    before_copy.Put(1, 1); before_copy.Put(1, 1); before_copy.Put(0, 2); before_copy.Put(0, 3); before_copy.Put(0, 3);
    before_copy.Compact(2); // Four copies; omit per-copy fields to prove byte preflight comes first.
    limits = {}; limits.text_bytes = 9;
    Reject(before_copy.Finish(), limits, false, "V4 text byte budget exceeded");

    const auto large_run = [](unsigned copies) {
        Wire wire; wire.Text(std::string(4096, 'A')); wire.Ext(12);
        wire.Put(1, 1); wire.Put(1, 1); wire.Put(0, 2); wire.Put(0, 3); wire.Put(0, 3);
        wire.Compact(copies - 2); wire.Put(0, 1);
        return wire.Finish();
    };
    const auto exact = mcoimg::ParseV4Document(large_run(255));
    Check(exact.figures.size() == 256 && exact.figures.back().text->utf8.size() == 4096,
          "Exact aggregate MiB of text rejected");
    Reject(large_run(256), {}, false, "V4 text byte budget exceeded");
}
