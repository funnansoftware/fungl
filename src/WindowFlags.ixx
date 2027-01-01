export module fungl:window_flags;

import std;

export namespace fungl
{
    // Choose a window's creation behavior.
    enum class WindowFlags : std::uint8_t
    {
        None = 0b00000000,
        Resizable = 0b00000001,
        Fullscreen = 0b00000010,
        Hidden = 0b00000100
    };
}
