export module fungl:texture_run;

import std;
export import :text_mask;
export import :texture;

namespace fungl::detail
{
    // DrawList records runs that the renderer and texture bindings consume.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct TextureRun
    {
        using Source = std::variant<std::shared_ptr<const TextMask>, std::shared_ptr<const TextureResource>>;

        std::size_t firstTriangle{};
        std::size_t triangleCount{};
        Source source;
    };

    // Consume one span of textured or untextured triangles up to the next
    // state change. A single texture run can cross several state boundaries.
    [[nodiscard]] inline auto NextTexture(std::span<const TextureRun>& runs, std::size_t first, std::size_t& end) noexcept -> const TextureRun*
    {
        while (!std::empty(runs) && runs.front().firstTriangle + runs.front().triangleCount <= first)
        {
            runs = runs.subspan(1);
        }

        if (std::empty(runs))
        {
            return nullptr;
        }

        const auto& run = runs.front();

        if (first < run.firstTriangle)
        {
            end = std::min(end, run.firstTriangle);
            return nullptr;
        }

        end = std::min(end, run.firstTriangle + run.triangleCount);
        return &run;
    }
}
