#include "Dashboard.h"

namespace
{
    using namespace panel;
    using Keyboard = fungl::EventKeyboard;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using WindowEvent = fungl::EventWindow;

    [[nodiscard]] auto Draw(fungl::RenderWindow& window, const InstrumentPanel& instruments, Radar& radar) -> std::expected<void, fungl::Error>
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

        DrawDashboard(window, *size, *density, instruments, radar);
        return window.display();
    }

    auto Pointer(InstrumentPanel& instruments, const Mouse& event, fungl::Size size) -> void
    {
        if (event.type == Mouse::Type::WheelScrolled)
        {
            instruments.wheel(event.position, size, event.delta.y);
        }
        else if (event.type == Mouse::Type::Moved)
        {
            instruments.drag(event.position, size);
        }
        else if (event.button == Mouse::Button::Left)
        {
            if (event.type == Mouse::Type::ButtonPressed)
            {
                instruments.press(event.position, size);
            }
            else if (event.type == Mouse::Type::ButtonReleased)
            {
                instruments.release();
            }
        }
    }

    using Contact = std::optional<std::pair<std::uint64_t, std::uint64_t>>;

    auto RegisterHandlers(fungl::RenderWindow& window, Radar& radar, InstrumentPanel& instruments, Contact& contact) -> void
    {
        window.handleEvent(
            [&](const WindowEvent& event) -> std::expected<void, fungl::Error>
            {
                if (event.type == WindowEvent::Type::Closed)
                {
                    window.close();
                }
                else if (event.type == WindowEvent::Type::RedrawRequested)
                {
                    return Draw(window, instruments, radar);
                }
                else if (event.type == WindowEvent::Type::LostFocus || event.type == WindowEvent::Type::Resized
                         || event.type == WindowEvent::Type::Hidden)
                {
                    instruments.release();
                    contact.reset();
                }

                return {};
            },
            [&](const Keyboard& event)
            {
                using Key = Keyboard::Key;
                const bool arrow = event.key == Key::Up || event.key == Key::Down || event.key == Key::Left || event.key == Key::Right;

                if (event.type == Keyboard::Type::Pressed && (!event.repeat || arrow))
                {
                    instruments.key(event.key);
                }
            },
            [&](const Mouse& event) -> std::expected<void, fungl::Error>
            {
                if (event.synthetic || contact)
                {
                    return {};
                }

                return window.size().transform([&](fungl::Size size) { Pointer(instruments, event, size); });
            },
            [&](const Touch& event) -> std::expected<void, fungl::Error>
            {
                const auto id = std::pair{event.device, event.finger};

                if (event.synthetic || (contact && *contact != id))
                {
                    return {};
                }

                if (event.type == Touch::Type::Pressed)
                {
                    contact = id;
                    return window.size().transform([&](fungl::Size size) { instruments.press(event.position, size); });
                }

                if (event.type == Touch::Type::Moved && contact)
                {
                    return window.size().transform([&](fungl::Size size) { instruments.drag(event.position, size); });
                }

                instruments.release();
                contact.reset();
                return {};
            });
    }

    [[nodiscard]] auto Run(fungl::RenderWindow& window, Radar& radar) -> std::expected<void, fungl::Error>
    {
        InstrumentPanel instruments;
        Contact contact;
        RegisterHandlers(window, radar, instruments, contact);
        using Clock = std::chrono::steady_clock;
        auto previous = Clock::now();

        while (window.isOpen())
        {
            const auto now = Clock::now();
            constexpr float maxDelta = 0.1F;
            instruments.advance(std::min(maxDelta, std::chrono::duration<float>{now - previous}.count()));
            previous = now;

            if (auto processed = window.processEvents(); !processed || !window.isOpen())
            {
                return processed;
            }

            if (auto frame = Draw(window, instruments, radar); !frame)
            {
                return frame;
            }

            if (instruments.paused())
            {
                if (auto waited = window.waitEvents(); !waited)
                {
                    return std::unexpected{std::move(waited.error())};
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

        Radar radar{font ? &*font : nullptr};
        auto window = fungl::RenderWindow::create({.title = "Instrument Panel", .size = PanelLayout::Wide});

        if (!window)
        {
            return std::unexpected{std::move(window.error())};
        }

        return Run(*window, radar);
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
