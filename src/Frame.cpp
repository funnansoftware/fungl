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

        std::vector<Layer> layers;
        DrawList immediate;

        auto append(std::shared_ptr<const RenderSnapshot> snapshot) -> void
        {
            auto& layer = layers.emplace_back();
            std::swap(immediate, layer.before);
            layer.retained = std::move(snapshot);
        }

        auto clear() noexcept -> void
        {
            layers.clear();
            immediate.clear();
        }

        [[nodiscard]] auto status() const -> std::expected<void, Error>
        {
            for (const auto& layer : layers)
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
            return std::empty(layers) && std::empty(immediate.triangles());
        }
    };
}
