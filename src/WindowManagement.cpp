module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :sdl_error;
import :surface;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto Request(bool accepted, std::string_view operation) -> std::expected<void, Error>
        {
            if (!accepted)
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, operation);
            }

            return {};
        }

        [[nodiscard]] auto Coordinate(float value) noexcept -> std::optional<int>
        {
            const auto rounded = std::round(static_cast<double>(value));

            if (!std::isfinite(rounded) || rounded < std::numeric_limits<int>::lowest() || rounded > std::numeric_limits<int>::max())
            {
                return std::nullopt;
            }

            // Do not reinterpret a saved position as one of SDL's special placement requests.
            const int coordinate = static_cast<int>(rounded);

            if (SDL_WINDOWPOS_ISUNDEFINED(coordinate) || SDL_WINDOWPOS_ISCENTERED(coordinate))
            {
                return std::nullopt;
            }

            return coordinate;
        }

        [[nodiscard]] auto SetClientPosition(SDL_Window* window, int x, int y) -> bool
        {
#ifdef _WIN32
            // SDL computes the outer frame position using the source monitor's DPI.
            constexpr auto excluded = SDL_WINDOW_BORDERLESS | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED;
            SDL_Point before{};
            const bool framed =
                (SDL_GetWindowFlags(window) & excluded) == 0 && SDL_GetWindowBordersSize(window, &before.y, &before.x, nullptr, nullptr);

            if (!SDL_SetWindowPosition(window, x, y))
            {
                return false;
            }

            // Win32 reports the new client origin synchronously.
            SDL_Point actual{};

            if (!framed || !SDL_GetWindowPosition(window, &actual.x, &actual.y) || (actual.x == x && actual.y == y))
            {
                return true;
            }

            // Retry once at the destination DPI only if the frame change accounts for
            // the entire offset. Leave other window manager adjustments alone.
            SDL_Point after{};

            if (SDL_GetWindowBordersSize(window, &after.y, &after.x, nullptr, nullptr)
                && std::int64_t{actual.x} - x == std::int64_t{after.x} - before.x && std::int64_t{actual.y} - y == std::int64_t{after.y} - before.y)
            {
                return SDL_SetWindowPosition(window, x, y);
            }

            return true;
#else
            return SDL_SetWindowPosition(window, x, y);
#endif
        }
    }

    auto RenderWindow::configure(const WindowOptions& options) -> std::expected<void, Error>
    {
        if (options.minimumSize != Size{})
        {
            if (auto result = setMinimumSize(options.minimumSize); !result)
            {
                return result;
            }
        }

        if (options.maximumSize != Size{})
        {
            if (auto result = setMaximumSize(options.maximumSize); !result)
            {
                return result;
            }
        }

        if (options.position)
        {
            if (auto result = setPosition(*options.position); !result)
            {
                return result;
            }
        }

        if (options.icon)
        {
            if (auto result = setIcon(*options.icon); !result)
            {
                return result;
            }
        }

        if (!options.flags.test(WindowFlags::Hidden))
        {
            return show();
        }

        return {};
    }

    auto RenderWindow::position() const -> std::expected<Point, Error>
    {
        int x{};
        int y{};

        if (isOpen() && !SDL_GetWindowPosition(windowSurface()->window.get(), &x, &y))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowPosition");
        }

        return Point{.x = static_cast<float>(x), .y = static_cast<float>(y)};
    }

    auto RenderWindow::minimumSize() const -> std::expected<Size, Error>
    {
        Size size{};

        if (isOpen() && !SDL_GetWindowMinimumSize(windowSurface()->window.get(), &size.width, &size.height))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowMinimumSize");
        }

        return size;
    }

    auto RenderWindow::maximumSize() const -> std::expected<Size, Error>
    {
        Size size{};

        if (isOpen() && !SDL_GetWindowMaximumSize(windowSurface()->window.get(), &size.width, &size.height))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowMaximumSize");
        }

        return size;
    }

    auto RenderWindow::hasFocus() const noexcept -> bool
    {
        return isOpen() && (SDL_GetWindowFlags(windowSurface()->window.get()) & SDL_WINDOW_INPUT_FOCUS) != 0;
    }

    auto RenderWindow::isVisible() const noexcept -> bool
    {
        return isOpen() && (SDL_GetWindowFlags(windowSurface()->window.get()) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) == 0;
    }

    auto RenderWindow::isFullscreen() const noexcept -> bool
    {
        return isOpen() && (SDL_GetWindowFlags(windowSurface()->window.get()) & SDL_WINDOW_FULLSCREEN) != 0;
    }

    auto RenderWindow::isMinimized() const noexcept -> bool
    {
        return isOpen() && (SDL_GetWindowFlags(windowSurface()->window.get()) & SDL_WINDOW_MINIMIZED) != 0;
    }

    auto RenderWindow::isMaximized() const noexcept -> bool
    {
        return isOpen() && (SDL_GetWindowFlags(windowSurface()->window.get()) & SDL_WINDOW_MAXIMIZED) != 0;
    }

    auto RenderWindow::setPosition(Point position) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        const auto x = Coordinate(position.x);
        const auto y = Coordinate(position.y);

        if (!x || !y)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Invalid desktop position"}};
        }

        return Request(SetClientPosition(windowSurface()->window.get(), *x, *y), "SDL_SetWindowPosition");
    }

    auto RenderWindow::setSize(Size size) -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_SetWindowSize(windowSurface()->window.get(), size.width, size.height), "SDL_SetWindowSize");
    }

    auto RenderWindow::setMinimumSize(Size size) -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_SetWindowMinimumSize(windowSurface()->window.get(), size.width, size.height), "SDL_SetWindowMinimumSize");
    }

    auto RenderWindow::setMaximumSize(Size size) -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_SetWindowMaximumSize(windowSurface()->window.get(), size.width, size.height), "SDL_SetWindowMaximumSize");
    }

    auto RenderWindow::show() -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_ShowWindow(windowSurface()->window.get()), "SDL_ShowWindow");
    }

    auto RenderWindow::hide() -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_HideWindow(windowSurface()->window.get()), "SDL_HideWindow");
    }

    auto RenderWindow::raise() -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_RaiseWindow(windowSurface()->window.get()), "SDL_RaiseWindow");
    }

    auto RenderWindow::minimize() -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_MinimizeWindow(windowSurface()->window.get()), "SDL_MinimizeWindow");
    }

    auto RenderWindow::maximize() -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_MaximizeWindow(windowSurface()->window.get()), "SDL_MaximizeWindow");
    }

    auto RenderWindow::restore() -> std::expected<void, Error>
    {
        return Request(!isOpen() || SDL_RestoreWindow(windowSurface()->window.get()), "SDL_RestoreWindow");
    }
}
