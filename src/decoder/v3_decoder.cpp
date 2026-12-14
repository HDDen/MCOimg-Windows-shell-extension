#include "decoder/v3_decoder.h"
#include "decoder/v3_planes.h"
#include "decoder/v3_rows.h"
#include "decoder/v3_palette.h"
#include "decoder/canvas_size.h"
#include <algorithm>
#include <functional>
#include <numeric>
#include <utility>

namespace mcoimg {
namespace {
using Pixels = std::vector<std::uint16_t>;
unsigned Bits(std::uint32_t value) {
    unsigned n = 0;
    while (value != 0) { ++n; value >>= 1; }
    return n;
}
void Require(bool valid, const char* message) {
    if (!valid) throw DecodeError(message);
}

std::vector<std::uint32_t> Palette(unsigned profile) {
    return V3Palette(profile);
}

using Dimensions = CanvasSize;

Pixels ReadLocalPalette(BitReader& r, unsigned color_bits, unsigned palette_size) {
    return ReadV3LocalPalette(r, color_bits, palette_size);
}

Pixels ReadBlock(BitReader& r, Dimensions size, unsigned algorithm, unsigned scan,
                 unsigned color_bits, unsigned palette_size, bool implicit_white,
                 unsigned profile, int inherited_background = -1,
                 const Pixels* shared_palette = nullptr) {
    const auto count = size.width * size.height;
    const auto color = [&]() { return static_cast<std::uint16_t>(r.ReadBits(color_bits)); };
    const auto read_background = [&]() {
        return inherited_background >= 0 ? static_cast<std::uint16_t>(inherited_background) :
               implicit_white ? std::uint16_t{0} : color();
    };
    Require(shared_palette == nullptr ||
            (!shared_palette->empty() && inherited_background >= 0 && algorithm != 0 &&
             algorithm != 10 && algorithm != 12), "Invalid shared region palette algorithm");
    if (algorithm == 0) {
        Pixels result(count);
        for (auto& pixel : result) pixel = color();
        return result;
    }
    if (algorithm == 4) {
        const auto background = read_background();
        std::uint16_t foreground;
        if (shared_palette != nullptr) {
            const auto index = r.ReadBits(Bits(static_cast<unsigned>(shared_palette->size() - 1)));
            Require(index < shared_palette->size(), "Shared foreground index out of range");
            foreground = (*shared_palette)[index];
            Require(foreground != background, "Shared foreground equals background");
        } else foreground = color();
        Pixels result(count);
        for (auto& pixel : result) pixel = r.ReadBits(1) != 0 ? foreground : background;
        return result;
    }
    Require(algorithm < 16, "Unknown v3 algorithm");
    const auto row_length = scan == 1 || scan == 3 ? size.height : size.width;
    if (algorithm == 10 || algorithm == 12) {
        const bool grayscale = profile >= 6 && profile <= 8;
        Require(grayscale || profile >= 9, "Direct codec requires grayscale or dynamic profile");
        Pixels direct(palette_size);
        std::iota(direct.begin(), direct.end(), std::uint16_t{0});
        if (algorithm == 10) return DecodeAdaptivePlanes(r, count, direct);
        return DecodeRows(r, count, row_length, color_bits, palette_size - 1, true, grayscale);
    }
    const bool sparse = algorithm == 3 || algorithm == 15;
    const auto background = sparse ? read_background() : std::uint16_t{0};
    const auto palette = shared_palette == nullptr ? ReadLocalPalette(r, color_bits, palette_size) : *shared_palette;
    if (algorithm == 9) return DecodeAdaptivePlanes(r, count, palette);
    const auto bits = Bits(static_cast<std::uint32_t>(palette.size() - 1));
    if (algorithm == 11 || algorithm == 13) {
        auto indices = DecodeRows(r, count, row_length, bits,
                                  static_cast<unsigned>(palette.size() - 1), algorithm == 11, false);
        for (auto& index : indices) {
            Require(index < palette.size(), "Row-delta palette index out of range");
            index = palette[index];
        }
        return indices;
    }
    const auto local_color = [&]() {
        const auto index = r.ReadBits(bits);
        Require(index < palette.size(), "Local pixel index out of range");
        return palette[index];
    };
    Pixels result;
    result.reserve(count);
    if (algorithm == 1) {
        for (unsigned i = 0; i < count; ++i) result.push_back(local_color());
    } else if (algorithm == 2 || algorithm == 14) {
        while (result.size() < count) {
            const auto pixel = local_color();
            const auto remaining = count - static_cast<unsigned>(result.size());
            const auto length = algorithm == 14 ? r.ReadVarUintV3() : r.ReadBoundedCompactV3(remaining - 1) + 1;
            Require(length != 0 && length <= remaining, "RLE exceeds pixel count");
            result.insert(result.end(), static_cast<std::size_t>(length), pixel);
        }
    } else if (sparse) {
        Require(shared_palette != nullptr || std::find(palette.begin(), palette.end(), background) == palette.end(),
                "Sparse palette includes background");
        result.assign(count, background);
        const auto segments = algorithm == 15 ? r.ReadVarUintV3() : r.ReadBoundedCompactV3(count - 1) + 1;
        Require(segments != 0 && segments <= count, "Invalid sparse segment count");
        std::uint64_t position = 0;
        for (std::uint64_t i = 0; i < segments; ++i) {
            Require(position < count, "Too many sparse segments");
            const auto skip = algorithm == 15 ? r.ReadVarUintV3() : r.ReadBoundedCompactV3(count - static_cast<unsigned>(position) - 1);
            Require(skip < count - position, "Sparse segment outside image");
            position += skip;
            const auto pixel = local_color();
            Require(shared_palette == nullptr || pixel != background, "Shared sparse segment uses background");
            const auto length = algorithm == 15 ? r.ReadVarUintV3() : r.ReadBoundedCompactV3(count - static_cast<unsigned>(position) - 1) + 1;
            Require(length != 0 && length <= count - position, "Sparse segment too long");
            std::fill_n(result.begin() + static_cast<std::ptrdiff_t>(position), static_cast<std::size_t>(length), pixel);
            position += length;
        }
    } else if (algorithm == 5) {
        for (unsigned i = 0; i < row_length; ++i) result.push_back(local_color());
        for (unsigned row = 1; row < count / row_length; ++row) {
            const auto previous = result.size() - row_length;
            const bool repeat = r.ReadBits(1) != 0;
            for (unsigned x = 0; x < row_length; ++x)
                result.push_back(repeat ? result[previous + x] : local_color());
        }
    } else if (algorithm == 6) {
        while (result.size() < count) {
            const auto remaining = count - static_cast<unsigned>(result.size());
            if (r.ReadBits(1) != 0) {
                Require(!result.empty() && remaining >= 3, "Invalid LZ match");
                const auto distance = r.ReadRangeCompactV3(static_cast<unsigned>(result.size()) - 1) + 1;
                const auto length = r.ReadRangeCompactV3(remaining - 3) + 3;
                Require(distance <= result.size() && length <= remaining, "LZ match out of range");
                for (std::uint64_t i = 0; i < length; ++i)
                    result.push_back(result[result.size() - static_cast<std::size_t>(distance)]);
            } else {
                const auto length = r.ReadRangeCompactV3(remaining - 1) + 1;
                for (std::uint64_t i = 0; i < length; ++i) result.push_back(local_color());
            }
        }
    } else if (algorithm == 7) {
        Require(scan == 0, "Quadtree requires horizontal scan");
        result.assign(count, palette.front());
        unsigned nodes = 0;
        std::function<void(unsigned, unsigned, unsigned, unsigned, unsigned)> node;
        node = [&](unsigned x, unsigned y, unsigned w, unsigned h, unsigned depth) {
            Require(depth <= 16 && ++nodes <= 2 * count, "Quadtree expansion exceeds limit");
            if (r.ReadBits(1) != 0) {
                const auto pixel = local_color();
                for (unsigned dy = 0; dy < h; ++dy)
                    std::fill_n(result.begin() + (y + dy) * size.width + x, w, pixel);
            } else {
                Require(w != 1 || h != 1, "Quadtree splits single pixel");
                if (w == 1) {
                    node(x, y, w, h / 2, depth + 1);
                    node(x, y + h / 2, w, h - h / 2, depth + 1);
                } else if (h == 1) {
                    node(x, y, w / 2, h, depth + 1);
                    node(x + w / 2, y, w - w / 2, h, depth + 1);
                } else {
                    node(x, y, w / 2, h / 2, depth + 1);
                    node(x + w / 2, y, w - w / 2, h / 2, depth + 1);
                    node(x, y + h / 2, w / 2, h - h / 2, depth + 1);
                    node(x + w / 2, y + h / 2, w - w / 2, h - h / 2, depth + 1);
                }
            }
        };
        node(0, 0, size.width, size.height, 0);
    } else if (algorithm == 8) {
        Pixels indices(count, 0);
        for (unsigned bit = 0; bit < bits; ++bit) {
            if (r.ReadBits(1) == 0) {
                for (auto& index : indices)
                    index = static_cast<std::uint16_t>(index | (r.ReadBits(1) << bit));
            } else {
                auto value = r.ReadBits(1);
                unsigned position = 0;
                while (position < count) {
                    const auto length = r.ReadRangeCompactV3(count - position - 1) + 1;
                    if (value != 0) {
                        for (std::uint64_t i = 0; i < length; ++i)
                            indices[position + i] = static_cast<std::uint16_t>(indices[position + i] | (1u << bit));
                    }
                    position += static_cast<unsigned>(length);
                    value ^= 1;
                }
            }
        }
        for (const auto index : indices) {
            Require(index < palette.size(), "Bitplane index out of range");
            result.push_back(palette[index]);
        }
    } else throw DecodeError("Invalid v3 algorithm dispatch");
    Require(result.size() == count, "Invalid decoded pixel count");
    return result;
}

Pixels FromScan(const Pixels& linear, Dimensions size, unsigned scan) {
    Pixels output(linear.size());
    for (unsigned i = 0; i < linear.size(); ++i) {
        unsigned x, y;
        if (scan == 0 || scan == 2) {
            y = i / size.width; x = i % size.width;
            if (scan == 2 && y % 2 != 0) x = size.width - 1 - x;
        } else {
            x = i / size.height; y = i % size.height;
            if (scan == 3 && x % 2 != 0) y = size.height - 1 - y;
        }
        output[y * size.width + x] = linear[i];
    }
    return output;
}

struct Bounds { unsigned x, y, width, height; };
Bounds ReadBounds(BitReader& r, Dimensions size, bool compact) {
    const auto x = r.ReadBits(compact ? Bits(size.width - 1) : 8);
    const auto y = r.ReadBits(compact ? Bits(size.height - 1) : 8);
    Require(x < size.width && y < size.height, "Region origin outside image");
    const auto width = r.ReadBits(compact ? Bits(size.width - x - 1) : 8) + 1;
    const auto height = r.ReadBits(compact ? Bits(size.height - y - 1) : 8) + 1;
    Require(width <= size.width - x && height <= size.height - y, "Region exceeds image");
    return {x, y, width, height};
}

Bounds ReadDeltaBounds(BitReader& r, Dimensions size, Bounds previous) {
    const auto delta = [&]() {
        const auto value = r.ReadCompactV3();
        return value % 2 == 0 ? static_cast<std::int64_t>(value / 2) :
                               -static_cast<std::int64_t>((value + 1) / 2);
    };
    const auto x = static_cast<std::int64_t>(previous.x) + delta();
    const auto y = static_cast<std::int64_t>(previous.y) + delta();
    const auto w = static_cast<std::int64_t>(previous.width) + delta();
    const auto h = static_cast<std::int64_t>(previous.height) + delta();
    Require(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= size.width && y + h <= size.height,
            "Delta region outside image");
    return {static_cast<unsigned>(x), static_cast<unsigned>(y),
            static_cast<unsigned>(w), static_cast<unsigned>(h)};
}

struct RegionHeader { unsigned algorithm, scan; bool hybrid; };
RegionHeader ReadRegionHeader(BitReader& r, bool allow_hybrid) {
    auto algorithm = r.ReadBits(5);
    const bool hybrid = allow_hybrid && algorithm == 31;
    if (hybrid) algorithm = r.ReadBits(5);
    Require(algorithm < 16, "Unknown region algorithm");
    const bool compact = algorithm == 0 || algorithm == 1 || algorithm == 4;
    const auto scan = compact ? 0u : r.ReadBits(2);
    return {algorithm, scan, hybrid};
}

Pixels ReadRegions(BitReader& r, Dimensions size, unsigned count, bool compact,
                   unsigned color_bits, unsigned palette_size, bool implicit_white,
                   unsigned profile) {
    Require(count > 0 && count <= 32, "Invalid region count");
    const auto background = implicit_white ? 0u : r.ReadBits(color_bits);
    const bool common = compact && r.ReadBits(1) != 0;
    const bool delta = compact && r.ReadBits(1) != 0;
    const bool shared = compact && r.ReadBits(1) != 0;
    const auto common_header = common ? ReadRegionHeader(r, true) : RegionHeader{0, 0, false};
    const auto palette = shared ? ReadLocalPalette(r, color_bits, palette_size) : Pixels{};
    Pixels pixels(size.width * size.height, static_cast<std::uint16_t>(background));
    Bounds previous{};
    for (unsigned i = 0; i < count; ++i) {
        const auto bounds = delta && i != 0 ? ReadDeltaBounds(r, size, previous) : ReadBounds(r, size, compact);
        previous = bounds;
        const bool individual = common_header.hybrid ? r.ReadBits(1) != 0 : !common;
        const auto header = individual ? ReadRegionHeader(r, false) : common_header;
        const Dimensions local_size{bounds.width, bounds.height};
        const auto linear = ReadBlock(r, local_size, header.algorithm, header.scan, color_bits,
                                      palette_size, implicit_white, profile,
                                      static_cast<int>(background), shared ? &palette : nullptr);
        const auto decoded = FromScan(linear, local_size, header.scan);
        for (unsigned row = 0; row < bounds.height; ++row)
            std::copy_n(decoded.begin() + row * bounds.width, bounds.width,
                        pixels.begin() + (bounds.y + row) * size.width + bounds.x);
    }
    return pixels;
}
}

V3Raster DecodeV3Pixels(const std::vector<std::uint8_t>& input, unsigned pixel_budget) {
    Require(pixel_budget <= 65536, "V3 pixel budget may only be lowered");
    Require(input.size() <= kImageInputLimit && input.size() >= 5, "Invalid v3 input length");
    if (input[0] != 0x13) throw UnsupportedDecode("Expected portable MCOimg v3 BIN");
    const auto header = input[2];
    const unsigned scan = (header >> 4) & 3;
    const bool implicit_white = (header & 0x40) != 0;
    const auto palette = Palette(header & 15);
    const auto color_bits = Bits(static_cast<std::uint32_t>(palette.size() - 1));
    BitReader reader(input.data() + 3, input.size() - 3);
    const auto size = ReadCanvasSize(reader);
    Require(size.width * size.height <= pixel_budget, "V4 raster pixel budget exceeded");
    const auto tag = reader.ReadBits(8);
    const auto container = tag >> 5, context = tag & 31;
    const auto algorithm = container <= 3 ? context : 0;
    Require(algorithm < 16, "Unknown v3 algorithm");
    const bool compact = algorithm == 0 || algorithm == 1 || algorithm == 4;
    Require(container != 0 || !compact, "Block requires compact header");
    Require(container != 1 || compact, "Invalid compact algorithm");
    Require((container != 1 && container < 4) || scan == 0, "Invalid top-level scan");
    Require(container != 3 || !compact || scan == 0, "Invalid compact bounds scan");
    Require(!implicit_white || container >= 2 || algorithm == 3 || algorithm == 4 || algorithm == 15,
            "Invalid implicit background flag");
    const auto transparent = (header & 0x80) != 0 ? static_cast<int>(reader.ReadBits(color_bits)) : -1;
    Pixels pixels;
    if (container == 0 || container == 1) {
        pixels = FromScan(ReadBlock(reader, size, algorithm, scan, color_bits,
                                   static_cast<unsigned>(palette.size()), implicit_white,
                                   header & 15), size, scan);
    } else if (container == 2 || container == 3) {
        const auto background = implicit_white ? 0u : reader.ReadBits(color_bits);
        const auto bounds = ReadBounds(reader, size, container == 3);
        const Dimensions cropped_size{bounds.width, bounds.height};
        const auto cropped = FromScan(ReadBlock(reader, cropped_size, algorithm, scan, color_bits,
                                     static_cast<unsigned>(palette.size()), implicit_white,
                                     header & 15, static_cast<int>(background)), cropped_size, scan);
        pixels.assign(size.width * size.height, static_cast<std::uint16_t>(background));
        for (unsigned row = 0; row < bounds.height; ++row)
            std::copy_n(cropped.begin() + row * bounds.width, bounds.width,
                        pixels.begin() + (bounds.y + row) * size.width + bounds.x);
    } else if (container == 4 || container == 5) {
        pixels = ReadRegions(reader, size, context + 1, container == 5, color_bits,
                             static_cast<unsigned>(palette.size()), implicit_white, header & 15);
    } else if (container == 6) {
        Require(!implicit_white || context == 0, "Invalid implicit solid context");
        const auto low_bits = std::min(5u, color_bits);
        Require(context < (1u << low_bits), "Solid context out of range");
        const auto color = implicit_white ? 0u : (context | (reader.ReadBits(color_bits - low_bits) << low_bits));
        Require(color < palette.size(), "Solid color out of range");
        pixels.assign(size.width * size.height, static_cast<std::uint16_t>(color));
    } else if (container == 7) {
        const auto background = implicit_white ? 0u : reader.ReadBits(color_bits);
        const auto local_palette = ReadLocalPalette(reader, color_bits, static_cast<unsigned>(palette.size()));
        const auto bits = Bits(static_cast<unsigned>(local_palette.size() - 1));
        const auto count = context + (reader.ReadBits(1) << 5) + 1;
        pixels.assign(size.width * size.height, static_cast<std::uint16_t>(background));
        for (unsigned i = 0; i < count; ++i) {
            const auto bounds = ReadBounds(reader, size, true);
            const auto color = reader.ReadBits(bits);
            Require(color < local_palette.size(), "Solid rect color index out of range");
            for (unsigned row = 0; row < bounds.height; ++row)
                std::fill_n(pixels.begin() + (bounds.y + row) * size.width + bounds.x,
                            bounds.width, local_palette[color]);
        }
    } else throw DecodeError("Invalid v3 container dispatch");
    reader.FinishV3();
    for (const auto pixel : pixels) Require(pixel < palette.size(), "Decoded color out of range");
    const auto alpha = transparent < 0 ? std::optional<std::uint16_t>{} :
                                        std::optional<std::uint16_t>{static_cast<std::uint16_t>(transparent)};
    return {size.width, size.height, header & 15u, alpha, std::move(pixels)};
}
Image DecodeV3(const std::vector<std::uint8_t>& input) {
    const auto raster = DecodeV3Pixels(input);
    const auto palette = Palette(raster.profile);
    Image image{raster.width, raster.height, 3, {}};
    image.rgba.resize(raster.pixels.size() * 4);
    for (std::size_t i = 0; i < raster.pixels.size(); ++i) {
        if (raster.transparent && raster.pixels[i] == *raster.transparent) continue;
        const auto argb = palette[raster.pixels[i]];
        image.rgba[i * 4] = static_cast<std::uint8_t>(argb >> 16);
        image.rgba[i * 4 + 1] = static_cast<std::uint8_t>(argb >> 8);
        image.rgba[i * 4 + 2] = static_cast<std::uint8_t>(argb);
        image.rgba[i * 4 + 3] = static_cast<std::uint8_t>(argb >> 24);
    }
    return image;
}
}
