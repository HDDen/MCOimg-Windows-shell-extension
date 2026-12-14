#include "scaling.h"
#include <algorithm>
#include <stdexcept>

namespace mcoimg {
Size FitSize(Size source, Size bounds) {
    if (!source.width || !source.height ||
        source.width > kMaximumDisplaySide || source.height > kMaximumDisplaySide ||
        !bounds.width || !bounds.height ||
        bounds.width > kMaximumPreviewSide || bounds.height > kMaximumPreviewSide) {
        throw std::invalid_argument("Invalid image or preview dimensions");
    }
    const auto integer_scale = std::min(bounds.width / source.width, bounds.height / source.height);
    if (integer_scale) return {source.width * integer_scale, source.height * integer_scale};
    if (std::uint64_t(bounds.width) * source.height <= std::uint64_t(bounds.height) * source.width) {
        return {bounds.width, std::max(1u, static_cast<std::uint32_t>(
            std::uint64_t(source.height) * bounds.width / source.width))};
    }
    return {std::max(1u, static_cast<std::uint32_t>(
        std::uint64_t(source.width) * bounds.height / source.height)), bounds.height};
}

Size FitDisplaySize(Size source, Size bounds) {
    FitSize(source, bounds); // Shared dimension validation.
    if (std::uint64_t(bounds.width) * source.height <= std::uint64_t(bounds.height) * source.width)
        return {bounds.width, std::max(1u, static_cast<std::uint32_t>(std::uint64_t(source.height) * bounds.width / source.width))};
    return {std::max(1u, static_cast<std::uint32_t>(std::uint64_t(source.width) * bounds.height / source.height)), bounds.height};
}
Image ScaleNearest(const Image& source, Size bounds) {
    const auto size = FitSize({source.width, source.height}, bounds);
    return ResizeNearestTo(source, size);
}
Image ResizeNearestTo(const Image& source, Size size) {
    FitSize({source.width, source.height}, size); // Validate both surfaces before allocation.
    if (source.rgba.size() != std::uint64_t(source.width) * source.height * 4) {
        throw std::invalid_argument("RGBA buffer size mismatch");
    }
    Image output{size.width, size.height, source.format_version,
        std::vector<std::uint8_t>(static_cast<std::size_t>(size.width) * size.height * 4)};
    for (std::uint32_t y = 0; y < size.height; ++y) {
        const auto sy = std::uint64_t(y) * source.height / size.height;
        for (std::uint32_t x = 0; x < size.width; ++x) {
            const auto sx = std::uint64_t(x) * source.width / size.width;
            const auto input_index = static_cast<std::size_t>((sy * source.width + sx) * 4);
            const auto output_index = (static_cast<std::size_t>(y) * size.width + x) * 4;
            std::copy_n(source.rgba.data() + input_index, 4, output.rgba.data() + output_index);
        }
    }
    return output;
}
}
