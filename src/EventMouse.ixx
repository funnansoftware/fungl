export module fungl:event_mouse;

import std;
import :point;

export namespace fungl
{
    struct EventMouse
    {
        enum class Type : std::uint8_t
        {
            Moved,
            ButtonPressed,
            ButtonReleased,
            WheelScrolled,
            Entered,
            Left
        };

        enum class Button : std::uint8_t
        {
            Unknown,
            Left,
            Middle,
            Right,
            X1,
            X2
        };

        Type type{Type::Moved};
        std::uint32_t device{};
        Point position{};
        // Motion uses window units. Wheel amounts are positive to the right and up.
        Point delta{};
        Button button{Button::Unknown};
        std::uint8_t clicks{};
        bool synthetic{};
    };
}
