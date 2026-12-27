export module fungl:event_keyboard;

import std;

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

        Type type{Type::Pressed};
        Key key{Key::Unknown};
        // The key's unshifted character under the active layout, or zero if it produces none.
        // Non-Latin layouts report Latin letters. Browsers report the modified character.
        char32_t character{};
        std::uint32_t device{};
        bool repeat{};
        bool shift{};
        bool control{};
        bool alt{};
        bool super{};
        bool capsLock{};
        bool numLock{};
        bool scrollLock{};
        bool altGr{};
    };
}
