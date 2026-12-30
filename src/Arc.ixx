export module fungl:arc;

import std;
import :draw_list;
import :edge_mode;
import :graphics;
import :line_cap;
import :point;
import :stroke_units;
import :transform_2d;

export namespace fungl
{
    struct Arc
    {
        Point center{};
        float radius{};
        // Degrees clockwise from the positive x axis. Negative sweeps run backwards.
        float startAngle{};
        float sweepAngle{};
        float thickness{1.0F};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        LineCap cap{LineCap::Flat};
        StrokeUnits units{StrokeUnits::Local};
        std::optional<EdgeMode> edges = std::nullopt;

        auto draw(DrawList& list) const -> void
        {
            if (radius <= 0 || thickness <= 0 || sweepAngle == 0 || !std::isfinite(startAngle) || !std::isfinite(sweepAngle))
            {
                return;
            }

            constexpr float turn = 360;
            const float sweep = std::min(std::abs(sweepAngle), turn);
            const float half = thickness * 0.5F;
            const float outer = radius + half;
            const float extent = sweep < turn && cap == LineCap::Square ? std::hypot(outer, half) : outer;

            if (!std::isfinite(std::abs(center.x) + extent) || !std::isfinite(std::abs(center.y) + extent))
            {
                return;
            }

            auto quad = DrawList::curveQuad(center, {.x = extent, .y = extent}, color);
            // Analytic.slang uses the sign of the half width for physical pixels.
            quad[0].texCoord = {.x = -2, .y = static_cast<float>(cap)};
            quad[1].texCoord = {.x = radius, .y = units == StrokeUnits::Pixels ? -half : half};
            quad[2].texCoord = {.x = extent, .y = sweep};

            if (sweep < turn)
            {
                // Store both boundary rays in clockwise order, including across zero.
                const float start = std::remainder(startAngle, turn);
                const auto from = Transform2D::rotation(start + std::min(0.0F, sweepAngle));
                const auto to = Transform2D::rotation(start + std::max(0.0F, sweepAngle));
                quad[1].color = {.r = from.xx, .g = from.yx, .b = to.xx, .a = to.yx};
            }

            list.drawAnalytic(quad, {.edges = edges ? edges : list.edges_});
        }
    };
}
