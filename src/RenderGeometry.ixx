export module fungl:render_geometry;

import std;
import :bounds;
import :draw_list;
import :edge_mode;
import :error;
import :graphics;
import :point;
import :prepared_stroke;
import :transform_2d;

namespace fungl::detail
{
    // A capture owns local positions. Only the snapshot stores transformed vertices.
    // RenderList and its template callers must agree on this type across partitions.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct RenderGeometry
    {
        struct Quad
        {
            std::array<Point, 4> corners;
            Color color;
        };

        struct Fan
        {
            Point center;
            Color color;
            std::vector<Point> contour;
            float inheritedRadius{};
        };

        struct Stroke
        {
            PreparedStroke geometry;
            Color color;
        };

        std::variant<DrawList, Quad, Fan, Stroke> data;
        std::unique_ptr<RenderGeometry> smooth = nullptr;

        [[nodiscard]] auto inheritsCurveEdges() const noexcept -> bool;
        auto prepareSmooth() -> void;

        [[nodiscard]] auto selected(EdgeMode edges) const noexcept -> const RenderGeometry&
        {
            return edges == EdgeMode::Smooth && smooth ? *smooth : *this;
        }

        [[nodiscard]] auto status() const -> std::expected<void, Error>
        {
            if (const auto* list = std::get_if<DrawList>(&data))
            {
                return list->status();
            }

            return {};
        }

        [[nodiscard]] auto errorTriangle() const noexcept -> std::size_t
        {
            const auto* list = std::get_if<DrawList>(&data);
            return list != nullptr ? ErrorTriangle(*list) : 0;
        }

        [[nodiscard]] auto count() const noexcept -> std::size_t;
        [[nodiscard]] auto localBounds() const noexcept -> Bounds;
        [[nodiscard]] auto materials() const noexcept -> std::span<const MaterialRun>;
        [[nodiscard]] auto sameLayout(const RenderGeometry& other) const -> bool;
        auto write(std::span<Triangle> destination, std::size_t first, const Transform2D& transform) const noexcept -> void;
    };
}
