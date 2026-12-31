#include "Radar.h"

#include "Drawing.h"
#include "InstrumentPanel.h"
#include "PanelLayout.h"
#include "Track.h"

namespace panel
{
    namespace
    {
        using fungl::Color;
        using fungl::DrawList;
        using fungl::Point;
        using fungl::Transform2D;
        using fungl::scene::NodeId;
        using fungl::scene::Scene;
        constexpr Color Grid{.r = 0.09F, .g = 0.29F, .b = 0.31F};
        constexpr Color Bearing{.r = 0.26F, .g = 0.60F, .b = 0.6F};
        constexpr float Radius = PanelLayout::Radius;
        constexpr int Turn = 360;
        constexpr int Rings = 4;
        constexpr float MarkerRadius = 6;

        [[nodiscard]] auto Ray(float angle) -> Point
        {
            return Transform2D::rotation(angle).apply({.y = -1});
        }

        auto Sweep(DrawList& target) -> void
        {
            constexpr float angle = 34;
            constexpr int trail = 64;
            constexpr float opacity = 0.31F;
            const auto tip = [](int offset)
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

        auto DrawGrid(DrawList& target) -> void
        {
            constexpr Color glass{.r = 0.02F, .g = 0.105F, .b = 0.13F};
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

            for (int i = 1; i < Rings; ++i)
            {
                const float radius = Radius * static_cast<float>(i) / Rings;
                target.draw(fungl::Arc{.radius = radius, .sweepAngle = Turn, .color = Grid});
            }
        }

        auto Ownship(DrawList& target) -> void
        {
            constexpr float fuselage = 12;
            constexpr float wing = 11;
            constexpr float tail = 5;
            constexpr float stroke = 3;
            Line(target, {.y = -fuselage}, {.y = fuselage}, White, stroke);
            Line(target, {.x = -wing}, {.x = wing}, White, stroke);
            Line(target, {.x = -tail, .y = fuselage - 2}, {.x = tail, .y = fuselage - 2}, White, 2);
        }

        [[nodiscard]] auto Course(Color color) -> fungl::Line
        {
            constexpr float vectorLength = 21;
            return {.start = {.y = -MarkerRadius}, .end = {.y = -vectorLength}, .thickness = 2, .color = color};
        }

        auto Marker(DrawList& target, bool selected) -> void
        {
            const auto color = selected ? Amber : Mint;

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
                target.draw(fungl::Circle{.radius = MarkerRadius, .color = Night, .outline = {.color = color, .thickness = 2}});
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
            auto& label = contacts_.emplace_back().label;
            label = font != nullptr ? fungl::Text{*font} : fungl::Text{};
            label.text = track.callSign;
            label.scale = font != nullptr ? 1 : 2;
            label.color = Mint;
        }
    }

    auto Radar::attach(Scene& scene, NodeId parent) -> std::expected<void, fungl::Error>
    {
        auto overlay = scene.addGroup(parent);

        if (!overlay)
        {
            return std::unexpected{std::move(overlay.error())};
        }

        overlay_ = *overlay;
        range_ = 0;

        if (auto grid = scene.add(overlay_, Artwork{DrawGrid}); !grid)
        {
            return std::unexpected{std::move(grid.error())};
        }

        for (auto& id : distances_)
        {
            auto text = scene.add(overlay_, fungl::Text{});

            if (!text)
            {
                return std::unexpected{std::move(text.error())};
            }

            id = *text;
        }

        auto sweep = scene.add(overlay_, Artwork{Sweep});

        if (!sweep)
        {
            return std::unexpected{std::move(sweep.error())};
        }

        sweep_ = *sweep;
        auto ownship = scene.add(overlay_, Artwork{Ownship});

        if (!ownship)
        {
            return std::unexpected{std::move(ownship.error())};
        }

        ownship_ = *ownship;

        for (auto& contact : contacts_)
        {
            auto course = scene.add(parent, Course(contact.label.color));

            if (!course)
            {
                return std::unexpected{std::move(course.error())};
            }

            contact.course = *course;
            auto marker = scene.add(parent, Artwork{[&](DrawList& list) { Marker(list, contact.label.color == Amber); }});

            if (!marker)
            {
                return std::unexpected{std::move(marker.error())};
            }

            contact.marker = *marker;
            auto name = scene.add(parent, contact.label);

            if (!name)
            {
                return std::unexpected{std::move(name.error())};
            }

            contact.name = *name;
        }

        return {};
    }

    auto Radar::setRange(Scene& scene, int range) -> std::expected<void, fungl::Error>
    {
        constexpr float digits = 10.5F;
        constexpr float offset = 17;

        for (const auto& [i, id] : std::views::zip(std::views::iota(1), distances_))
        {
            fungl::Text label;
            label.text = std::format("{:g}", static_cast<float>(range * i) / Rings);
            label.color = Muted;
            const float radius = Radius * static_cast<float>(i) / Rings;

            if (auto updated = scene.update(id, label); !updated)
            {
                return updated;
            }

            const auto transform = LabelTransform({.x = -offset, .y = -radius + digits}, label.text, digits);

            if (auto moved = scene.setTransform(id, transform); !moved)
            {
                return moved;
            }
        }

        range_ = range;
        return {};
    }

    auto Radar::Contact::style(Scene& scene, bool selected, float rasterScale) -> std::expected<void, fungl::Error>
    {
        const auto color = selected ? Amber : Mint;

        if (color != label.color)
        {
            if (auto changed = scene.update(course, Course(color)); !changed)
            {
                return changed;
            }

            if (auto changed = scene.update(marker, Artwork{[selected](DrawList& list) { Marker(list, selected); }}); !changed)
            {
                return changed;
            }
        }
        else if (label.rasterScale == rasterScale)
        {
            return {};
        }

        auto next = label;
        next.color = color;
        next.rasterScale = rasterScale;

        if (auto changed = scene.update(name, next); !changed)
        {
            return changed;
        }

        label = std::move(next);
        return {};
    }

    auto Radar::update(Scene& scene, const InstrumentPanel& instruments, float rasterScale) -> std::expected<void, fungl::Error>
    {
        if (range_ != instruments.range())
        {
            if (auto changed = setRange(scene, instruments.range()); !changed)
            {
                return changed;
            }
        }

        const float seconds = instruments.time();
        constexpr float degreesPerSecond = 42;
        const float units = static_cast<float>(range_) / Radius;

        // Cancel the camera's range zoom for the grid and each contact's artwork.
        // Track positions remain in nautical miles and font masks follow display density.
        const auto fixed = Transform2D::scaling(units, units);
        transforms_.clear();
        transforms_.push_back({.id = overlay_, .local = fixed});
        transforms_.push_back({.id = sweep_, .local = Transform2D::rotation(seconds * degreesPerSecond)});
        transforms_.push_back({.id = ownship_, .local = Transform2D::rotation(instruments.flight().heading)});

        constexpr float pad = 11;
        constexpr fungl::Bounds aircraft{.left = -16, .top = -16, .right = 16, .bottom = 16};
        occupied_.clear();
        occupied_.push_back(aircraft);

        for (const auto& track : Traffic())
        {
            const auto center = track.position(seconds) / units;
            occupied_.push_back({.left = center.x - pad, .top = center.y - pad, .right = center.x + pad, .bottom = center.y + pad});
        }

        for (const auto& [i, track, contact] : std::views::zip(std::views::iota(0UZ), Traffic(), contacts_))
        {
            if (auto styled = contact.style(scene, instruments.selected() == i, rasterScale); !styled)
            {
                return styled;
            }

            const auto position = track.position(seconds);
            const auto center = position / units;
            const auto symbol = Transform2D::translation(position) * fixed;

            // Rotate the north-pointing course line independently of the upright diamond.
            const auto direction = track.direction(seconds);
            const Transform2D turn{.xx = -direction.y, .xy = -direction.x, .yx = direction.x, .yy = -direction.y};
            transforms_.push_back({.id = contact.course, .local = symbol * turn});
            transforms_.push_back({.id = contact.marker, .local = symbol});
            std::optional<fungl::Bounds> box;

            if (fungl::Length(center) <= Radius)
            {
                auto size = contact.label.size();

                if (!size)
                {
                    return std::unexpected{std::move(size.error())};
                }

                box = PlaceLabel(center, *size, occupied_);
            }

            if (auto shown = scene.setVisible(contact.name, box.has_value()); !shown)
            {
                return shown;
            }

            if (box)
            {
                occupied_.push_back(*box);
                const auto offset = Point{.x = box->left, .y = box->top} - center;
                transforms_.push_back({.id = contact.name, .local = symbol * Transform2D::translation(offset)});
            }
        }

        return scene.setTransforms(transforms_);
    }
}
