module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :sdl_deleter;
import :sdl_error;
import :surface;

namespace fungl
{
    namespace
    {
        using Bitmap = std::unique_ptr<SDL_Surface, detail::SDLDeleter<SDL_DestroySurface>>;

        [[nodiscard]] auto CopyImage(const Image& image) -> std::expected<Bitmap, Error>
        {
            const auto [width, height] = image.size();
            constexpr int bytes = sizeof(Pixel);

            if (width <= 0 || height <= 0 || width > std::numeric_limits<int>::max() / bytes)
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "Invalid cursor or icon dimensions"}};
            }

            constexpr auto format = SDL_PIXELFORMAT_RGBA32;
            Bitmap bitmap{SDL_CreateSurface(width, height, format)};

            if (!bitmap)
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_CreateSurface");
            }

            if (!SDL_ConvertPixels(width, height, format, std::data(image.pixels()), width * bytes, format, bitmap->pixels, bitmap->pitch))
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_ConvertPixels");
            }

            return bitmap;
        }

        [[nodiscard]] auto SystemCursor(CursorShape shape) noexcept -> std::optional<SDL_SystemCursor>
        {
            using enum CursorShape;

            switch (shape)
            {
                case Default:
                    return SDL_SYSTEM_CURSOR_DEFAULT;
                case Text:
                    return SDL_SYSTEM_CURSOR_TEXT;
                case Wait:
                    return SDL_SYSTEM_CURSOR_WAIT;
                case Crosshair:
                    return SDL_SYSTEM_CURSOR_CROSSHAIR;
                case Progress:
                    return SDL_SYSTEM_CURSOR_PROGRESS;
                case ResizeNorthwestSoutheast:
                    return SDL_SYSTEM_CURSOR_NWSE_RESIZE;
                case ResizeNortheastSouthwest:
                    return SDL_SYSTEM_CURSOR_NESW_RESIZE;
                case ResizeHorizontal:
                    return SDL_SYSTEM_CURSOR_EW_RESIZE;
                case ResizeVertical:
                    return SDL_SYSTEM_CURSOR_NS_RESIZE;
                case Move:
                    return SDL_SYSTEM_CURSOR_MOVE;
                case NotAllowed:
                    return SDL_SYSTEM_CURSOR_NOT_ALLOWED;
                case Pointer:
                    return SDL_SYSTEM_CURSOR_POINTER;
            }

            return std::nullopt;
        }

        [[nodiscard]] auto SelectCursor(detail::Context& context, detail::Context::Cursor next) -> std::expected<void, Error>
        {
            // Install before replacing. SDL must never point at the old owner after it is destroyed.
            if (!SDL_SetCursor(next.get()))
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetCursor");
            }

            context.cursor = std::move(next);
            return {};
        }
    }

    auto RenderWindow::setIcon(const Image& icon) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        const auto surface = windowSurface();
        auto bitmap = CopyImage(icon);

        if (!bitmap)
        {
            return std::unexpected{std::move(bitmap.error())};
        }

        if (!SDL_SetWindowIcon(surface->window.get(), bitmap->get()))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetWindowIcon");
        }

        return {};
    }

    auto RenderWindow::setCursor(CursorShape shape) const -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        const auto surface = windowSurface();
        const auto native = SystemCursor(shape);

        if (!native)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Unknown cursor shape"}};
        }

        detail::Context::Cursor cursor{SDL_CreateSystemCursor(*native)};

        if (!cursor)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_CreateSystemCursor");
        }

        return SelectCursor(*surface->context, std::move(cursor));
    }

    auto RenderWindow::setCursor(const Image& image, Point hotspot) const -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        const auto surface = windowSurface();
        const auto inside = [](float coordinate, int extent)
        { return coordinate >= 0 && static_cast<double>(coordinate) < extent && std::trunc(coordinate) == coordinate; };

        if (!inside(hotspot.x, image.size().width) || !inside(hotspot.y, image.size().height))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "The hotspot must be a pixel inside the cursor"}};
        }

        auto bitmap = CopyImage(image);

        if (!bitmap)
        {
            return std::unexpected{std::move(bitmap.error())};
        }

        detail::Context::Cursor cursor{SDL_CreateColorCursor(bitmap->get(), static_cast<int>(hotspot.x), static_cast<int>(hotspot.y))};

        if (!cursor)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_CreateColorCursor");
        }

        return SelectCursor(*surface->context, std::move(cursor));
    }

    auto RenderWindow::isMouseCaptured() const noexcept -> bool
    {
        if (!isOpen())
        {
            return false;
        }

        const auto surface = windowSurface();
        return surface->context->captureOwner == surface->id && (SDL_GetWindowFlags(surface->window.get()) & SDL_WINDOW_MOUSE_CAPTURE) != 0;
    }

    auto RenderWindow::setMouseCaptured(bool enabled) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        const auto surface = windowSurface();

        if (!enabled)
        {
            if (!surface->releaseCapture())
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_CaptureMouse");
            }

            return {};
        }

        auto* const native = surface->window.get();

        // SDL capture targets the mouse focus globally. Never capture on behalf of a different window.
        if (SDL_GetKeyboardFocus() != native || SDL_GetMouseFocus() != native || SDL_GetWindowRelativeMouseMode(native))
        {
            return std::unexpected{
                Error{.code = ErrorCode::InvalidOperation, .message = "Capture requires mouse and keyboard focus in absolute mode"}};
        }

        if (!SDL_CaptureMouse(true))
        {
            auto error = detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_CaptureMouse");
            // SDL remembers the capture request even if the platform fails to fulfill it.
            std::ignore = SDL_CaptureMouse(false);
            surface->context->captureOwner = 0;
            return error;
        }

        surface->context->captureOwner = surface->id;
        return {};
    }
}
