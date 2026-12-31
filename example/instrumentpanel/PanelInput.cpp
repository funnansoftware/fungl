#include "PanelInput.h"

namespace panel
{
    namespace
    {
        using Mouse = fungl::EventMouse;
        using Touch = fungl::EventTouch;
        using Keyboard = fungl::EventKeyboard;
    }

    auto PanelInput::mouse(InstrumentPanel& instruments, const Mouse& event, fungl::Size size) -> std::expected<void, fungl::Error>
    {
        if (event.synthetic)
        {
            return {};
        }

        if (event.type == Mouse::Type::Left && (!owner_ || std::holds_alternative<std::uint32_t>(*owner_)))
        {
            instruments.leave();
            return {};
        }

        if (event.type == Mouse::Type::Moved)
        {
            return route(instruments, event.device, Touch::Type::Moved, event.position, size);
        }

        if (activation_)
        {
            return {};
        }

        if (event.type == Mouse::Type::WheelScrolled && !owner_)
        {
            return instruments.wheel(event.position, size, event.delta.y);
        }

        if (event.button == Mouse::Button::Left && event.type == Mouse::Type::ButtonPressed)
        {
            return route(instruments, event.device, Touch::Type::Pressed, event.position, size);
        }

        if (event.button == Mouse::Button::Left && event.type == Mouse::Type::ButtonReleased)
        {
            return route(instruments, event.device, Touch::Type::Released, event.position, size);
        }

        return {};
    }

    auto PanelInput::touch(InstrumentPanel& instruments, const Touch& event, fungl::Size size) -> std::expected<void, fungl::Error>
    {
        if (event.synthetic || activation_)
        {
            return {};
        }

        return route(instruments, Finger{event.device, event.finger}, event.type, event.position, size);
    }

    auto PanelInput::route(InstrumentPanel& instruments, const Pointer& source, Touch::Type phase, fungl::Point point, fungl::Size size)
        -> std::expected<void, fungl::Error>
    {
        using enum Touch::Type;
        const bool mouse = std::holds_alternative<std::uint32_t>(source);

        if (mouse && !owner_ && phase == Moved)
        {
            return instruments.move(point, size, true);
        }

        if (phase == Pressed && !owner_)
        {
            auto pressed = instruments.press(point, size);

            if (pressed)
            {
                owner_ = source;
            }

            return pressed;
        }

        if (owner_ == source && phase == Canceled)
        {
            cancel(instruments);
        }
        else if (owner_ == source && (phase == Moved || phase == Released))
        {
            // A release can carry the last movement, including a drop into a dock.
            if (auto moved = instruments.move(point, size, mouse); !moved)
            {
                cancel(instruments);
                return moved;
            }

            if (phase == Released)
            {
                instruments.release();
                owner_.reset();
            }
        }

        return {};
    }

    auto PanelInput::cancel(InstrumentPanel& instruments) -> void
    {
        instruments.cancel();
        owner_.reset();
        activation_.reset();
    }

    auto PanelInput::keyboard(InstrumentPanel& instruments, const Keyboard& event, fungl::Size size) -> std::expected<void, fungl::Error>
    {
        using Key = Keyboard::Key;
        using Mod = Keyboard::Modifiers;
        const KeyPress source{event.device, event.key};

        if (event.type == Keyboard::Type::Released)
        {
            if (activation_ == source)
            {
                activation_.reset();
                instruments.release();
            }

            return {};
        }

        const bool arrow = event.key == Key::Up || event.key == Key::Down || event.key == Key::Left || event.key == Key::Right;

        if ((event.repeat && !arrow) || event.modifiers.test({Mod::Control, Mod::Alt, Mod::Super, Mod::AltGr}, fungl::FlagMatch::Any))
        {
            return {};
        }

        if (event.key == Key::Escape || event.key == Key::Home || event.key == Key::R)
        {
            cancel(instruments);
        }

        if (activation_ || (owner_ && event.key != Key::Space))
        {
            return {};
        }

        if (event.key == Key::Tab)
        {
            return instruments.focus(event.modifiers.test(Mod::Shift) ? FocusMove::Previous : FocusMove::Next, size);
        }

        const bool activate = event.key == Key::Enter || event.key == Key::NumpadEnter || event.key == Key::Space;

        if (activate && instruments.focused() != PanelControl::None)
        {
            activation_ = source;
            instruments.pressFocused();
            return {};
        }

        const auto front = instruments.front();
        instruments.key(event.key);

        if (front != instruments.front())
        {
            return instruments.focus(FocusMove::Validate, size);
        }

        return {};
    }

    auto PanelInput::window(InstrumentPanel& instruments, fungl::EventWindow::Type change) -> void
    {
        using enum fungl::EventWindow::Type;

        if (change == LostFocus || change == Hidden || change == Resized || change == Minimized || change == Closed)
        {
            cancel(instruments);
        }
    }
}
