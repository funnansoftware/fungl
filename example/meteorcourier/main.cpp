#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

import std;
import fungl;

#include "Artwork.h"
#include "Controls.h"
#include "Effects.h"
#include "Game.h"
#include "Ship.h"
#include "Simulation.h"
#include "View.h"
#include "sky.h"

#ifdef __EMSCRIPTEN__
// Stage a local file in the page's virtual filesystem before the game opens it.
// clang-format off
EM_JS(void, chooseFile, (int music), {
    const picker = document.getElementById(music ? 'music' : 'ship');
    const selection = music ? 'musicSelection' : 'shipSelection';
    if (Module[selection] === 2) return;
    picker.value = "";
    picker.onchange = async () => {
        const file = picker.files[0];
        if (!file) return;
        Module[selection] = 2;
        try {
            const bytes = new Uint8Array(await file.arrayBuffer());
            FS.writeFile(music ? 'flight.wav' : 'pixel-painter.png', bytes);
            Module[selection] = 1;
        } catch {
            Module[selection] = -1;
        }
    };
    picker.click();
});

EM_JS(int, fileSelection, (int music), {
    const selection = music ? 'musicSelection' : 'shipSelection';
    const result = Module[selection] || 0;
    if (result !== 2) Module[selection] = 0;
    return result;
});
// clang-format on
#endif

namespace
{
    using Clock = std::chrono::steady_clock;
    constexpr std::string_view ReadingShip = "READING PNG   L TO CANCEL";

    [[nodiscard]] auto ParseFiles(auto remaining, std::filesystem::path& ship, std::filesystem::path& track) -> bool
    {
        while (!std::empty(remaining))
        {
            const std::filesystem::path argument{remaining.front()};
            remaining = remaining.subspan(1);

            if (argument == "--music" && std::empty(track) && !std::empty(remaining))
            {
                track = remaining.front();
                remaining = remaining.subspan(1);
            }
            else if (argument != "--music" && std::empty(ship))
            {
                ship = argument;
            }
            else
            {
                return false;
            }
        }

        return true;
    }

    auto ReportGamepad(const fungl::Window& window, const fungl::EventGamepad& pad, const Bindings& bindings) -> void
    {
        using Type = fungl::EventGamepad::Type;

        if (pad.type == Type::Disconnected)
        {
            std::cout << "Gamepad " << pad.device << " disconnected\n";
            return;
        }

        if (pad.type != Type::Connected && pad.type != Type::Remapped)
        {
            return;
        }

        if (const auto info = window.gamepadInfo(pad.device))
        {
            const auto supports = [&](const Bindings::Digital& action)
            { return std::ranges::any_of(action.buttons, [&](auto button) { return info->hasButton(button); }); };
            const bool stick = info->hasAxis(bindings.horizontal) && info->hasAxis(bindings.vertical);
            const bool directions = supports(bindings.left) && supports(bindings.right) && supports(bindings.up) && supports(bindings.down);
            std::cout << std::format(
                "Gamepad {} {} ({}) | {} buttons, {} axes | stick {} | direction buttons {} | launch {} | pause {} | rumble {}\n", pad.device,
                pad.type == Type::Connected ? "connected" : "remapped", info->name, std::size(info->buttons), std::size(info->axes), stick,
                directions, supports(bindings.start), supports(bindings.pause), info->rumble);
        }
        else if (info.error().code != fungl::ErrorCode::GamepadNotConnected)
        {
            // A disconnect in the same poll is already reported by its own event.
            std::cerr << info.error().message << '\n';
        }
    }

    auto RegisterHandlers(fungl::Window& window, Simulation& simulation, Controls& controls, std::optional<Effects>& effects) -> void
    {
        using WindowEvent = fungl::EventWindow;
        window.handleEvent(
            [&](const WindowEvent& event)
            {
                if (event.type == WindowEvent::Type::Closed)
                {
                    window.close();
                }
                else if (event.type == WindowEvent::Type::LostFocus)
                {
                    controls.loseFocus();
                    simulation.loseFocus();
                }
                else if (event.type == WindowEvent::Type::Backgrounding || event.type == WindowEvent::Type::Backgrounded)
                {
                    controls.loseFocus();
                    simulation.suspend();

                    // A final pickup or impact can still be playing on the results screen.
                    if (effects)
                    {
                        effects->suspend();
                    }
                }
                else if (event.type == WindowEvent::Type::Resumed)
                {
                    simulation.resume();

                    if (window.hasFocus())
                    {
                        controls.gainFocus(window.input());
                    }
                }
                else if (event.type == WindowEvent::Type::Focused && !simulation.suspended())
                {
                    controls.gainFocus(window.input());
                }
            },
            [&](const fungl::EventDrop& drop)
            {
                if (simulation.state().phase == Flight::Phase::Ready)
                {
                    controls.drop(drop);
                }
            },
            [&](const fungl::EventGamepad& pad)
            {
                controls.handle(pad, window.input());
                ReportGamepad(window, pad, controls.getBindings());
            });
    }

    [[nodiscard]] auto LoadShip(std::optional<fungl::AssetLoader>& loader, const std::filesystem::path& path) -> std::string_view
    {
        if (!loader)
        {
            auto created = fungl::AssetLoader::create();

            if (!created)
            {
                std::cerr << created.error().message << '\n';
                return "COULD NOT START LOADER   L TO RETRY";
            }

            loader = std::move(*created);
        }

        if (loader->pending())
        {
            loader->cancel();
            return "LOAD CANCELLED   L TO RETRY";
        }

        if (auto started = loader->load(path); !started)
        {
            std::cerr << started.error().message << '\n';
            return "COULD NOT LOAD PNG   L TO RETRY";
        }

        return ReadingShip;
    }

    [[nodiscard]] auto AcceptDrop(Controls& controls, std::optional<fungl::AssetLoader>& loader, std::filesystem::path& path) -> bool
    {
        auto dropped = controls.takeShip();

        if (!dropped)
        {
            return false;
        }

        if (loader)
        {
            loader->cancel();
        }

        path = std::move(*dropped);
        return true;
    }

    [[nodiscard]] auto ProcessEvents(fungl::Window& window, const Simulation& simulation) -> std::expected<bool, fungl::Error>
    {
        const auto timeout = simulation.suspended() ? std::nullopt : std::optional{std::chrono::milliseconds::zero()};
        return window.waitEvents(timeout);
    }

    [[nodiscard]] auto UpdateShip(std::optional<fungl::AssetLoader>& loader, fungl::assets::Cache& cache, Ship& ship,
                                  const std::filesystem::path& path, bool load, std::string_view notice) -> std::string_view
    {
        if (load)
        {
            notice = LoadShip(loader, path);
        }

        if (!loader || !loader->pending())
        {
            return notice;
        }

        const auto bytes = loader->poll();

        if (!bytes)
        {
            std::cerr << bytes.error().message << '\n';
            return "COULD NOT READ PNG   L TO RETRY";
        }

        if (!*bytes)
        {
            return ReadingShip;
        }

        if (auto changed = ship.replaceHull(cache, path, **bytes); !changed)
        {
            std::cerr << changed.error().message << '\n';
            return changed.error().code == fungl::ErrorCode::InvalidImage ? "NEED A VISIBLE 16 X 16 PNG   L TO RETRY"
                                                                          : "COULD NOT LOAD SHIP   L TO RETRY";
        }

        return "CUSTOM SHIP   L TO RELOAD";
    }

    [[nodiscard]] auto Present(fungl::Window& window, View& view, Ship& ship, Simulation& simulation, std::string_view message)
        -> std::expected<void, fungl::Error>
    {
        const auto& frame = simulation.renderState();
        const auto time = simulation.animationTime();

        if (auto animated = ship.update(frame, time); !animated)
        {
            return animated;
        }

        view.draw(frame, std::chrono::duration<float>{time}.count(), message);
        return window.display();
    }

    auto RumbleOnHit(const fungl::Window& window, const Controls& controls, FlightEvents events) -> void
    {
        const auto device = controls.rumbleTarget(events);

        if (!device)
        {
            return;
        }

        constexpr fungl::GamepadRumble hit{.lowFrequency = 0.7F, .highFrequency = 0.3F, .duration = std::chrono::milliseconds{120}};
        const auto result = window.gamepadRumble(*device, hit);

        if (!result && result.error().code != fungl::ErrorCode::GamepadRumbleUnsupported
            && result.error().code != fungl::ErrorCode::GamepadNotConnected)
        {
            std::cerr << result.error().message << '\n';
        }
    }

    [[nodiscard]] auto UpdateEffects(std::optional<Effects>& effects, Flight::Phase before, Flight::Phase after, FlightEvents events,
                                     const std::filesystem::path& track, const Actions& actions) -> std::string
    {
        // Wait for the player to launch before opening audio in a browser.
        if (!effects && before != after && after == Flight::Phase::Flying)
        {
            if (auto opened = Effects::create())
            {
                effects = std::move(*opened);
                // Launch and pause can reach the same tick. A new device has no track to resume.
                before = Flight::Phase::Ready;
            }
            else
            {
                std::cerr << "Continuing without sound. " << opened.error().message << '\n';
            }
        }

        if (!effects)
        {
            return "AUDIO OFF";
        }

        if (before != after)
        {
            effects->transition(before, after, track);
        }

        effects->update(actions);
        effects->play(events);
        return effects->status();
    }
}

#ifdef _MSC_VER
auto wmain(int argc, wchar_t* argv[]) -> int
#else
auto main(int argc, char* argv[]) -> int
#endif
try
{
    const std::span args{argv, static_cast<std::size_t>(argc)};
    std::filesystem::path path;
    std::filesystem::path track;

    if (!ParseFiles(args | std::views::drop(1), path, track))
    {
        std::cerr << "Usage: meteorcourier [ship.png] [--music track.wav]\n";
        return 1;
    }

    constexpr float stickDeadZone = 0.2F;
    auto window = fungl::Window::create(
        {.logicalSize = Game::Playfield, .gamepadDeadZones = {.leftStick = stickDeadZone, .rightStick = stickDeadZone}, .restoreHeldInput = true});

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

    auto ship = Ship::create(*sheet);

    if (!ship)
    {
        std::cerr << ship.error().message << '\n';
        return 1;
    }

    fungl::assets::Cache cache;
    std::optional<fungl::AssetLoader> loader;
#ifdef __EMSCRIPTEN__
    std::string_view notice = "DROP PNG OR L TO CHOOSE A PNG";
    std::string_view musicNotice = "B TO CHOOSE A WAV";
#else
    std::string_view notice = "DROP PNG OR L TO LOAD PIXEL-PAINTER.PNG";
    const std::string_view musicNotice = std::empty(track) ? "" : "WAV SELECTED";
#endif

    if (std::empty(path))
    {
        path = "pixel-painter.png";
    }
    else
    {
        notice = LoadShip(loader, path);
    }

    auto sky = MakeSky();

    if (!sky)
    {
        std::cerr << sky.error().message << '\n';
        return 1;
    }

    View view{*window, *sky, *ship, *sheet};
    Simulation simulation;
    Controls controls;
    std::optional<Effects> effects;
    RegisterHandlers(*window, simulation, controls, effects);

    auto previous = Clock::now();

    while (window->isOpen())
    {
        const auto previousPhase = simulation.state().phase;

        if (auto processed = ProcessEvents(*window, simulation); !processed)
        {
            std::cerr << processed.error().message << '\n';
            return 1;
        }

        if (!window->isOpen() || simulation.suspended())
        {
            continue;
        }

        const auto actions = controls.read(window->input());
        const bool ready = simulation.state().phase == Flight::Phase::Ready;
        const bool loadRequested = ready && actions.loadShip;

#ifdef __EMSCRIPTEN__
        if (loadRequested)
        {
            chooseFile(false);
        }
        else if (ready && actions.chooseMusic)
        {
            chooseFile(true);
        }

        const int selection = fileSelection(false);
        const bool load = ready && selection == 1;

        if (load)
        {
            path = "pixel-painter.png";
        }

        const int music = fileSelection(true);
        const bool loading = music == 2 || selection == 2;

        if (music == 2)
        {
            musicNotice = "READING WAV";
        }
        else if (music == 1)
        {
            track = "flight.wav";
            musicNotice = "WAV SELECTED   B TO CHANGE";
        }
        else if (music < 0)
        {
            track.clear();
            musicNotice = "COULD NOT READ WAV   B TO RETRY";
        }

        if (selection == 2)
        {
            notice = "READING PNG";
        }
        else if (selection < 0)
        {
            notice = "COULD NOT READ PNG   L TO RETRY";
        }
#else
        const bool load = loadRequested;
        constexpr bool loading = false;
#endif

        const bool dropped = AcceptDrop(controls, loader, path);
        notice = UpdateShip(loader, cache, *ship, path, load || dropped, notice);
        const auto now = Clock::now();
        const auto events = simulation.advance(now - previous, actions, loading);
        previous = now;

        // Launch with the current hull. A late read must never change it mid-flight.
        if (ready && simulation.state().phase != Flight::Phase::Ready && loader)
        {
            loader->cancel();
        }

        RumbleOnHit(*window, controls, events);
        const auto status = UpdateEffects(effects, previousPhase, simulation.state().phase, events, track, actions);
        const auto message = simulation.state().phase == Flight::Phase::Ready ? std::format("{}    {}", notice, musicNotice) : status;

        if (auto presented = Present(*window, view, *ship, simulation, message); !presented)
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
