module;

#include <SDL3/SDL.h>

module fungl:release_window;

import std;

namespace fungl::detail
{
    struct ReleaseWindow
    {
        SDL_GPUDevice* device{};

        auto operator()(SDL_Window* window) const noexcept -> void
        {
            SDL_ReleaseWindowFromGPUDevice(device, window);
            SDL_DestroyWindow(window);
        }
    };

    using ClaimedWindow = std::unique_ptr<SDL_Window, ReleaseWindow>;
}
