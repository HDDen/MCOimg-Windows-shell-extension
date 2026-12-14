#include "decoder/v3_palette.h"
#include "decoder/generated/palette_tables.h"
#include <array>

namespace mcoimg {
namespace {
void Require(bool valid, const char* message) {
    if (!valid) throw DecodeError(message);
}
unsigned Bits(unsigned value) {
    unsigned n = 0;
    while (value != 0) { ++n; value >>= 1; }
    return n;
}
unsigned PaletteLength(BitReader& r, unsigned bits, unsigned size) {
    unsigned count;
    if (size <= 64) count = r.ReadBits(bits) + 1;
    else if (r.ReadBits(1) == 0) count = r.ReadBits(6) + 1;
    else if (r.ReadBits(1) == 0) count = r.ReadBits(6) + 65;
    else {
        Require(size > 128, "Invalid extended palette length prefix");
        count = r.ReadBits(Bits(size - 129)) + 129;
    }
    Require(count <= size, "Palette length exceeds profile size");
    return count;
}
}

std::vector<std::uint32_t> V3Palette(unsigned profile) {
    Require(profile < kProfileTables.size(), "Invalid palette profile");
    const auto& table = kProfileTables[profile];
    Require(table.size >= 2 && table.size <= 512 && table.colors[0] == 0xffffffffu,
            "Invalid canonical palette table");
    return {table.colors, table.colors + table.size};
}

std::vector<std::uint16_t> ReadV3LocalPalette(BitReader& r, unsigned color_bits, unsigned palette_size) {
    Require(color_bits > 0 && color_bits <= 9 && palette_size == (1u << color_bits), "Invalid palette size/bits");
    std::vector<std::uint16_t> colors;
    std::array<bool, 512> seen{};
    const auto add = [&](std::uint64_t color) {
        Require(color < palette_size && !seen[static_cast<std::size_t>(color)], "Invalid/duplicate local color");
        seen[static_cast<std::size_t>(color)] = true;
        colors.push_back(static_cast<std::uint16_t>(color));
    };
    bool descriptor = false;
    unsigned length = 0;
    if (palette_size <= 64) {
        descriptor = r.ReadBits(1) != 0;
        if (!descriptor) length = r.ReadBits(color_bits) + 1;
    } else if (r.ReadBits(1) == 0) length = r.ReadBits(6) + 1;
    else if (r.ReadBits(1) == 0) length = r.ReadBits(6) + 65;
    else if (r.ReadBits(1) == 0) length = r.ReadBits(8) + 129;
    else if (r.ReadBits(1) == 0) length = r.ReadBits(7) + 385;
    else descriptor = true;
    if (!descriptor) {
        Require(length != 0 && length <= palette_size, "Invalid flat palette length");
        for (unsigned i = 0; i < length; ++i) add(r.ReadBits(color_bits));
    } else {
        switch (r.ReadBits(2)) {
        case 0:
            for (unsigned i = 0; i < palette_size; ++i) {
                if (r.ReadBits(1) != 0) add(i);
            }
            break;
        case 1: {
            const auto count = PaletteLength(r, color_bits, palette_size);
            std::uint64_t color = r.ReadBits(color_bits);
            add(color);
            for (unsigned i = 1; i < count; ++i) {
                color += r.ReadCompactV3() + 1;
                add(color);
            }
            break;
        }
        case 2: {
            const auto count = r.ReadRangeCompactV3(palette_size - 1) + 1;
            std::uint64_t previous_end = 0;
            for (std::uint64_t i = 0; i < count; ++i) {
                const auto start = r.ReadBits(color_bits);
                const auto count_in_run = r.ReadCompactV3() + 1;
                Require(start < palette_size && count_in_run <= palette_size - start &&
                        (i == 0 || start > previous_end), "Invalid palette range");
                for (std::uint64_t j = 0; j < count_in_run; ++j) add(start + j);
                previous_end = start + count_in_run - 1;
            }
            break;
        }
        case 3: {
            Require(palette_size == 512, "Bank descriptor requires Global512");
            if (r.ReadBits(1) == 0) {
                const auto bank_mask = r.ReadBits(8);
                Require(bank_mask != 0, "Empty bank mask");
                for (unsigned bank = 0; bank < 8; ++bank) {
                    if ((bank_mask & (1u << bank)) == 0) continue;
                    const auto before = colors.size();
                    for (unsigned offset = 0; offset < 64; ++offset) {
                        if (r.ReadBits(1) != 0) add((bank << 6) | offset);
                    }
                    Require(colors.size() > before, "Empty selected palette bank");
                }
            } else {
                const auto count = PaletteLength(r, color_bits, palette_size);
                if (r.ReadBits(1) == 0) {
                    Require(count <= 64, "Single bank palette exceeds 64 colors");
                    const auto bank = r.ReadBits(3);
                    for (unsigned i = 0; i < count; ++i) add((bank << 6) | r.ReadBits(6));
                } else {
                    const auto mask = r.ReadBits(8);
                    std::vector<unsigned> banks;
                    for (unsigned bank = 0; bank < 8; ++bank) {
                        if ((mask & (1u << bank)) != 0) banks.push_back(bank);
                    }
                    Require(banks.size() > 1 && count <= banks.size() * 64, "Invalid ordered bank mask/count");
                    const auto bank_bits = Bits(static_cast<unsigned>(banks.size() - 1));
                    std::array<bool, 8> used{};
                    for (unsigned i = 0; i < count; ++i) {
                        const auto bank = r.ReadBits(bank_bits);
                        Require(bank < banks.size(), "Ordered bank index out of range");
                        used[bank] = true;
                        add((banks[bank] << 6) | r.ReadBits(6));
                    }
                    for (unsigned bank = 0; bank < banks.size(); ++bank)
                        Require(used[bank], "Unused bank in ordered palette");
                }
            }
            break;
        }
        }
    }
    Require(!colors.empty(), "Empty local palette");
    return colors;
}
}
