#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
struct V4TextState { unsigned align, font_size; };
// Called after the second escape's TEXT subopcode; width is never sticky.
V4Figure ReadV4Text(BitReader& reader, const V4Header& header, V4Style style,
                   V4TextState& state, unsigned byte_budget);
}
