export module fungl:line;

import std;
import :draw_list;
export import :edge_mode;
export import :line_cap;
export import :stroke_units;
import :graphics;
import :point;
import :triangle;

export namespace fungl
{
    struct Line
    {
        Point start{};
        Point end{};
        float thickness{1.0F};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        LineCap cap{LineCap::Flat};
        StrokeUnits units{StrokeUnits::Local};
        std::optional<EdgeMode> edges = std::nullopt;

        constexpr auto draw(DrawList& list) const -> void
        {
            const float dx = end.x - start.x;
            const float dy = end.y - start.y;
            const float length = std::hypot(dx, dy);

            if (length == 0 || !std::isfinite(length) || thickness <= 0 || !std::isfinite(thickness))
            {
                return;
            }

            const float halfThickness = thickness * 0.5F;
            const Point offset{.x = dy / length * halfThickness, .y = -dx / length * halfThickness};
            const Point extension = cap == LineCap::Flat ? Point{} : Point{.x = -offset.y, .y = offset.x};
            const auto from = start - extension;
            const auto to = end + extension;
            const auto mode = edges ? edges : list.edges_;
            const bool canFill = rectangular();

            if (canFill && mode == EdgeMode::Hard)
            {
                list.draw(Triangle{from + offset, to + offset, to - offset, color});
                list.draw(Triangle{from + offset, to - offset, from - offset, color});
                return;
            }

            // The same quad supplies bounds and a transformed basis for the instance
            // shader. Only round caps and pixel strokes need extra shape parameters.
            const auto vertex = [&](Point p) { return Vertex{.x = p.x, .y = p.y, .color = color}; };
            std::array quad{vertex(from + offset), vertex(to + offset), vertex(to - offset), vertex(from - offset)};

            if (!canFill)
            {
                quad[0].texCoord = {.x = units == StrokeUnits::Pixels ? thickness : 0.0F, .y = static_cast<float>(cap)};
                quad[1].texCoord = {.x = length, .y = thickness};
            }

            list.drawAnalytic(quad, {.edges = mode, .canFill = canFill && !mode});
        }

    private:
        friend class RenderTarget;

        [[nodiscard]] constexpr auto rectangular() const noexcept -> bool
        {
            return units == StrokeUnits::Local && cap != LineCap::Round;
        }
    };
}
