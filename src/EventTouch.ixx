export module fungl:event_touch;

import std;
import :point;

export namespace fungl
{
    struct EventTouch
    {
        enum class Type : std::uint8_t
        {
            Pressed,
            Moved,
            Released,
            Canceled
        };

        Type type{Type::Pressed};
        std::uint64_t device{};
        std::uint64_t finger{};
        // Both position and motion are in the same window units as drawing.
        Point position{};
        Point delta{};
        float pressure{};
        bool synthetic{};
    };
}
