module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl:face;

import std;
import :error;
import :file;
import :font;
import :sdl_deleter;

namespace fungl
{
    struct Font::Face
    {
        // FreeType can read from the stream and its backing bytes until the font closes.
        std::vector<std::byte> bytes;
        detail::File stream;
        using Handle = std::unique_ptr<TTF_Font, detail::SDLDeleter<TTF_CloseFont>>;
        Handle handle;
        std::array<Handle, 2> scaled;
        bool initialized{};

        Face() = default;
        Face(const Face&) = delete;
        Face(Face&&) = delete;
        auto operator=(const Face&) -> Face& = delete;
        auto operator=(Face&&) -> Face& = delete;

        [[nodiscard]] auto rasterFont(float scale) -> std::expected<TTF_Font*, Error>;

        ~Face()
        {
            if (initialized)
            {
                scaled = {};
                handle.reset();
                TTF_Quit();
            }
        }
    };
}
