module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :sdl_deleter;
import :sdl_error;
import :surface;
import :video;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto DesktopRect(SDL_Rect rect) noexcept -> Viewport
        {
            return {.position = {.x = static_cast<float>(rect.x), .y = static_cast<float>(rect.y)}, .size = {.width = rect.w, .height = rect.h}};
        }

        [[nodiscard]] auto Mode(const SDL_DisplayMode& mode) noexcept -> DisplayMode
        {
            return {.size = {.width = mode.w, .height = mode.h}, .pixelDensity = mode.pixel_density, .refreshRate = mode.refresh_rate};
        }

        [[nodiscard]] auto ReadModes(Display& display) -> std::expected<void, Error>
        {
            const auto* const desktop = SDL_GetDesktopDisplayMode(display.id);

            if (desktop == nullptr)
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetDesktopDisplayMode");
            }

            display.desktopMode = Mode(*desktop);
            const auto* const current = SDL_GetCurrentDisplayMode(display.id);

            if (current == nullptr)
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetCurrentDisplayMode");
            }

            display.currentMode = Mode(*current);
            int count{};
            const std::unique_ptr<SDL_DisplayMode*, decltype(&SDL_free)> modes{SDL_GetFullscreenDisplayModes(display.id, &count), SDL_free};

            if (!modes)
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetFullscreenDisplayModes");
            }

            display.modes.reserve(static_cast<std::size_t>(count));

            for (const auto* mode : std::span{modes.get(), static_cast<std::size_t>(count)})
            {
                display.modes.push_back(Mode(*mode));
            }

            return {};
        }

        [[nodiscard]] auto ReadDisplay(SDL_DisplayID id) -> std::expected<Display, Error>
        {
            const auto* const name = SDL_GetDisplayName(id);

            if (name == nullptr)
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetDisplayName");
            }

            Display result{.id = id, .name = name, .contentScale = SDL_GetDisplayContentScale(id), .modes = {}};

            if (result.contentScale == 0)
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetDisplayContentScale");
            }

            SDL_Rect rect{};

            if (!SDL_GetDisplayBounds(id, &rect))
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetDisplayBounds");
            }

            result.bounds = DesktopRect(rect);

            if (!SDL_GetDisplayUsableBounds(id, &rect))
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetDisplayUsableBounds");
            }

            result.workArea = DesktopRect(rect);

            if (auto read = ReadModes(result); !read)
            {
                return std::unexpected{std::move(read.error())};
            }

            return result;
        }
    }

    auto Display::fit(Viewport saved) const noexcept -> Viewport
    {
        const auto [width, height] = workArea.size;

        if (width <= 0 || height <= 0 || saved.size.width <= 0 || saved.size.height <= 0)
        {
            return {};
        }

        const Size extent{.width = std::min(saved.size.width, width), .height = std::min(saved.size.height, height)};
        const auto clamp = [](float value, float origin, int range)
        { return std::isfinite(value) ? std::clamp(std::round(value), origin, origin + static_cast<float>(range)) : origin; };

        return {.position = {.x = clamp(saved.position.x, workArea.position.x, width - extent.width),
                             .y = clamp(saved.position.y, workArea.position.y, height - extent.height)},
                .size = extent};
    }

    auto RenderWindow::displays() -> std::expected<std::vector<Display>, Error>
    {
        // Placement can be chosen before the first window, without requiring a GPU.
        auto video = detail::Video::create();

        if (!video)
        {
            return std::unexpected{std::move(video.error())};
        }

        int count{};
        const std::unique_ptr<SDL_DisplayID, detail::SDLDeleter<SDL_free>> ids{SDL_GetDisplays(&count)};

        if (!ids)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetDisplays");
        }

        std::vector<Display> result;
        result.reserve(static_cast<std::size_t>(count));

        for (const auto id : std::span{ids.get(), static_cast<std::size_t>(count)})
        {
            auto display = ReadDisplay(id);

            if (!display)
            {
                return std::unexpected{std::move(display.error())};
            }

            result.push_back(std::move(*display));
        }

        return result;
    }

    auto RenderWindow::displayId() const -> std::expected<std::uint32_t, Error>
    {
        if (!isOpen())
        {
            return 0;
        }

        const auto id = SDL_GetDisplayForWindow(windowSurface()->window.get());

        if (id == 0)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetDisplayForWindow");
        }

        return id;
    }
}
