import std;
import fungl;
import fungl.audio;

#include "PushToTalk.h"

namespace
{
    constexpr fungl::Color Ink{.r = 0.04F, .g = 0.07F, .b = 0.12F};
    constexpr fungl::Color Panel{.r = 0.08F, .g = 0.13F, .b = 0.20F};
    constexpr fungl::Color Track{.r = 0.16F, .g = 0.23F, .b = 0.31F};
    constexpr fungl::Color White{.r = 0.95F, .g = 0.98F, .b = 1};
    constexpr fungl::Color Muted{.r = 0.66F, .g = 0.75F, .b = 0.86F};
    constexpr fungl::Color Mint{.r = 0.33F, .g = 0.94F, .b = 0.78F};
    constexpr fungl::Color Coral{.r = 1, .g = 0.4F, .b = 0.38F};

    auto Label(fungl::Window& window, fungl::Point position, std::string_view text, fungl::Color color, int scale = 2) -> void
    {
        fungl::Text label;
        label.text = text;
        label.position = position;
        label.color = color;
        label.scale = scale;
        window.draw(label);
    }

    auto Draw(fungl::Window& window, const PushToTalk& talk) -> void
    {
        constexpr fungl::Point title{.x = 40, .y = 36};
        constexpr fungl::Point format{.x = 582, .y = 40};
        window.clear(Ink);
        Label(window, title, "PUSH TO TALK", Mint, 3);
        Label(window, format, "48 KHZ  /  MONO", Muted);

        constexpr fungl::Rectangle panel{.position = {.x = title.x, .y = 88}, .size = {.width = 720, .height = 192}, .color = Panel, .radius = 16};
        constexpr fungl::Point indicator{.x = 76, .y = 134};
        constexpr float radius = 9;
        constexpr fungl::Point status{.x = 102, .y = 120};
        constexpr fungl::Point microphone{.x = 654, .y = 127};
        const auto idle = talk.playing() ? Mint : Muted;
        const auto light = talk.recording() ? Coral : idle;
        window.draw(panel);
        window.draw(fungl::Circle{.center = indicator, .radius = radius, .color = light});
        Label(window, status, talk.status(), White, 4);
        Label(window, microphone, talk.recording() ? "MIC ON" : "MIC OFF", light);

        // Expand quiet speech on the meter while keeping the recorded samples untouched.
        constexpr int bars = 42;
        constexpr float stride = 16;
        constexpr float left = 66;
        constexpr fungl::Size barSize{.width = 12, .height = 32};
        const auto lit = static_cast<int>(std::ceil(std::sqrt(talk.level()) * bars));

        for (int i = 0; i < bars; ++i)
        {
            const fungl::Point position{.x = left + (stride * static_cast<float>(i)), .y = 176};
            const auto signal = i == bars - 1 ? Coral : Mint;
            window.draw(fungl::Rectangle{.position = position, .size = barSize, .color = i < lit ? signal : Track});
        }

        constexpr fungl::Point level{.x = left, .y = 236};
        constexpr fungl::Point timer{.x = 602, .y = level.y};
        Label(window, level, "INPUT LEVEL", Muted);
        Label(window, timer, std::format("{:.1f} / {} SEC", talk.seconds(), PushToTalk::MaxSeconds), White);

        constexpr float footer = 328;
        constexpr std::array controls{
            std::tuple{title.x, "SPACE", Mint}, std::tuple{116.0F, "Release to play", White},
            std::tuple{362.0F, "T", Mint},      std::tuple{390.0F, "Test tone", White},
            std::tuple{632.0F, "ESC", Mint},    std::tuple{684.0F, "Cancel", White},
        };

        for (const auto& [x, text, color] : controls)
        {
            Label(window, {.x = x, .y = footer}, text, color);
        }
    }
}

auto main() -> int
try
{
    constexpr fungl::Size size{.width = 800, .height = 384};
    auto window = fungl::Window::create({.title = "Push to Talk", .size = size, .logicalSize = size});

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    PushToTalk talk;
    window->handleEvent(
        [&](const fungl::EventWindow& event)
        {
            talk.handleEvent(event);

            if (event.type == fungl::EventWindow::Type::Closed)
            {
                window->close();
            }
        },
        [&](const fungl::EventKeyboard& event) { talk.handleEvent(event); });

    while (window->isOpen())
    {
        talk.update();
        const bool active = talk.recording() || talk.playing();
        Draw(*window, talk);

        if (auto displayed = window->display(); !displayed)
        {
            std::cerr << displayed.error().message << '\n';
            return 1;
        }

        // Wake for input while idle. Keep readings and playback status current otherwise.
        using namespace std::chrono_literals;
        constexpr auto refresh = 16ms;

        if (auto waited = window->waitEvents(active ? std::optional{refresh} : std::nullopt); !waited)
        {
            std::cerr << waited.error().message << '\n';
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
