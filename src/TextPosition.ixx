export module fungl:text_position;

import std;

export namespace fungl
{
    // An insertion point on a visual line. Columns count Unicode code points.
    struct TextPosition
    {
        std::size_t line{};
        std::size_t column{};

        constexpr auto operator==(const TextPosition&) const noexcept -> bool = default;
    };
}
