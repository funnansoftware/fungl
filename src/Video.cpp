module;

#include <SDL3/SDL.h>

module fungl:video;

import std;
import :error;
import :sdl_error;

namespace fungl::detail
{
    // Window::Context owns the SDL subsystem lifetime in the context partition.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class Video
    {
    public:
        [[nodiscard]] static auto create() -> std::expected<Video, Error>
        {
            if (!SDL_InitSubSystem(Subsystems))
            {
                return SDLError(ErrorCode::InitializationFailed, "SDL_InitSubSystem");
            }

            return Video{};
        }

        ~Video()
        {
            if (initialized_)
            {
                SDL_QuitSubSystem(Subsystems);
            }
        }

        Video(const Video&) = delete;

        Video(Video&& other) noexcept : initialized_{std::exchange(other.initialized_, false)}
        {
        }

        auto operator=(const Video&) -> Video& = delete;
        auto operator=(Video&&) -> Video& = delete;

    private:
        static constexpr auto Subsystems = SDL_INIT_VIDEO | SDL_INIT_GAMEPAD;

        Video() = default;

        bool initialized_{true};
    };
}
