module;

#include <SDL3/SDL.h>

module fungl:file;

import std;
import :error;
import :sdl_error;

namespace fungl::detail
{
    using File = std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)>;

    [[nodiscard]] extern auto OpenFile(const std::filesystem::path& path, ErrorCode code, const char* mode = "rb") -> std::expected<File, Error>
    {
        std::u8string utf8;

        try
        {
            utf8 = path.u8string();
        }
        catch (const std::system_error& error)
        {
            return std::unexpected{Error{.code = code, .message = error.what()}};
        }

        if (std::empty(utf8) || utf8.contains(u8'\0'))
        {
            return std::unexpected{Error{.code = code, .message = "Invalid file path"}};
        }

        File file{SDL_IOFromFile(reinterpret_cast<const char*>(utf8.c_str()), mode), SDL_CloseIO};

        if (!file)
        {
            return SDLError(code, "SDL_IOFromFile");
        }

        return file;
    }
}
