#pragma once
#include "decoder/v4_document.h"
#include "input/bounded_stream.h"
#include <functional>

namespace mcoimg {
class UnknownImageFormat : public DecodeError {
public:
    UnknownImageFormat() : DecodeError("Not a supported MCOimg binary version") {}
};
class ImageTooLarge : public DecodeError {
public:
    ImageTooLarge() : DecodeError("MCOimg input exceeds the selected file limit") {}
};
using V4ImageRenderer = std::function<Image(const V4Document&)>;
// Selects only portable binary v3 (0x13) or v4 (0x14). No text/Base91 sniffing.
// Size validation precedes format inspection and renderer invocation.
// An empty callback uses the portable non-text RenderV4 implementation.
Image DecodeImage(const std::vector<std::uint8_t>& input, InputKind kind,
                  const V4ImageRenderer& render_v4 = {});
}
