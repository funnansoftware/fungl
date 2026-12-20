module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl:face;

import std;
import :file;
import :font;

namespace fungl
{
    struct Font::Face
    {
        // FreeType can read from the stream and its backing bytes until the font closes.
        std::vector<std::byte> bytes;
        detail::File stream{nullptr, SDL_CloseIO};
        std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)> handle{nullptr, TTF_CloseFont};
        bool initialized{};

        Face() = default;
        Face(const Face&) = delete;
        Face(Face&&) = delete;
        auto operator=(const Face&) -> Face& = delete;
        auto operator=(Face&&) -> Face& = delete;

        ~Face()
        {
            if (initialized)
            {
                handle.reset();
                TTF_Quit();
            }
        }
    };
}
