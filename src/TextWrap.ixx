export module fungl:text_wrap;

import std;

export namespace fungl
{
    enum class TextWrap : std::uint8_t
    {
        None,
        Word,
        Character
    };
}
