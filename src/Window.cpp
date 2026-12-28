module;

#include <SDL3/SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

module fungl;
import std;
import :context;
import :frame;
import :clip_rect;
import :resolved_state;
import :view_mapping;
import :release_window;
import :renderer;
import :sdl_deleter;
import :sdl_error;
import :surface;
import :transform_2d;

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

    Window::Window(std::shared_ptr<Surface> surface) noexcept : surface_{std::move(surface)}
    {
    }

    auto Window::create() -> std::expected<Window, Error>
    {
        return create({});
    }

    auto Window::create(WindowOptions options) -> std::expected<Window, Error>
    {
        if (options.size.width <= 0 || options.size.height <= 0)
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = "Window dimensions must be positive"}};
        }

        if (options.logicalSize && (options.logicalSize->width <= 0 || options.logicalSize->height <= 0))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = "Logical dimensions must be positive"}};
        }

        if (options.title.contains('\0'))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowCreationFailed, .message = "Window title must not contain a null byte"}};
        }

        auto context = Context::acquire();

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

        auto pipelines = detail::CreateFillPipelines(device, window->get());

        if (!pipelines)
        {
            return std::unexpected{std::move(pipelines.error())};
        }

        auto surface = std::make_shared<Surface>(std::move(*context), std::move(*window), std::move(*pipelines));

        if (surface->id == 0)
        {
            return detail::SDLError(ErrorCode::WindowCreationFailed, "SDL_GetWindowID");
        }

        surface->logicalSize = options.logicalSize;

        if (auto dimensions = surface->size(); !dimensions)
        {
            return std::unexpected{std::move(dimensions.error())};
        }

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

        return Window{std::move(surface)};
    }

    auto Window::isOpen() const noexcept -> bool
    {
        return surface_ && !surface_->closeRequested;
    }

    auto Window::close() noexcept -> void
    {
        if (!surface_)
        {
            return;
        }

        surface_->closeRequested = true;

        if (!surface_->redrawing)
        {
            surface_.reset();
        }
    }

    auto Window::size() const -> std::expected<Size, Error>
    {
        if (!isOpen())
        {
            return Size{};
        }

        return surface_->size();
    }

    auto Window::pixelDensity() const -> std::expected<float, Error>
    {
        if (!isOpen())
        {
            return 0.0F;
        }

        const float density = SDL_GetWindowPixelDensity(surface_->window.get());

        if (density == 0.0F)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowPixelDensity");
        }

        return density;
    }

    auto Window::displayScale() const -> std::expected<float, Error>
    {
        if (!isOpen())
        {
            return 0.0F;
        }

        const float scale = SDL_GetWindowDisplayScale(surface_->window.get());

        if (scale == 0.0F)
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowDisplayScale");
        }

        return scale;
    }

    auto Window::safeArea() const -> std::expected<Viewport, Error>
    {
        if (!isOpen())
        {
            return Viewport{};
        }

        SDL_Rect area{};

        if (!SDL_GetWindowSafeArea(surface_->window.get(), &area))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowSafeArea");
        }

        return Viewport{.position = {.x = static_cast<float>(area.x), .y = static_cast<float>(area.y)}, .size = {.width = area.w, .height = area.h}};
    }

    auto Window::setTitle(std::string_view title) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        if (title.contains('\0'))
        {
            return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "Window title must not contain a null byte"}};
        }

        if (!SDL_SetWindowTitle(surface_->window.get(), std::string{title}.c_str()))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetWindowTitle");
        }

        return {};
    }

    auto Window::setFullscreen(bool fullscreen) -> std::expected<void, Error>
    {
        if (isOpen() && !SDL_SetWindowFullscreen(surface_->window.get(), fullscreen))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetWindowFullscreen");
        }

        return {};
    }

    auto Window::supportsPresentMode(PresentMode mode) const noexcept -> bool
    {
        const auto native = detail::ToSDLPresentMode(mode);
        return isOpen() && native && SDL_WindowSupportsGPUPresentMode(surface_->context->device.get(), surface_->window.get(), *native);
    }

    auto Window::setPresentMode(PresentMode mode) -> std::expected<void, Error>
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

        return surface_->setPresentMode(*native, surface_->target);
    }

    auto Window::setCursorVisible(bool visible) const -> std::expected<void, Error>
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

    auto Window::setRelativeMouse(bool enabled) -> std::expected<void, Error>
    {
        if (isOpen() && !SDL_SetWindowRelativeMouseMode(surface_->window.get(), enabled))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetWindowRelativeMouseMode");
        }

        return {};
    }

    auto Window::setTextInput(bool enabled) -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        auto* const window = surface_->window.get();

        if (!(enabled ? SDL_StartTextInput(window) : SDL_StopTextInput(window)))
        {
            return detail::SDLError(ErrorCode::WindowOperationFailed, enabled ? "SDL_StartTextInput" : "SDL_StopTextInput");
        }

        return {};
    }

    auto Window::getClipboardText() const -> std::expected<std::string, Error>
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

    auto Window::setClipboardText(std::string_view text) const -> std::expected<void, Error>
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

    auto Window::handleEvent(std::nullptr_t) noexcept -> void
    {
        if (isOpen())
        {
            surface_->handler.reset();
        }
    }

    auto Window::setEventHandler(EventHandler handler) -> void
    {
        if (isOpen())
        {
            surface_->handler = std::make_shared<EventHandler>(std::move(handler));
        }
    }

    auto Window::sendEvent(const Event& e) -> void
    {
        if (isOpen())
        {
            surface_->events.push_back(e);
        }
    }

    auto Window::processEvents() -> std::expected<void, Error>
    {
        if (!surface_ || surface_->redrawing)
        {
            return {};
        }

        const auto surface = surface_;
        auto polled = surface->context->pollEvents();

        if (!polled)
        {
            return polled;
        }

        if (surface != surface_)
        {
            // A synchronous redraw moved the window. Leave its result for the new owner.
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
            auto result = surface->dispatchEvent(*current);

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

    auto Window::clear(Color color) noexcept -> void
    {
        if (isOpen())
        {
            surface_->clearColor = color;
            surface_->pending.clear();
        }
    }

    RenderScope::RenderScope(Window& window, const RenderState& state) : surface_{window.surface_}
    {
        window.statePush(state);
    }

    RenderScope::~RenderScope() noexcept
    {
        if (const auto surface = surface_.lock())
        {
            surface->statePop();
        }
    }

    auto Window::activeState() const noexcept -> const detail::ResolvedState*
    {
        return surface_ && !std::empty(surface_->states) ? &surface_->states.back().resolved : nullptr;
    }

    auto Window::currentState() const noexcept -> const detail::ResolvedState&
    {
        if (const auto* state = activeState())
        {
            return *state;
        }

        static const detail::ResolvedState empty;
        return surface_ ? surface_->root : empty;
    }

    auto Window::statePush(const RenderState& state) -> void
    {
        if (!isOpen())
        {
            return;
        }

        auto& states = surface_->states;
        detail::StateEntry entry{.local = state, .resolved = detail::ResolveState(currentState(), state)};

        if (std::size(states) < states.capacity()) [[likely]]
        {
            states.push_back(std::move(entry));
            return;
        }

        // A new-handler can move the window or grow this same stack. Allocate
        // separately and take no iterators into the live stack until it returns.
        const auto owner = surface_;
        // The count constructor lets a debug iterator allocation throw.
        std::vector<detail::StateEntry> storage(0);

        while (std::size(states) == states.capacity())
        {
            storage.reserve(std::max(1UZ, std::size(states) * 2));

            if (storage.capacity() > states.capacity())
            {
                for (auto& previous : states)
                {
                    storage.push_back(std::move(previous));
                }

                states.swap(storage);
            }
        }

        owner->states.push_back(std::move(entry));
    }

    auto Window::statePop() noexcept -> void
    {
        if (surface_)
        {
            surface_->statePop();
        }
    }

    auto Window::viewMapping() const -> std::expected<ViewMapping, Error>
    {
        if (!isOpen())
        {
            return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "Cannot map a closed window"}};
        }

        if (auto dimensions = size(); !dimensions)
        {
            return std::unexpected{std::move(dimensions.error())};
        }

        const auto& state = currentState();

        if (state.clip && !detail::IsFinite(*state.clip))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidClip, .message = "Viewport edges must be finite"}};
        }

        if (!detail::IsFinite(state.transform))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidTransform, .message = "Invalid camera or transform"}};
        }

        return detail::MakeViewMapping(state, surface_->logicalSize);
    }

    auto Window::borrowForShape() noexcept -> DrawList*
    {
        if (!isOpen() || surface_->pending.immediate.active_ != nullptr)
        {
            return nullptr;
        }

        return &surface_->pending.immediate;
    }

    auto Window::pendingDrawList() noexcept -> std::shared_ptr<DrawList>
    {
        if (!isOpen())
        {
            return {};
        }

        // Keep the list alive even if a custom drawable closes the window.
        return {surface_, &surface_->pending.immediate};
    }

    // On a mixed segment, project simple shapes as they are written. Complex
    // outlines still need the original local-space tessellator and range path.
    auto Window::emitProjected(DrawList& list, const auto& object, const Transform2D& transform) -> void
    {
        const auto project = [&](Point p)
        {
            return Point{.x = (transform.xx * p.x) + (transform.xy * p.y) + transform.tx,
                         .y = (transform.yx * p.x) + (transform.yy * p.y) + transform.ty};
        };
        using T = std::remove_cvref_t<decltype(object)>;

        if constexpr (std::same_as<T, Rectangle>)
        {
            if (object.size.width <= 0 || object.size.height <= 0)
            {
                return;
            }

            if (!object.outline.visible() && !object.rounded())
            {
                const auto [a, b, c, d] = object.corners(0);
                const auto topLeft = project(a);
                const auto bottomRight = project(c);
                list.draw(Triangle{topLeft, project(b), bottomRight, object.color});
                list.draw(Triangle{topLeft, bottomRight, project(d), object.color});
                return;
            }
        }
        else if constexpr (std::same_as<T, Triangle>)
        {
            if (!object.outline.visible())
            {
                auto vertices = object.vertices;

                for (auto& vertex : vertices)
                {
                    const auto p = project({vertex.x, vertex.y});
                    vertex.x = p.x;
                    vertex.y = p.y;
                }

                list.triangles_.push_back(vertices);
                return;
            }
        }
        else if constexpr (std::same_as<T, Circle>)
        {
            if (!object.outline.visible())
            {
                emitProjected(list, Ellipse{object.center, object.radius, object.radius, object.color, {}}, transform);
                return;
            }
        }
        else if constexpr (std::same_as<T, Ellipse>)
        {
            if (!object.outline.visible())
            {
                const int segments = object.segmentCount();

                if (segments > 0)
                {
                    const auto center = project(object.center);
                    object.template drawContour<false>(segments, nullptr, object.directionSampler(segments), [&](Point from, Point to)
                                                       { list.draw(Triangle{center, project(from), project(to), object.color}); });
                }

                return;
            }
        }

        list.submit(object, &transform);
    }

    // These exact geometry types emit synchronously and never invoke user draw callbacks.
    auto Window::drawShape(const auto& object, const Transform2D& transform) -> void
    {
        if (!isOpen())
        {
            return;
        }

        auto& list = surface_->pending.immediate;

        // Only a draw that can grow the vector needs a strong owner.
        // Select the template explicitly to avoid redispatching to drawShape.
        if (!hasRoom(list, object)) [[unlikely]]
        {
            drawWithState<>(object, transform);
            return;
        }

        // A matching complete prefix already has a validated GPU matrix.
        // The capacity check rules out growth here. The owning fallback above
        // handles partial appends and restores the transform if growth throws.
        if (list.shared_ && list.end_ == std::size(list.triangles_) && *list.shared_ == transform)
        {
            list.draw(object);
            list.end_ = std::size(list.triangles_);
            return;
        }

        if (!detail::IsFinite(transform))
        {
            rejectState(false, ErrorCode::InvalidTransform);
            return;
        }

        if (list.active_ != nullptr || std::empty(list.triangles_))
        {
            list.submit(object, &transform);
            return;
        }

        if (list.shared_)
        {
            list.materialize();
        }

        emitProjected(list, object, transform);
    }

    auto Window::drawWithState(const Circle& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto Window::drawWithState(const Ellipse& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto Window::drawWithState(const Line& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto Window::drawWithState(const Rectangle& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto Window::drawWithState(const Triangle& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto Window::draw(const RenderList& list) -> void
    {
        if (isOpen())
        {
            const auto& state = currentState();

            if (validate(state, true))
            {
                const auto surface = surface_;
                // Snapshotting the list can grow the stack through a new-handler.
                appendRetained(surface, list, detail::ResolvedState{state});
            }
        }
    }

    auto Window::appendRetained(const std::shared_ptr<Surface>& surface, const RenderList& list, const detail::ResolvedState& state) -> void
    {
        // The source getter can close the original surface or move it to another window.
        if (surface->closeRequested)
        {
            return;
        }

        auto snapshot = list.snapshot();
        auto views = list.schedule(state);
        surface->pending.append(std::move(snapshot), state.transform, state.clip, std::move(views));
    }

    auto Window::validate(const detail::ResolvedState& state, bool retained) -> bool
    {
        if (state.clip && !detail::IsFinite(*state.clip))
        {
            rejectState(retained, ErrorCode::InvalidClip);
            return false;
        }

        if (!detail::IsFinite(state.transform))
        {
            rejectState(retained, ErrorCode::InvalidTransform);
            return false;
        }

        if (!detail::IsRecognized(state.blend))
        {
            rejectState(retained, ErrorCode::InvalidBlendMode);
            return false;
        }

        return true;
    }

    auto Window::rejectState(bool retained, ErrorCode code) -> void
    {
        // Both the message and its deferred error record can allocate.
        const auto surface = surface_;
        auto previous = surface->pending.immediate.error_;
        const auto* message = "Draw transform must be finite";

        if (code == ErrorCode::InvalidClip)
        {
            message = "Viewport edges must be finite";
        }
        else if (code == ErrorCode::InvalidBlendMode)
        {
            message = "Draw blend mode is not recognized";
        }

        surface->pending.immediate.recordError({.code = code, .message = message});

        if (retained)
        {
            // A failed layer allocation leaves the immediate segment in place.
            // Preserve any earlier error, but do not publish this rejection.
            try
            {
                surface->pending.append(nullptr);
            }
            catch (...)
            {
                surface->pending.immediate.error_ = std::move(previous);
                throw;
            }
        }
    }

    auto Window::draw(const RenderList& list, RenderState state) -> void
    {
        if (isOpen())
        {
            const auto resolved = detail::ResolveState(currentState(), std::move(state));

            if (validate(resolved, true))
            {
                const auto surface = surface_;
                appendRetained(surface, list, resolved);
            }
        }
    }

    auto Window::display() -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        // Copying a deferred error or presenting can allocate. A new-handler
        // may close or replace the window while we consume the original frame.
        const auto surface = surface_;

        if (auto result = surface->pending.status(surface->target); !result)
        {
            surface->pending.clear();
            return result;
        }

        // During a synchronous redraw the event watch presents the frame once.
        surface->renderer.setFrame(surface->clearColor, surface->pending);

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
