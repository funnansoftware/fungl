export module fungl:texture_filter;

import std;

export namespace fungl
{
    // How a sprite samples its texture between texels.
    enum class TextureFilter : std::uint8_t
    {
        Nearest,
        Linear
    };
}
