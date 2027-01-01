module;

#include <SDL3/SDL.h>

module fungl:video;

import std;
import :error;
import :sdl_error;

namespace fungl::detail
{
    // Context owns the SDL subsystem lifetime in the context partition.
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
                // Finish any worker post before SDL tears down its event queue.
                {
                    const std::scoped_lock lock{WakeMutex};
                    --Users;
                }

                SDL_QuitSubSystem(Subsystems);
            }
        }

        [[nodiscard]] static auto wakeEventLoop() -> std::expected<void, Error>
        {
            std::unique_lock lock{WakeMutex};

            if (Users == 0)
            {
                return {};
            }

            if (WakeType == 0)
            {
                lock.unlock();
                return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "No SDL user event available for waking the loop"}};
            }

            // Bypass application filters and watches on the posting thread.
            SDL_Event event{};
            event.user.type = WakeType;
            event.user.data1 = &WakeType;

            if (SDL_PeepEvents(&event, 1, SDL_ADDEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) != 1)
            {
                lock.unlock();
                return SDLError(ErrorCode::WindowOperationFailed, "SDL_PeepEvents");
            }

            return {};
        }

        // SDL sends mobile lifecycle changes only to event watches. Preserve their
        // place among input events without calling user code on the posting thread.
        [[nodiscard]] static auto postLifecycle(SDL_WindowID id, const SDL_Event& transition) noexcept -> bool
        {
            SDL_Event event{};
            event.user.type = WakeType;
            event.user.data1 = &WakeType;
            event.user.windowID = id;
            event.user.code = static_cast<Sint32>(transition.type);
            return WakeType != 0 && SDL_PeepEvents(&event, 1, SDL_ADDEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1;
        }

        // Match our own posts even when a host uses a bare SDL_EVENT_USER.
        [[nodiscard]] static auto isWakeEvent(const SDL_Event& event) noexcept -> bool
        {
            return event.type == WakeType && WakeType != 0 && event.user.data1 == &WakeType;
        }

        Video(const Video&) = delete;

        Video(Video&& other) noexcept : initialized_{std::exchange(other.initialized_, false)}
        {
        }

        auto operator=(const Video&) -> Video& = delete;
        auto operator=(Video&&) -> Video& = delete;

    private:
        static constexpr auto Subsystems = SDL_INIT_VIDEO | SDL_INIT_GAMEPAD;

        Video()
        {
            const std::scoped_lock lock{WakeMutex};

            if (WakeType == 0)
            {
                WakeType = SDL_RegisterEvents(1);
            }

            ++Users;
        }

        inline static std::mutex WakeMutex;
        inline static Uint32 WakeType{};
        inline static unsigned int Users{};
        bool initialized_{true};
    };
}
