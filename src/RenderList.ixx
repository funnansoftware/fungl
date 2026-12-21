export module fungl:render_list;

import std;
import :draw_list;
import :drawable;
import :error;
import :render_id;
import :transform_2d;

namespace fungl::detail
{
    struct RenderSnapshot;
}

export namespace fungl
{
    class Window;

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
            DrawList capture;
            capture.draw(object);
            return append(std::move(capture));
        }

        [[nodiscard]] auto update(RenderId id, const Drawable auto& object) -> std::expected<void, Error>
        {
            if (!contains(id))
            {
                return invalidId();
            }

            // A custom drawable can change the list while it is being captured.
            DrawList capture;
            capture.draw(object);
            return replace(id, std::move(capture));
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
        friend class Window;
        struct State;

        [[nodiscard]] static auto invalidId() -> std::unexpected<Error>;
        [[nodiscard]] auto append(DrawList capture) -> RenderId;
        [[nodiscard]] auto replace(RenderId id, DrawList capture) -> std::expected<void, Error>;
        [[nodiscard]] auto snapshot() const -> std::shared_ptr<const detail::RenderSnapshot>;

        std::unique_ptr<State> state_;
    };
}
