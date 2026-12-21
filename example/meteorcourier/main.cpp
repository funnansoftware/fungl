#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

import std;
import fungl;

#include "Controls.h"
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

#ifdef _MSC_VER
auto wmain(int argc, wchar_t* argv[]) -> int
#else
auto main(int argc, char* argv[]) -> int
#endif
{
    if (argc > 2)
    {
        std::cerr << "Usage: meteorcourier [ship.png]\n";
        return 1;
    }

    const std::filesystem::path path = argc == 2 ? std::filesystem::path{argv[1]} : std::filesystem::path{};

    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    auto ship = Ship::create(path);

    if (!ship)
    {
        std::cerr << ship.error().message << '\n';
        return 1;
    }

    auto sheet = art::spriteSheet();

    if (!sheet)
    {
        std::cerr << sheet.error().message << '\n';
        return 1;
    }

    auto sky = makeSky();

    if (!sky)
    {
        std::cerr << sky.error().message << '\n';
        return 1;
    }

    Game game;
    Controls controls;
    bool load{};
    using Keyboard = fungl::EventKeyboard;
    using WindowEvent = fungl::EventWindow;
    window->handleEvent(fungl::Overloaded{
        [&](const Keyboard& key)
        {
            controls.handle(key);

            if (game.phase == Game::Phase::Ready && key.type == Keyboard::Type::Pressed && !key.repeat && key.key == Keyboard::Key::L)
            {
                load = true;
            }
        },
        [&](const fungl::EventGamepad& pad) { controls.handle(pad); },
        [&](const WindowEvent& event)
        {
            if (event.type == WindowEvent::Type::Closed)
            {
                window->close();
            }
            else if (event.type == WindowEvent::Type::LostFocus)
            {
                controls.reset();

                if (game.phase == Game::Phase::Flying)
                {
                    game.pause();
                }
            }
        },
    });

    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    float time{};
#ifdef __EMSCRIPTEN__
    std::string_view notice = "L TO CHOOSE A PIXEL PAINTER PNG";
#else
    std::string_view notice = ship->custom ? "CUSTOM SHIP   L TO RELOAD" : "L TO LOAD PIXEL-PAINTER.PNG";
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
            auto replacement = Ship::create(std::empty(path) ? std::filesystem::path{"pixel-painter.png"} : path);

            if (replacement)
            {
                *ship = std::move(*replacement);
                notice = "CUSTOM SHIP   L TO RELOAD";
            }
            else
            {
                std::cerr << replacement.error().message << '\n';
                notice = "NEED A VISIBLE 16 X 16 PNG   L TO RETRY";
            }
        }

        if (std::exchange(controls.pause, false))
        {
            game.pause();
        }

        if (std::exchange(controls.start, false))
        {
            game.start();
        }

        const auto now = Clock::now();
        const float seconds = std::min(0.05f, std::chrono::duration<float>{now - previous}.count());
        previous = now;

        if (game.phase == Game::Phase::Ready || game.phase == Game::Phase::Flying)
        {
            time += seconds;
        }

        game.update(seconds, controls.direction());
        auto size = window->size();

        if (!size)
        {
            std::cerr << size.error().message << '\n';
            return 1;
        }

        View{*window, *sky, *sheet, *ship, time}.draw(game, *size, notice);

        if (auto presented = window->display(); !presented)
        {
            std::cerr << presented.error().message << '\n';
            return 1;
        }
    }

    return 0;
}
