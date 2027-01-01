export module fungl:event_keyboard;

import std;
export import :enum_flags;

export namespace fungl
{
    struct EventKeyboard
    {
        enum class Type : std::uint8_t
        {
            Pressed,
            Released
        };

        // Physical key positions use the labels of a US keyboard.
        enum class Key : std::uint8_t
        {
            Unknown,
            A,
            B,
            C,
            D,
            E,
            F,
            G,
            H,
            I,
            J,
            K,
            L,
            M,
            N,
            O,
            P,
            Q,
            R,
            S,
            T,
            U,
            V,
            W,
            X,
            Y,
            Z,

            Digit0,
            Digit1,
            Digit2,
            Digit3,
            Digit4,
            Digit5,
            Digit6,
            Digit7,
            Digit8,
            Digit9,

            F1,
            F2,
            F3,
            F4,
            F5,
            F6,
            F7,
            F8,
            F9,
            F10,
            F11,
            F12,
            F13,
            F14,
            F15,
            F16,
            F17,
            F18,
            F19,
            F20,
            F21,
            F22,
            F23,
            F24,

            Escape,
            Enter,
            Backspace,
            Tab,
            Space,
            CapsLock,
            PrintScreen,
            ScrollLock,
            Pause,
            Insert,
            Delete,
            Home,
            End,
            PageUp,
            PageDown,
            Left,
            Right,
            Up,
            Down,

            Minus,
            Equals,
            LeftBracket,
            RightBracket,
            Backslash,
            NonUsHash,
            NonUsBackslash,
            Semicolon,
            Apostrophe,
            Grave,
            Comma,
            Period,
            Slash,

            LeftControl,
            RightControl,
            LeftShift,
            RightShift,
            LeftAlt,
            RightAlt,
            LeftSuper,
            RightSuper,
            Application,
            Menu,
            Mode,

            NumLock,
            Numpad0,
            Numpad1,
            Numpad2,
            Numpad3,
            Numpad4,
            Numpad5,
            Numpad6,
            Numpad7,
            Numpad8,
            Numpad9,
            NumpadDivide,
            NumpadMultiply,
            NumpadMinus,
            NumpadPlus,
            NumpadEnter,
            NumpadPeriod,
            NumpadComma,
            NumpadEquals,

            Mute,
            VolumeUp,
            VolumeDown,
            MediaPlayPause,
            MediaPlay,
            MediaPause,
            MediaStop,
            MediaNextTrack,
            MediaPreviousTrack,
        };

        // Either side of a modifier key sets the same flag.
        enum class Modifiers : std::uint8_t
        {
            None = 0b00000000,
            Shift = 0b00000001,
            Control = 0b00000010,
            Alt = 0b00000100,
            Super = 0b00001000,
            CapsLock = 0b00010000,
            NumLock = 0b00100000,
            ScrollLock = 0b01000000,
            AltGr = 0b10000000
        };

        // The key's unshifted character under the active layout, or zero if it produces none.
        // Non-Latin layouts report Latin letters. Browsers report the modified character.
        char32_t character{};
        std::uint32_t device{};
        Type type{Type::Pressed};
        Key key{Key::Unknown};
        EnumFlags<Modifiers> modifiers{Modifiers::None};
        bool repeat{};

        // Format this event's layout and modifier snapshot, independent of text entry.
        [[nodiscard]] auto shortcutLabel() const -> std::string;
    };
}
