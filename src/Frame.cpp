module fungl:frame;

import std;
import :draw_list;
import :error;
import :render_snapshot;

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

        auto append(std::shared_ptr<const RenderSnapshot> snapshot) -> void
        {
            auto& layer = layerCount == std::size(layers) ? layers.emplace_back() : layers[layerCount];
            std::swap(immediate, layer.before);
            layer.retained = std::move(snapshot);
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

            return immediate.status();
        }

        [[nodiscard]] auto empty() const noexcept -> bool
        {
            return layerCount == 0 && std::empty(immediate.triangles());
        }
    };
}
