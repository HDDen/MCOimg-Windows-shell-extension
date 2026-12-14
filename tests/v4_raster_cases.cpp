#include "decoder/v4_document.h"
#include <stdexcept>
#include <string>

namespace {
void Check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}
class Bits {
public:
    void Put(std::uint32_t value, unsigned bits) {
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
        else throw std::runtime_error("Unexpected fixture length");
    }
    void Header(unsigned mode = 1) { Put(mode, 2); Put(0, 4); Put(0, 2); Put(7, 6); Put(0, 1); }
    void Point(unsigned x = 0, unsigned y = 0) { Put(x + 1, 4); Put(y + 1, 4); }
    void Ext(unsigned code) { Put(15, 4); Put(code, 4); }
    void Layer(const std::vector<std::uint8_t>& payload) {
        Ext(14); Point(); Put(0, 4); Compact(static_cast<unsigned>(payload.size()));
        for (const auto byte : payload) Put(byte, 8);
    }
    std::vector<std::uint8_t> Bytes() const { return bytes_; }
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
void Reject(const std::vector<std::uint8_t>& input, mcoimg::V4Limits limits = {}, const char* reason = nullptr) {
    try { mcoimg::ParseV4Document(input, limits); }
    catch (const mcoimg::UnsupportedDecode&) { throw std::runtime_error("Raster unexpectedly unsupported"); }
    catch (const mcoimg::DecodeError& error) {
        if (reason != nullptr) Check(error.what() == std::string(reason), "Unexpected raster rejection reason");
        return;
    }
    throw std::runtime_error("Invalid/budget-exceeding raster accepted");
}
std::vector<std::uint8_t> Solid256() {
    Bits body;
    body.Put(3, 2); body.Put(0, 1); body.Put(255, 8); // canonical extended square 256
    body.Put(0xc0, 8); // solid white, explicit, no further color bits for mono
    return body.Bytes();
}
}

void RasterRegressions() {
    // Literal v3 1x1 solid white: dimensions byte 0, solid container tag 0xc0.
    const std::vector<std::uint8_t> solid{0, 0xc0};
    Bits empty; empty.Header();
    Reject(empty.Finish(), {}, "V4 mixed document has no raster layers");
    Bits vector; vector.Header(0); vector.Layer(solid);
    Reject(vector.Finish(), {}, "V4 raster layer is only allowed at mixed document root");
    Bits group; group.Header(); group.Ext(13); group.Compact(0); group.Layer(solid);
    Reject(group.Finish(), {}, "V4 raster layer is only allowed at mixed document root");
    for (const unsigned opcode : {12u, 14u}) {
        Bits history; history.Header(); history.Layer(solid); history.Put(opcode, 4);
        if (opcode == 14) history.Put(0, 2);
        history.Put(0, opcode == 14 ? 3 : 5); history.Put(0, opcode == 14 ? 3 : 5);
        Reject(history.Finish(), {}, "V4 repeat has no previous figure");
    }
    Bits back; back.Header(); back.Layer(solid); back.Ext(9); back.Put(1, 3);
    Reject(back.Finish(), {}, "V4 repeat back has no matching figure");
    Bits color; color.Header(); color.Layer(solid); color.Ext(12);
    Reject(color.Finish(), {}, "V4 repeat color run has no previous figure");
    for (const unsigned length : {0u, 1u}) {
        Bits short_payload; short_payload.Header(); short_payload.Layer(std::vector<std::uint8_t>(length));
        Reject(short_payload.Finish(), {}, "V4 raster payload too short");
    }
    Bits trailing; trailing.Header(); trailing.Layer({0, 0xc0, 0});
    Reject(trailing.Finish(), {}, "Trailing payload bytes");
    auto bad_padding = Solid256(); bad_padding.back() |= 128;
    Bits padding; padding.Header(); padding.Layer(bad_padding);
    Reject(padding.Finish(), {}, "Nonzero padding");
    Bits truncated; truncated.Header(); truncated.Ext(14); truncated.Point(); truncated.Put(0, 4); truncated.Compact(275);
    Reject(truncated.Finish(), {}, "V4 raster payload exceeds input");
    Bits noncanonical; noncanonical.Header(); noncanonical.Ext(14); noncanonical.Point(); noncanonical.Put(0, 4);
    noncanonical.Put(7, 3); noncanonical.Put(2, 8);
    Reject(noncanonical.Finish(), {}, "Non-canonical compact uint");
    Bits origin; origin.Header(); origin.Ext(14); origin.Point(9, 0);
    Reject(origin.Finish());
    Bits one; one.Header(); one.Layer(solid);
    mcoimg::V4Limits limits;
    limits.raster_pixels = 0;
    Reject(one.Finish(), limits, "V4 raster pixel budget exceeded");
    limits.raster_pixels = 1048577;
    Bits another; another.Header(); another.Layer(solid);
    Reject(another.Finish(), limits, "V4 limits may only lower the decoder budgets");

    const auto large = Solid256();
    Bits boundary; boundary.Header();
    for (unsigned i = 0; i < 16; ++i) boundary.Layer(large);
    const auto exact = boundary.Finish();
    limits = {}; limits.figures = 16; limits.points = 16;
    const auto document = mcoimg::ParseV4Document(exact, limits);
    Check(document.figures.size() == 16 && document.figures.back().raster->pixels.size() == 65536,
          "Exact million-pixel aggregate rejected");
    limits.raster_pixels = 1048575;
    Reject(exact, limits, "V4 raster pixel budget exceeded");
    Bits excessive; excessive.Header();
    for (unsigned i = 0; i < 17; ++i) excessive.Layer(large);
    Reject(excessive.Finish(), {}, "V4 raster pixel budget exceeded");
    // Dimensions alone must trigger the cap, before tag/pixel parsing/allocation.
    const std::vector<std::uint8_t> dimension_only{0x13, 0, 0, 0xfb, 7};
    bool capped = false;
    try { mcoimg::DecodeV3Pixels(dimension_only, 1); }
    catch (const mcoimg::DecodeError& error) { capped = error.what() == std::string("V4 raster pixel budget exceeded"); }
    Check(capped, "V3 pixel cap was deferred past geometry");
}
