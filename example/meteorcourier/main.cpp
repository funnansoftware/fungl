#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

import std;
import fungl;

#include "Artwork.h"
#include "Controls.h"
#include "Game.h"
#include "Ship.h"
#include "View.h"
#include "sky.h"

#ifdef __EMSCRIPTEN__
// The browser picker copies the chosen PNG into this page's virtual filesystem.
// clang-format off
EM_JS(void, chooseShip, (), {
    const picker = document.getElementById('ship');
    picker.value = "";
    picker.onchange = async () => {
        const file = picker.files[0];
        if (!file) return;
        try {
            FS.writeFile('pixel-painter.png', new Uint8Array(await file.arrayBuffer()));
            Module['shipSelection'] = 1;
        } catch {
            Module['shipSelection'] = -1;
        }
    };
    picker.click();
});

EM_JS(int, shipSelection, (), {
    const result = Module['shipSelection'] || 0;
    Module['shipSelection'] = 0;
    return result;
});
// clang-format on
#endif

namespace
{
    auto RegisterHandlers(fungl::Window& window, Game& game, Controls& controls, bool& load) -> void
    {
        using Keyboard = fungl::EventKeyboard;
        using WindowEvent = fungl::EventWindow;
        window.handleEvent(
            [&](const Keyboard& key)
            {
                controls.handle(key);

                if (game.state().phase == Flight::Phase::Ready && key.type == Keyboard::Type::Pressed && !key.repeat && key.key == Keyboard::Key::L)
                {
                    load = true;
                }
            },
            [&](const fungl::EventGamepad& pad) { controls.handle(pad); },
            [&](const WindowEvent& event)
            {
                if (event.type == WindowEvent::Type::Closed)
                {
                    window.close();
                }
                else if (event.type == WindowEvent::Type::LostFocus)
                {
                    controls.reset();

                    if (game.state().phase == Flight::Phase::Flying)
                    {
                        game.pause();
                    }
                }
            });
    }

    [[nodiscard]] auto ReloadShip(Ship& ship, const std::filesystem::path& path, const fungl::Texture& sheet) -> std::string_view
    {
        auto replacement = Ship::create(std::empty(path) ? std::filesystem::path{"pixel-painter.png"} : path, sheet);

        if (!replacement)
        {
            std::cerr << replacement.error().message << '\n';
            return "NEED A VISIBLE 16 X 16 PNG   L TO RETRY";
        }

        ship = std::move(*replacement);
        return "CUSTOM SHIP   L TO RELOAD";
    }

    auto ApplyControls(Game& game, Controls& controls) -> void
    {
        if (controls.takePause())
        {
            game.pause();
        }

        if (controls.takeStart())
        {
            game.start();
        }
    }
}

#ifdef _MSC_VER
auto wmain(int argc, wchar_t* argv[]) -> int
#else
auto main(int argc, char* argv[]) -> int
#endif
try
{
    if (argc > 2)
    {
        std::cerr << "Usage: meteorcourier [ship.png]\n";
        return 1;
    }

    const std::span args{argv, static_cast<std::size_t>(argc)};
    const std::filesystem::path path = argc == 2 ? std::filesystem::path{args.back()} : std::filesystem::path{};

    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    auto sheet = art::SpriteSheet();

    if (!sheet)
    {
        std::cerr << sheet.error().message << '\n';
        return 1;
    }

    auto ship = Ship::create(path, *sheet);

    if (!ship)
    {
        std::cerr << ship.error().message << '\n';
        return 1;
    }

    auto sky = MakeSky();

    if (!sky)
    {
        std::cerr << sky.error().message << '\n';
        return 1;
    }

    View view{*window, *sky, *ship, *sheet};
    Game game;
    Controls controls;
    bool load{};
    RegisterHandlers(*window, game, controls, load);

    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    float time{};
#ifdef __EMSCRIPTEN__
    std::string_view notice = "L TO CHOOSE A PIXEL PAINTER PNG";
#else
    std::string_view notice = ship->custom() ? "CUSTOM SHIP   L TO RELOAD" : "L TO LOAD PIXEL-PAINTER.PNG";
#endif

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

#ifdef __EMSCRIPTEN__
        if (std::exchange(load, false))
        {
            chooseShip();
        }

        const int selection = shipSelection();
        load = selection == 1;

        if (selection < 0)
        {
            notice = "COULD NOT READ PNG   L TO RETRY";
        }
#endif

        if (std::exchange(load, false))
        {
            notice = ReloadShip(*ship, path, *sheet);
        }

        ApplyControls(game, controls);

        const auto now = Clock::now();
        constexpr float maxTimeStep = 0.05F;
        const float seconds = std::min(maxTimeStep, std::chrono::duration<float>{now - previous}.count());
        previous = now;

        if (game.state().phase == Flight::Phase::Ready || game.state().phase == Flight::Phase::Flying)
        {
            time += seconds;
        }

        game.update(seconds, controls.direction());

        if (auto animated = ship->update(game.state(), time); !animated)
        {
            std::cerr << animated.error().message << '\n';
            return 1;
        }

        auto size = window->size();

        if (!size)
        {
            std::cerr << size.error().message << '\n';
            return 1;
        }

        view.draw(game.state(), *size, time, notice);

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
catch (...)
{
    std::cerr << "Unexpected error in Meteor Courier\n";
    return 1;
}
