#include "decoder/image_decoder.h"
#include "rendering/v4_renderer.h"
#include <stdexcept>

namespace mcoimg {
Image DecodeImage(const std::vector<std::uint8_t>& input, InputKind kind, const V4ImageRenderer& render_v4) {
    if (kind != InputKind::bin && kind != InputKind::image) throw std::invalid_argument("Invalid image input kind");
    const auto limit = kind == InputKind::bin ? kBinInputLimit : kImageInputLimit;
    if (input.size() > limit) throw ImageTooLarge();
    if (input.empty()) throw DecodeError("Empty MCOimg input");
    if (input[0] == 0x13) return DecodeV3(input);
    if (input[0] != 0x14) throw UnknownImageFormat();
    const auto document = ParseV4Document(input);
    auto image = render_v4 ? render_v4(document) : RenderV4(document);
    if (image.width != document.header.size.width || image.height != document.header.size.height ||
        image.format_version != 4 || image.rgba.size() != static_cast<std::size_t>(image.width) * image.height * 4)
        throw DecodeError("Invalid V4 renderer output");
    return image;
}
}
