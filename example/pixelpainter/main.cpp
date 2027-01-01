import std;
import fungl;
import fungl.scene;
import fungl.ui;

#include "../accessibility/Bridge.h"
#include "Artwork.h"
#include "Painter.h"
#include "PngDialog.h"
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

    [[nodiscard]] auto WaitForInput(fungl::Window& window, const Painter& painter, bool showingStatus) -> std::expected<bool, fungl::Error>
    {
        // A message that expired during display() needs an immediate redraw.
        std::optional<std::chrono::milliseconds> timeout;

        if (showingStatus)
        {
            timeout = std::chrono::ceil<std::chrono::milliseconds>(painter.statusUntil - std::chrono::steady_clock::now());
        }

        if (painter.dialog)
        {
            // Recover a missed wake without polling continuously while the picker is open.
            constexpr auto retry = std::chrono::milliseconds{250};
            timeout = std::min(timeout.value_or(retry), retry);
        }

        auto waited = window.waitEvents(timeout);

        // Leave any dialog result pending and skip uploads and drawing until resume.
        while (waited && window.isOpen() && painter.suspended)
        {
            waited = window.waitEvents();
        }

        return waited;
    }

    [[nodiscard]] auto HandleEvent(const fungl::Event& event, fungl::Window& window, Toolbar& toolbar, ui::Controls& controls, Painter& painter,
                                   ui::View& view, accessibility::Bridge& bridge) -> std::expected<void, fungl::Error>
    {
        const auto reply = toolbar.route(controls, painter, event, view);

        if (!reply)
        {
            return std::unexpected{reply.error()};
        }

        bridge.leave(reply->tabExit);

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

        if (const auto* key = std::get_if<Keyboard>(&event); key != nullptr && key->type == Keyboard::Type::Pressed && key->key == Keyboard::Key::W
                                                             && !key->repeat && !toolbar.stroke && !painter.dialog)
        {
            painter.saveScreenshot(window);
            return toolbar.refresh(controls, painter);
        }

        return {};
    }

    [[nodiscard]] auto SyncToolbar(const Toolbar& toolbar, ui::Controls& controls, const Painter& painter, const ui::View& view,
                                   accessibility::Bridge& bridge) -> std::expected<void, fungl::Error>
    {
        if (auto refreshed = toolbar.refresh(controls, painter); !refreshed)
        {
            return refreshed;
        }

        const auto frame = controls.sync(view);

        if (!frame)
        {
            return std::unexpected{frame.error()};
        }

        if (!std::empty(frame->unplaced))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "A toolbar control needs a box."}};
        }

        for (const auto& failure : frame->failures)
        {
            std::cerr << failure.name << " failed to paint. " << failure.error.message << '\n';
        }

        return bridge.publish(view);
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
    PngDialog files;
    View artwork;
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    auto toolbar = Toolbar::create(controls, painter);

    if (!toolbar)
    {
        std::cerr << toolbar.error().message << '\n';
        return 1;
    }

    auto window = fungl::Window::create({.title = "Pixel Painter", .enableScreenshots = true});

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

    accessibility::Bridge bridge{controls};

    if (auto attached = bridge.attach(*window); !attached)
    {
        std::cerr << attached.error().message << '\n';
        return 1;
    }

    painter.announce = [&](const std::string& message) { bridge.announce(message); };
    window->handleEvent([&](const fungl::Event& event) { return HandleEvent(event, *window, *toolbar, controls, painter, *view, bridge); });

    while (window->isOpen())
    {
        const auto dispatched = bridge.dispatch(*view,
                                                [&](const ui::Reply& reply)
                                                {
                                                    toolbar->apply(reply, painter);
                                                    return toolbar->refresh(controls, painter);
                                                });

        if (!dispatched)
        {
            std::cerr << dispatched.error().message << '\n';
            return 1;
        }

        // The canvas and preview share one texture.
        files.update(painter);
        auto uploaded = painter.upload();

        if (!uploaded)
        {
            std::cerr << uploaded.error().message << '\n';
            return 1;
        }

        const bool showingStatus = std::chrono::steady_clock::now() < painter.statusUntil;

        // A window without an area has no surface to present. Wait for the next resize.
        if (Toolbar::hasArea(*view))
        {
            if (auto synced = SyncToolbar(*toolbar, controls, painter, *view, bridge); !synced)
            {
                std::cerr << synced.error().message << '\n';
                return 1;
            }

            artwork.draw(*window, toolbar->layout, painter, *uploaded);
            window->draw(scene);

            if (auto presented = window->display(); !presented)
            {
                std::cerr << presented.error().message << '\n';
                return 1;
            }
        }

        if (auto waited = WaitForInput(*window, painter, showingStatus); !waited)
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
