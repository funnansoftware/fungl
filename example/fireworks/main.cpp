import std;
import fungl;

#include "Fireworks.h"

auto main() -> int
try
{
    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    Fireworks fireworks;

    // A touch can also produce a synthetic mouse event, and vice versa.
    window->handleEvent(
        [&fireworks](const fungl::EventMouse& mouse)
        {
            if (!mouse.synthetic && mouse.type == fungl::EventMouse::Type::ButtonPressed)
            {
                fireworks.launch(mouse.position);
            }
        },
        [&fireworks](const fungl::EventTouch& touch)
        {
            if (!touch.synthetic && touch.type == fungl::EventTouch::Type::Pressed)
            {
                fireworks.launch(touch.position);
            }
        });

    constexpr fungl::Color sky{.r = 0.018F, .g = 0.032F, .b = 0.095F};
    constexpr float maxTimeStep = 0.05F;
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();

    while (window->isOpen())
    {
        if (auto processed = window->processEvents(); !processed)
        {
            std::cerr << processed.error().message << '\n';
            return 1;
        }

        if (!window->isOpen())
        {
            break;
        }

        const auto size = window->size();

        if (!size)
        {
            std::cerr << size.error().message << '\n';
            return 1;
        }

        const auto now = Clock::now();
        const float elapsed = std::min(maxTimeStep, std::chrono::duration<float>{now - previous}.count());
        previous = now;

        fireworks.update(elapsed, *size);
        window->clear(sky);
        window->draw(fireworks);

        if (auto presented = window->display(); !presented)
        {
            std::cerr << presented.error().message << '\n';
            return 1;
        }
    }

    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
