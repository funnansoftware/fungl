module;

#include <SDL3/SDL.h>

module fungl:release_window;

import std;
import :gpu_deleter;

namespace fungl::detail
{
    extern auto ReleaseWindow(SDL_GPUDevice* device, SDL_Window* window) noexcept -> void
    {
        SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyWindow(window);
    }

    using ClaimedWindow = std::unique_ptr<SDL_Window, GPUDeleter<SDL_Window, ReleaseWindow>>;
}
