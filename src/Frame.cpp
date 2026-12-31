module;

#include <SDL3/SDL.h>

module fungl:frame;

import std;
import :draw_list;
import :error;
import :render_snapshot;
import :clip_rect;
import :shader_program;
import :shader_binding;
import :texture;
import :material_run;
import :transform_2d;
import :view_schedule;

namespace fungl::detail
{
    // The last immediate segment stays at a stable address while custom drawables record into it.
    // RenderTarget, RenderSurface and the renderer must share the same type across module partitions.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct Frame
    {
        struct Layer
        {
            DrawList before;
            std::shared_ptr<const RenderSnapshot> retained;
            Transform2D transform;
            std::optional<ClipRect> clip;
            std::shared_ptr<const ViewSchedule> views;
            // Set before upload and kept for redraw after releasing the CPU snapshot.
            std::size_t vertexSource{};
        };

        // The WebGPU budget and the renderer must agree on exactly which
        // submissions need a uniform push, including the first identity view.
        struct ViewBinding
        {
            std::optional<Transform2D> current;
            const ClipRect::Mask* mask{};

            [[nodiscard]] auto change(const Transform2D& view, const std::optional<ClipRect>& clip) noexcept -> bool
            {
                // The submitted frame owns the masks for the entire pass.
                const auto* next = clip ? clip->mask.get() : nullptr;

                const bool same = mask == next || (mask != nullptr && next != nullptr && mask->sameCircle(*next));
                mask = next;

                if (current == view && same)
                {
                    return false;
                }

                current = view;
                return true;
            }
        };

        // The fragment slot keeps its bytes until the next push, even when a
        // built-in pipeline that ignores it was used between two custom draws.
        struct FragmentBinding
        {
            std::span<const std::byte> current;

            [[nodiscard]] auto change(const BoundShader& binding) noexcept -> bool
            {
                const std::span<const std::byte> next{binding.parameters};

                if (std::empty(next) || std::data(next) == std::data(current) || std::ranges::equal(current, next))
                {
                    return false;
                }

                current = next;
                return true;
            }
        };

        // Only the first layerCount entries belong to this frame. The rest keep their storage for later frames.
        std::vector<Layer> layers;
        std::size_t layerCount{};
        DrawList immediate;
        bool usePainter{};

        [[nodiscard]] auto submitted() noexcept -> std::span<Layer>
        {
            return std::span{layers}.first(layerCount);
        }

        [[nodiscard]] auto submitted() const noexcept -> std::span<const Layer>
        {
            return std::span{layers}.first(layerCount);
        }

        auto append(std::shared_ptr<const RenderSnapshot> snapshot, Transform2D transform = {}, std::optional<ClipRect> clip = {},
                    std::shared_ptr<const ViewSchedule> views = {}) -> void
        {
            auto& layer = layerCount == std::size(layers) ? layers.emplace_back() : layers[layerCount];
            std::swap(immediate, layer.before);
            layer.retained = std::move(snapshot);
            layer.transform = transform;
            layer.clip = std::move(clip);
            layer.views = std::move(views);
            ++layerCount;
        }

        auto clear() noexcept -> void
        {
            immediate.clear();

            // Undo the swaps in reverse so that each segment gets its own storage back.
            for (auto& layer : submitted() | std::views::reverse)
            {
                layer.before.clear();
                layer.retained.reset();
                layer.views.reset();
                std::swap(immediate, layer.before);
            }

            layerCount = 0;
            usePainter = false;
        }

        [[nodiscard]] auto ordered(const Layer& layer) const noexcept -> bool
        {
            if (usePainter || !layer.views || std::empty(layer.views->draws))
            {
                return false;
            }

            return !layer.views->finalOnly || (&layer == &submitted().back() && std::empty(SubmittedTriangles(immediate)));
        }

        // The same retained list can be valid on one target and sample its own output on another.
        // Limit target-specific checks to the prefix before the first recorded failure.
        [[nodiscard]] static auto checkBindings(ShaderTarget target, const TextureResource* output, const auto& runs,
                                                std::span<const MaterialRun> materials, std::size_t limit) -> std::expected<void, Error>
        {
            auto feedback = limit;

            if (output != nullptr)
            {
                const auto found = std::ranges::find(materials, output, &MaterialRun::texture);

                if (found != std::end(materials))
                {
                    feedback = std::min(limit, found->firstTriangle);
                }
            }

            for (const auto& run : runs)
            {
                if (run.firstTriangle >= limit || run.firstTriangle > feedback)
                {
                    break;
                }

                const auto* binding = ShaderAccess::get(run.shader);

                if (binding != nullptr && binding->program->target != target)
                {
                    return std::unexpected{
                        Error{.code = ErrorCode::IncompatibleShader, .message = "Shader format or sample count does not match this render target"}};
                }
            }

            if (feedback < limit)
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "A render texture cannot sample itself"}};
            }

            return {};
        }

        [[nodiscard]] auto status(ShaderTarget target, const TextureResource* output) -> std::expected<void, Error>
        {
            const auto checkImmediate = [&](const DrawList& list) -> std::expected<void, Error>
            {
                if (auto result = checkBindings(target, output, ClipRuns(list), MaterialRuns(list), ErrorTriangle(list)); !result)
                {
                    return result;
                }

                return list.status();
            };

            for (const auto& layer : submitted())
            {
                if (auto result = checkImmediate(layer.before); !result)
                {
                    return result;
                }

                if (!layer.retained)
                {
                    continue;
                }

                const auto& layout = *layer.retained->layout;
                std::span<const ViewSchedule::Range> ranges;
                auto limit = layout.errorTriangle;

                if (layer.views)
                {
                    ranges = layer.views->ranges;
                    limit = std::min(limit, layer.views->errorTriangle);
                }

                if (auto result = checkBindings(target, output, ranges, layout.materials, limit); !result)
                {
                    return result;
                }

                if (layer.views && layer.views->error)
                {
                    return std::unexpected{*layer.views->error};
                }

                if (!layout.status)
                {
                    return layout.status;
                }
            }

            if (auto result = checkImmediate(immediate); !result)
            {
                return result;
            }

#ifdef __EMSCRIPTEN__
            // SDL WebGPU reserves a 32 KiB binding in each 1 MiB uniform buffer.
            constexpr auto lastOffset = (1024UZ * 1024) - (32 * 1024);

            if (!selectFragmentOrder(lastOffset))
            {
                return std::unexpected{Error{.code = ErrorCode::PresentationFailed, .message = "Too many fragment uniforms for a WebGPU frame"}};
            }

            constexpr auto maxViews = (lastOffset / UniformAlignment) + 1;

            if (countViews() > maxViews)
            {
                return std::unexpected{Error{.code = ErrorCode::PresentationFailed, .message = "Too many view changes for a WebGPU frame"}};
            }
#endif

            return {};
        }

#if defined(__EMSCRIPTEN__) || defined(FUNGL_RENDER_STATS)
        static constexpr auto UniformAlignment = 256UZ;

        // Grouping programs can increase fragment pushes. Fall back to the
        // original schedule if it lets this entire frame fit the device budget.
        [[nodiscard]] auto selectFragmentOrder(std::size_t lastOffset) noexcept -> bool
        {
            usePainter = false;

            if (fitsFragmentBudget(lastOffset))
            {
                return true;
            }

            usePainter = true;
            return fitsFragmentBudget(lastOffset);
        }

        [[nodiscard]] auto fitsFragmentBudget(std::size_t lastOffset) const noexcept -> bool
        {
            struct Budget
            {
                FragmentBinding fragment;
                std::size_t offset{};
            };

            Budget budget;
            const auto fits = [&](const ShaderBinding& shader)
            {
                if (const auto* binding = ShaderAccess::get(shader); binding && budget.fragment.change(*binding))
                {
                    // SDL reserves a 32 KiB binding at every 256-byte aligned offset.
                    if (budget.offset > lastOffset)
                    {
                        return false;
                    }

                    const auto slots = (std::size(budget.fragment.current) + UniformAlignment - 1) / UniformAlignment;
                    budget.offset += slots * UniformAlignment;
                }

                return true;
            };
            // Keep budget for clips that a resize could reveal on replay.
            const auto check = [&](const auto& run) { return (run.clip && run.clip->empty()) || fits(run.shader); };

            for (const auto& layer : submitted())
            {
                if (!std::ranges::all_of(ClipRuns(layer.before), check))
                {
                    return false;
                }

                if (ordered(layer))
                {
                    for (const auto& draw : layer.views->draws)
                    {
                        if (!check(layer.views->ranges[draw.view]))
                        {
                            return false;
                        }
                    }
                }
                else if (layer.views && !std::ranges::all_of(layer.views->ranges, check))
                {
                    return false;
                }
            }

            return std::ranges::all_of(ClipRuns(immediate), check);
        }

#endif

#ifdef __EMSCRIPTEN__
        // Match recordFrame's uniform changes without disturbing pending
        // snapshots or replacing the last successfully submitted frame.
        [[nodiscard]] auto countViews() const noexcept -> std::size_t
        {
            ViewBinding binding;
            std::size_t count{};
            const auto visit = [&](const Transform2D& view, const std::optional<ClipRect>& clip)
            {
                if (binding.change(view, clip))
                {
                    ++count;
                }
            };
            const auto visitImmediate = [&](const DrawList& list)
            {
                const auto view = SubmittedTransform(list);
                std::size_t end{};

                for (const auto& run : ClipRuns(list))
                {
                    if (run.firstTriangle > end)
                    {
                        visit(view, {});
                    }

                    visit(view, run.clip);
                    end = run.firstTriangle + run.triangleCount;
                }

                if (end < std::size(SubmittedTriangles(list)))
                {
                    visit(view, {});
                }
            };

            for (const auto& layer : submitted())
            {
                visitImmediate(layer.before);

                if (layer.retained && layer.retained->layout->count != 0)
                {
                    if (ordered(layer))
                    {
                        for (const auto& draw : layer.views->draws)
                        {
                            const auto& range = layer.views->ranges[draw.view];
                            visit(range.transform, range.clip);
                        }
                    }
                    else if (layer.views)
                    {
                        for (const auto& range : layer.views->ranges)
                        {
                            visit(range.transform, range.clip);
                        }
                    }
                    else
                    {
                        visit(layer.transform, layer.clip);
                    }
                }
            }

            visitImmediate(immediate);
            return count;
        }
#endif

        [[nodiscard]] auto empty() const noexcept -> bool
        {
            return layerCount == 0 && std::empty(SubmittedTriangles(immediate));
        }
    };
}
