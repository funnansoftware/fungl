export module fungl:clip_run;

import std;
import :blend_mode;
import :clip_rect;
import :shader_binding;

namespace fungl::detail
{
    // Gaps use the root clip, the built-in shader and alpha blending. Texture runs are independent.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ClipRun
    {
        std::size_t firstTriangle{};
        std::size_t triangleCount{};
        std::optional<ClipRect> clip = std::nullopt;
        ShaderBinding shader;
        BlendMode blend{BlendMode::Alpha};
    };
}
