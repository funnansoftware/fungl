export module fungl:material_run;

import std;
import :edge_mode;
import :error;
import :point;
export import :text_mask;
export import :texture;

export namespace fungl::detail
{
    // Each path has its own records. Optional gradient records follow the
    // normalized cubic edges of a fill, or start at record zero for a stroke.
    using PathRecords = std::vector<std::array<Point, 4>>;
}

namespace fungl::detail
{
    // DrawList records runs that the renderer and texture bindings consume.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct MaterialRun
    {
        // Retained quads can inherit a different edge mode on every replay.
        // A local rectangle can join the surrounding fill when drawn hard.
        struct Analytic
        {
            std::optional<EdgeMode> edges;
            bool canFill{};
            std::shared_ptr<const PathRecords> path = nullptr;

            [[nodiscard]] auto operator==(const Analytic&) const noexcept -> bool = default;
        };

        using Source = std::variant<std::shared_ptr<const TextMask>, std::shared_ptr<const TextureResource>, Analytic>;

        std::size_t firstTriangle{};
        std::size_t triangleCount{};
        Source source;

        [[nodiscard]] auto texture() const noexcept -> const TextureResource*
        {
            const auto* resource = std::get_if<std::shared_ptr<const TextureResource>>(&source);
            return resource != nullptr ? resource->get() : nullptr;
        }

        [[nodiscard]] auto analytic() const noexcept -> const Analytic*
        {
            return std::get_if<Analytic>(&source);
        }

        [[nodiscard]] auto hasPathBuffer() const noexcept -> bool
        {
            const auto* shape = analytic();
            return shape != nullptr && shape->path != nullptr;
        }

        [[nodiscard]] static auto incompatibleShader() -> Error
        {
            return {.code = ErrorCode::IncompatibleShader, .message = "Analytic shapes require the built-in shader"};
        }

        [[nodiscard]] auto sameSource(const MaterialRun& other) const noexcept -> bool
        {
            // Keep comparisons in the draw loop free of throwing variant access.
            if (const auto* shape = analytic())
            {
                const auto* next = other.analytic();
                return next != nullptr && *shape == *next;
            }

            if (const auto* mask = std::get_if<std::shared_ptr<const TextMask>>(&source))
            {
                const auto* next = std::get_if<std::shared_ptr<const TextMask>>(&other.source);
                return next != nullptr && *mask == *next;
            }

            return source.index() == other.source.index() && texture() == other.texture();
        }
    };

    // A material can cross view boundaries. Only consume a skipped fill
    // completely when the current view covers its entire remaining range.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    [[nodiscard]] inline auto NextMaterial(std::span<const MaterialRun>& runs, std::size_t first, std::size_t& end, EdgeMode edges) noexcept
        -> const MaterialRun*
    {
        while (!std::empty(runs) && runs.front().firstTriangle < end)
        {
            const auto& run = runs.front();
            const auto limit = run.firstTriangle + run.triangleCount;
            const auto* shape = run.analytic();

            const bool fill = shape != nullptr && shape->canFill && shape->edges.value_or(edges) != EdgeMode::Smooth;

            if (limit > first && !fill)
            {
                if (first < run.firstTriangle)
                {
                    end = run.firstTriangle;
                    return nullptr;
                }

                end = std::min(end, limit);
                return &run;
            }

            if (limit > end)
            {
                break;
            }

            runs = runs.subspan(1);
        }

        return nullptr;
    }
}
