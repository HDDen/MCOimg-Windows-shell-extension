#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
V4Figure ReadV4Raster(BitReader& reader, const V4Header& header, unsigned pixel_budget);
}
