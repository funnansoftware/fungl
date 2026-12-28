#include <cstdio>

import std;
import fungl;

#include "Brush.h"
#include "Sand.h"
#include "StatusBar.h"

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

    // Create the texture once, then replace its pixels when they change.
    [[nodiscard]] auto Upload(std::optional<fungl::Texture>& texture, const fungl::Image& image, bool changed)
        -> std::expected<fungl::Texture, fungl::Error>
    {
        if (!texture)
        {
            auto created = fungl::Texture::create(image);

            if (created)
            {
                texture = *created;
            }

            return created;
        }

        if (changed)
        {
            if (auto updated = texture->update(image); !updated)
            {
                return std::unexpected{std::move(updated.error())};
            }
        }

        return *texture;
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

    [[nodiscard]] auto DrawBar(fungl::Window& window, fungl::Size size, StatusBar& labels) -> std::expected<void, fungl::Error>
    {
        constexpr fungl::Color bar{.r = 0.09F, .g = 0.115F, .b = 0.18F};
        constexpr int unit = 24;
        const int height = BarHeight(size);
        const int scale = height / unit;
        const int margin = height / 2;
        labels.counter.scale = scale;
        labels.title.scale = scale;
        labels.controls.scale = scale;
        auto counterSize = labels.counter.size();

        if (!counterSize)
        {
            return std::unexpected{std::move(counterSize.error())};
        }

        auto titleSize = labels.title.size();

        if (!titleSize)
        {
            return std::unexpected{std::move(titleSize.error())};
        }

        auto controlsSize = labels.controls.size();

        if (!controlsSize)
        {
            return std::unexpected{std::move(controlsSize.error())};
        }

        const int inset = (height - counterSize->height) / 2;
        const auto top = static_cast<float>(inset);
        window.draw(fungl::Rectangle{.size = {.width = size.width, .height = height}, .color = bar});
        labels.counter.position = {.x = static_cast<float>(std::max(0, size.width - margin - counterSize->width)), .y = top};
        window.draw(labels.counter);

        const int reserved = titleSize->width + (2 * margin);

        if (size.width >= reserved + counterSize->width + margin)
        {
            labels.title.position = {.x = static_cast<float>(margin), .y = top};
            window.draw(labels.title);
        }

        if (size.width >= controlsSize->width + (2 * reserved))
        {
            const int left = (size.width - controlsSize->width) / 2;
            labels.controls.position = {.x = static_cast<float>(left), .y = top};
            window.draw(labels.controls);
        }

        return {};
    }

    [[nodiscard]] auto Field(fungl::Size size) -> fungl::Rectangle
    {
        const int top = BarHeight(size);
        return {.position = {.y = static_cast<float>(top)}, .size = {.width = size.width, .height = size.height - top}};
    }

    auto DrawField(fungl::Window& window, fungl::Size size, const fungl::Texture& texture) -> void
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

    constexpr fungl::Color gold{.r = 1, .g = 0.8F, .b = 0.4F};
    constexpr fungl::Color muted{.r = 0.72F, .g = 0.77F, .b = 0.85F};
    constexpr fungl::Color mint{.r = 0.51F, .g = 0.94F, .b = 0.78F};
    StatusBar labels;
    labels.counter.text = "-- FPS";
    labels.counter.color = mint;
    labels.title.text = "FALLING SAND";
    labels.title.color = gold;
    labels.controls.text = "HOLD TO POUR    RIGHT DRAG TO ERASE    C TO CLEAR";
    labels.controls.color = muted;

    using Clock = std::chrono::steady_clock;
    constexpr double tick = 1.0 / 144;
    constexpr double maxElapsed = 0.05;
    constexpr double sampleInterval = 0.5;
    auto previous = Clock::now();
    auto sampleStart = previous;
    double pending{};
    int frames{};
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

        const auto current = Upload(texture, sand.image(), sand.takeChanges());

        if (!current)
        {
            std::cerr << current.error().message << '\n';
            return 1;
        }

        DrawField(*window, *size, *current);

        if (auto drawn = DrawBar(*window, *size, labels); !drawn)
        {
            std::cerr << drawn.error().message << '\n';
            return 1;
        }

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
            labels.counter.text = std::to_string(std::lround(frames / seconds)) + " FPS";
            frames = 0;
            sampleStart = end;
        }
    }

    return 0;
}
catch (const std::exception& error)
{
    std::ignore = std::fputs(error.what(), stderr);
    std::ignore = std::fputc('\n', stderr);
    return 1;
}
catch (...)
{
    std::ignore = std::fputs("Unexpected error in Falling Sand\n", stderr);
    return 1;
}
