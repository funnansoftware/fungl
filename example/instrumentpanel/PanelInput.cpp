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

        if (event.type == Mouse::Type::WheelScrolled && !owner_)
        {
            return instruments.wheel(event.position, size, event.delta.y);
        }

        if (event.type == Mouse::Type::Moved)
        {
            return route(instruments, event.device, Touch::Type::Moved, event.position, size);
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
        if (event.synthetic)
        {
            return {};
        }

        return route(instruments, Finger{event.device, event.finger}, event.type, event.position, size);
    }

    auto PanelInput::route(InstrumentPanel& instruments, const Pointer& source, Touch::Type phase, fungl::Point point, fungl::Size size)
        -> std::expected<void, fungl::Error>
    {
        using enum Touch::Type;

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
            instruments.drag(point, size);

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
    }

    auto PanelInput::keyboard(InstrumentPanel& instruments, const Keyboard& event) -> void
    {
        using Key = Keyboard::Key;
        const bool arrow = event.key == Key::Up || event.key == Key::Down || event.key == Key::Left || event.key == Key::Right;

        if (event.type != Keyboard::Type::Pressed || (event.repeat && !arrow))
        {
            return;
        }

        if (event.key == Key::Escape || event.key == Key::Home || event.key == Key::R)
        {
            owner_.reset();
        }

        if (!owner_ || event.key == Key::Space)
        {
            instruments.key(event.key);
        }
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
