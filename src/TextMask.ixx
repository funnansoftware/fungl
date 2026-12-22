export module fungl:text_mask;

import std;
import :size;

namespace fungl::detail
{
    // Text and TextureRun share this definition. A forward declaration in TextureRun triggers LNK1179 in MSVC Release builds.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct TextMask
    {
        Size size{};
        std::vector<std::uint8_t> pixels;
        bool nearest{};
    };
}
