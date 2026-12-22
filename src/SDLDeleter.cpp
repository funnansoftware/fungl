module;

#include <SDL3/SDL.h>

module fungl:sdl_deleter;

import std;

namespace fungl::detail
{
    // Release SDL objects that need no device. The function is part of the type, so owners store only the pointer.
    template <auto Release>
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct SDLDeleter
    {
        template <typename T>
            requires std::invocable<decltype(Release), T*>
        auto operator()(T* resource) const noexcept -> void
        {
            // SDL maps SDL_free to free during static analysis, and this deleter is the RAII owner.
            // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
            Release(resource);
        }
    };

    // Share this owner. clang-tidy rejects the deleter if two partitions each instantiate it.
    using CopyPass = std::unique_ptr<SDL_GPUCopyPass, SDLDeleter<SDL_EndGPUCopyPass>>;
}
