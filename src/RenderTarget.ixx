export module fungl:render_target;

import std;
import :blend_mode;
import :circle;
import :clip_rect;
import :clip_run;
import :draw_list;
import :drawable;
import :ellipse;
import :error;
import :graphics;
import :line;
import :rectangle;
import :render_list;
import :render_list_source;
import :render_state;
import :resolved_state;
import :shader_binding;
import :transform_2d;
import :triangle;
import :view_mapping;

namespace fungl::detail
{
    struct RenderSurface;
    struct WindowTestAccess;
}

export namespace fungl
{
    class RenderScope;
    class RenderTexture;
    class RenderWindow;

    class RenderTarget
    {
    public:
        virtual ~RenderTarget() = default;
        RenderTarget(const RenderTarget&) = delete;
        auto operator=(const RenderTarget&) -> RenderTarget& = delete;

        [[nodiscard]] virtual auto size() const -> std::expected<Size, Error> = 0;
        [[nodiscard]] virtual auto display() -> std::expected<void, Error> = 0;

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
            // Resolving a mask may invoke a new-handler that replaces this target.
            const auto surface = surface_;
            const auto resolved = detail::ResolveState(currentState(), std::move(state));

            if (surface == surface_)
            {
                drawResolved(object, resolved);
            }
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
            const auto surface = surface_;
            const auto resolved = detail::ResolveState(currentState(), std::move(state));

            if (surface == surface_)
            {
                drawSource(source, resolved);
            }
        }

    private:
        friend class RenderScope;
        friend class RenderTexture;
        friend class RenderWindow;
        friend class Shader;
        friend struct detail::WindowTestAccess;

        explicit RenderTarget(std::shared_ptr<detail::RenderSurface> surface) noexcept : surface_{std::move(surface)}
        {
        }

        RenderTarget(RenderTarget&&) noexcept = default;
        auto operator=(RenderTarget&&) noexcept -> RenderTarget& = default;

        [[nodiscard]] auto isOpen() const noexcept -> bool;
        [[nodiscard]] auto pendingDrawList() noexcept -> std::shared_ptr<DrawList>;
        [[nodiscard]] auto activeState() const noexcept -> const detail::ResolvedState*;
        [[nodiscard]] auto currentState() const noexcept -> const detail::ResolvedState&;
        [[nodiscard]] auto validate(const detail::ResolvedState& state, bool retained) -> bool;
        static auto appendRetained(const std::shared_ptr<detail::RenderSurface>& surface, const RenderList& list, const detail::ResolvedState& state)
            -> void;

        auto drawSource(const RenderListSource auto& source, const detail::ResolvedState& state) -> void
        {
            if (!isOpen() || !validate(state, true))
            {
                return;
            }

            // The getter can change the stack or replace the target.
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
                    list->submit(object, &transform, &run, state.edges);
                }
            }
            else if (state.edges == EdgeMode::Smooth)
            {
                if (auto list = pendingDrawList(); list && validate(state, false))
                {
                    list->submit(object, &transform, nullptr, state.edges);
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
                // A nested target draw starts with its own state. Direct list draws inherit.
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

            using T = std::remove_cvref_t<decltype(object)>;

            if constexpr (std::same_as<T, Circle> || std::same_as<T, Ellipse>)
            {
                if (object.edges == EdgeMode::Smooth)
                {
                    return spare >= 2 && std::size(list.materials_) < list.materials_.capacity();
                }
            }

            if constexpr (std::same_as<T, Line>)
            {
                const bool fill = object.rectangular() && object.edges.value_or(EdgeMode::Hard) == EdgeMode::Hard;

                if (!fill && std::size(list.materials_) == list.materials_.capacity())
                {
                    return false;
                }
            }

            if (spare >= maxTriangles)
            {
                return true;
            }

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
        // the target, so keep the original owner and callback scope alive.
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

        // A draw callback can close, move or replace its target.
        std::shared_ptr<detail::RenderSurface> surface_;
    };
}
