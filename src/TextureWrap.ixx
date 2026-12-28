export module fungl:texture_wrap;

import std;

export namespace fungl
{
    // What a sprite samples outside its texture.
    enum class TextureWrap : std::uint8_t
    {
        Clamp,
        Repeat
    };
}
