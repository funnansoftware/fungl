export module fungl:text_layout;

import std;
import :point;
import :size;
import :viewport;
export import :text_line;
export import :text_position;

namespace fungl::detail
{
    struct PreparedText;
}

export namespace fungl
{
    // An owning snapshot. All geometry includes the label's position and scale.
    class TextLayout
    {
    public:
        [[nodiscard]] auto size() const noexcept -> Size
        {
            return size_;
        }

        [[nodiscard]] auto lineAdvance() const noexcept -> int
        {
            return advance_;
        }

        [[nodiscard]] auto lines() const noexcept -> std::span<const TextLine>
        {
            return lines_;
        }

        [[nodiscard]] auto hitTest(Point point) const noexcept -> TextPosition;
        [[nodiscard]] auto caretPosition(TextPosition position) const noexcept -> Point;
        [[nodiscard]] auto offsetAt(TextPosition position) const noexcept -> std::size_t;
        // Prefer the following line when two visual lines share a soft wrap.
        [[nodiscard]] auto positionAt(std::size_t offset) const noexcept -> TextPosition;
        // Half-open source range in code points. Either endpoint can come first.
        [[nodiscard]] auto selectionRects(std::size_t first, std::size_t last) const -> std::vector<Viewport>;

    private:
        friend struct detail::PreparedText;
        TextLayout() = default;

        Size size_{};
        int advance_{};
        std::vector<TextLine> lines_;
        std::vector<std::vector<int>> stops_;
    };
}
