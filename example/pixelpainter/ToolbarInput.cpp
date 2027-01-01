#include "Toolbar.h"

#include "Painter.h"

namespace
{
    namespace ui = fungl::ui;
    using Keyboard = fungl::EventKeyboard;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using WindowEvent = fungl::EventWindow::Type;

    [[nodiscard]] auto Synthetic(const fungl::Event& event) -> bool
    {
        const auto* pointer = std::get_if<Mouse>(&event);
        const auto* finger = std::get_if<Touch>(&event);
        return (pointer != nullptr && pointer->synthetic) || (finger != nullptr && finger->synthetic);
    }

    auto UpdateSuspension(Painter& painter, WindowEvent change) -> void
    {
        if (change == WindowEvent::Backgrounding || change == WindowEvent::Backgrounded)
        {
            painter.suspended = true;
        }
        else if (change == WindowEvent::Resumed)
        {
            painter.suspended = false;
        }
    }

    auto Shortcut(Painter& painter, const Keyboard& event) -> void
    {
        using enum Keyboard::Modifiers;

        switch (event.key)
        {
            case Keyboard::Key::P:
                painter.erasing = false;
                break;
            case Keyboard::Key::E:
                painter.erasing = true;
                break;
            case Keyboard::Key::T:
                painter.togglePreview();
                break;
            case Keyboard::Key::Z:
                painter.undo();
                break;
            case Keyboard::Key::O:
                painter.dialog = FileDialog::Mode::Open;
                break;
            case Keyboard::Key::S:
                if (event.modifiers.test({Control, Super, Shift}, fungl::FlagMatch::Any))
                {
                    painter.dialog = FileDialog::Mode::Save;
                }
                else
                {
                    painter.save();
                }

                break;
            case Keyboard::Key::V:
                painter.savePreview();
                break;
            default:
                break;
        }
    }
}

auto Toolbar::endStroke(Painter& painter) -> void
{
    stroke.reset();
    painter.endStroke();
}

auto Toolbar::mouse(ui::Controls& controls, Painter& painter, const Mouse& event) -> void
{
    if (stroke)
    {
        const auto* owner = std::get_if<Mouse>(&stroke->press);

        if ((owner == nullptr) || owner->device != event.device)
        {
            return;
        }

        const bool released = event.type == Mouse::Type::ButtonReleased && event.button == owner->button;

        if (event.type == Mouse::Type::Moved || released)
        {
            painter.drag(layout, event.position);
        }

        if (released || event.type == Mouse::Type::Left)
        {
            endStroke(painter);
        }
    }
    else if (event.type == Mouse::Type::ButtonPressed && (event.button == Mouse::Button::Left || event.button == Mouse::Button::Right))
    {
        painter.press(layout, event.position, event.button == Mouse::Button::Right);

        if (painter.previous)
        {
            std::ignore = stroke.emplace(Stroke{.press = event, .suspension = controls.suspend()});
        }
    }
    else if (event.type == Mouse::Type::Moved)
    {
        painter.hover = layout.cell(event.position);
    }
    else if (event.type == Mouse::Type::Left)
    {
        painter.hover.reset();
    }
}

auto Toolbar::touch(ui::Controls& controls, Painter& painter, const Touch& event) -> void
{
    if (stroke)
    {
        const auto* owner = std::get_if<Touch>(&stroke->press);

        if ((owner == nullptr) || owner->device != event.device || owner->finger != event.finger)
        {
            return;
        }

        if (event.type == Touch::Type::Moved || event.type == Touch::Type::Released)
        {
            painter.drag(layout, event.position);
        }

        if (event.type == Touch::Type::Released || event.type == Touch::Type::Canceled)
        {
            endStroke(painter);
        }
    }
    else if (event.type == Touch::Type::Pressed)
    {
        painter.press(layout, event.position);

        if (painter.previous)
        {
            std::ignore = stroke.emplace(Stroke{.press = event, .suspension = controls.suspend()});
        }
    }
}

auto Toolbar::route(ui::Controls& controls, Painter& painter, const fungl::Event& event, const ui::View& view)
    -> std::expected<ui::Reply, fungl::Error>
{
    // Window events still cancel presses and restore focus without an area.
    if ((painter.suspended || painter.dialog || !hasArea(view)) && !std::holds_alternative<fungl::EventWindow>(event))
    {
        return ui::Reply{.handled = painter.suspended};
    }

    auto reply = controls.route(event, view);

    if (!reply)
    {
        endStroke(painter);
        return std::unexpected{std::move(reply.error())};
    }

    if (const auto* window = std::get_if<fungl::EventWindow>(&event))
    {
        const auto change = window->type;
        UpdateSuspension(painter, change);

        if (change == WindowEvent::Resized || change == WindowEvent::LostFocus || change == WindowEvent::Hidden || change == WindowEvent::Minimized
            || change == WindowEvent::Closed || change == WindowEvent::Backgrounding || change == WindowEvent::Backgrounded)
        {
            endStroke(painter);
        }

        return reply;
    }

    if (Synthetic(event))
    {
        return reply;
    }

    const auto* pointer = std::get_if<Mouse>(&event);
    const auto* finger = std::get_if<Touch>(&event);

    if (reply->action)
    {
        apply(*reply, painter);
    }

    if (reply->handled || reply->controlHit)
    {
        if ((pointer != nullptr) || (finger != nullptr))
        {
            painter.hover.reset();
        }

        if (!reply->action)
        {
            return reply;
        }
    }
    else if (pointer != nullptr)
    {
        mouse(controls, painter, *pointer);
    }
    else if (finger != nullptr)
    {
        touch(controls, painter, *finger);
    }
    else if (const auto* key = std::get_if<Keyboard>(&event); (key != nullptr) && key->type == Keyboard::Type::Pressed && !key->repeat)
    {
        if (!stroke)
        {
            Shortcut(painter, *key);
        }
        else if (key->key == Keyboard::Key::Escape)
        {
            endStroke(painter);
        }
    }

    // A release and the next press can arrive before the window draws again.
    if (auto copied = refresh(controls, painter); !copied)
    {
        endStroke(painter);
        return std::unexpected{std::move(copied.error())};
    }

    return reply;
}
