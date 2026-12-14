#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
// Reads after the extended subopcode (groups are handled by the scope parser).
// Budgets are remaining expanded resources, including complete copied trees,
// checked before allocating paths or copying history figures.
std::vector<V4Figure> ReadV4Extended(unsigned command, BitReader& reader, const V4Header& header,
    V4Style& style, const std::vector<V4Figure>& scene, const std::vector<std::size_t>& history,
    unsigned figure_budget, unsigned point_budget, unsigned text_budget);
}
