#include <cstdio>

import std;
import fungl;

#include "../common/PixelLabel.h"
#include "Brush.h"
#include "Sand.h"

namespace
{
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using Keyboard = fungl::EventKeyboard;
    using WindowEvent = fungl::EventWindow;
    constexpr fungl::Size Grid{.width = 320, .height = 168};

    auto RegisterHandlers(fungl::Window& window, Brush& brush, Sand& sand) -> void
    {
        window.handleEvent(
            [&](const WindowEvent& event)
            {
                if (event.type == WindowEvent::Type::Closed)
                {
                    window.close();
                }
                else if (event.type == WindowEvent::Type::LostFocus || event.type == WindowEvent::Type::Resized)
                {
                    brush.reset();
                }
            },
            [&](const Mouse& event) { brush.handle(event); }, [&](const Touch& event) { brush.handle(event); },
            [&](const Keyboard& event)
            {
                if (event.type == Keyboard::Type::Pressed && event.key == Keyboard::Key::C && !event.repeat)
                {
                    brush.reset();
                    sand.clear();
                }
            });
    }

    auto Opening(Sand& sand) -> void
    {
        // Start with three short showers. These are ordinary grains that can
        // be dug out or cleared just like the ones poured by the user.
        constexpr int left = 74;
        constexpr int middle = 157;
        constexpr int right = 239;

        for (int y = Grid.height - 1; y > 0; --y)
        {
            sand.pour(middle, y);

            if (y > Grid.height / 3)
            {
                sand.pour(left, y);
            }

            if (y > Grid.height / 2)
            {
                sand.pour(right, y);
            }
        }
    }

    [[nodiscard]] auto BarHeight(fungl::Size size) -> int
    {
        constexpr int compactWidth = 480;
        constexpr int compactHeight = 240;
        constexpr int height = 48;
        return size.width < compactWidth || size.height < compactHeight ? height / 2 : height;
    }

    auto DrawBar(fungl::Window& window, fungl::Size size, std::string_view fps) -> void
    {
        constexpr fungl::Color bar{.r = 0.09F, .g = 0.115F, .b = 0.18F};
        constexpr fungl::Color gold{.r = 1, .g = 0.8F, .b = 0.4F};
        constexpr fungl::Color muted{.r = 0.72F, .g = 0.77F, .b = 0.85F};
        constexpr fungl::Color mint{.r = 0.51F, .g = 0.94F, .b = 0.78F};
        constexpr int glyphHeight = 7;
        constexpr int unit = 24;
        const int height = BarHeight(size);
        const int scale = height / unit;
        const int margin = height / 2;
        const int inset = (height - (glyphHeight * scale)) / 2;
        const auto top = static_cast<float>(inset);
        window.draw(fungl::Rectangle{.size = {.width = size.width, .height = height}, .color = bar});

        PixelLabel counter{.text = fps, .position = {.y = top}, .scale = scale, .color = mint};
        counter.position.x = static_cast<float>(std::max(0, size.width - margin - counter.width()));
        window.draw(counter);

        const PixelLabel title{.text = "FALLING SAND", .position = {.x = static_cast<float>(margin), .y = top}, .scale = scale, .color = gold};
        const int reserved = title.width() + (2 * margin);

        if (size.width >= reserved + counter.width() + margin)
        {
            window.draw(title);
        }

        PixelLabel controls{.text = "HOLD TO POUR    RIGHT DRAG TO ERASE    C TO CLEAR", .position = {.y = top}, .scale = scale, .color = muted};

        if (size.width >= controls.width() + (2 * reserved))
        {
            const int left = (size.width - controls.width()) / 2;
            controls.position.x = static_cast<float>(left);
            window.draw(controls);
        }
    }

    [[nodiscard]] auto Field(fungl::Size size) -> fungl::Rectangle
    {
        const int top = BarHeight(size);
        return {.position = {.y = static_cast<float>(top)}, .size = {.width = size.width, .height = size.height - top}};
    }

    auto Draw(fungl::Window& window, fungl::Size size, const fungl::Texture& texture, std::string_view fps) -> void
    {
        constexpr fungl::Color night{.r = 0.035F, .g = 0.047F, .b = 0.09F};
        constexpr fungl::Color horizon{.r = 0.13F, .g = 0.17F, .b = 0.26F};
        const auto width = static_cast<float>(size.width);
        const auto height = static_cast<float>(size.height);
        const auto field = Field(size);
        const fungl::Vertex a{.color = night};
        const fungl::Vertex b{.x = width, .color = night};
        const fungl::Vertex c{.x = width, .y = height, .color = horizon};
        const fungl::Vertex d{.y = height, .color = horizon};
        window.clear(night);
        window.draw(fungl::Triangle{a, b, c});
        window.draw(fungl::Triangle{a, c, d});
        window.draw(fungl::Sprite{.texture = texture, .position = field.position, .size = field.size});
        DrawBar(window, size, fps);
    }
}

auto main() -> int
try
{
    auto image = fungl::Image::create(Grid, fungl::Pixel{.a = 0});

    if (!image)
    {
        std::cerr << image.error().message << '\n';
        return 1;
    }

    Sand sand{std::move(*image)};
    Opening(sand);
    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    Brush brush;
    RegisterHandlers(*window, brush, sand);

    using Clock = std::chrono::steady_clock;
    constexpr double tick = 1.0 / 144;
    constexpr double maxElapsed = 0.05;
    constexpr double sampleInterval = 0.5;
    auto previous = Clock::now();
    auto sampleStart = previous;
    double pending{};
    int frames{};
    std::string fps{"-- FPS"};
    std::optional<fungl::Texture> texture;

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
        pending += std::min(maxElapsed, std::chrono::duration<double>{now - previous}.count());
        previous = now;

        while (pending >= tick)
        {
            brush.apply(sand, Field(*size));
            sand.step();
            pending -= tick;
        }

        if (sand.takeChanges() || !texture)
        {
            auto updated = fungl::Texture::create(sand.image());

            if (!updated)
            {
                std::cerr << updated.error().message << '\n';
                return 1;
            }

            texture = std::move(*updated);
        }

        Draw(*window, *size, *texture, fps);

        if (auto presented = window->display(); !presented)
        {
            std::cerr << presented.error().message << '\n';
            return 1;
        }

        // Measure completed frames over real time, independently of the physics clock.
        ++frames;
        const auto end = Clock::now();
        const double seconds = std::chrono::duration<double>{end - sampleStart}.count();

        if (seconds >= sampleInterval)
        {
            fps = std::to_string(std::lround(frames / seconds)) + " FPS";
            frames = 0;
            sampleStart = end;
        }
    }

    return 0;
}
catch (const std::exception& error)
{
    static_cast<void>(std::fputs(error.what(), stderr));
    static_cast<void>(std::fputc('\n', stderr));
    return 1;
}
catch (...)
{
    static_cast<void>(std::fputs("Unexpected error in Falling Sand\n", stderr));
    return 1;
}
