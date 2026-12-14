#include "windows/font_resource.h"
#include "windows/resource_ids.h"
#include "decoder/bit_reader.h"

namespace mcoimg {
std::vector<std::uint8_t> ReadEmbeddedFont(HMODULE module) {
    if (!module) throw DecodeError("Missing font resource module");
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(MCOIMG_INTER_FONT_RESOURCE), MAKEINTRESOURCEW(10));
    if (!resource) throw DecodeError("Embedded font resource unavailable");
    const auto size = SizeofResource(module, resource);
    if (size == 0 || size > kFontResourceLimit) throw DecodeError("Invalid embedded font resource size");
    const auto loaded = LoadResource(module, resource);
    const auto bytes = loaded ? static_cast<const std::uint8_t*>(LockResource(loaded)) : nullptr;
    if (!bytes) throw DecodeError("Cannot access embedded font resource");
    // Resource storage belongs to the module; LoadResource handles are not freed.
    return {bytes, bytes + size};
}
}
