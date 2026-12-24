export module fungl:render_scope;

import std;
import :render_state;
import :window;

export namespace fungl
{
    class [[nodiscard]] RenderScope
    {
    public:
        RenderScope(Window& window, const RenderState& state);
        ~RenderScope() noexcept;

        RenderScope(const RenderScope&) = delete;
        RenderScope(RenderScope&&) = delete;
        auto operator=(const RenderScope&) -> RenderScope& = delete;
        auto operator=(RenderScope&&) -> RenderScope& = delete;

    private:
        // Follow moves of the surface without keeping a closed window alive.
        std::weak_ptr<Window::Surface> surface_;
    };
}
