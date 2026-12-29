export module fungl:render_scope;

import std;
import :render_state;
import :render_target;

export namespace fungl
{
    class [[nodiscard]] RenderScope
    {
    public:
        RenderScope(RenderTarget& target, const RenderState& state);
        ~RenderScope() noexcept;

        RenderScope(const RenderScope&) = delete;
        RenderScope(RenderScope&&) = delete;
        auto operator=(const RenderScope&) -> RenderScope& = delete;
        auto operator=(RenderScope&&) -> RenderScope& = delete;

    private:
        // Follow moves of the surface without keeping a target alive.
        std::weak_ptr<detail::RenderSurface> surface_;
    };
}
