import std;
import fungl;

#include "Painter.h"
#include "draw.h"

namespace
{
    [[nodiscard]] auto run() -> std::expected<void, fungl::Error>
    {
        auto initial = makeRocket();

        if (!initial)
        {
            return std::unexpected{std::move(initial.error())};
        }

        Painter painter{std::move(*initial)};
        auto window = fungl::Window::create();

        if (!window)
        {
            return std::unexpected{std::move(window.error())};
        }

        auto size = window->size();

        if (!size)
        {
            return std::unexpected{std::move(size.error())};
        }

        Layout layout{*size};
        std::optional<fungl::EventTouch> finger;
        using Mouse = fungl::EventMouse;
        using Touch = fungl::EventTouch;
        using Keyboard = fungl::EventKeyboard;
        using WindowEvent = fungl::EventWindow;

        window->handleEvent(fungl::Overloaded{
            [&](const Mouse& event)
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
            },
            [&](const Touch& event)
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
            },
            [&](const Keyboard& event)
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
                    case Keyboard::Key::Z:
                        painter.undo();
                        break;
                    case Keyboard::Key::S:
                        painter.save();
                        break;
                    default:
                        break;
                }
            },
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
        });

        while (window->isOpen())
        {
            if (auto processed = window->processEvents(); !processed)
            {
                return processed;
            }

            if (!window->isOpen())
            {
                break;
            }

            // Upload at most once per frame. Both sprites share this snapshot.
            if (!painter.texture)
            {
                auto texture = fungl::Texture::create(painter.image);

                if (!texture)
                {
                    return std::unexpected{std::move(texture.error())};
                }

                painter.texture = std::move(*texture);
            }

            draw(*window, layout, painter);

            if (auto presented = window->display(); !presented)
            {
                return presented;
            }
        }

        return {};
    }
}

auto main() -> int
{
    if (auto result = run(); !result)
    {
        std::cerr << result.error().message << '\n';
        return 1;
    }

    return 0;
}
