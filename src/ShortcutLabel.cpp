module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :keyboard_event;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto KeyLabel(const EventKeyboard& event) -> std::string
        {
            const auto value = event.character;
            constexpr char32_t firstControl = 0x7F;
            constexpr char32_t lastControl = 0x9F;

            if (value < U' ' || (value >= firstControl && value <= lastControl))
            {
                return std::string{detail::PhysicalKeyName(event.key)};
            }

            if (value == U' ')
            {
                return "Space";
            }

            // Preserve non-ASCII keycaps without locale-dependent case conversion.
            const auto upper = value >= U'a' && value <= U'z' ? value - U'a' + U'A' : value;
            std::array<char, 4> bytes{};
            auto* const end = SDL_UCS4ToUTF8(upper, std::data(bytes));
            return {std::data(bytes), end};
        }
    }

    auto EventKeyboard::shortcutLabel() const -> std::string
    {
        using enum Modifiers;
        std::string result;
        const auto add = [&](Modifiers flag, std::string_view label, Key left, Key right)
        {
            if (modifiers.test(flag) && key != left && key != right)
            {
                result += label;
            }
        };

        add(Control, "Ctrl+", Key::LeftControl, Key::RightControl);
        add(Alt, "Alt+", Key::LeftAlt, Key::RightAlt);
        add(AltGr, "AltGr+", Key::Mode, Key::Mode);
        add(Shift, "Shift+", Key::LeftShift, Key::RightShift);
#ifdef __APPLE__
        add(Super, "Cmd+", Key::LeftSuper, Key::RightSuper);
#else
        add(Super, "Super+", Key::LeftSuper, Key::RightSuper);
#endif
        result += KeyLabel(*this);
        return result;
    }
}
