export module fungl:text_line;

import std;
import :point;
import :size;

export namespace fungl
{
    struct TextLine
    {
        // Range in the original string, in Unicode code points. Excludes line breaks.
        std::size_t start{};
        std::size_t length{};
        Point position{};
        Size size{};
        float baseline{};

        constexpr auto operator==(const TextLine&) const noexcept -> bool = default;
    };
}
