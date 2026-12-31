#include "InstrumentPanel.h"
#include "LayoutStorage.h"
#include "PanelInput.h"

namespace
{
    using namespace panel;
    using Keyboard = fungl::EventKeyboard;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using WindowEvent = fungl::EventWindow;

    [[nodiscard]] auto Draw(fungl::RenderWindow& window, InstrumentPanel& instruments) -> std::expected<void, fungl::Error>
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

        return window.display();
    }

    auto RegisterHandlers(fungl::RenderWindow& window, InstrumentPanel& instruments, PanelInput& input) -> void
    {
        window.handleEvent(
            [&](const WindowEvent& event) -> std::expected<void, fungl::Error>
            {
                input.window(instruments, event.type);

                if (event.type == WindowEvent::Type::Closed)
                {
                    window.close();
                }
                else if (event.type == WindowEvent::Type::RedrawRequested)
                {
                    return Draw(window, instruments);
                }

                return {};
            },
            [&](const Keyboard& event) { return window.size().and_then([&](fungl::Size size) { return input.keyboard(instruments, event, size); }); },
            [&](const Mouse& event) { return window.size().and_then([&](fungl::Size size) { return input.mouse(instruments, event, size); }); },
            [&](const Touch& event) { return window.size().and_then([&](fungl::Size size) { return input.touch(instruments, event, size); }); });
    }

    // Both polling and waiting dispatch input. Save committed changes before
    // returning to the browser or leaving the loop on a close event.
    [[nodiscard]] auto ProcessInput(fungl::RenderWindow& window, const InstrumentPanel& instruments, bool wait) -> std::expected<void, fungl::Error>
    {
        const auto before = instruments.settings();
        auto result = wait ? window.waitEvents().transform([](bool) {}) : window.processEvents();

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
        PanelInput input;
        RegisterHandlers(window, instruments, input);
        using Clock = std::chrono::steady_clock;
        auto previous = Clock::now();

        while (window.isOpen())
        {
            const auto now = Clock::now();
            constexpr float maxDelta = 0.1F;
            instruments.advance(std::min(maxDelta, std::chrono::duration<float>{now - previous}.count()));
            previous = now;

            if (auto processed = ProcessInput(window, instruments, false); !processed || !window.isOpen())
            {
                return processed;
            }

            if (auto frame = Draw(window, instruments); !frame)
            {
                return frame;
            }

            if (instruments.paused())
            {
                if (auto waited = ProcessInput(window, instruments, true); !waited)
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
