export module fungl:events;

import std;

export import :event_window;

export namespace fungl
{
    using Event = std::variant<EventWindow>;
}
