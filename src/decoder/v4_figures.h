#pragma once
#include "decoder/v4_document.h"

namespace mcoimg {
struct V4Resources { std::uint64_t figures, points, text_bytes; };
// Every stored node counts, including group containers and their descendants.
V4Resources V4FigureResources(const V4Figure& figure);
void ValidateV4Figure(const V4Figure& figure, const V4Header& header);
V4Figure RepeatV4Figure(const V4Figure& source, V4Point delta, V4Style style, const V4Header& header);
}
