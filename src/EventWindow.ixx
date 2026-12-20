export module fungl:event_window;

import std;

export namespace fungl
{
    struct EventWindow
    {
        enum class Type : std::uint8_t
        {
            Unknown,
            Closed,
            Resized,
            Focused,
            LostFocus,
            RedrawRequested
        };

        Type type{Type::Unknown};
    };
}
