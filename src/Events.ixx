export module fungl:events;

import std;

export namespace fungl
{
    struct EventWindow
    {
        enum class Type
        {
            Unknown,
            Closed,
            Resized,
            Focused,
            LostFocus
        };

        Type type{Type::Unknown};
    };

    using Event = std::variant<EventWindow>;
}