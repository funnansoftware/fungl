module;

#include <version>

export module fungl:window;

import std;
import :blend_mode;
import :circle;
import :clip_rect;
import :clip_run;
import :draw_list;
import :drawable;
import :ellipse;
import :error;
export import :event_handler;
import :events;
import :graphics;
import :line;
import :overloaded;
import :present_mode;
import :rectangle;
import :render_list;
import :render_list_source;
import :render_state;
import :resolved_state;
import :shader_binding;
import :transform_2d;
import :triangle;
import :view_mapping;
import :viewport;
import :window_options;

namespace fungl::detail
{
    struct WindowTestAccess;
}

export namespace fungl
{
    class RenderScope;

    class Window
    {
    public:
        [[nodiscard]] static auto create() -> std::expected<Window, Error>;
        [[nodiscard]] static auto create(WindowOptions options) -> std::expected<Window, Error>;

        ~Window() = default;
        Window(const Window&) = delete;
        Window(Window&&) noexcept = default;
        auto operator=(const Window&) -> Window& = delete;
        auto operator=(Window&&) noexcept -> Window& = default;

        [[nodiscard]] auto isOpen() const noexcept -> bool;
        auto close() noexcept -> void;
        [[nodiscard]] auto size() const -> std::expected<Size, Error>;
        // Pixels per window unit. Zero for a closed window.
        [[nodiscard]] auto pixelDensity() const -> std::expected<float, Error>;
        // The pixel density times the user's display scaling, for sizing content. Zero for a closed window.
        [[nodiscard]] auto displayScale() const -> std::expected<float, Error>;
        // The area clear of notches, rounded corners and system bars, in window units. Empty for a closed window.
        [[nodiscard]] auto safeArea() const -> std::expected<Viewport, Error>;

        [[nodiscard]] auto setTitle(std::string_view title) -> std::expected<void, Error>;
        [[nodiscard]] auto setFullscreen(bool fullscreen) -> std::expected<void, Error>;
        // False for a closed window or a value outside PresentMode.
        [[nodiscard]] auto supportsPresentMode(PresentMode mode) const noexcept -> bool;
        // An unsupported mode reports an error and keeps the current mode.
        [[nodiscard]] auto setPresentMode(PresentMode mode) -> std::expected<void, Error>;
        // SDL shares one cursor across the application's windows.
        [[nodiscard]] auto setCursorVisible(bool visible) const -> std::expected<void, Error>;
        // Hides the cursor and reports unbounded motion through EventMouse::delta.
        [[nodiscard]] auto setRelativeMouse(bool enabled) -> std::expected<void, Error>;
        // Starts or stops EventText delivery. On touch devices this shows or hides the on-screen keyboard.
        [[nodiscard]] auto setTextInput(bool enabled) -> std::expected<void, Error>;

        [[nodiscard]] auto getClipboardText() const -> std::expected<std::string, Error>;
        [[nodiscard]] auto setClipboardText(std::string_view text) const -> std::expected<void, Error>;

        [[nodiscard]] auto processEvents() -> std::expected<void, Error>;
        auto sendEvent(const Event& e) -> void;

        auto handleEvent(std::nullptr_t) noexcept -> void;

        template <detail::EventHandler F>
        auto handleEvent(F&& f) -> void
        {
            if (detail::IsEmptyHandler(f))
            {
                handleEvent(nullptr);
                return;
            }

            installEventHandler(std::forward<F>(f));
        }

        template <typename... F>
            requires detail::EventHandlerSet<F...>
        auto handleEvent(F&&... handlers) -> void
        {
            // Check each callback before combining potentially ambiguous bool conversions.
            if ((detail::IsEmptyHandler(handlers) || ...))
            {
                handleEvent(nullptr);
                return;
            }

            installEventHandler(Overloaded<std::decay_t<F>...>{std::forward<F>(handlers)...});
        }

        auto clear(Color color = {}) noexcept -> void;

        auto statePush(const RenderState& state) -> void;
        auto statePop() noexcept -> void;
        [[nodiscard]] auto viewMapping() const -> std::expected<ViewMapping, Error>;

        auto draw(const Drawable auto& object) -> void
        {
            if (const auto* state = activeState())
            {
                drawResolved(object, *state);
                return;
            }

            drawPlain(object);
        }

        auto draw(const Drawable auto& object, RenderState state) -> void
        {
            drawResolved(object, detail::ResolveState(currentState(), std::move(state)));
        }

        auto draw(const RenderList& list) -> void;
        auto draw(const RenderList& list, RenderState state) -> void;

        auto draw(const RenderListSource auto& source) -> void
        {
            // Keep the stack snapshot alive across a reentrant getter.
            drawSource(source, detail::ResolvedState{currentState()});
        }

        auto draw(const RenderListSource auto& source, RenderState state) -> void
        {
            drawSource(source, detail::ResolveState(currentState(), std::move(state)));
        }

        [[nodiscard]] auto display() -> std::expected<void, Error>;

    private:
        friend class RenderScope;
        friend class Texture;
        friend class Shader;
        friend struct detail::WindowTestAccess;

        struct Context;
        struct Surface;

        [[nodiscard]] auto activeState() const noexcept -> const detail::ResolvedState*;
        [[nodiscard]] auto currentState() const noexcept -> const detail::ResolvedState&;
        [[nodiscard]] auto validate(const detail::ResolvedState& state, bool retained) -> bool;
        static auto appendRetained(const std::shared_ptr<Surface>& surface, const RenderList& list, const detail::ResolvedState& state) -> void;

        auto drawSource(const RenderListSource auto& source, const detail::ResolvedState& state) -> void
        {
            if (!isOpen() || !validate(state, true))
            {
                return;
            }

            // The getter can change the stack or replace the window.
            const auto surface = surface_;
            appendRetained(surface, source.renderList(), state);
        }

        auto drawResolved(const Drawable auto& object, const detail::ResolvedState& state) -> void
        {
            // A callback may invalidate every stack reference, even on a nested draw.
            const auto transform = state.transform;

            if (state.clip || !state.shader.isBuiltin() || state.blend != BlendMode::Alpha)
            {
                if (auto list = pendingDrawList(); list && validate(state, false))
                {
                    const detail::ClipRun run{.clip = state.clip, .shader = state.shader, .blend = state.blend};
                    list->submit(object, &transform, &run);
                }
            }
            else if (transform == Transform2D{})
            {
                drawPlain(object);
            }
            else
            {
                drawWithState(object, transform);
            }
        }

        auto drawPlain(const Drawable auto& object) -> void
        {
            // Only exact synchronous shapes can bypass the callback lifetime guard.
            using T = std::remove_cvref_t<decltype(object)>;

            if constexpr (std::same_as<T, Rectangle> || std::same_as<T, Triangle> || std::same_as<T, Circle> || std::same_as<T, Ellipse>
                          || std::same_as<T, Line>)
            {
                if (auto* list = borrowForShape(); list != nullptr && hasRoom(*list, object))
                {
                    list->draw(object);
                    return;
                }
            }

            if (auto list = pendingDrawList())
            {
                // A nested window draw starts with its own state. Direct list draws inherit.
                if (list->active_ != nullptr) [[unlikely]]
                {
                    list->submit(object, nullptr);
                    return;
                }

                list->draw(object);
            }
        }

        [[nodiscard]] auto borrowForShape() noexcept -> DrawList*;

        // Use the owning path whenever an allocation could call a new-handler.
        // A curved edge emits up to one fill triangle and two border triangles.
        [[nodiscard]] static auto hasRoom(const DrawList& list, const auto& object) noexcept -> bool
        {
            const auto spare = list.triangles_.capacity() - std::size(list.triangles_);
            constexpr auto maxTriangles = 4UZ * (detail::MaxSegmentsPerQuadrant + 1) * 3;

            if (spare >= maxTriangles)
            {
                return true;
            }

            using T = std::remove_cvref_t<decltype(object)>;

            if constexpr (std::same_as<T, Rectangle>)
            {
                constexpr auto outlined = 2UZ + (4UZ * 2);
                return !object.rounded() && spare >= (object.outline.visible() ? outlined : 2UZ);
            }
            else if constexpr (std::same_as<T, Triangle>)
            {
                constexpr auto outlined = 1UZ + (3UZ * 2);
                return spare >= (object.outline.visible() ? outlined : 1UZ);
            }
            else if constexpr (std::same_as<T, Line>)
            {
                return spare >= 2;
            }
            else if constexpr (std::same_as<T, Circle>)
            {
                return hasRoom(list, Ellipse{object.center, object.radius, object.radius, object.color, object.outline});
            }
            else
            {
                return spare >= static_cast<std::size_t>(object.segmentCount()) * (object.outline.visible() ? 3U : 1U);
            }
        }

        // The template wins for derived types. User code can close or replace
        // the window, so keep the original owner and callback scope alive.
        auto drawWithState(const Drawable auto& object, const Transform2D& transform) -> void
        {
            if (auto list = pendingDrawList())
            {
                if (!detail::IsFinite(transform))
                {
                    rejectState(false, ErrorCode::InvalidTransform);
                    return;
                }

                list->submit(object, &transform);
            }
        }

        auto drawWithState(const Circle& object, const Transform2D& transform) -> void;
        auto drawWithState(const Ellipse& object, const Transform2D& transform) -> void;
        auto drawWithState(const Line& object, const Transform2D& transform) -> void;
        auto drawWithState(const Rectangle& object, const Transform2D& transform) -> void;
        auto drawWithState(const Triangle& object, const Transform2D& transform) -> void;
        auto drawShape(const auto& object, const Transform2D& transform) -> void;
        static auto emitProjected(DrawList& list, const auto& object, const Transform2D& transform) -> void;
        auto rejectState(bool retained, ErrorCode code) -> void;

#ifndef __cpp_lib_move_only_function
        using EventHandler = std::function<std::expected<bool, Error>(const Event&)>;
#else
        using EventHandler = std::move_only_function<std::expected<bool, Error>(const Event&)>;
#endif
        explicit Window(std::shared_ptr<Surface> surface) noexcept;
        auto setEventHandler(EventHandler handler) -> void;
        [[nodiscard]] auto pendingDrawList() noexcept -> std::shared_ptr<DrawList>;

        template <detail::EventHandler F>
        auto installEventHandler(F&& f) -> void
        {
            using Handler = std::decay_t<F>;

#ifndef __cpp_lib_move_only_function
            // std::function needs a copyable target. Only wrap move-only captures.
            if constexpr (!std::is_copy_constructible_v<Handler>)
            {
                auto handler = std::make_shared<Handler>(std::forward<F>(f));
                setEventHandler([handler = std::move(handler)](const Event& event) { return detail::InvokeHandler(*handler, event); });
            }
            else
#endif
            {
                // An lvalue handler may be copyable even when it explicitly deletes its move constructor.
                struct Adapter
                {
                    Handler handler;

                    [[nodiscard]] auto operator()(const Event& event) -> std::expected<bool, Error>
                    {
                        return detail::InvokeHandler(handler, event);
                    }
                };

                setEventHandler(Adapter{.handler = std::forward<F>(f)});
            }
        }

        // Event dispatch keeps the surface alive if a handler closes or replaces the window.
        std::shared_ptr<Surface> surface_;
    };
}
