module;

#include <SDL3/SDL.h>
#ifdef SDL_PLATFORM_MACOS
#include "CocoaTextInput.h"
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

module fungl;
import std;
import :context;
import :gamepad_event;
import :image;
import :pixel;
import :render_surface;
import :release_window;
import :renderer;
import :sdl_deleter;
import :sdl_error;
import :shader_program;
import :surface;
import :texture_download;
import :window_frames;

namespace fungl
{
    namespace detail
    {
#ifdef __EMSCRIPTEN__
        // Asyncify lets the browser composite the canvas before the next iteration.
        EM_ASYNC_JS(void, funglWaitForFrame, (), { await new Promise(requestAnimationFrame); });
#endif

        namespace
        {
            struct JoystickLock
            {
                JoystickLock()
                {
                    SDL_LockJoysticks();
                }

                ~JoystickLock()
                {
                    SDL_UnlockJoysticks();
                }

                JoystickLock(const JoystickLock&) = delete;
                JoystickLock(JoystickLock&&) = delete;
                auto operator=(const JoystickLock&) -> JoystickLock& = delete;
                auto operator=(JoystickLock&&) -> JoystickLock& = delete;
            };

            template <typename T>
            [[nodiscard]] auto WithGamepad(const RenderSurface* surface, std::uint32_t device, auto operation) -> std::expected<T, Error>
            {
                if (surface != nullptr && !surface->closeRequested)
                {
                    // Keep the connection and mapping stable from lookup through the operation.
                    const JoystickLock lock;
                    const auto& gamepads = surface->context->gamepads;

                    if (const auto pad = gamepads.find(device); pad != std::end(gamepads) && SDL_GamepadConnected(pad->second.get()))
                    {
                        auto* const gamepad = pad->second.get();
                        const auto properties = SDL_GetGamepadProperties(gamepad);

                        if (properties == 0)
                        {
                            return SDLError(ErrorCode::GamepadQueryFailed, "SDL_GetGamepadProperties");
                        }

                        return operation(gamepad, properties);
                    }
                }

                return std::unexpected{Error{.code = ErrorCode::GamepadNotConnected, .message = std::format("Gamepad {} is not connected", device)}};
            }

            [[nodiscard]] auto NeedsConfiguration(const WindowOptions& options) noexcept -> bool
            {
                return options.position || options.minimumSize != Size{} || options.maximumSize != Size{} || options.icon;
            }

            [[nodiscard]] auto ValidLimits(const WindowOptions& options) noexcept -> bool
            {
                const auto valid = [](int minimum, int maximum) { return minimum >= 0 && (maximum == 0 || minimum <= maximum); };
                return valid(options.minimumSize.width, options.maximumSize.width) && valid(options.minimumSize.height, options.maximumSize.height);
            }

            [[nodiscard]] auto CreateClaimedWindow(SDL_GPUDevice* device, const WindowOptions& options) -> std::expected<ClaimedWindow, Error>
            {
                SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;

                if (options.flags.test(WindowFlags::Resizable))
                {
                    flags |= SDL_WINDOW_RESIZABLE;
                }

                if (options.flags.test(WindowFlags::Fullscreen))
                {
                    flags |= SDL_WINDOW_FULLSCREEN;
                }

                // Avoid flashing the default position and icon while applying creation options.
                if (options.flags.test(WindowFlags::Hidden) || NeedsConfiguration(options))
                {
                    flags |= SDL_WINDOW_HIDDEN;
                }

                std::unique_ptr<SDL_Window, SDLDeleter<SDL_DestroyWindow>> window{
                    SDL_CreateWindow(options.title.c_str(), options.size.width, options.size.height, flags)};

                if (!window)
                {
                    return SDLError(ErrorCode::WindowCreationFailed, "SDL_CreateWindow");
                }

                if (!SDL_ClaimWindowForGPUDevice(device, window.get()))
                {
                    return SDLError(ErrorCode::WindowCreationFailed, "SDL_ClaimWindowForGPUDevice");
                }

                return ClaimedWindow{window.release(), {device}};
            }

            // SDL asserts on an unknown present mode, so only the listed values reach it.
            [[nodiscard]] auto ToSDLPresentMode(PresentMode mode) noexcept -> std::optional<SDL_GPUPresentMode>
            {
                switch (mode)
                {
                    case PresentMode::VSync:
                        return SDL_GPU_PRESENTMODE_VSYNC;
                    case PresentMode::Immediate:
                        return SDL_GPU_PRESENTMODE_IMMEDIATE;
                    case PresentMode::Mailbox:
                        return SDL_GPU_PRESENTMODE_MAILBOX;
                }

                return std::nullopt;
            }

#ifndef __EMSCRIPTEN__
            // Without a frame on screen, presentation may return early and let a render loop spin.
            auto PaceFrame(SDL_Window* window, bool drawn, std::chrono::steady_clock::time_point previous) noexcept -> void
            {
                const bool concealed = (SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0;

                if (drawn && !concealed)
                {
                    return;
                }

                const auto* const mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
                const float refreshRate = mode != nullptr ? mode->refresh_rate : 0.0F;
                const auto wait = PresentWait(std::chrono::steady_clock::now() - previous, refreshRate);
                SDL_DelayPrecise(static_cast<Uint64>(wait.count()));
            }
#endif
        }
    }

    RenderWindow::RenderWindow(std::shared_ptr<Surface> surface) noexcept : RenderTarget{std::move(surface)}
    {
    }

    auto RenderWindow::windowSurface() const noexcept -> std::shared_ptr<Surface>
    {
        // Only the window factory can supply or replace this target's surface.
        return std::static_pointer_cast<Surface>(surface_);
    }

    auto RenderWindow::create() -> std::expected<RenderWindow, Error>
    {
        return create({});
    }

    auto RenderWindow::create(WindowOptions options) -> std::expected<RenderWindow, Error>
    {
        if (options.size.width <= 0 || options.size.height <= 0)
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = "Window dimensions must be positive"}};
        }

        if (!detail::ValidLimits(options))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = "Invalid window size limits"}};
        }

        if (options.logicalSize && (options.logicalSize->width <= 0 || options.logicalSize->height <= 0))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = "Logical dimensions must be positive"}};
        }

        if (options.title.contains('\0'))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = "Window title must not contain a null byte"}};
        }

        InputState inputState;

        if (auto configured = inputState.setGamepadDeadZones(options.gamepadDeadZones); !configured)
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = std::move(configured.error().message)}};
        }

        auto context = detail::Context::acquire();

        if (!context)
        {
            return std::unexpected{std::move(context.error())};
        }

        auto* const device = (*context)->device.get();
        auto window = detail::CreateClaimedWindow(device, options);

        if (!window)
        {
            return std::unexpected{std::move(window.error())};
        }

        const auto format = SDL_GetGPUSwapchainTextureFormat(device, window->get());

        if (format == SDL_GPU_TEXTUREFORMAT_INVALID)
        {
            return detail::SDLError(ErrorCode::PipelineCreationFailed, "SDL_GetGPUSwapchainTextureFormat");
        }

        if (options.enableScreenshots && format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM && format != SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM)
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = "Screenshots require a BGRA8 or RGBA8 swapchain"}};
        }

        const detail::ShaderTarget target{.format = format};
        auto pipelines = detail::CreateFillPipelines(device, target);

        if (!pipelines)
        {
            return std::unexpected{std::move(pipelines.error())};
        }

        // Keep the device alive for the claimed window if surface construction throws.
        auto surface = std::make_shared<Surface>(*context, std::move(*window), target, std::move(*pipelines));

        if (surface->id == 0)
        {
            return detail::SDLError(ErrorCode::WindowCreationFailed, "SDL_GetWindowID");
        }

        surface->logicalSize = options.logicalSize;
        surface->input = std::move(inputState);
        surface->restoreHeldInput = options.restoreHeldInput;

        RenderWindow result{surface};

        if (detail::NeedsConfiguration(options))
        {
            if (auto configured = result.configure(options); !configured)
            {
                return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = std::move(configured.error().message)}};
            }
        }

        if (options.enableScreenshots)
        {
            surface->screenshots.emplace();
        }

        if (auto dimensions = surface->size(); !dimensions)
        {
            return std::unexpected{std::move(dimensions.error())};
        }

        surface->watchTarget = surface;

        if (!SDL_AddEventWatch(Surface::watch, surface.get()))
        {
            return detail::SDLError(ErrorCode::WindowCreationFailed, "SDL_AddEventWatch");
        }

        surface->watching = true;
        surface->context->windows.emplace(surface->id, surface.get());

        // A new window may join after the shared queue delivered the connection events.
        for (const auto id : surface->context->gamepads | std::views::keys)
        {
            surface->events.emplace_back(EventGamepad{.type = EventGamepad::Type::Connected, .device = id});
        }

        return result;
    }

    auto RenderWindow::close() noexcept -> void
    {
        if (!surface_)
        {
            return;
        }

        surface_->closeRequested = true;
        std::ignore = windowSurface()->releaseCapture();

        if (!windowSurface()->redrawing)
        {
            surface_.reset();
        }
    }

#ifdef SDL_PLATFORM_MACOS
    auto RenderWindow::cocoaWindow() const noexcept -> void*
    {
        if (!isOpen())
        {
            return nullptr;
        }

        const auto properties = SDL_GetWindowProperties(windowSurface()->window.get());
        return SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    }
#endif

    auto RenderWindow::size() const -> std::expected<Size, Error>
    {
        if (!isOpen())
        {
            return Size{};
        }

        return windowSurface()->size();
    }

    auto RenderWindow::pixelDensity() const -> std::expected<float, Error>
    {
        if (!isOpen())
        {
            return 0.0F;
        }

        const float density = SDL_GetWindowPixelDensity(windowSurface()->window.get());

        if (density == 0.0F)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowPixelDensity");
        }

        return density;
    }

    auto RenderWindow::displayScale() const -> std::expected<float, Error>
    {
        if (!isOpen())
        {
            return 0.0F;
        }

        const float scale = SDL_GetWindowDisplayScale(windowSurface()->window.get());

        if (scale == 0.0F)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowDisplayScale");
        }

        return scale;
    }

    auto RenderWindow::safeArea() const -> std::expected<Viewport, Error>
    {
        if (!isOpen())
        {
            return Viewport{};
        }

        SDL_Rect area{};

        if (!SDL_GetWindowSafeArea(windowSurface()->window.get(), &area))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowSafeArea");
        }

        return Viewport{.position = {.x = static_cast<float>(area.x), .y = static_cast<float>(area.y)}, .size = {.width = area.w, .height = area.h}};
    }

    auto RenderWindow::setTitle(std::string_view title) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        if (title.contains('\0'))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "Window title must not contain a null byte"}};
        }

        if (!SDL_SetWindowTitle(windowSurface()->window.get(), std::string{title}.c_str()))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetWindowTitle");
        }

        return {};
    }

    auto RenderWindow::setFullscreen(bool fullscreen) -> std::expected<void, Error>
    {
        if (isOpen() && !SDL_SetWindowFullscreen(windowSurface()->window.get(), fullscreen))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetWindowFullscreen");
        }

        return {};
    }

    auto RenderWindow::supportsPresentMode(PresentMode mode) const noexcept -> bool
    {
        const auto native = detail::ToSDLPresentMode(mode);
        return isOpen() && native && SDL_WindowSupportsGPUPresentMode(surface_->context->device.get(), windowSurface()->window.get(), *native);
    }

    auto RenderWindow::setPresentMode(PresentMode mode) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        const auto native = detail::ToSDLPresentMode(mode);

        if (!native || !supportsPresentMode(mode))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "The window does not support this present mode"}};
        }

        return windowSurface()->setPresentMode(*native, surface_->renderer.format());
    }

    auto RenderWindow::setCursorVisible(bool visible) const -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        if (!(visible ? SDL_ShowCursor() : SDL_HideCursor()))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, visible ? "SDL_ShowCursor" : "SDL_HideCursor");
        }

        return {};
    }

    auto RenderWindow::setRelativeMouse(bool enabled) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        const auto surface = windowSurface();

        if (!SDL_SetWindowRelativeMouseMode(surface->window.get(), enabled))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetWindowRelativeMouseMode");
        }

        // Turning relative mode off later must not revive a drag.
        if (enabled && !surface->releaseCapture())
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_CaptureMouse");
        }

        return {};
    }

    auto RenderWindow::setTextInput(bool enabled) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        auto* const window = windowSurface()->window.get();

        if (!(enabled ? SDL_StartTextInput(window) : SDL_StopTextInput(window)))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, enabled ? "SDL_StartTextInput" : "SDL_StopTextInput");
        }

        if (!enabled)
        {
            return setTextInputArea(std::nullopt);
        }

        return {};
    }

    auto RenderWindow::setTextInputArea(std::optional<Viewport> area, int cursor) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        SDL_Rect rect{};

        if (area)
        {
            const auto x = std::round(static_cast<double>(area->position.x));
            const auto y = std::round(static_cast<double>(area->position.y));
            const auto [width, height] = area->size;
            const auto valid = [](double start, int extent)
            {
                using Limits = std::numeric_limits<int>;
                return extent > 0 && start >= Limits::lowest() && start <= Limits::max() - extent;
            };

            if (!valid(x, width) || !valid(y, height) || cursor < 0 || cursor > width)
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Invalid text input area or cursor offset"}};
            }

            rect = {.x = static_cast<int>(x), .y = static_cast<int>(y), .w = width, .h = height};
        }

        auto* const window = windowSurface()->window.get();

        if (!SDL_SetTextInputArea(window, area ? &rect : nullptr, area ? cursor : 0))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetTextInputArea");
        }

#ifdef SDL_PLATFORM_MACOS
        windowSurface()->textInput.update(area && SDL_TextInputActive(window) ? window : nullptr);
#endif
        return {};
    }

    auto RenderWindow::getClipboardText() const -> std::expected<std::string, Error>
    {
        if (!isOpen())
        {
            return std::string{};
        }

        // SDL also returns an empty string when it cannot read the clipboard.
        const std::unique_ptr<char, detail::SDLDeleter<SDL_free>> text{SDL_GetClipboardText()};

        if (!text)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetClipboardText");
        }

        return std::string{text.get()};
    }

    auto RenderWindow::setClipboardText(std::string_view text) const -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        if (text.contains('\0'))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "Clipboard text must not contain a null byte"}};
        }

        if (!SDL_SetClipboardText(std::string{text}.c_str()))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetClipboardText");
        }

        return {};
    }

    auto RenderWindow::handleEvent(std::nullptr_t) noexcept -> void
    {
        if (isOpen())
        {
            windowSurface()->handler.reset();
        }
    }

    auto RenderWindow::setEventHandler(EventHandler handler) -> void
    {
        if (isOpen())
        {
            windowSurface()->handler = std::make_shared<EventHandler>(std::move(handler));
        }
    }

    auto RenderWindow::setUnhandledEventHandler(std::nullptr_t) -> void
    {
        installUnhandledEventHandler(nullptr);
    }

    auto RenderWindow::installUnhandledEventHandler(UnhandledEventHandler handler) -> void
    {
        if (isOpen())
        {
            const auto surface = windowSurface();
            auto next = handler ? std::make_shared<UnhandledEventHandler>(std::move(handler)) : nullptr;
            auto& context = *surface->context;
            context.unhandledOwner = next ? surface->id : 0;
            context.unhandledHandler = std::move(next);
        }
    }

    auto RenderWindow::sendEvent(const Event& e) -> void
    {
        if (isOpen())
        {
            windowSurface()->events.emplace_back(e);
        }
    }

    auto RenderWindow::input() const noexcept -> const InputState&
    {
        static const InputState empty;
        return isOpen() ? windowSurface()->input : empty;
    }

    auto RenderWindow::gamepadInfo(std::uint32_t device) const -> std::expected<GamepadInfo, Error>
    {
        return detail::WithGamepad<GamepadInfo>(windowSurface().get(), device, [device](SDL_Gamepad* pad, SDL_PropertiesID properties)
                                                { return detail::DescribeGamepad(device, pad, properties); });
    }

    auto RenderWindow::gamepadRumble(std::uint32_t device, GamepadRumble rumble) const -> std::expected<void, Error>
    {
        return detail::WithGamepad<void>(windowSurface().get(), device, [rumble](SDL_Gamepad* pad, SDL_PropertiesID properties)
                                         { return detail::RumbleGamepad(pad, properties, rumble); });
    }

    auto RenderWindow::setGamepadDeadZones(GamepadDeadZones zones) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        return windowSurface()->input.setGamepadDeadZones(zones);
    }

    auto RenderWindow::setGamepadDeadZones(std::uint32_t device, GamepadDeadZones zones) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        return windowSurface()->input.setGamepadDeadZones(device, zones);
    }

    auto RenderWindow::clearGamepadDeadZones(std::uint32_t device) noexcept -> void
    {
        if (isOpen())
        {
            windowSurface()->input.clearGamepadDeadZones(device);
        }
    }

    auto RenderWindow::processEvents() -> std::expected<void, Error>
    {
        return waitEvents(std::chrono::milliseconds::zero()).transform([](bool) {});
    }

    auto RenderWindow::waitEvents(std::optional<std::chrono::milliseconds> timeout) -> std::expected<bool, Error>
    {
        const auto surface = windowSurface();

        if (!surface || surface->redrawing)
        {
            return false;
        }

        // A synchronous redraw can close this window and leave an error for its owner.
        if (surface->closeRequested)
        {
            return dispatchEvents(surface).transform([] { return false; });
        }

        surface->input.beginFrame();
        auto activity = surface->context->pumpEvents(timeout);

        if (!activity)
        {
            return activity;
        }

        return dispatchEvents(surface).transform([ready = *activity] { return ready; });
    }

    auto RenderWindow::dispatchEvents(const std::shared_ptr<Surface>& surface) -> std::expected<void, Error>
    {
        if (surface != surface_)
        {
            // A callback moved the window. Leave its result for the new owner.
            return {};
        }

        // A handler can close the surface and report an error in the same redraw.
        auto redrawResult = std::exchange(surface->redrawResult, {});

        if (surface->closeRequested)
        {
            close();
            return redrawResult;
        }

        if (!redrawResult)
        {
            return redrawResult;
        }

        // Callbacks may close the window or enqueue events for the next poll.
        const auto pending = std::exchange(surface->events, {});

        for (auto current = std::begin(pending); current != std::end(pending); ++current)
        {
            try
            {
                if (current->held)
                {
                    surface->input.restoreHeld(*current->held);
                }

                surface->input.handleEvent(current->event);
            }
            catch (const std::exception& error)
            {
                // State tracking can allocate for a new device. Its event is still undelivered.
                surface->events.insert(std::begin(surface->events), current, std::end(pending));
                return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = error.what()}};
            }

            if (!current->releasedCapture && surface->context->captureOwner == surface->id && surface->endsCapture(current->event))
            {
                std::ignore = surface->releaseCapture();
            }

            auto result = surface->dispatchEvent(current->event);

            if (surface->closeRequested)
            {
                if (surface == surface_)
                {
                    close();
                }

                return result;
            }

            if (!result || surface != surface_)
            {
                // Resume with the undelivered events first, even after a move.
                surface->events.insert(std::begin(surface->events), std::next(current), std::end(pending));
                return result;
            }
        }

        return {};
    }

    auto RenderWindow::capture() const -> std::expected<Image, Error>
    {
        // Keep the original surface alive across the GPU wait, including a yield on WebGPU.
        const auto surface = windowSurface();

        if (!surface || surface->closeRequested)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot capture a closed window"}};
        }

        const auto& frames = surface->screenshots;

        if (!frames)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Screenshots were not enabled for this window"}};
        }

        if (!frames->displayed)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "The window has not presented a frame"}};
        }

        auto image = detail::DownloadTexture(surface->context->device.get(), frames->displayed.get(), frames->size, ErrorCode::WindowCaptureFailed);

        if (!image)
        {
            return image;
        }

        const bool bgra = surface->renderer.format() == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;

        for (auto& pixel : image->pixels())
        {
            if (bgra)
            {
                std::swap(pixel.r, pixel.b);
            }

            // The window shows RGB directly, even when the clear color has zero alpha.
            pixel.a = std::numeric_limits<std::uint8_t>::max();
        }

        return image;
    }

    auto RenderWindow::display() -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        // Copying a deferred error or presenting can allocate. A new-handler
        // may close or replace the window while we consume the original frame.
        const auto surface = windowSurface();

        if (auto result = surface->submit(); !result)
        {
            return result;
        }

        // During a synchronous redraw the event watch presents the frame once.
        if (surface->redrawing)
        {
            return {};
        }

        auto drawn = surface->present();

        if (!drawn)
        {
            return std::unexpected{std::move(drawn.error())};
        }

#ifdef __EMSCRIPTEN__
        detail::funglWaitForFrame();
#else
        detail::PaceFrame(surface->window.get(), *drawn, surface->displayed);
        surface->displayed = std::chrono::steady_clock::now();
#endif
        return {};
    }
}
