#pragma once
#include "decoder/bit_reader.h"

namespace mcoimg {
struct CanvasSize { unsigned width, height; };
// V3 and v4 use the same four canonical dimension forms.
CanvasSize ReadCanvasSize(BitReader& reader);
}
