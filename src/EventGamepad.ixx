export module fungl:event_gamepad;

import std;

export namespace fungl
{
    struct EventGamepad
    {
        enum class Type : std::uint8_t
        {
            Unknown,
            Connected,
            Disconnected,
            Remapped,
            ButtonPressed,
            ButtonReleased,
            AxisMoved
        };

        enum class Button : std::uint8_t
        {
            Unknown,
            South,
            East,
            West,
            North,
            Back,
            Guide,
            Start,
            LeftStick,
            RightStick,
            LeftShoulder,
            RightShoulder,
            DPadUp,
            DPadDown,
            DPadLeft,
            DPadRight,
            Misc1,
            RightPaddle1,
            LeftPaddle1,
            RightPaddle2,
            LeftPaddle2,
            Touchpad,
            Misc2,
            Misc3,
            Misc4,
            Misc5,
            Misc6
        };

        enum class Axis : std::uint8_t
        {
            Unknown,
            LeftX,
            LeftY,
            RightX,
            RightY,
            LeftTrigger,
            RightTrigger
        };

        Type type{Type::Unknown};
        std::uint32_t device{};
        Button button{Button::Unknown};
        Axis axis{Axis::Unknown};
        float value{}; // Sticks range from -1 to 1. Triggers range from 0 to 1.
    };
}
