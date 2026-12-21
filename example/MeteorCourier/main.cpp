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

namespace
{
    [[nodiscard]] auto run(const std::filesystem::path& path) -> std::expected<void, fungl::Error>
    {
        auto window = fungl::Window::create();

        if (!window)
        {
            return std::unexpected{std::move(window.error())};
        }

        auto ship = Ship::create(path);

        if (!ship)
        {
            return std::unexpected{std::move(ship.error())};
        }

        auto sheet = art::spriteSheet();

        if (!sheet)
        {
            return std::unexpected{std::move(sheet.error())};
        }

        auto sky = makeSky();

        if (!sky)
        {
            return std::unexpected{std::move(sky.error())};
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
                return processed;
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
                return std::unexpected{std::move(size.error())};
            }

            View{*window, *sky, *sheet, *ship, time}.draw(game, *size, notice);

            if (auto presented = window->display(); !presented)
            {
                return presented;
            }
        }

        return {};
    }
}

#ifdef _MSC_VER
auto wmain(int argc, wchar_t* argv[]) -> int
#else
auto main(int argc, char* argv[]) -> int
#endif
{
    if (argc > 2)
    {
        std::cerr << "Usage: MeteorCourier [ship.png]\n";
        return 1;
    }

    const std::filesystem::path path = argc == 2 ? std::filesystem::path{argv[1]} : std::filesystem::path{};

    if (auto result = run(path); !result)
    {
        std::cerr << result.error().message << '\n';
        return 1;
    }

    return 0;
}
