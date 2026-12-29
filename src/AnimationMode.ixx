export module fungl:animation_mode;

import std;

export namespace fungl
{
    enum class AnimationMode : std::uint8_t
    {
        Loop,
        Once
    };
}
