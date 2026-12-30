module;

#include <SDL3/SDL.h>

module fungl:render_surface;

import std;
import :context;
import :error;
import :frame;
import :graphics;
import :render_state;
import :render_target;
import :renderer;
import :resolved_state;
import :shader_program;
import :texture;
import :texture_upload;

namespace fungl::detail
{
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct StateEntry
    {
        RenderState local;
        ResolvedState resolved;
    };

    // Shared by a target and any callbacks currently recording into its frame.
    struct RenderSurface
    {
        std::shared_ptr<Context> context;
        TriangleRenderer renderer;
        Color clearColor{};
        Frame pending;
        std::optional<Size> logicalSize;
        ResolvedState root;
        std::vector<StateEntry> states;
        bool closeRequested{};

        RenderSurface(std::shared_ptr<Context> sharedContext, ShaderTarget target, BlendPipelines fill, GPUTexture multisample = {})
            : context{std::move(sharedContext)}, renderer{target, std::move(fill), std::move(multisample)}
        {
        }

        auto statePop() noexcept -> void
        {
            if (!closeRequested && !std::empty(states))
            {
                states.pop_back();
            }
        }

        [[nodiscard]] auto submit(const TextureResource* output = nullptr) -> std::expected<void, Error>
        {
            if (auto result = pending.status(renderer.shaderTarget(), output); !result)
            {
                pending.clear();
                return result;
            }

            auto color = clearColor;

            if (output != nullptr)
            {
                // Blending leaves premultiplied colors in a texture. Start in the same representation.
                color.r *= color.a;
                color.g *= color.a;
                color.b *= color.a;
            }

            renderer.setFrame(color, pending);
            return {};
        }
    };
}
