#pragma once
#include "windows/memory_font.h"

namespace mcoimg::font_detail {
struct TextRow { NativeShapedRun run; float width; bool forced_break = false; };
// By default ASCII words separated by one space; cluster mode also accepts
// Latin/Cyrillic letters, marks, punctuation, NBSP and ASCII space runs.
// Optional Unicode boundary maps may split tokens, never shaped clusters.
// Trailing/soft-break spaces are trimmed; leading spaces retain their advance
// unless continuing whitespace trimming from a preceding forced cluster break.
// Glyphs are never reshaped or split inside
// a shaping cluster. An oversized cluster retains its advance and terminates
// its same-word fragment; painting clips only at the output canvas.
std::vector<TextRow> WrapWords(const std::u16string& text, const NativeShapedRun& shaped,
                             unsigned width, std::size_t line_budget, bool split_clusters = false,
                             bool trim_leading = false, const std::vector<std::uint8_t>* breaks = nullptr);
}
