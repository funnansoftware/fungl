#include "Radar.h"

#include "Drawing.h"
#include "Track.h"

namespace panel
{
    namespace
    {
        using fungl::Color;
        using fungl::Point;
        using fungl::RenderTarget;
        using fungl::Transform2D;
        constexpr Color Grid{.r = 0.09F, .g = 0.29F, .b = 0.31F};
        constexpr Color Bearing{.r = 0.26F, .g = 0.60F, .b = 0.6F};
        constexpr float Radius = PanelLayout::Radius;
        constexpr int Turn = 360;

        [[nodiscard]] auto Ray(float angle) -> Point
        {
            return Transform2D::rotation(angle).apply({.y = -1});
        }

        auto Sweep(RenderTarget& target, float seconds) -> void
        {
            constexpr float degreesPerSecond = 42;
            constexpr float start = 34;
            constexpr int trail = 64;
            constexpr float opacity = 0.31F;
            const float angle = start + (seconds * degreesPerSecond);
            const auto tip = [angle](int offset)
            {
                const Point point = Ray(angle - static_cast<float>(offset)) * Radius;
                const float fade = 1 - (static_cast<float>(offset) / trail);
                auto color = Mint;
                color.a = opacity * fade * fade;
                return fungl::Vertex{.x = point.x, .y = point.y, .color = color};
            };
            constexpr fungl::Vertex origin{.color = {.r = Mint.r, .g = Mint.g, .b = Mint.b, .a = 0}};
            auto previous = tip(0);

            for (int i = 1; i <= trail; ++i)
            {
                const auto next = tip(i);
                target.draw(fungl::Triangle{origin, previous, next});
                previous = next;
            }

            Line(target, {}, Ray(angle) * Radius, Mint, 2);
        }

        auto GridAndSweep(RenderTarget& target, const InstrumentPanel& instruments) -> void
        {
            constexpr Color glass{.r = 0.02F, .g = 0.105F, .b = 0.13F};
            constexpr int rings = 4;
            constexpr int tickStep = 3;
            constexpr int majorStep = 15;
            constexpr int spokeStep = 45;
            constexpr float majorLength = 12;
            constexpr float minorLength = 5;
            target.draw(fungl::Circle{.radius = Radius, .color = glass});

            for (int angle = 0; angle < Turn; angle += tickStep)
            {
                const auto ray = Ray(static_cast<float>(angle));
                const bool major = angle % majorStep == 0;

                if (angle % spokeStep == 0)
                {
                    Line(target, {}, ray * Radius, Grid);
                }

                Line(target, ray * (Radius - (major ? majorLength : minorLength)), ray * Radius, major ? Cyan : Bearing);
            }

            for (int i = 1; i < rings; ++i)
            {
                const float radius = Radius * static_cast<float>(i) / rings;
                target.draw(fungl::Arc{.radius = radius, .sweepAngle = Turn, .color = Grid});
                constexpr float digits = 10.5F;
                constexpr float offset = 17;
                Label(target, {.x = -offset, .y = -radius + digits}, std::format("{:g}", static_cast<float>(instruments.range() * i) / rings), Muted,
                      digits);
            }

            Sweep(target, instruments.time());
        }

        auto Ownship(RenderTarget& target, float heading) -> void
        {
            const fungl::RenderScope pose{target, {.transform = Transform2D::rotation(heading)}};
            constexpr float fuselage = 12;
            constexpr float wing = 11;
            constexpr float tail = 5;
            constexpr float stroke = 3;
            Line(target, {.y = -fuselage}, {.y = fuselage}, White, stroke);
            Line(target, {.x = -wing}, {.x = wing}, White, stroke);
            Line(target, {.x = -tail, .y = fuselage - 2}, {.x = tail, .y = fuselage - 2}, White, 2);
        }

        auto Marker(RenderTarget& target, Point direction, bool selected) -> void
        {
            constexpr float radius = 6;
            constexpr float vectorLength = 21;
            const auto color = selected ? Amber : Mint;
            Line(target, direction * radius, direction * vectorLength, color, 2);

            if (selected)
            {
                constexpr float arm = 9;
                constexpr std::array points{Point{.y = -arm}, Point{.x = arm}, Point{.y = arm}, Point{.x = -arm}, Point{.y = -arm}};

                for (const auto i : std::views::iota(1UZ, std::size(points)))
                {
                    Line(target, points[i - 1], points[i], color, 2);
                }
            }
            else
            {
                target.draw(fungl::Circle{.radius = radius, .color = Night, .outline = {.color = color, .thickness = 2}});
            }
        }

        [[nodiscard]] auto PlaceLabel(Point center, fungl::Size size, const std::vector<fungl::Bounds>& occupied) -> std::optional<fungl::Bounds>
        {
            constexpr float gap = 12;
            const auto width = static_cast<float>(size.width);
            const auto height = static_cast<float>(size.height);
            const float right = center.x + gap;
            const float left = center.x - gap - width;
            const float above = center.y - height - 2;
            const float below = center.y + 2;

            for (const Point corner :
                 {Point{.x = right, .y = above}, Point{.x = left, .y = above}, Point{.x = right, .y = below}, Point{.x = left, .y = below}})
            {
                const fungl::Bounds box{.left = corner.x, .top = corner.y, .right = corner.x + width, .bottom = corner.y + height};
                const Point farthest{.x = std::max(std::abs(box.left), std::abs(box.right)), .y = std::max(std::abs(box.top), std::abs(box.bottom))};

                if (fungl::Length(farthest) < Radius && std::ranges::none_of(occupied, [&](const auto& item) { return box.intersects(item); }))
                {
                    return box;
                }
            }

            return std::nullopt;
        }
    }

    Radar::Radar(const fungl::Font* font)
    {
        for (const auto& track : Traffic())
        {
            auto& label = labels_.emplace_back(font != nullptr ? fungl::Text{*font} : fungl::Text{});
            label.text = track.callSign;
            label.scale = font != nullptr ? 1 : 2;
        }
    }

    auto Radar::draw(RenderTarget& target, const PanelLayout& layout, const InstrumentPanel& instruments, float density) -> void
    {
        const auto range = static_cast<float>(instruments.range());
        const float seconds = instruments.time();
        const float units = range / Radius;
        const fungl::RenderScope world{target, layout.radar(range)};

        // The camera measures distance in nautical miles. Cancel just the range
        // magnification for the overlay, keeping the window's display scale.
        const auto fixed = Transform2D::scaling(units, units);
        {
            const fungl::RenderScope overlay{target, {.transform = fixed}};
            GridAndSweep(target, instruments);
            Ownship(target, instruments.flight().heading);
        }

        constexpr float pad = 11;
        constexpr fungl::Bounds aircraft{.left = -16, .top = -16, .right = 16, .bottom = 16};
        std::vector occupied{aircraft};
        const auto tracks = Traffic();
        const float rasterScale = layout.frame(Portal::Radar).transform.xx * density;
        occupied.reserve(1 + (2 * std::size(tracks)));

        for (const auto& track : tracks)
        {
            const auto center = track.position(seconds) / units;
            occupied.push_back({.left = center.x - pad, .top = center.y - pad, .right = center.x + pad, .bottom = center.y + pad});
        }

        for (const auto& [i, track, label] : std::views::zip(std::views::iota(0UZ), tracks, labels_))
        {
            const auto position = track.position(seconds);
            const auto center = position / units;
            constexpr float margin = 24;

            const auto distance = fungl::Length(center);

            if (distance > Radius + margin)
            {
                continue;
            }

            const fungl::RenderScope symbol{target, {.transform = Transform2D::translation(position) * fixed}};
            const bool selected = instruments.selected() == i;
            Marker(target, track.direction(seconds), selected);

            if (distance > Radius)
            {
                continue;
            }

            label.rasterScale = rasterScale;
            label.color = selected ? Amber : Mint;
            const auto size = label.size();

            if (!size)
            {
                // Let display() report the preparation error on the same frame.
                target.draw(label);
                continue;
            }

            if (const auto box = PlaceLabel(center, *size, occupied))
            {
                occupied.push_back(*box);
                label.position = Point{.x = box->left, .y = box->top} - center;
                target.draw(label);
            }
        }
    }
}
