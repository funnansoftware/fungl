#include "Instrument.h"

namespace aa
{
    namespace
    {
        using fungl::Color;
        using fungl::Point;
        using fungl::Vertex;
        constexpr float Turn = 2 * std::numbers::pi_v<float>;
        constexpr Color Grid{.r = 0.12F, .g = 0.49F, .b = 0.52F};
        constexpr Color Cyan{.r = 0.27F, .g = 0.86F, .b = 1};
        constexpr Color Mint{.r = 0.36F, .g = 1, .b = 0.71F};
        constexpr Color Amber{.r = 1, .g = 0.72F, .b = 0.25F};

        [[nodiscard]] auto Direction(float angle) -> Point
        {
            return {.x = std::cos(angle), .y = std::sin(angle)};
        }

        auto Radar(std::vector<Stroke>& panel, float phase) -> void
        {
            constexpr Point center{.x = 490, .y = 540};
            constexpr float radius = 420;
            constexpr int rings = 4;
            constexpr int ticks = 120;
            constexpr int majorInterval = 5;
            constexpr float majorLength = 23;
            constexpr float minorLength = 9;
            constexpr float rimWidth = 2;

            for (int ring = 1; ring <= rings; ++ring)
            {
                panel.push_back({.start = center,
                                 .end = {},
                                 .radius = radius * static_cast<float>(ring) / rings,
                                 .width = ring == rings ? rimWidth : 1.0F,
                                 .color = ring == rings ? Cyan : Grid});
            }

            for (int tick = 0; tick < ticks; ++tick)
            {
                const auto ray = Direction(static_cast<float>(tick) * Turn / ticks);
                const bool major = tick % majorInterval == 0;
                const auto edge = center + ray * radius;
                panel.push_back({.start = edge - ray * (major ? majorLength : minorLength), .end = edge, .width = 1, .color = major ? Cyan : Grid});
            }

            constexpr float initialAngle = -0.94F;
            const auto sweep = Direction(initialAngle + phase);
            panel.push_back({.start = center, .end = center + sweep * radius, .width = 2, .color = Mint});

            // Distribute synthetic tracks along a spiral with different headings.
            constexpr int tracks = 18;
            constexpr float angleStep = 2.4F;
            constexpr float separation = 87;
            constexpr float marker = 12;
            constexpr float leader = 37;
            constexpr int diamondInterval = 3;
            constexpr std::array corners{Point{.y = -marker}, Point{.x = marker}, Point{.y = marker}, Point{.x = -marker}, Point{.y = -marker}};

            for (int i = 1; i <= tracks; ++i)
            {
                const float angle = angleStep * static_cast<float>(i);
                const auto position = center + Direction(angle + phase) * (separation * std::sqrt(static_cast<float>(i)));
                const auto heading = Direction(2 * angle);
                const bool diamond = i % diamondInterval == 0;
                panel.push_back(
                    {.start = position + heading * marker, .end = position + heading * leader, .width = 1, .color = diamond ? Amber : Mint});

                if (diamond)
                {
                    for (const auto side : std::views::iota(1UZ, std::size(corners)))
                    {
                        panel.push_back({.start = position + corners[side - 1], .end = position + corners[side], .width = 2, .color = Amber});
                    }
                }
                else
                {
                    panel.push_back({.start = position, .end = {}, .radius = marker, .width = 2, .color = Mint});
                }
            }
        }

        auto FlightDisplay(std::vector<Stroke>& panel, float phase) -> void
        {
            constexpr Point center{.x = 1450, .y = 540};
            constexpr float bank = -0.18F;
            constexpr float pitch = 49;
            constexpr float travel = 60;
            constexpr float rate = 4;
            const auto tangent = Direction(bank + (phase * 0.5F));
            const Point normal{.x = -tangent.y, .y = tangent.x};
            const auto horizon = center + normal * (pitch + (travel * std::sin(rate * phase)));
            constexpr float gap = 35;
            constexpr float step = 58;
            constexpr float span = 324;
            constexpr float rung = 134;
            constexpr int steps = 5;
            constexpr float reticle = 14;

            for (const float side : {-1.0F, 1.0F})
            {
                const auto along = tangent * side;
                panel.push_back({.start = horizon + along * gap, .end = horizon + along * span, .width = 2, .color = Cyan});

                for (int i = -steps; i <= steps; ++i)
                {
                    if (i != 0)
                    {
                        const auto origin = horizon + normal * (step * static_cast<float>(i));
                        const auto tip = origin + along * (i % 2 == 0 ? rung : rung * 0.5F);
                        panel.push_back({.start = origin + along * gap, .end = tip, .width = 1, .color = Mint});
                    }
                }

                // Fixed tapes and flight path marker stay level while the horizon rolls.
                constexpr float tape = 360;
                constexpr float spacing = 22;
                constexpr int marks = 16;
                constexpr int major = 4;
                constexpr float tick = 14;

                for (int i = -marks; i <= marks; ++i)
                {
                    const auto origin = center + Point{.x = tape * side, .y = spacing * static_cast<float>(i)};
                    const auto length = i % major == 0 ? 2 * tick : tick;
                    panel.push_back({.start = origin, .end = origin + Point{.x = side * length}, .width = 1, .color = Grid});
                }

                constexpr float wing = 60;
                panel.push_back({.start = center + Point{.x = reticle * side}, .end = center + Point{.x = wing * side}, .width = 2, .color = Amber});
            }

            panel.push_back({.start = center, .end = {}, .radius = reticle, .width = 2, .color = Amber});
            panel.push_back({.start = center - Point{.y = reticle}, .end = center - Point{.y = 2 * reticle}, .width = 2, .color = Amber});
        }

        [[nodiscard]] auto At(Point position, Color color, Point local = {}) -> Vertex
        {
            return {.x = position.x, .y = position.y, .color = color, .texCoord = local};
        }

        using Quad = std::array<Vertex, 4>;

        auto Fill(fungl::DrawList& list, const Quad& vertices) -> void
        {
            list.draw(fungl::Triangle{vertices[0], vertices[1], vertices[2]});
            list.draw(fungl::Triangle{vertices[0], vertices[2], vertices[3]});
        }

        // Stitch radial strips including the seam. Keep the first and last edges bit-identical.
        auto Ring(fungl::DrawList& list, int segments, const auto& sample) -> void
        {
            const auto first = sample(Point{.x = 1});
            auto previous = first;

            for (int segment = 1; segment <= segments; ++segment)
            {
                const auto next = segment == segments ? first : sample(Direction(Turn * static_cast<float>(segment) / static_cast<float>(segments)));

                for (const auto i : std::views::iota(1UZ, std::size(next)))
                {
                    if (previous[i].x != previous[i - 1].x || previous[i].y != previous[i - 1].y)
                    {
                        Fill(list, {previous[i - 1], previous[i], next[i], next[i - 1]});
                    }
                }

                previous = next;
            }
        }

        [[nodiscard]] auto RingSegments(float radius) -> int
        {
            // Keep the chord error near 0.02 pixels, independently of panel scale.
            constexpr float density = 16;
            return static_cast<int>(std::ceil(density * std::sqrt(radius)));
        }

        auto FringeRing(fungl::DrawList& list, const Stroke& stroke) -> void
        {
            const float core = (stroke.width - 1) * 0.5F;
            const float outer = core + 1;
            auto transparent = stroke.color;
            transparent.a = 0;
            Ring(list, RingSegments(stroke.radius),
                 [&](Point ray)
                 {
                     const auto edge = stroke.start + ray * stroke.radius;
                     return Quad{At(edge - ray * outer, transparent), At(edge - ray * core, stroke.color), At(edge + ray * core, stroke.color),
                                 At(edge + ray * outer, transparent)};
                 });
        }

        auto FringeLine(fungl::DrawList& list, const Stroke& stroke) -> void
        {
            const auto along = fungl::Normalize(stroke.end - stroke.start);
            const Point normal{.x = -along.y, .y = along.x};
            const auto box = [&](float offset, Color color)
            {
                const auto start = stroke.start - along * offset;
                const auto end = stroke.end + along * offset;
                const auto edge = normal * ((0.5F * stroke.width) + offset);
                return Quad{At(start - edge, color), At(end - edge, color), At(end + edge, color), At(start + edge, color)};
            };
            const auto inner = box(-0.5F, stroke.color);
            auto transparent = stroke.color;
            transparent.a = 0;
            const auto outer = box(0.5F, transparent);

            if (stroke.width > 1)
            {
                Fill(list, inner);
            }

            for (const auto i : std::views::iota(0UZ, std::size(inner)))
            {
                const auto next = (i + 1) % std::size(inner);
                Fill(list, {inner[i], inner[next], outer[next], outer[i]});
            }
        }

        // The benchmark uses opaque strokes. Carry signed width in the spare alpha lane.
        auto Analytic(fungl::DrawList& list, const Stroke& stroke) -> void
        {
            auto data = stroke.color;
            const float extent = (0.5F * stroke.width) + 1;

            if (stroke.radius > 0)
            {
                // A coarse annulus bounds the shader work. Circumscribe the outer edge.
                constexpr int segments = 16;
                data.a = -stroke.width;
                const auto outer = (stroke.radius + extent) / std::cos(std::numbers::pi_v<float> / segments);
                const auto inner = std::max(0.0F, stroke.radius - extent);
                Ring(list, segments,
                     [&](Point ray)
                     {
                         const auto at = [&](Point offset) { return At(stroke.start + offset, data, offset / stroke.radius); };
                         return std::array{at(ray * inner), at(ray * outer)};
                     });
                return;
            }

            data.a = stroke.width;
            const auto delta = stroke.end - stroke.start;
            const auto length = fungl::Length(delta);
            const auto along = delta / length;
            const auto edge = Point{.x = -along.y, .y = along.x} * extent;
            const auto start = stroke.start - along;
            const auto end = stroke.end + along;
            const float cap = 1 + (2 / length);
            Fill(list, {At(start - edge, data, {.x = -cap, .y = -extent}), At(end - edge, data, {.x = cap, .y = -extent}),
                        At(end + edge, data, {.x = cap, .y = extent}), At(start + edge, data, {.x = -cap, .y = extent})});
        }

        auto Solid(fungl::DrawList& list, const Stroke& stroke, Geometry geometry) -> void
        {
            if (stroke.radius <= 0)
            {
                list.draw(fungl::Line{.start = stroke.start, .end = stroke.end, .thickness = stroke.width, .color = stroke.color});
                return;
            }

            const float half = stroke.width / 2;

            if (geometry == Geometry::Fine)
            {
                // Match the fringe mesh's angles, with a solid strip and no transparent interior.
                Ring(list, RingSegments(stroke.radius),
                     [&](Point ray)
                     {
                         const auto edge = stroke.start + ray * stroke.radius;
                         return std::array{At(edge - ray * half, stroke.color), At(edge + ray * half, stroke.color)};
                     });
                return;
            }

            list.draw(fungl::Circle{.center = stroke.start,
                                    .radius = stroke.radius + half,
                                    .color = {.a = 0},
                                    .outline = {.color = stroke.color, .thickness = stroke.width}});
        }
    }

    auto Panel(fungl::Size size, std::size_t frame) -> std::vector<Stroke>
    {
        constexpr Point design{.x = 1920, .y = 1080};
        constexpr float rate = 0.0014F;
        const auto phase = static_cast<float>(frame) * rate;
        std::vector<Stroke> panel;
        Radar(panel, phase);
        FlightDisplay(panel, phase);

        // Screen-space stroke widths stay at one and two pixels.
        const Point extent{.x = static_cast<float>(size.width), .y = static_cast<float>(size.height)};
        const auto scale = std::min(extent.x / design.x, extent.y / design.y);
        const auto offset = (extent - design * scale) * 0.5F;

        for (auto& stroke : panel)
        {
            stroke.start = offset + stroke.start * scale;
            stroke.end = offset + stroke.end * scale;
            stroke.radius *= scale;
        }

        return panel;
    }

    auto Instrument::draw(fungl::DrawList& list) const -> void
    {
        for (const auto& stroke : strokes)
        {
            if (stroke.width <= 0 || (stroke.radius <= 0 && stroke.start == stroke.end))
            {
                continue;
            }

            switch (geometry)
            {
                case Geometry::Plain:
                case Geometry::Fine:
                    Solid(list, stroke, geometry);
                    break;
                case Geometry::Fringe:
                    if (stroke.radius > 0)
                    {
                        FringeRing(list, stroke);
                    }
                    else
                    {
                        FringeLine(list, stroke);
                    }

                    break;
                case Geometry::Analytic:
                    Analytic(list, stroke);
                    break;
            }
        }
    }
}
