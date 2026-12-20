module;

#include <SDL3/SDL.h>

module fungl:keyboard_event;

import std;
import :event_keyboard;

namespace fungl::detail
{
    // Unmapped scancodes retain Key::Unknown. The public enumeration is independent of SDL's numbering.
    constexpr auto KeyboardKeys = []
    {
        using enum EventKeyboard::Key;
        std::array<EventKeyboard::Key, SDL_SCANCODE_COUNT> keys{};
        keys.at(SDL_SCANCODE_A) = A;
        keys.at(SDL_SCANCODE_B) = B;
        keys.at(SDL_SCANCODE_C) = C;
        keys.at(SDL_SCANCODE_D) = D;
        keys.at(SDL_SCANCODE_E) = E;
        keys.at(SDL_SCANCODE_F) = F;
        keys.at(SDL_SCANCODE_G) = G;
        keys.at(SDL_SCANCODE_H) = H;
        keys.at(SDL_SCANCODE_I) = I;
        keys.at(SDL_SCANCODE_J) = J;
        keys.at(SDL_SCANCODE_K) = K;
        keys.at(SDL_SCANCODE_L) = L;
        keys.at(SDL_SCANCODE_M) = M;
        keys.at(SDL_SCANCODE_N) = N;
        keys.at(SDL_SCANCODE_O) = O;
        keys.at(SDL_SCANCODE_P) = P;
        keys.at(SDL_SCANCODE_Q) = Q;
        keys.at(SDL_SCANCODE_R) = R;
        keys.at(SDL_SCANCODE_S) = S;
        keys.at(SDL_SCANCODE_T) = T;
        keys.at(SDL_SCANCODE_U) = U;
        keys.at(SDL_SCANCODE_V) = V;
        keys.at(SDL_SCANCODE_W) = W;
        keys.at(SDL_SCANCODE_X) = X;
        keys.at(SDL_SCANCODE_Y) = Y;
        keys.at(SDL_SCANCODE_Z) = Z;

        keys.at(SDL_SCANCODE_0) = Digit0;
        keys.at(SDL_SCANCODE_1) = Digit1;
        keys.at(SDL_SCANCODE_2) = Digit2;
        keys.at(SDL_SCANCODE_3) = Digit3;
        keys.at(SDL_SCANCODE_4) = Digit4;
        keys.at(SDL_SCANCODE_5) = Digit5;
        keys.at(SDL_SCANCODE_6) = Digit6;
        keys.at(SDL_SCANCODE_7) = Digit7;
        keys.at(SDL_SCANCODE_8) = Digit8;
        keys.at(SDL_SCANCODE_9) = Digit9;

        keys.at(SDL_SCANCODE_F1) = F1;
        keys.at(SDL_SCANCODE_F2) = F2;
        keys.at(SDL_SCANCODE_F3) = F3;
        keys.at(SDL_SCANCODE_F4) = F4;
        keys.at(SDL_SCANCODE_F5) = F5;
        keys.at(SDL_SCANCODE_F6) = F6;
        keys.at(SDL_SCANCODE_F7) = F7;
        keys.at(SDL_SCANCODE_F8) = F8;
        keys.at(SDL_SCANCODE_F9) = F9;
        keys.at(SDL_SCANCODE_F10) = F10;
        keys.at(SDL_SCANCODE_F11) = F11;
        keys.at(SDL_SCANCODE_F12) = F12;
        keys.at(SDL_SCANCODE_F13) = F13;
        keys.at(SDL_SCANCODE_F14) = F14;
        keys.at(SDL_SCANCODE_F15) = F15;
        keys.at(SDL_SCANCODE_F16) = F16;
        keys.at(SDL_SCANCODE_F17) = F17;
        keys.at(SDL_SCANCODE_F18) = F18;
        keys.at(SDL_SCANCODE_F19) = F19;
        keys.at(SDL_SCANCODE_F20) = F20;
        keys.at(SDL_SCANCODE_F21) = F21;
        keys.at(SDL_SCANCODE_F22) = F22;
        keys.at(SDL_SCANCODE_F23) = F23;
        keys.at(SDL_SCANCODE_F24) = F24;

        keys.at(SDL_SCANCODE_ESCAPE) = Escape;
        keys.at(SDL_SCANCODE_RETURN) = Enter;
        keys.at(SDL_SCANCODE_BACKSPACE) = Backspace;
        keys.at(SDL_SCANCODE_TAB) = Tab;
        keys.at(SDL_SCANCODE_SPACE) = Space;
        keys.at(SDL_SCANCODE_CAPSLOCK) = CapsLock;
        keys.at(SDL_SCANCODE_PRINTSCREEN) = PrintScreen;
        keys.at(SDL_SCANCODE_SCROLLLOCK) = ScrollLock;
        keys.at(SDL_SCANCODE_PAUSE) = Pause;
        keys.at(SDL_SCANCODE_INSERT) = Insert;
        keys.at(SDL_SCANCODE_DELETE) = Delete;
        keys.at(SDL_SCANCODE_HOME) = Home;
        keys.at(SDL_SCANCODE_END) = End;
        keys.at(SDL_SCANCODE_PAGEUP) = PageUp;
        keys.at(SDL_SCANCODE_PAGEDOWN) = PageDown;
        keys.at(SDL_SCANCODE_LEFT) = Left;
        keys.at(SDL_SCANCODE_RIGHT) = Right;
        keys.at(SDL_SCANCODE_UP) = Up;
        keys.at(SDL_SCANCODE_DOWN) = Down;

        keys.at(SDL_SCANCODE_MINUS) = Minus;
        keys.at(SDL_SCANCODE_EQUALS) = Equals;
        keys.at(SDL_SCANCODE_LEFTBRACKET) = LeftBracket;
        keys.at(SDL_SCANCODE_RIGHTBRACKET) = RightBracket;
        keys.at(SDL_SCANCODE_BACKSLASH) = Backslash;
        keys.at(SDL_SCANCODE_NONUSHASH) = NonUsHash;
        keys.at(SDL_SCANCODE_NONUSBACKSLASH) = NonUsBackslash;
        keys.at(SDL_SCANCODE_SEMICOLON) = Semicolon;
        keys.at(SDL_SCANCODE_APOSTROPHE) = Apostrophe;
        keys.at(SDL_SCANCODE_GRAVE) = Grave;
        keys.at(SDL_SCANCODE_COMMA) = Comma;
        keys.at(SDL_SCANCODE_PERIOD) = Period;
        keys.at(SDL_SCANCODE_SLASH) = Slash;

        keys.at(SDL_SCANCODE_LCTRL) = LeftControl;
        keys.at(SDL_SCANCODE_RCTRL) = RightControl;
        keys.at(SDL_SCANCODE_LSHIFT) = LeftShift;
        keys.at(SDL_SCANCODE_RSHIFT) = RightShift;
        keys.at(SDL_SCANCODE_LALT) = LeftAlt;
        keys.at(SDL_SCANCODE_RALT) = RightAlt;
        keys.at(SDL_SCANCODE_LGUI) = LeftSuper;
        keys.at(SDL_SCANCODE_RGUI) = RightSuper;
        keys.at(SDL_SCANCODE_APPLICATION) = Application;
        keys.at(SDL_SCANCODE_MENU) = Menu;
        keys.at(SDL_SCANCODE_MODE) = Mode;

        keys.at(SDL_SCANCODE_NUMLOCKCLEAR) = NumLock;
        keys.at(SDL_SCANCODE_KP_0) = Numpad0;
        keys.at(SDL_SCANCODE_KP_1) = Numpad1;
        keys.at(SDL_SCANCODE_KP_2) = Numpad2;
        keys.at(SDL_SCANCODE_KP_3) = Numpad3;
        keys.at(SDL_SCANCODE_KP_4) = Numpad4;
        keys.at(SDL_SCANCODE_KP_5) = Numpad5;
        keys.at(SDL_SCANCODE_KP_6) = Numpad6;
        keys.at(SDL_SCANCODE_KP_7) = Numpad7;
        keys.at(SDL_SCANCODE_KP_8) = Numpad8;
        keys.at(SDL_SCANCODE_KP_9) = Numpad9;
        keys.at(SDL_SCANCODE_KP_DIVIDE) = NumpadDivide;
        keys.at(SDL_SCANCODE_KP_MULTIPLY) = NumpadMultiply;
        keys.at(SDL_SCANCODE_KP_MINUS) = NumpadMinus;
        keys.at(SDL_SCANCODE_KP_PLUS) = NumpadPlus;
        keys.at(SDL_SCANCODE_KP_ENTER) = NumpadEnter;
        keys.at(SDL_SCANCODE_KP_PERIOD) = NumpadPeriod;
        keys.at(SDL_SCANCODE_KP_COMMA) = NumpadComma;
        keys.at(SDL_SCANCODE_KP_EQUALS) = NumpadEquals;

        keys.at(SDL_SCANCODE_MUTE) = Mute;
        keys.at(SDL_SCANCODE_VOLUMEUP) = VolumeUp;
        keys.at(SDL_SCANCODE_VOLUMEDOWN) = VolumeDown;
        keys.at(SDL_SCANCODE_MEDIA_PLAY_PAUSE) = MediaPlayPause;
        keys.at(SDL_SCANCODE_MEDIA_PLAY) = MediaPlay;
        keys.at(SDL_SCANCODE_MEDIA_PAUSE) = MediaPause;
        keys.at(SDL_SCANCODE_MEDIA_STOP) = MediaStop;
        keys.at(SDL_SCANCODE_MEDIA_NEXT_TRACK) = MediaNextTrack;
        keys.at(SDL_SCANCODE_MEDIA_PREVIOUS_TRACK) = MediaPreviousTrack;
        return keys;
    }();

    [[nodiscard]] extern auto KeyboardEvent(const SDL_KeyboardEvent& event) noexcept -> EventKeyboard
    {
        const bool pressed = event.type == SDL_EVENT_KEY_DOWN;
        const auto index = static_cast<std::size_t>(event.scancode);
        return {
            .type = pressed ? EventKeyboard::Type::Pressed : EventKeyboard::Type::Released,
            .key = index < std::size(KeyboardKeys) ? std::span{KeyboardKeys}.subspan(index).front() : EventKeyboard::Key::Unknown,
            .device = event.which,
            .repeat = pressed && event.repeat,
            .shift = (event.mod & SDL_KMOD_SHIFT) != 0,
            .control = (event.mod & SDL_KMOD_CTRL) != 0,
            .alt = (event.mod & SDL_KMOD_ALT) != 0,
            .super = (event.mod & SDL_KMOD_GUI) != 0,
            .capsLock = (event.mod & SDL_KMOD_CAPS) != 0,
            .numLock = (event.mod & SDL_KMOD_NUM) != 0,
            .scrollLock = (event.mod & SDL_KMOD_SCROLL) != 0,
            .altGr = (event.mod & SDL_KMOD_MODE) != 0,
        };
    }
}
