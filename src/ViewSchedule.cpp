module fungl:view_schedule;

import std;
import :blend_mode;
import :clip_rect;
import :edge_mode;
import :error;
import :resolved_state;
import :shader_binding;
import :material_run;
import :transform_2d;

namespace fungl::detail
{
    // Resolved ranges use the same triangle offsets as a retained layout.
    // Only changes in draw state introduce a new boundary.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ViewSchedule
    {
        struct Range
        {
            std::size_t firstTriangle{};
            Transform2D transform;
            std::optional<ClipRect> clip;
            ShaderBinding shader;
            BlendMode blend{BlendMode::Alpha};
            EdgeMode edges{EdgeMode::Hard};
        };

        // A reordered draw references the original vertex interval and retained
        // material run. Indices stay valid after releasing the CPU vertex pages.
        struct Draw
        {
            std::size_t first{};
            std::size_t end{};
            std::size_t view{};
            std::size_t material{std::dynamic_extent};
        };

        std::vector<Range> ranges;
        std::vector<Draw> draws;
        bool finalOnly{};
        std::optional<Error> error;
        std::size_t errorTriangle{std::dynamic_extent};

        // Advance the material cursor in painter order. Keep a run that spans the
        // next boundary so each binding sees its own portion of the same material.
        auto append(const ResolvedState& view, std::size_t first, std::size_t end, std::span<const MaterialRun>& materials) -> void
        {
            if (first >= end)
            {
                return;
            }

            if (!view.shader.isBuiltin())
            {
                for (auto cursor = first; cursor < end;)
                {
                    auto next = end;
                    const auto* material = NextMaterial(materials, cursor, next, view.edges);

                    if (material != nullptr && material->analytic() != nullptr)
                    {
                        error = MaterialRun::incompatibleShader();
                        errorTriangle = cursor;
                        return;
                    }

                    auto input = ShaderInput::Fill;

                    if (material != nullptr)
                    {
                        input = std::holds_alternative<std::shared_ptr<const TextMask>>(material->source) ? ShaderInput::Text : ShaderInput::Sprite;
                    }

                    if (!view.shader.supports(input))
                    {
                        error = IncompatibleShader(input);
                        errorTriangle = cursor;
                        return;
                    }

                    cursor = next;
                }
            }

            if (!std::empty(ranges))
            {
                const auto& previous = ranges.back();

                if (previous.transform == view.transform && previous.clip == view.clip && previous.shader == view.shader
                    && previous.blend == view.blend && previous.edges == view.edges)
                {
                    return;
                }
            }

            ranges.push_back({.firstTriangle = first,
                              .transform = view.transform,
                              .clip = view.clip,
                              .shader = view.shader,
                              .blend = view.blend,
                              .edges = view.edges});
        }
    };
}
