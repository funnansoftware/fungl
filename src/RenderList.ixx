export module fungl:render_list;

import std;
import :circle;
import :draw_list;
import :drawable;
import :edge_mode;
import :error;
import :graphics;
import :prepared_stroke;
import :rectangle;
import :render_id;
import :resolved_state;
import :transform_2d;
export import :render_geometry;

namespace fungl::detail
{
    struct RenderSnapshot;
    struct ViewSchedule;
}

export namespace fungl::detail
{
    class SceneViews;
}

export namespace fungl
{
    class RenderTarget;

    class RenderList
    {
    public:
        RenderList();
        ~RenderList();
        RenderList(const RenderList&) = delete;
        RenderList(RenderList&&) noexcept;
        auto operator=(const RenderList&) -> RenderList& = delete;
        auto operator=(RenderList&&) noexcept -> RenderList&;

        [[nodiscard]] auto add(const Drawable auto& object) -> RenderId
        {
            return append(capture(object));
        }

        [[nodiscard]] auto update(RenderId id, const Drawable auto& object) -> std::expected<void, Error>
        {
            if (!contains(id))
            {
                return invalidId();
            }

            return replace(id, capture(object));
        }

        [[nodiscard]] auto remove(RenderId id) -> std::expected<void, Error>;
        [[nodiscard]] auto moveBefore(RenderId id, std::optional<RenderId> before) -> std::expected<void, Error>;
        [[nodiscard]] auto setTransform(RenderId id, Transform2D transform) -> std::expected<void, Error>;
        [[nodiscard]] auto setVisible(RenderId id, bool visible) -> std::expected<void, Error>;

        [[nodiscard]] auto contains(RenderId id) const noexcept -> bool;
        [[nodiscard]] auto size() const noexcept -> std::size_t;
        [[nodiscard]] auto empty() const noexcept -> bool;
        auto clear() noexcept -> void;

    private:
        friend class RenderTarget;
        friend class detail::SceneViews;
        struct State;

        // The template wins for derived types and wrappers. Only exact built-ins
        // can bypass a private DrawList without changing observable callbacks.
        [[nodiscard]] auto capture(const Drawable auto& object) -> detail::RenderGeometry
        {
            // Only the final vector stroke grants access to its prepared geometry.
            // Wrappers still run their draw callback and can record other shapes.
            if constexpr (requires {
                              { object.preparedStroke() } -> std::same_as<const detail::PreparedStroke&>;
                              { object.color } -> std::same_as<const Color&>;
                          })
            {
                return {.data = detail::RenderGeometry::Stroke{.geometry = object.preparedStroke(), .color = object.color}};
            }
            else
            {
                // Detach the spare before a custom drawable can update or clear this list.
                auto list = takeCapture();
                // Defer inherited edge settings until the list is drawn into a view.
                list.submit(object, nullptr, nullptr, std::nullopt);
                return {.data = std::move(list)};
            }
        }

        [[nodiscard]] auto capture(const Rectangle& object) -> detail::RenderGeometry;
        [[nodiscard]] auto capture(const Circle& object) -> detail::RenderGeometry;
        [[nodiscard]] static auto invalidId() -> std::unexpected<Error>;
        [[nodiscard]] auto find(RenderId id) const noexcept -> std::size_t;
        [[nodiscard]] auto append(detail::RenderGeometry geometry) -> RenderId;
        [[nodiscard]] auto takeCapture() noexcept -> DrawList;
        [[nodiscard]] auto replace(RenderId id, detail::RenderGeometry geometry) -> std::expected<void, Error>;
        [[nodiscard]] auto snapshot(EdgeMode edges) const -> std::shared_ptr<const detail::RenderSnapshot>;
        [[nodiscard]] auto schedule(const detail::ResolvedState& base) const -> std::shared_ptr<const detail::ViewSchedule>;

        std::unique_ptr<State> state_;
    };
}
