#include "windows/font_text_input.h"
#include "decoder/bit_reader.h"

namespace mcoimg::font_detail {
std::u16string NormalizeParagraphInput(const std::u16string& text) {
    if (text.size() > 4096) throw UnsupportedDecode("Paragraph text limit exceeded before normalization");
    std::u16string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = text[i];
        if (c == u'\r' && i + 1 < text.size() && text[i + 1] == u'\n') {
            result.push_back(u'\n');
            ++i;
        } else result.push_back(c == u'\t' ? u' ' : c);
    }
    return result;
}
}
