export module fungl:resolved_state;

import std;
import :blend_mode;
export import :clip_rect;
import :render_state;
import :size;
import :transform_2d;

namespace fungl::detail
{
    // Keep the unclipped placement and the two factors separately through
    // submission so window scopes and scene groups can replace just the camera.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ResolvedState
    {
        Transform2D transform{};
        std::optional<ClipRect> clip = std::nullopt;
        Size extent{};
        double x{};
        double y{};
        Transform2D view{};
        Transform2D model{};
        ShaderBinding shader;
        BlendMode blend{BlendMode::Alpha};
        EdgeMode edges{EdgeMode::Hard};

        [[nodiscard]] auto operator==(const ResolvedState&) const noexcept -> bool = default;
    };

    [[nodiscard]] extern auto ResolveState(const ResolvedState& parent, RenderState local) noexcept -> ResolvedState;
}
