export module fungl:text_mask;

import std;
import :size;
import :texture_run;

namespace fungl::detail
{
    struct TextMask
    {
        Size size{};
        std::vector<std::uint8_t> pixels;
    };
}
