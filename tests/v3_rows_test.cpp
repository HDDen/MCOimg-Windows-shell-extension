#include "decoder/v3_rows.h"
#include <iostream>
#include <stdexcept>

namespace {
using Values = std::vector<std::uint16_t>;
void Check(bool valid) {
    if (!valid) throw std::runtime_error("Row-delta regression");
}
template<class Function> void Reject(Function action) {
    bool rejected = false;
    try { action(); } catch (const mcoimg::DecodeError&) { rejected = true; }
    Check(rejected);
}
Values Decode(const std::vector<std::uint8_t>& wire, unsigned count, unsigned width,
              bool compact, bool direct = false, unsigned bits = 1, unsigned maximum = 1) {
    mcoimg::BitReader reader(wire);
    const auto values = mcoimg::DecodeRows(reader, count, width, bits, maximum, compact, direct);
    reader.FinishV3();
    return values;
}
}
int main() {
    try {
        // Literal LSB-first wires. Expected scalars do not come from an encoder.
        Check(Decode({0x02}, 1, 1, true) == Values{1}); // explicit base row
        Check(Decode({0x04}, 1, 1, false) == Values{1});
        Check(Decode({0x00}, 1, 1, true, false, 0, 0) == Values{0}); // zero-bit local scalar
        Check(Decode({0x01}, 1, 1, true) == Values{0}); // virtual base, repeat
        Check(Decode({0x13}, 1, 1, true) == Values{1}); // raw
        Check(Decode({0x25}, 1, 1, true) == Values{1}); // indexed
        Check(Decode({0x27}, 1, 1, true) == Values{1}); // same scalar
        Check(Decode({0x29}, 1, 1, true) == Values{1}); // segments
        Check(Decode({0x6b}, 1, 1, true) == Values{1}); // trimmed mask
        Check(Decode({0x0d}, 2, 1, true) == Values({0, 0})); // repeat run
        Check(Decode({0x0f}, 1, 1, true) == Values{0}); // predicted
        Check(Decode({0x11}, 1, 1, false) == Values{1}); // classic raw
        Check(Decode({0x05}, 1, 1, false) == Values{0}); // repeat
        Check(Decode({0x39}, 1, 1, false) == Values{1}); // indexed
        Check(Decode({0xcd}, 1, 1, false) == Values{1}); // mask
        Check(Decode({0x5d}, 1, 1, false) == Values{1}); // segments
        Check(Decode({0xed}, 1, 1, false) == Values{1}); // same-scalar mask
        Check(Decode({0x3d}, 2, 1, false) == Values({0, 0})); // repeat run

        Check(Decode({0xf8, 0x00}, 6, 3, true) == Values({0, 0, 1, 1, 0, 0})); // wrap left
        Check(Decode({0xf8, 0x01}, 6, 3, true) == Values({0, 0, 1, 0, 1, 0})); // wrap right
        Check(Decode({0x25, 0x00}, 1, 1, true, true, 3, 7) == Values{1}); // residual +1
        Reject([] { Decode({0xa5, 0x00}, 1, 1, true, true, 3, 7); }); // residual -1 from zero
        Reject([] { Decode({0x1f}, 1, 1, true); }); // shifted virtual predictor
        Reject([] { Decode({0x1b}, 1, 1, false); });
        Reject([] { Decode({0x0d}, 1, 1, true); }); // repeat run cannot fit
        Reject([] { Decode({0x3d}, 1, 1, false); });
        Reject([] { Decode({0x0b}, 1, 1, true); }); // empty trimmed mask
        Reject([] { Decode({0x0d}, 1, 1, false); }); // empty classic mask
        Reject([] { Decode({0x65}, 3, 3, true); }); // count outside residual range
        Reject([] { Decode({0x40, 0x5d}, 6, 3, false); }); // descending indexed positions
        Reject([] { Decode({0x02}, 1, 1, true, false, 1, 0); }); // invalid initial scalar
        Reject([] { Decode({}, 1, 1, true); });
        Reject([] { Decode({}, 0, 1, true); });
        Reject([] { Decode({}, 65537, 1, true); });
        Reject([] { Decode({}, 5, 2, true); });
        Reject([] { Decode({}, 1, 0, true); });
        Reject([] { Decode({}, 1, 1, true, false, 10, 511); });
        Reject([] { Decode({}, 1, 1, true, false, 9, 512); });
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
