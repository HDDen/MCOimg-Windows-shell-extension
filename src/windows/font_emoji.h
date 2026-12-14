#pragma once
#include "windows/font_paragraph_internal.h"
struct ID2D1RenderTarget;

namespace mcoimg {
bool ContainsEmojiText(const std::u16string& text);
class EmojiTextPlan {
public:
    static std::unique_ptr<EmojiTextPlan> Prepare(const NativeFont& font, const TextSceneLayer& layer,
                                                Size canvas, TextParagraphLimits limits);
    ~EmojiTextPlan();
    font_detail::TextWork Work() const;
    void Paint(Image& image, std::size_t& masks, std::size_t mask_limit);
    // Draw the logical layout into a caller-owned transformed display surface.
    void Draw(ID2D1RenderTarget* target);
private:
    struct State;
    explicit EmojiTextPlan(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};
}
