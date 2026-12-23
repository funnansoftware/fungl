module fungl:frame;

import std;
import :draw_list;
import :error;
import :render_snapshot;
import :render_state;

namespace fungl::detail
{
    // The last immediate segment stays at a stable address while custom drawables record into it.
    // Window, Surface and the renderer must share the same type across module partitions.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct Frame
    {
        struct Layer
        {
            DrawList before;
            std::shared_ptr<const RenderSnapshot> retained;
            RenderState state;
        };

        // The WebGPU budget and the renderer must agree on exactly which
        // submissions need a uniform push, including the first identity view.
        struct ViewBinding
        {
            std::optional<Transform2D> current;

            [[nodiscard]] auto change(const Transform2D& view) noexcept -> bool
            {
                if (current == view)
                {
                    return false;
                }

                current = view;
                return true;
            }
        };

        // Only the first layerCount entries belong to this frame. The rest keep their storage for later frames.
        std::vector<Layer> layers;
        std::size_t layerCount{};
        DrawList immediate;

        [[nodiscard]] auto submitted() noexcept -> std::span<Layer>
        {
            return std::span{layers}.first(layerCount);
        }

        [[nodiscard]] auto submitted() const noexcept -> std::span<const Layer>
        {
            return std::span{layers}.first(layerCount);
        }

        auto append(std::shared_ptr<const RenderSnapshot> snapshot, RenderState state = {}) -> void
        {
            auto& layer = layerCount == std::size(layers) ? layers.emplace_back() : layers[layerCount];
            std::swap(immediate, layer.before);
            layer.retained = std::move(snapshot);
            layer.state = state;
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
                std::swap(immediate, layer.before);
            }

            layerCount = 0;
        }

        [[nodiscard]] auto status() const -> std::expected<void, Error>
        {
            for (const auto& layer : submitted())
            {
                if (auto result = layer.before.status(); !result)
                {
                    return result;
                }

                if (layer.retained && !layer.retained->layout->status)
                {
                    return layer.retained->layout->status;
                }
            }

            if (auto result = immediate.status(); !result)
            {
                return result;
            }

#ifdef __EMSCRIPTEN__
            // SDL WebGPU uses 256-byte offsets into a 1 MiB vertex uniform
            // buffer. Its entire 32 KiB binding must fit at the last offset.
            constexpr auto maxViews = ((1024UZ * 1024 - 32 * 1024) / 256) + 1;

            if (layerCount > (maxViews - 1) / 2 && countViews() > maxViews)
            {
                return std::unexpected{Error{.code = ErrorCode::PresentationFailed, .message = "Too many view changes for a WebGPU frame"}};
            }
#endif

            return {};
        }

#ifdef __EMSCRIPTEN__
        // Match recordFrame's uniform changes without disturbing pending
        // snapshots or replacing the last successfully submitted frame.
        [[nodiscard]] auto countViews() const noexcept -> std::size_t
        {
            ViewBinding binding;
            std::size_t count{};
            const auto visit = [&](const Transform2D& view)
            {
                if (binding.change(view))
                {
                    ++count;
                }
            };

            for (const auto& layer : submitted())
            {
                if (!std::empty(SubmittedTriangles(layer.before)))
                {
                    visit(SubmittedTransform(layer.before));
                }

                if (layer.retained && layer.retained->layout->count != 0)
                {
                    visit(layer.state.transform);
                }
            }

            if (!std::empty(SubmittedTriangles(immediate)))
            {
                visit(SubmittedTransform(immediate));
            }

            return count;
        }
#endif

        [[nodiscard]] auto empty() const noexcept -> bool
        {
            return layerCount == 0 && std::empty(SubmittedTriangles(immediate));
        }
    };
}
