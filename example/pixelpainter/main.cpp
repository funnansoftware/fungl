import std;
import fungl;
import fungl.scene;
import fungl.ui;

#include "Artwork.h"
#include "Painter.h"
#include "Toolbar.h"
#include "View.h"

namespace
{
    namespace ui = fungl::ui;

    [[nodiscard]] auto WindowView(const fungl::Window& window) -> std::expected<ui::View, fungl::Error>
    {
        auto view = ui::View::fromWindow(window);

        if (view)
        {
            // The board fits the window in whole units. Keep its actual pixel density for text.
            view->scale = 1;
        }

        return view;
    }

    [[nodiscard]] auto HandleEvent(const fungl::Event& event, fungl::Window& window, Toolbar& toolbar, ui::Controls& controls, Painter& painter,
                                   ui::View& view) -> std::expected<void, fungl::Error>
    {
        const auto reply = toolbar.route(controls, painter, event, view);

        if (!reply)
        {
            return std::unexpected{reply.error()};
        }

        if (reply->handled)
        {
            return {};
        }

        using WindowEvent = fungl::EventWindow::Type;

        if (const auto* change = std::get_if<fungl::EventWindow>(&event))
        {
            if (change->type == WindowEvent::Closed)
            {
                window.close();
            }
            else if (change->type == WindowEvent::Resized || change->type == WindowEvent::ScaleChanged)
            {
                auto current = WindowView(window);

                if (!current)
                {
                    return std::unexpected{std::move(current.error())};
                }

                if (auto placed = toolbar.arrange(controls, painter, *current); !placed)
                {
                    return placed;
                }

                view = std::move(*current);
            }
        }

        using Keyboard = fungl::EventKeyboard;

        if (const auto* key = std::get_if<Keyboard>(&event);
            key != nullptr && key->type == Keyboard::Type::Pressed && key->key == Keyboard::Key::W && !key->repeat && !toolbar.stroke)
        {
            painter.saveScreenshot(window);
            return toolbar.refresh(controls, painter);
        }

        return {};
    }
}

auto main() -> int
try
{
    auto initial = MakeRocket();

    if (!initial)
    {
        std::cerr << initial.error().message << '\n';
        return 1;
    }

    Painter painter{std::move(*initial)};
    View artwork;
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    auto toolbar = Toolbar::create(controls, painter);

    if (!toolbar)
    {
        std::cerr << toolbar.error().message << '\n';
        return 1;
    }

    auto window = fungl::Window::create({.enableScreenshots = true});

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    auto view = WindowView(*window);

    if (!view)
    {
        std::cerr << view.error().message << '\n';
        return 1;
    }

    if (auto placed = toolbar->arrange(controls, painter, *view); !placed)
    {
        std::cerr << placed.error().message << '\n';
        return 1;
    }

    window->handleEvent([&](const fungl::Event& event) { return HandleEvent(event, *window, *toolbar, controls, painter, *view); });

    while (window->isOpen())
    {
        // The canvas and preview share one texture.
        auto uploaded = painter.upload();

        if (!uploaded)
        {
            std::cerr << uploaded.error().message << '\n';
            return 1;
        }

        const bool showingStatus = std::chrono::steady_clock::now() < painter.statusUntil;

        if (auto refreshed = toolbar->refresh(controls, painter); !refreshed)
        {
            std::cerr << refreshed.error().message << '\n';
            return 1;
        }

        const auto frame = controls.sync(*view);

        if (!frame)
        {
            std::cerr << frame.error().message << '\n';
            return 1;
        }

        if (!std::empty(frame->unplaced))
        {
            std::cerr << "A toolbar control needs a box.\n";
            return 1;
        }

        for (const auto& failure : frame->failures)
        {
            std::cerr << failure.name << " failed to paint. " << failure.error.message << '\n';
        }

        artwork.draw(*window, toolbar->layout, painter, *uploaded);
        window->draw(scene);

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
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
