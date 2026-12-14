#include "decoder/bit_reader.h"
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool value) {
    if (!value) throw std::runtime_error("Bit reader regression");
}
template<class Function> void Reject(Function action) {
    bool rejected = false;
    try { action(); } catch (const mcoimg::DecodeError&) { rejected = true; }
    Check(rejected);
}
}

int main() {
    try {
        using mcoimg::BitReader;
        const std::array<std::uint8_t, 4> bits{0x96, 0x35, 0x12, 0xfa};
        BitReader reader(bits.data(), bits.size());
        Check(reader.ReadBits(0) == 0 && reader.Position() == 0);
        Check(reader.ReadBits(3) == 6);
        Check(reader.ReadBits(7) == 0x32);
        Check(reader.ReadBits(6) == 13);
        Check(reader.ReadBits(16) == 0xfa12);
        reader.FinishV3();
        Reject([&] { reader.ReadBits(1); });
        BitReader word(bits.data(), bits.size());
        Check(word.ReadBits(32) == 0xfa123596u);
        Reject([&] { word.ReadBits(33); });
        BitReader empty(nullptr, 0);
        Check(empty.ReadBits(0) == 0);
        empty.FinishV3();
        Reject([] { BitReader invalid(nullptr, 1); });
        Reject([&] { BitReader invalid(bits.data(), bits.size(), 33); });
        Reject([&] { BitReader invalid(bits.data(), (std::numeric_limits<std::size_t>::max)()); });

        const std::uint8_t varuint[]{0x80, 0x01};
        BitReader var(varuint, 2);
        Check(var.ReadVarUintV4() == 128);
        const std::uint8_t noncanonical[]{0x80, 0x00};
        BitReader old(noncanonical, 2);
        Check(old.ReadVarUintV3() == 0);
        Reject([&] { BitReader r(noncanonical, 2); r.ReadVarUintV4(); });
        const std::uint8_t maximum[]{0xff, 0xff, 0xff, 0xff, 0x7f};
        BitReader max(maximum, 5);
        Check(max.ReadVarUintV4() == (std::uint64_t{1} << 35) - 1);
        const std::uint8_t long_var[]{0x80, 0x80, 0x80, 0x80, 0x80, 0x00};
        Reject([&] { BitReader r(long_var, 6); r.ReadVarUintV3(); });
        Reject([&] { BitReader r(varuint, 1); r.ReadVarUintV4(); });

        // Literal LSB-first wires, not produced by a companion writer.
        const std::array<std::array<std::uint8_t, 3>, 7> compact{{
            {{0x00, 0, 0}}, {{0x06, 0, 0}}, {{0x01, 0, 0}},
            {{0x3d, 0, 0}}, {{0x03, 0, 0}}, {{0xfb, 0x07, 0}},
            {{0xa7, 0x14, 0x00}}
        }};
        const std::uint64_t expected[]{0, 3, 4, 19, 20, 275, 276};
        for (std::size_t i = 0; i < compact.size(); ++i) {
            BitReader v3(compact[i].data(), 3), v4(compact[i].data(), 3);
            Check(v3.ReadCompactV3() == expected[i]);
            Check(v4.ReadCompactV4() == expected[i]);
        }
        const std::uint8_t escaped_small[]{0x27, 0x00};
        BitReader legacy(escaped_small, 2);
        Check(legacy.ReadCompactV3() == 4);
        Reject([&] { BitReader r(escaped_small, 2); r.ReadCompactV4(); });
        const std::uint8_t bounded[]{0xc7}; // 111 + five-bit (300 - 276)
        BitReader range(bounded, 1);
        Check(range.ReadBoundedCompactV3(300) == 300);
        Reject([&] { BitReader r(bounded, 1); r.ReadBoundedCompactV3(275); });
        const std::uint8_t all_ones[]{0x07};
        BitReader tiny(all_ones, 1);
        Check(tiny.ReadBoundedCompactV3(5) == 7);
        Reject([&] { BitReader r(all_ones, 1); r.ReadRangeCompactV3(5); });
        BitReader zero(nullptr, 0);
        Check(zero.ReadRangeCompactV3(0) == 0 && zero.Position() == 0);

        const std::uint8_t padding[]{0x05, 0x00};
        BitReader strict(padding, 2);
        Check(strict.ReadBits(3) == 5);
        Reject([&] { strict.FinishV3(); }); // A whole trailing byte is not v3 padding.
        BitReader v4_padding(padding, 2);
        Check(v4_padding.ReadBits(3) == 5);
        v4_padding.FinishV4();
        const std::uint8_t outside[]{0xf5};
        BitReader limited(outside, 1, 3);
        Check(limited.ReadBits(3) == 5);
        limited.FinishV4(); // Bits beyond the explicit substream limit are not consumed.
        Reject([&] { BitReader r(outside, 1); r.ReadBits(3); r.FinishByte(); });
        BitReader bytes(bits.data(), bits.size());
        bytes.ReadBits(1);
        Check(bytes.ReadBytes(1) == std::vector<std::uint8_t>{0xcb});
        const auto position = bytes.Position();
        Reject([&] { bytes.ReadBytes(4); });
        Check(bytes.Position() == position); // Check before allocating/consuming.
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
