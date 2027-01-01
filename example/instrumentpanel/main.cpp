#include "../accessibility/Bridge.h"
#include "InstrumentPanel.h"
#include "LayoutStorage.h"

namespace
{
    using namespace panel;
    using Keyboard = fungl::EventKeyboard;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using WindowEvent = fungl::EventWindow;

    [[nodiscard]] auto Draw(fungl::RenderWindow& window, InstrumentPanel& instruments, accessibility::Bridge& bridge)
        -> std::expected<void, fungl::Error>
    {
        auto size = window.size();

        if (!size)
        {
            return std::unexpected{std::move(size.error())};
        }

        auto density = window.pixelDensity();

        if (!density)
        {
            return std::unexpected{std::move(density.error())};
        }

        if (auto result = instruments.draw(window, *size, *density); !result)
        {
            return result;
        }

        if (auto result = bridge.publish({.size = *size, .mapping = fungl::ViewMapping{*size}, .pixelDensity = *density}); !result)
        {
            return result;
        }

        return window.display();
    }

    auto RegisterHandlers(fungl::RenderWindow& window, InstrumentPanel& instruments, accessibility::Bridge& bridge) -> void
    {
        window.handleEvent(
            [&](const WindowEvent& event) -> std::expected<void, fungl::Error>
            {
                if (auto routed = instruments.input(event, {}); !routed)
                {
                    return routed;
                }

                if (event.type == WindowEvent::Type::Closed)
                {
                    window.close();
                }
                else if (event.type == WindowEvent::Type::RedrawRequested)
                {
                    return Draw(window, instruments, bridge);
                }

                return {};
            },
            [&](const Keyboard& event)
            {
                fungl::ui::TabExit exit{};
                auto result = window.size().and_then([&](fungl::Size size) { return instruments.input(event, size, &exit); });
                bridge.leave(exit);
                return result;
            },
            [&](const Mouse& event) { return window.size().and_then([&](fungl::Size size) { return instruments.input(event, size); }); },
            [&](const Touch& event) { return window.size().and_then([&](fungl::Size size) { return instruments.input(event, size); }); });
    }

    // Both polling and waiting dispatch input. Save committed changes before
    // returning to the browser or leaving the loop on a close event.
    [[nodiscard]] auto ProcessInput(fungl::RenderWindow& window, InstrumentPanel& instruments, accessibility::Bridge& bridge, bool wait)
        -> std::expected<void, fungl::Error>
    {
        const auto before = instruments.settings();
        auto result = wait && !bridge.pending() ? window.waitEvents().transform([](bool) {}) : window.processEvents();

        if (result && window.isOpen() && bridge.pending())
        {
            result = window.size().and_then(
                [&](fungl::Size size)
                {
                    return bridge.dispatch({.size = size, .mapping = fungl::ViewMapping{size}},
                                           [&](const auto& reply) { return instruments.apply(reply, size); });
                });
        }

        if (instruments.settings() != before)
        {
            if (auto saved = SaveLayout(instruments.settings()); !saved)
            {
                std::cerr << saved.error().message << '\n';
            }
        }

        return result;
    }

    [[nodiscard]] auto Run(fungl::RenderWindow& window, const fungl::Font* font) -> std::expected<void, fungl::Error>
    {
        const auto loaded = LoadLayout();

        if (!loaded)
        {
            std::cerr << loaded.error().message << ". Starting with tiled portals.\n";
        }

        InstrumentPanel instruments{loaded.value_or(LayoutSettings{}), font};
        accessibility::Bridge bridge{instruments.controls()};

        if (auto attached = bridge.attach(window); !attached)
        {
            return attached;
        }

        RegisterHandlers(window, instruments, bridge);
        using Clock = std::chrono::steady_clock;
        auto previous = Clock::now();

        while (window.isOpen())
        {
            const auto now = Clock::now();
            constexpr float maxDelta = 0.1F;
            instruments.advance(std::min(maxDelta, std::chrono::duration<float>{now - previous}.count()));
            previous = now;

            if (auto processed = ProcessInput(window, instruments, bridge, false); !processed || !window.isOpen())
            {
                return processed;
            }

            if (auto frame = Draw(window, instruments, bridge); !frame)
            {
                return frame;
            }

            if (instruments.paused())
            {
                if (auto waited = ProcessInput(window, instruments, bridge, true); !waited)
                {
                    return waited;
                }

                previous = Clock::now();
            }
        }

        return {};
    }

    [[nodiscard]] auto Start(std::span<char*> args) -> std::expected<void, fungl::Error>
    {
        std::optional<fungl::Font> font;

        if (std::size(args) == 2 && std::string_view{args.front()} == "--font")
        {
            constexpr float points = 16;
            auto loaded = fungl::Font::create(args.back(), points);

            if (!loaded)
            {
                return std::unexpected{std::move(loaded.error())};
            }

            font.emplace(std::move(*loaded));
        }
        else if (!std::empty(args))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Usage: instrumentpanel [--font path]"}};
        }

        auto window = fungl::RenderWindow::create({.title = "Instrument Panel", .size = PanelLayout::Wide});

        if (!window)
        {
            return std::unexpected{std::move(window.error())};
        }

        return Run(*window, font ? &*font : nullptr);
    }
}

auto main(int argc, char** argv) -> int
try
{
    if (auto result = Start(std::span{argv, static_cast<std::size_t>(argc)}.subspan(1)); !result)
    {
        std::cerr << result.error().message << '\n';
        return 1;
    }

    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
