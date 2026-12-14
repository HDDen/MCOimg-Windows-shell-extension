#pragma once
#include <string>

namespace mcoimg::font_detail {
// Rendering copy only: CRLF becomes LF, TAB becomes one ASCII space.
// Standalone CR is retained for control-glyph/whitespace handling.
// Embedded NUL is retained for nominal control-glyph shaping.
std::u16string NormalizeParagraphInput(const std::u16string& text);
}
