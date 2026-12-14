#include "decoder/v4_document.h"
#include <stdexcept>
#include <string>

namespace {
void Check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}
class Wire {
public:
    Wire() { Put(0, 2); Put(0, 4); Put(0, 2); Put(7, 6); Put(0, 1); }
    void Put(std::uint32_t value, unsigned bits) {
        for (unsigned i = 0; i < bits; ++i) {
            if (used_ == 0) bytes_.push_back(0);
            bytes_.back() |= static_cast<std::uint8_t>(((value >> i) & 1u) << used_);
            used_ = (used_ + 1) % 8;
        }
    }
    void Ext(unsigned code) { Put(15, 4); Put(code, 4); }
    void Small(unsigned value) { Put(0, 1); Put(value, 2); }
    void Group(unsigned count) { Ext(13); Small(count - 1); }
    void Point(unsigned x, unsigned y) { Put(x + 1, 4); Put(y + 1, 4); }
    void Dot(unsigned x = 1, unsigned y = 1) { Put(4, 4); Point(x, y); }
    void Repeat() { Put(14, 4); Put(0, 2); Put(0, 3); Put(0, 3); }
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
void Reject(const std::vector<std::uint8_t>& input, mcoimg::V4Limits limits = {}, const char* error = nullptr) {
    try { mcoimg::ParseV4Document(input, limits); }
    catch (const mcoimg::DecodeError& caught) {
        if (error != nullptr) Check(caught.what() == std::string(error), "Unexpected group rejection reason");
        return;
    }
    throw std::runtime_error("Invalid/budget-exceeding group accepted");
}
}

void GroupRegressions() {
    Wire ended; ended.Group(1); ended.Put(0, 4);
    Reject(ended.Finish(), {}, "Unexpected v4 END inside group");
    Wire history; history.Dot(); history.Group(1); history.Repeat();
    Reject(history.Finish(), {}, "V4 repeat has no previous figure");
    Wire overflow; overflow.Group(1); overflow.Ext(10); overflow.Put(0, 1); overflow.Small(0);
    overflow.Point(1, 1); overflow.Point(2, 2);
    Reject(overflow.Finish(), {}, "V4 group contains too many figures");
    Wire raster; raster.Group(1); raster.Ext(14);
    Reject(raster.Finish());
    Wire huge; huge.Ext(13); huge.Put(7, 3);
    for (unsigned i = 0; i < 4; ++i) huge.Put(255, 8);
    huge.Put(127, 8);
    Reject(huge.Finish(), {}, "V4 figure budget exceeded");

    Wire deep;
    for (unsigned i = 0; i < 32; ++i) deep.Group(1);
    deep.Dot();
    const auto boundary = deep.Finish();
    mcoimg::V4Limits limits;
    limits.figures = 33; limits.points = 1; limits.commands = 34;
    Check(mcoimg::ParseV4Document(boundary, limits).figures.size() == 1, "32 nested groups rejected");
    limits.group_depth = 31;
    Reject(boundary, limits, "V4 group depth budget exceeded");
    limits = {}; limits.figures = 32;
    Reject(boundary, limits, "V4 figure budget exceeded");
    Wire too_deep;
    for (unsigned i = 0; i < 33; ++i) too_deep.Group(1);
    too_deep.Dot();
    Reject(too_deep.Finish(), {}, "V4 group depth budget exceeded");
    limits = {}; limits.group_depth = 33;
    Reject(boundary, limits, "V4 limits may only lower the decoder budgets");

    Wire local_commands;
    local_commands.Group(1);
    for (unsigned i = 0; i < 5; ++i) { local_commands.Put(3, 4); local_commands.Put(0, 3); }
    local_commands.Dot();
    const auto styled = local_commands.Finish();
    limits = {}; limits.commands = 8;
    Check(mcoimg::ParseV4Document(styled, limits).figures.size() == 1, "Exact nested command budget rejected");
    limits.commands = 7;
    Reject(styled, limits, "V4 command budget exceeded");

    Wire simple; simple.Group(1); simple.Dot(); simple.Repeat();
    const auto repeated = simple.Finish(); // Two group nodes and their two dots.
    limits = {}; limits.figures = 4; limits.points = 2;
    Check(mcoimg::ParseV4Document(repeated, limits).figures.size() == 2, "Exact repeated tree budget rejected");
    limits.figures = 3;
    Reject(repeated, limits, "V4 figure budget exceeded");
    limits = {}; limits.points = 1;
    Reject(repeated, limits, "V4 point budget exceeded");
    Wire long_repeat; long_repeat.Group(1); long_repeat.Dot();
    long_repeat.Put(12, 4); long_repeat.Put(0, 5); long_repeat.Put(0, 5);
    limits = {}; limits.figures = 4; limits.points = 2;
    Check(mcoimg::ParseV4Document(long_repeat.Finish(), limits).figures.size() == 2, "Long group repeat failed");
    Wire back; back.Group(1); back.Dot(); back.Dot(2, 2);
    back.Ext(9); back.Put(1, 3); back.Put(1, 1); back.Put(0, 2); back.Put(0, 3); back.Put(0, 3);
    const auto back_input = back.Finish();
    limits = {}; limits.figures = 5; limits.points = 3;
    Check(mcoimg::ParseV4Document(back_input, limits).figures.back().children.size() == 1, "History group repeat lost children");
    limits.figures = 4;
    Reject(back_input, limits, "V4 figure budget exceeded");
    limits = {}; limits.group_depth = 0;
    Reject(repeated, limits, "V4 group depth budget exceeded");
    Wire flat; flat.Dot();
    Check(mcoimg::ParseV4Document(flat.Finish(), limits).figures.size() == 1, "Zero group depth disabled flat figures");
}
