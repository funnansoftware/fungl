module;

#include <SDL3/SDL.h>

module fungl:file;

import std;
import :error;
import :sdl_deleter;
import :sdl_error;

namespace fungl::detail
{
    using File = std::unique_ptr<SDL_IOStream, SDLDeleter<SDL_CloseIO>>;

    [[nodiscard]] extern auto OpenFile(const std::filesystem::path& path, ErrorCode code, const char* mode = "rb") -> std::expected<File, Error>
    {
#ifdef _WIN32
        // SDL needs UTF-8 even when the native path uses wide characters.
        std::string bytes;

        try
        {
            const auto utf8 = path.u8string();
            bytes.assign(std::begin(utf8), std::end(utf8));
        }
        catch (const std::system_error& error)
        {
            return std::unexpected{Error{.code = code, .message = error.what()}};
        }

#else
        const auto& bytes = path.native();
#endif

        if (std::empty(bytes) || bytes.contains('\0'))
        {
            return std::unexpected{Error{.code = code, .message = "Invalid file path"}};
        }

        File file{SDL_IOFromFile(bytes.c_str(), mode)};

        if (!file)
        {
            return SDLError(code, "SDL_IOFromFile");
        }

        return file;
    }
}
