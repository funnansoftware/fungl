module;

#include <SDL3/SDL.h>

module fungl:gpu_deleter;

import std;

namespace fungl::detail
{
    // The renderer and upload partitions instantiate this deleter for their GPU resources.
    template <typename T, auto Release>
        requires std::invocable<decltype(Release), SDL_GPUDevice*, T*>
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct GPUDeleter
    {
        SDL_GPUDevice* device{};

        auto operator()(T* resource) const noexcept -> void
        {
            Release(device, resource);
        }
    };

    using GPUTransfer = std::unique_ptr<SDL_GPUTransferBuffer, GPUDeleter<SDL_GPUTransferBuffer, SDL_ReleaseGPUTransferBuffer>>;
}
