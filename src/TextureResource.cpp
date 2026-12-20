module;

#include <SDL3/SDL.h>

module fungl:texture_resource;

import std;
import :size;
import :texture;
import :texture_upload;

namespace fungl::detail
{
    struct TextureResource
    {
        // The alias shares the window context's lifetime, even between windows.
        std::shared_ptr<SDL_GPUDevice> device;
        GPUTexture texture;
        Size size;
    };
}
