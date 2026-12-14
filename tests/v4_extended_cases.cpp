#include "decoder/v4_document.h"
#include <stdexcept>
#include <string>

namespace {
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
    void Point(int x, int y) { Put(static_cast<unsigned>(x + 1), 4); Put(static_cast<unsigned>(y + 1), 4); }
    void Dot(int x, int y) { Put(4, 4); Point(x, y); }
    void Small(unsigned value) { Put(0, 1); Put(value, 2); }
    void HugeCount() { Put(7, 3); for (unsigned i = 0; i < 4; ++i) Put(255, 8); Put(127, 8); }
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
template<class Emit> void Reject(const char* label, Emit emit, const char* message = nullptr) {
    Wire wire;
    emit(wire);
    try { mcoimg::ParseV4Document(wire.Finish()); }
    catch (const mcoimg::UnsupportedDecode&) { throw std::runtime_error(std::string(label) + ": unexpectedly unsupported"); }
    catch (const mcoimg::DecodeError& error) {
        if (message != nullptr && error.what() != std::string(message))
            throw std::runtime_error(std::string(label) + ": " + error.what());
        return;
    }
    throw std::runtime_error(std::string(label) + ": invalid input accepted");
}
}

void ExtendedRegressions() {
    Reject("empty style", [](Wire& w) { w.Ext(11); w.Put(0, 3); });
    Reject("repeat distance one", [](Wire& w) { w.Dot(1, 1); w.Ext(9); w.Put(0, 3); });
    Reject("repeat before history", [](Wire& w) { w.Ext(9); w.Put(1, 3); });
    Reject("color repeat before history", [](Wire& w) { w.Ext(12); });
    Reject("delta line overscan", [](Wire& w) {
        w.Ext(0); w.Put(0, 2); w.Point(-1, -1); w.Put(1, 3); w.Put(0, 3);
    });
    Reject("axis line overscan", [](Wire& w) {
        w.Ext(1); w.Put(0, 1); w.Put(0, 2); w.Point(8, 8); w.Put(2, 3);
    });
    Reject("orthogonal overscan", [](Wire& w) {
        w.Ext(4); w.Put(0, 1); w.Put(0, 2); w.Small(0); w.Point(8, 0); w.Put(0, 1); w.Put(2, 3);
    });
    Reject("bounds outside canvas margin", [](Wire& w) {
        w.Ext(5); w.Put(0, 1); w.Small(0); w.Point(8, 0); w.Put(1, 4); w.Put(0, 4);
    });
    Reject("unused local coordinate", [](Wire& w) {
        w.Ext(5); w.Put(0, 1); w.Small(0); w.Point(0, 0); w.Put(2, 4); w.Put(0, 4);
        w.Put(3, 2); w.Put(0, 1); w.Put(0, 2); w.Put(0, 1);
    });
    Reject("local delta outside bounds", [](Wire& w) {
        w.Ext(6); w.Put(0, 1); w.Put(0, 2); w.Small(0); w.Point(0, 0); w.Put(2, 4); w.Put(2, 4);
        w.Put(0, 2); w.Put(0, 2); w.Put(1, 3); w.Put(0, 3);
    });
    Reject("ellipse zero axis", [](Wire& w) {
        w.Ext(8); w.Point(1, 1); w.Point(1, 1); w.Put(0, 1); w.Put(0, 3);
    });
    Reject("ellipse nonintegral third point", [](Wire& w) {
        w.Ext(8); w.Point(1, 1); w.Point(2, 2); w.Put(0, 1); w.Put(0, 3);
    });
    Reject("ellipse depth outside margin", [](Wire& w) {
        w.Ext(8); w.Point(1, 8); w.Point(3, 8); w.Put(0, 1); w.Put(0, 3);
    });
    Reject("dot run needs stroke", [](Wire& w) {
        w.Ext(11); w.Put(2, 3); w.Put(0, 1);
        w.Ext(10); w.Put(0, 1); w.Small(0); w.Point(1, 1); w.Point(2, 2);
    });
    Reject("cumulative repeat outside margin", [](Wire& w) {
        w.Dot(7, 1); w.Ext(12); w.Put(1, 1); w.Put(1, 1); w.Put(0, 2);
        w.Put(2, 3); w.Put(0, 3); w.Small(0); w.Put(0, 1);
    });
    Reject("huge dot expansion", [](Wire& w) {
        w.Ext(10); w.Put(0, 1); w.HugeCount();
    }, "V4 figure budget exceeded");
    Reject("huge path allocation", [](Wire& w) {
        w.Ext(4); w.Put(0, 1); w.Put(0, 2); w.HugeCount();
    }, "V4 point budget exceeded");
    Reject("huge repeat expansion", [](Wire& w) {
        w.Dot(1, 1); w.Ext(12); w.Put(0, 1); w.Put(1, 1); w.Put(0, 2);
        w.Put(0, 3); w.Put(0, 3); w.HugeCount();
    }, "V4 figure budget exceeded");
    // Style commands produce no figures and must work even at zero geometry budget.
    Wire style;
    style.Ext(11); style.Put(7, 3); style.Put(0, 1); style.Put(0, 1); style.Put(7, 3);
    mcoimg::V4Limits limits;
    limits.figures = 0; limits.points = 0; limits.commands = 2;
    if (!mcoimg::ParseV4Document(style.Finish(), limits).figures.empty())
        throw std::runtime_error("Style-only document used geometry budget");
}
