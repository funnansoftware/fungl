#include <SDL3/SDL.h>

import std;
import fungl;

namespace
{
    auto require(bool condition, const char* message) -> void
    {
        if (!condition)
        {
            throw std::runtime_error{message};
        }
    }
}

auto main() -> int
try
{
    fungl::Window first;
    int count{};
    auto** windows = SDL_GetWindows(&count);
    const auto id = windows && count == 1 ? SDL_GetWindowID(windows[0]) : 0;
    SDL_free(windows);
    require(id != 0, "Expected one window");

    fungl::Window second;
    int closeRequests{};
    first.handleEvent(
        [&](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                ++closeRequests;
                first.close();
            }
        });

    // Poll from a different window. The callback belongs to the recipient's next poll.
    SDL_Event request{};
    request.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    request.window.windowID = id;
    require(SDL_PushEvent(&request), "Could not queue an SDL window close request");
    second.processEvents();
    require(first.isOpen() && second.isOpen() && closeRequests == 0, "Close delivered to the wrong window");
    first.processEvents();
    require(!first.isOpen() && closeRequests == 1, "Close callback did not run exactly once");

    // The remaining window must still have a working GPU device.
    second.clear();
    second.draw(fungl::Triangle{fungl::Vertex{10, 10}, fungl::Vertex{80, 10}, fungl::Vertex{10, 80}});
    second.display();
    second.sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    second.processEvents();
    require(!second.isOpen(), "Unhandled close did not close the window");

    fungl::Window reopened;
    reopened.display();
    reopened.close();
    reopened.close();
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
