module;

#include <SDL3/SDL.h>

module fungl:keyboard_event;

import std;
import :event_keyboard;
import :input_state;

namespace fungl::detail
{
    // Unmapped scancodes retain Key::Unknown. The public enumeration is independent of SDL's numbering.
    constexpr auto KeyboardKeys = []
    {
        using enum EventKeyboard::Key;
        std::array<EventKeyboard::Key, SDL_SCANCODE_COUNT> keys{};
        keys[SDL_SCANCODE_A] = A;
        keys[SDL_SCANCODE_B] = B;
        keys[SDL_SCANCODE_C] = C;
        keys[SDL_SCANCODE_D] = D;
        keys[SDL_SCANCODE_E] = E;
        keys[SDL_SCANCODE_F] = F;
        keys[SDL_SCANCODE_G] = G;
        keys[SDL_SCANCODE_H] = H;
        keys[SDL_SCANCODE_I] = I;
        keys[SDL_SCANCODE_J] = J;
        keys[SDL_SCANCODE_K] = K;
        keys[SDL_SCANCODE_L] = L;
        keys[SDL_SCANCODE_M] = M;
        keys[SDL_SCANCODE_N] = N;
        keys[SDL_SCANCODE_O] = O;
        keys[SDL_SCANCODE_P] = P;
        keys[SDL_SCANCODE_Q] = Q;
        keys[SDL_SCANCODE_R] = R;
        keys[SDL_SCANCODE_S] = S;
        keys[SDL_SCANCODE_T] = T;
        keys[SDL_SCANCODE_U] = U;
        keys[SDL_SCANCODE_V] = V;
        keys[SDL_SCANCODE_W] = W;
        keys[SDL_SCANCODE_X] = X;
        keys[SDL_SCANCODE_Y] = Y;
        keys[SDL_SCANCODE_Z] = Z;

        keys[SDL_SCANCODE_0] = Digit0;
        keys[SDL_SCANCODE_1] = Digit1;
        keys[SDL_SCANCODE_2] = Digit2;
        keys[SDL_SCANCODE_3] = Digit3;
        keys[SDL_SCANCODE_4] = Digit4;
        keys[SDL_SCANCODE_5] = Digit5;
        keys[SDL_SCANCODE_6] = Digit6;
        keys[SDL_SCANCODE_7] = Digit7;
        keys[SDL_SCANCODE_8] = Digit8;
        keys[SDL_SCANCODE_9] = Digit9;

        keys[SDL_SCANCODE_F1] = F1;
        keys[SDL_SCANCODE_F2] = F2;
        keys[SDL_SCANCODE_F3] = F3;
        keys[SDL_SCANCODE_F4] = F4;
        keys[SDL_SCANCODE_F5] = F5;
        keys[SDL_SCANCODE_F6] = F6;
        keys[SDL_SCANCODE_F7] = F7;
        keys[SDL_SCANCODE_F8] = F8;
        keys[SDL_SCANCODE_F9] = F9;
        keys[SDL_SCANCODE_F10] = F10;
        keys[SDL_SCANCODE_F11] = F11;
        keys[SDL_SCANCODE_F12] = F12;
        keys[SDL_SCANCODE_F13] = F13;
        keys[SDL_SCANCODE_F14] = F14;
        keys[SDL_SCANCODE_F15] = F15;
        keys[SDL_SCANCODE_F16] = F16;
        keys[SDL_SCANCODE_F17] = F17;
        keys[SDL_SCANCODE_F18] = F18;
        keys[SDL_SCANCODE_F19] = F19;
        keys[SDL_SCANCODE_F20] = F20;
        keys[SDL_SCANCODE_F21] = F21;
        keys[SDL_SCANCODE_F22] = F22;
        keys[SDL_SCANCODE_F23] = F23;
        keys[SDL_SCANCODE_F24] = F24;

        keys[SDL_SCANCODE_ESCAPE] = Escape;
        keys[SDL_SCANCODE_RETURN] = Enter;
        keys[SDL_SCANCODE_BACKSPACE] = Backspace;
        keys[SDL_SCANCODE_TAB] = Tab;
        keys[SDL_SCANCODE_SPACE] = Space;
        keys[SDL_SCANCODE_CAPSLOCK] = CapsLock;
        keys[SDL_SCANCODE_PRINTSCREEN] = PrintScreen;
        keys[SDL_SCANCODE_SCROLLLOCK] = ScrollLock;
        keys[SDL_SCANCODE_PAUSE] = Pause;
        keys[SDL_SCANCODE_INSERT] = Insert;
        keys[SDL_SCANCODE_DELETE] = Delete;
        keys[SDL_SCANCODE_HOME] = Home;
        keys[SDL_SCANCODE_END] = End;
        keys[SDL_SCANCODE_PAGEUP] = PageUp;
        keys[SDL_SCANCODE_PAGEDOWN] = PageDown;
        keys[SDL_SCANCODE_LEFT] = Left;
        keys[SDL_SCANCODE_RIGHT] = Right;
        keys[SDL_SCANCODE_UP] = Up;
        keys[SDL_SCANCODE_DOWN] = Down;

        keys[SDL_SCANCODE_MINUS] = Minus;
        keys[SDL_SCANCODE_EQUALS] = Equals;
        keys[SDL_SCANCODE_LEFTBRACKET] = LeftBracket;
        keys[SDL_SCANCODE_RIGHTBRACKET] = RightBracket;
        keys[SDL_SCANCODE_BACKSLASH] = Backslash;
        keys[SDL_SCANCODE_NONUSHASH] = NonUsHash;
        keys[SDL_SCANCODE_NONUSBACKSLASH] = NonUsBackslash;
        keys[SDL_SCANCODE_SEMICOLON] = Semicolon;
        keys[SDL_SCANCODE_APOSTROPHE] = Apostrophe;
        keys[SDL_SCANCODE_GRAVE] = Grave;
        keys[SDL_SCANCODE_COMMA] = Comma;
        keys[SDL_SCANCODE_PERIOD] = Period;
        keys[SDL_SCANCODE_SLASH] = Slash;

        keys[SDL_SCANCODE_LCTRL] = LeftControl;
        keys[SDL_SCANCODE_RCTRL] = RightControl;
        keys[SDL_SCANCODE_LSHIFT] = LeftShift;
        keys[SDL_SCANCODE_RSHIFT] = RightShift;
        keys[SDL_SCANCODE_LALT] = LeftAlt;
        keys[SDL_SCANCODE_RALT] = RightAlt;
        keys[SDL_SCANCODE_LGUI] = LeftSuper;
        keys[SDL_SCANCODE_RGUI] = RightSuper;
        keys[SDL_SCANCODE_APPLICATION] = Application;
        keys[SDL_SCANCODE_MENU] = Menu;
        keys[SDL_SCANCODE_MODE] = Mode;

        keys[SDL_SCANCODE_NUMLOCKCLEAR] = NumLock;
        keys[SDL_SCANCODE_KP_0] = Numpad0;
        keys[SDL_SCANCODE_KP_1] = Numpad1;
        keys[SDL_SCANCODE_KP_2] = Numpad2;
        keys[SDL_SCANCODE_KP_3] = Numpad3;
        keys[SDL_SCANCODE_KP_4] = Numpad4;
        keys[SDL_SCANCODE_KP_5] = Numpad5;
        keys[SDL_SCANCODE_KP_6] = Numpad6;
        keys[SDL_SCANCODE_KP_7] = Numpad7;
        keys[SDL_SCANCODE_KP_8] = Numpad8;
        keys[SDL_SCANCODE_KP_9] = Numpad9;
        keys[SDL_SCANCODE_KP_DIVIDE] = NumpadDivide;
        keys[SDL_SCANCODE_KP_MULTIPLY] = NumpadMultiply;
        keys[SDL_SCANCODE_KP_MINUS] = NumpadMinus;
        keys[SDL_SCANCODE_KP_PLUS] = NumpadPlus;
        keys[SDL_SCANCODE_KP_ENTER] = NumpadEnter;
        keys[SDL_SCANCODE_KP_PERIOD] = NumpadPeriod;
        keys[SDL_SCANCODE_KP_COMMA] = NumpadComma;
        keys[SDL_SCANCODE_KP_EQUALS] = NumpadEquals;

        keys[SDL_SCANCODE_MUTE] = Mute;
        keys[SDL_SCANCODE_VOLUMEUP] = VolumeUp;
        keys[SDL_SCANCODE_VOLUMEDOWN] = VolumeDown;
        keys[SDL_SCANCODE_MEDIA_PLAY_PAUSE] = MediaPlayPause;
        keys[SDL_SCANCODE_MEDIA_PLAY] = MediaPlay;
        keys[SDL_SCANCODE_MEDIA_PAUSE] = MediaPause;
        keys[SDL_SCANCODE_MEDIA_STOP] = MediaStop;
        keys[SDL_SCANCODE_MEDIA_NEXT_TRACK] = MediaNextTrack;
        keys[SDL_SCANCODE_MEDIA_PREVIOUS_TRACK] = MediaPreviousTrack;
        return keys;
    }();

    namespace
    {
        // Masked keycodes name keys without a character. Those below space and Delete are control codes.
        [[nodiscard]] constexpr auto KeyCharacter(SDL_Keycode key) noexcept -> char32_t
        {
            const bool printable = (key & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK)) == 0 && key >= SDLK_SPACE && key != SDLK_DELETE;
            return printable ? static_cast<char32_t>(key) : U'\0';
        }

        [[nodiscard]] constexpr auto KeyModifiers(SDL_Keymod state) noexcept -> EnumFlags<EventKeyboard::Modifiers>
        {
            using enum EventKeyboard::Modifiers;
            constexpr std::array mappings{
                std::pair{SDL_KMOD_SHIFT, Shift},       std::pair{SDL_KMOD_CTRL, Control},  std::pair{SDL_KMOD_ALT, Alt},
                std::pair{SDL_KMOD_GUI, Super},         std::pair{SDL_KMOD_CAPS, CapsLock}, std::pair{SDL_KMOD_NUM, NumLock},
                std::pair{SDL_KMOD_SCROLL, ScrollLock}, std::pair{SDL_KMOD_MODE, AltGr},
            };
            EnumFlags<EventKeyboard::Modifiers> modifiers;

            for (const auto& [mask, modifier] : mappings)
            {
                if ((state & mask) != 0)
                {
                    modifiers.set(modifier);
                }
            }

            return modifiers;
        }
    }

    [[nodiscard]] extern auto PhysicalKeyName(EventKeyboard::Key key) -> std::string_view
    {
        if (key != EventKeyboard::Key::Unknown)
        {
            for (const auto [code, mapped] : std::views::zip(std::views::iota(0), KeyboardKeys))
            {
                if (key == mapped)
                {
                    return SDL_GetScancodeName(static_cast<SDL_Scancode>(code));
                }
            }
        }

        return "Unknown";
    }

    extern auto ReadKeys(InputState& input, std::span<const bool> keys) -> void
    {
        for (const auto [down, key] : std::views::zip(keys, KeyboardKeys))
        {
            if (down && key != EventKeyboard::Key::Unknown)
            {
                input.handleEvent(EventKeyboard{.key = key});
            }
        }
    }

    [[nodiscard]] extern auto KeyboardEvent(const SDL_KeyboardEvent& event) noexcept -> EventKeyboard
    {
        const bool pressed = event.type == SDL_EVENT_KEY_DOWN;
        const auto index = static_cast<std::size_t>(event.scancode);
        return {
            .character = KeyCharacter(event.key),
            .device = event.which,
            .type = pressed ? EventKeyboard::Type::Pressed : EventKeyboard::Type::Released,
            .key = index < std::size(KeyboardKeys) ? KeyboardKeys[index] : EventKeyboard::Key::Unknown,
            .modifiers = KeyModifiers(event.mod),
            .repeat = pressed && event.repeat,
        };
    }
}
