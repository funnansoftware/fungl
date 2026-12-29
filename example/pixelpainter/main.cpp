import std;
import fungl;

#include "Artwork.h"
#include "Layout.h"
#include "Painter.h"
#include "View.h"

namespace
{
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using Keyboard = fungl::EventKeyboard;

    auto HandleMouse(Painter& painter, const Layout& layout, const std::optional<Touch>& finger, const Mouse& event) -> void
    {
        if (event.synthetic || finger)
        {
            return;
        }

        if (event.type == Mouse::Type::ButtonPressed && (event.button == Mouse::Button::Left || event.button == Mouse::Button::Right))
        {
            painter.press(layout, event.position, event.button == Mouse::Button::Right);
        }
        else if (event.type == Mouse::Type::Moved)
        {
            painter.move(layout, event.position);
        }
        else if (event.type == Mouse::Type::ButtonReleased)
        {
            painter.move(layout, event.position);
            painter.endStroke();
        }
        else if (event.type == Mouse::Type::Left)
        {
            painter.endStroke();
        }
    }

    auto HandleTouch(Painter& painter, const Layout& layout, std::optional<Touch>& finger, const Touch& event) -> void
    {
        if (event.synthetic)
        {
            return;
        }

        if (event.type == Touch::Type::Pressed && !finger)
        {
            finger = event;
            painter.press(layout, event.position);
        }
        else if (finger && event.device == finger->device && event.finger == finger->finger)
        {
            if (event.type != Touch::Type::Canceled)
            {
                painter.move(layout, event.position);
            }

            if (event.type == Touch::Type::Released || event.type == Touch::Type::Canceled)
            {
                finger.reset();
                painter.endStroke();
            }
        }
    }

    auto HandleKeyboard(Painter& painter, const Keyboard& event) -> void
    {
        if (event.type != Keyboard::Type::Pressed || event.repeat)
        {
            return;
        }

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
            case Keyboard::Key::S:
                painter.save();
                break;
            default:
                break;
        }
    }

    // Keep pending edits until the upload succeeds.
    [[nodiscard]] auto Upload(Painter& painter) -> std::expected<void, fungl::Error>
    {
        if (!painter.texture)
        {
            auto texture = fungl::Texture::create(painter.image, {.wrap = fungl::TextureWrap::Repeat});

            if (!texture)
            {
                return std::unexpected{std::move(texture.error())};
            }

            painter.texture = std::move(*texture);
        }
        else if (painter.dirty)
        {
            if (auto updated = painter.texture->update(painter.image, *painter.dirty); !updated)
            {
                return updated;
            }
        }

        painter.dirty.reset();
        return {};
    }
}

auto main() -> int
{
    auto initial = MakeRocket();

    if (!initial)
    {
        std::cerr << initial.error().message << '\n';
        return 1;
    }

    Painter painter{std::move(*initial)};
    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    auto size = window->size();

    if (!size)
    {
        std::cerr << size.error().message << '\n';
        return 1;
    }

    Layout layout{*size};
    View view;
    std::optional<fungl::EventTouch> finger;
    using WindowEvent = fungl::EventWindow;

    window->handleEvent(
        [&](const WindowEvent& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == WindowEvent::Type::Closed)
            {
                window->close();
            }
            else if (event.type == WindowEvent::Type::LostFocus || event.type == WindowEvent::Type::Resized)
            {
                finger.reset();
                painter.endStroke();
                auto current = window->size();

                if (!current)
                {
                    return std::unexpected{std::move(current.error())};
                }

                layout = Layout{*current};
            }

            return {};
        },
        [&](const Mouse& event) { HandleMouse(painter, layout, finger, event); },
        [&](const Touch& event) { HandleTouch(painter, layout, finger, event); }, [&](const Keyboard& event) { HandleKeyboard(painter, event); });

    while (window->isOpen())
    {
        // Upload at most once per frame. The canvas and preview share one texture.
        if (auto uploaded = Upload(painter); !uploaded)
        {
            std::cerr << uploaded.error().message << '\n';
            return 1;
        }

        const bool showingStatus = std::chrono::steady_clock::now() < painter.statusUntil;
        view.draw(*window, layout, painter);

        if (auto presented = window->display(); !presented)
        {
            std::cerr << presented.error().message << '\n';
            return 1;
        }

        // A message that expired during display() needs an immediate redraw.
        std::optional<std::chrono::milliseconds> timeout;

        if (showingStatus)
        {
            timeout = std::chrono::ceil<std::chrono::milliseconds>(painter.statusUntil - std::chrono::steady_clock::now());
        }

        if (auto waited = window->waitEvents(timeout); !waited)
        {
            std::cerr << waited.error().message << '\n';
            return 1;
        }
    }

    return 0;
}
