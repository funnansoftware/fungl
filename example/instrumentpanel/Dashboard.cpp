#include "Dashboard.h"

#include "Drawing.h"
#include "Track.h"

namespace panel
{
    namespace
    {
        using fungl::Color;
        using fungl::Point;
        using fungl::RenderTarget;
        constexpr float Small = 10.5F;
        constexpr Color Glass{.r = 0.03F, .g = 0.075F, .b = 0.105F};

        auto Button(RenderTarget& target, fungl::Bounds bounds, std::string_view text, Color color, bool active = false) -> void
        {
            constexpr Color button{.r = 0.09F, .g = 0.175F, .b = 0.235F};
            const Point start{.x = bounds.left, .y = bounds.top};
            const Point end{.x = bounds.right, .y = bounds.bottom};
            const fungl::Size size{.width = static_cast<int>(end.x - start.x), .height = static_cast<int>(end.y - start.y)};
            target.draw(fungl::Rectangle{.position = start, .size = size, .color = active ? color : button, .radius = 4});
            Label(target, (start + end) / 2, text, active ? Night : color);
        }

        auto Header(RenderTarget& target, const PanelLayout& layout, const InstrumentPanel& instruments) -> void
        {
            constexpr int height = 64;
            constexpr Point title{.x = 205, .y = 32};
            constexpr Point compact{.x = 154, .y = 32};
            constexpr float titleHeight = 21;
            constexpr Point crest{.x = 36, .y = 32};
            constexpr float half = 15;
            constexpr float drop = 10;
            const auto width = static_cast<float>(layout.design.width);
            const bool paused = instruments.paused();
            Box(target, {}, {.width = layout.design.width, .height = height}, Panel);
            Line(target, {.y = height}, {.x = width, .y = height}, Rule);

            for (const float side : {-1.0F, 1.0F})
            {
                Line(target, crest + Point{.y = -drop}, crest + Point{.x = side * half, .y = drop}, Mint, 4);
                Line(target, crest, crest + Point{.x = side * half, .y = drop}, Mint, 4);
            }

            if (layout.design == PanelLayout::Wide)
            {
                constexpr int minute = 60;
                constexpr Point status{.x = 706, .y = 32};
                constexpr Point indicator{.x = 612, .y = 32};
                constexpr Point help{.x = 468, .y = 32};
                Label(target, title, "INSTRUMENT PANEL", White, titleHeight);
                Label(target, help, instruments.dropTarget() ? "DROP AT EDGE TO DOCK" : "DRAG TITLE TO MOVE", Muted, Small);
                const int ticks = static_cast<int>(instruments.time());
                const auto color = paused ? Amber : Mint;
                target.draw(fungl::Circle{.center = indicator, .radius = 4, .color = color});
                Label(target, status, std::format("{}  {:02}:{:02}", paused ? "PAUSED" : "LIVE", ticks / minute, ticks % minute), color);
            }
            else
            {
                constexpr float compactHeight = 12.25F;
                Label(target, compact, "INSTRUMENT PANEL", White, compactHeight);
            }

            Button(target, layout.tileButton(), "TILE", Cyan);
            Button(target, layout.pauseButton(), paused ? "RESUME" : "PAUSE", paused ? Amber : White, paused);
            Button(target, layout.resetButton(), "RESET", White);
        }

        auto Frame(RenderTarget& target, std::string_view title, Color accent, bool focused, bool floating) -> void
        {
            constexpr auto bar = static_cast<int>(PanelLayout::Bar);
            constexpr fungl::Size body{.width = 560, .height = 480};
            constexpr fungl::Size frame{.width = body.width, .height = body.height + (2 * bar)};
            constexpr Point top{.y = -PanelLayout::Bar};
            constexpr Point offset{.x = 43, .y = -24};
            constexpr float advance = 6;
            const auto handle = focused ? accent : Muted;

            if (floating)
            {
                constexpr Color shadow{.a = 0.42F};
                constexpr Point shift{.x = 5, .y = 8};
                Box(target, top + shift, frame, shadow);
            }

            Box(target, top, frame, Panel);
            Box(target, {}, body, Glass);
            Box(target, top, {.width = 4, .height = bar}, accent);
            Label(target, offset + Point{.x = advance * static_cast<float>(std::size(title))}, title, White);

            constexpr std::array columns{18.0F, 26.0F};
            constexpr std::array rows{-32.0F, -24.0F, -16.0F};

            for (const float x : columns)
            {
                for (const float y : rows)
                {
                    target.draw(fungl::Circle{.center = {.x = x, .y = y}, .radius = 2, .color = handle});
                }
            }

            for (const auto y : {0, body.height})
            {
                const Point start{.y = static_cast<float>(y)};
                Line(target, start, start + Point{.x = static_cast<float>(body.width)}, Rule);
            }

            constexpr Point corner{.x = 552, .y = 520};
            constexpr std::array strokes{7.0F, 14.0F, 21.0F};

            for (const auto length : strokes)
            {
                Line(target, corner - Point{.x = length}, corner - Point{.y = length}, handle, 2);
            }

            if (focused)
            {
                constexpr Point edge{.x = PanelLayout::FrameSize.x};
                Line(target, top, top + edge, accent, 2);
            }
        }

        auto Compass(RenderTarget& target, Point center) -> void
        {
            constexpr float radius = PanelLayout::Radius + 1;
            constexpr float labels = radius + 15;
            constexpr int step = 30;
            constexpr std::array names{"N", "030", "060", "E", "120", "150", "S", "210", "240", "W", "300", "330"};
            constexpr float turn = 360;
            target.draw(fungl::Arc{.center = center, .radius = radius, .sweepAngle = turn, .thickness = 2, .color = Cyan});

            for (const auto& [i, name] : std::views::zip(std::views::iota(0), names))
            {
                const auto offset = fungl::Transform2D::rotation(static_cast<float>(i * step)).apply({.y = -labels});
                const bool cardinal = i % 3 == 0;
                Label(target, center + offset, name, cardinal ? White : Muted, cardinal ? LabelHeight : Small);
            }
        }

        auto RadarFrame(RenderTarget& target, const PanelLayout& layout, const InstrumentPanel& instruments) -> void
        {
            constexpr Point unit{.x = 534, .y = -24};
            constexpr Point rangeLabel{.x = 277, .y = -24};
            constexpr Point status{.x = 280, .y = 504};
            constexpr Point north{.x = 44, .y = 24};
            Frame(target, "TRAFFIC RADAR", Mint, instruments.focus() == Portal::Radar,
                  layout.placements[std::to_underlying(Portal::Radar)].dock == Dock::Free);
            Label(target, rangeLabel, "RANGE", Muted, Small);
            Label(target, unit, "NM", Muted);
            Label(target, north, "NORTH UP", Muted, Small);
            Compass(target, PanelLayout::Center);

            for (const auto& [i, range] : std::views::zip(std::views::iota(0UZ), PanelLayout::Ranges))
            {
                Button(target, PanelLayout::rangeButton(i), std::to_string(range), Mint, range == instruments.range());
            }

            if (const auto selected = instruments.selected())
            {
                constexpr int turn = 360;
                constexpr float toDegrees = 180 / std::numbers::pi_v<float>;
                const auto& track = Traffic()[*selected];
                const auto p = track.position(instruments.time());
                const auto bearing = (std::lround(std::atan2(p.x, -p.y) * toDegrees) + turn) % turn;
                const auto distance = fungl::Length(p);
                const auto* note = distance > static_cast<float>(instruments.range()) ? "  OUTSIDE" : "";
                Label(target, status, std::format("{}   BRG {:03}   {:.1f} NM{}", track.callSign, bearing, distance, note), Amber);
            }
            else
            {
                Label(target, status, "SELECT A TRACK FOR BEARING AND RANGE", Muted);
            }
        }

        auto FlightFrame(RenderTarget& target, const PanelLayout& layout, const InstrumentPanel& instruments) -> void
        {
            constexpr Point left{.x = 91, .y = 504};
            constexpr Point right{.x = 450, .y = 504};
            constexpr Point center{.x = 280, .y = 504};
            const auto flight = instruments.flight();
            Frame(target, "PRIMARY FLIGHT DISPLAY", Cyan, instruments.focus() == Portal::Flight,
                  layout.placements[std::to_underlying(Portal::Flight)].dock == Dock::Free);
            Button(target, PanelLayout::autoButton(), instruments.automatic() ? "AUTO" : "MANUAL", instruments.automatic() ? Cyan : Amber, true);
            Label(target, left, std::format("PITCH {:+.1f}", flight.pitch), White);
            Label(target, right, std::format("BANK {:+.1f}", flight.bank), White);
            Label(target, center, "DRAG TO STEER", Muted, Small);
        }

        auto DropGuides(RenderTarget& target, const PanelLayout& layout, Dock destination, Color accent) -> void
        {
            const bool wide = layout.design == PanelLayout::Wide;

            for (const auto dock : {Dock::First, Dock::Second})
            {
                const auto area = layout.dropTarget(dock);
                const Point center{.x = (area.left + area.right) / 2, .y = (area.top + area.bottom) / 2};
                const bool active = dock == destination;
                const float sign = dock == Dock::First ? -1.0F : 1.0F;
                const Point direction = wide ? Point{.x = sign} : Point{.y = sign};
                const auto ink = active ? Night : accent;
                constexpr float radius = 31;
                constexpr float depth = 8;
                constexpr float span = 11;
                constexpr Point textOffset{.y = 12};
                constexpr Point iconOffset{.y = -10};
                const Point normal{.x = -direction.y, .y = direction.x};
                const auto tip = center + iconOffset + direction * (depth / 2);

                if (active)
                {
                    constexpr float tint = 0.13F;
                    auto color = accent;
                    color.a = tint;
                    const auto slot = layout.slot(dock);
                    constexpr fungl::Size size{.width = static_cast<int>(PanelLayout::FrameSize.x),
                                               .height = static_cast<int>(PanelLayout::FrameSize.y)};
                    target.draw(fungl::Rectangle{
                        .position = {.x = slot.left, .y = slot.top}, .size = size, .color = color, .outline = {.color = accent, .thickness = 3}});
                }

                target.draw(fungl::Circle{
                    .center = center, .radius = radius, .color = active ? accent : Panel, .outline = {.color = accent, .thickness = 2}});
                Line(target, tip, tip - direction * depth + normal * span, ink, 3);
                Line(target, tip, tip - direction * depth - normal * span, ink, 3);
                Label(target, center + textOffset, "DOCK", ink, Small);
            }
        }
    }

    auto DrawDashboard(fungl::RenderTarget& target, fungl::Size size, float density, const InstrumentPanel& instruments, Radar& radar) -> void
    {
        target.clear(Night);

        if (size.width <= 0 || size.height <= 0)
        {
            return;
        }

        const auto layout = instruments.layout(size);
        {
            const fungl::RenderScope frame{target, layout.dashboard};
            Header(target, layout, instruments);
        }

        // Draw an entire portal before the next one's opaque frame. Use the
        // reverse of the hit-test order so a covered instrument cannot bleed through.
        for (const auto portal : {Other(instruments.focus()), instruments.focus()})
        {
            {
                const fungl::RenderScope frame{target, layout.frame(portal)};

                if (portal == Portal::Radar)
                {
                    RadarFrame(target, layout, instruments);
                }
                else
                {
                    FlightFrame(target, layout, instruments);
                }
            }

            if (portal == Portal::Radar)
            {
                radar.draw(target, layout, instruments, density);
            }
            else
            {
                const fungl::RenderScope horizon{target, layout.flight()};
                DrawFlight(target, instruments.flight());
            }
        }

        if (const auto destination = instruments.dropTarget())
        {
            const fungl::RenderScope guides{target, layout.dashboard};
            DropGuides(target, layout, *destination, instruments.focus() == Portal::Radar ? Mint : Cyan);
        }
    }
}
