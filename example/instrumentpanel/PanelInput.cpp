#include "InstrumentPanel.h"

namespace panel
{
    namespace
    {
        using Mouse = fungl::EventMouse;
        using Touch = fungl::EventTouch;
        using Keyboard = fungl::EventKeyboard;
        using Key = Keyboard::Key;

        [[nodiscard]] auto Shortcut(const Keyboard& event) -> bool
        {
            using Mod = Keyboard::Modifiers;
            const bool arrow = event.key == Key::Up || event.key == Key::Down || event.key == Key::Left || event.key == Key::Right;
            return event.type == Keyboard::Type::Pressed && (arrow || !event.repeat)
                   && !event.modifiers.test({Mod::Control, Mod::Alt, Mod::Super, Mod::AltGr}, fungl::FlagMatch::Any);
        }
    }

    auto InstrumentPanel::controls() -> fungl::ui::Controls&
    {
        return dashboard_.controls();
    }

    auto InstrumentPanel::apply(const fungl::ui::Reply& reply, fungl::Size size) -> std::expected<void, fungl::Error>
    {
        apply(reply);
        return dashboard_.refresh(size, *this);
    }

    auto InstrumentPanel::apply(const fungl::ui::Reply& reply) -> void
    {
        const auto& buttons = dashboard_.buttons();

        if (reply.activated(buttons.tile))
        {
            key(Key::Home);
        }
        else if (reply.activated(buttons.reset))
        {
            key(Key::R);
        }
        else if (const auto paused = reply.toggled(buttons.pause))
        {
            paused_ = *paused;
        }
        else if (const auto mode = reply.toggled(buttons.automatic); mode && *mode != automatic())
        {
            key(Key::A);
        }
        else if (const auto selected = reply.chosen(buttons.ranges))
        {
            settings_.front = Portal::Radar;
            rangeIndex_ = *selected;
        }
    }

    auto InstrumentPanel::handleGesture(PanelInput& gesture, const fungl::Event& event, fungl::Size size) -> void
    {
        if (const auto* keyEvent = std::get_if<Keyboard>(&event))
        {
            const auto code = keyEvent->key;

            if (Shortcut(*keyEvent) && (code == Key::Space || code == Key::Escape || code == Key::Home || code == Key::R))
            {
                key(code);
            }

            return;
        }

        // The final movement may be delivered on release, including a drop into a dock.
        if (const auto* mouse = std::get_if<Mouse>(&event);
            mouse != nullptr && !mouse->synthetic && gesture.owner == PanelInput::Pointer{mouse->device})
        {
            if (mouse->type == Mouse::Type::Moved)
            {
                drag(gesture, mouse->position, size);
            }
            else if (mouse->type == Mouse::Type::ButtonReleased && mouse->button == Mouse::Button::Left)
            {
                drag(gesture, mouse->position, size);
                release();
            }

            return;
        }

        if (const auto* touch = std::get_if<Touch>(&event);
            touch != nullptr && !touch->synthetic && gesture.owner == PanelInput::Pointer{PanelInput::Finger{touch->device, touch->finger}})
        {
            if (touch->type == Touch::Type::Canceled)
            {
                gesture_.reset();
            }
            else if (touch->type == Touch::Type::Moved || touch->type == Touch::Type::Released)
            {
                drag(gesture, touch->position, size);

                if (touch->type == Touch::Type::Released)
                {
                    release();
                }
            }
        }
    }

    auto InstrumentPanel::handlePortal(const fungl::Event& event, const fungl::scene::Pick& hit, fungl::Size size) -> bool
    {
        if (const auto* mouse = std::get_if<Mouse>(&event))
        {
            if (mouse->type == Mouse::Type::ButtonPressed && mouse->button == Mouse::Button::Left)
            {
                pressPortal(mouse->device, hit, size, mouse->position);
                return true;
            }

            if (mouse->type == Mouse::Type::WheelScrolled && mouse->delta.y != 0 && dashboard_.portal(hit.id) == Portal::Radar
                && fungl::ViewMapping{size}.nested(layout(size).radar(static_cast<float>(range()))).toLocal(mouse->position, size))
            {
                key(mouse->delta.y > 0 ? Key::Equals : Key::Minus);
                return true;
            }
        }

        if (const auto* touch = std::get_if<Touch>(&event); touch != nullptr && touch->type == Touch::Type::Pressed)
        {
            pressPortal(PanelInput::Finger{touch->device, touch->finger}, hit, size, touch->position);
            return true;
        }

        return false;
    }

    auto InstrumentPanel::input(const fungl::Event& event, fungl::Size size, fungl::ui::TabExit* exit) -> std::expected<void, fungl::Error>
    {
        if (const auto* window = std::get_if<fungl::EventWindow>(&event))
        {
            using enum fungl::EventWindow::Type;
            const auto change = window->type;

            if (change == LostFocus || change == Hidden || change == Resized || change == Minimized || change == Closed)
            {
                gesture_.reset();
            }

            return dashboard_.route(event, size, *this).transform([](const auto&) {});
        }

        if (size.width <= 0 || size.height <= 0)
        {
            cancel();
            return {};
        }

        if (gesture_)
        {
            handleGesture(*gesture_, event, size);
            return {};
        }

        const auto* keyboard = std::get_if<Keyboard>(&event);
        const bool shortcut = keyboard != nullptr && Shortcut(*keyboard);

        // A held button takes every key it is routed. Release it first.
        if (shortcut && (keyboard->key == Key::Home || keyboard->key == Key::R))
        {
            cancel();
        }

        auto reply = dashboard_.route(event, size, *this);

        if (!reply)
        {
            return std::unexpected{std::move(reply.error())};
        }

        if (exit != nullptr)
        {
            *exit = reply->tabExit;
        }

        if (reply->tabExit != fungl::ui::TabExit::None || (reply->handled && !reply->action))
        {
            return {};
        }

        if (reply->action)
        {
            apply(*reply);
        }
        else if (shortcut)
        {
            if (dashboard_.interaction().pressed)
            {
                return {};
            }

            key(keyboard->key);
        }
        else if (!reply->hit || !handlePortal(event, *reply->hit, size))
        {
            return {};
        }

        // Reflect shortcuts and portal raises before another event or focus query.
        auto refreshed = dashboard_.refresh(size, *this);

        if (!refreshed)
        {
            cancel();
        }

        return refreshed;
    }
}
