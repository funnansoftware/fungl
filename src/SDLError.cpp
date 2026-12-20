module;

#include <SDL3/SDL.h>

module fungl:sdl_error;

import std;
import :error;

namespace fungl::detail
{
    [[nodiscard]] extern auto SDLError(ErrorCode code, std::string_view operation) -> std::unexpected<Error>
    {
        // Copy SDL's diagnostic before cleanup can overwrite it.
        return std::unexpected{Error{.code = code, .message = std::format("{} failed: {}", operation, SDL_GetError())}};
    }
}
