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
            constexpr float titleHeight = 21;
            constexpr Point title{.x = 205, .y = 32};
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

            Label(target, title, "INSTRUMENT PANEL", White, titleHeight);

            if (layout.design == PanelLayout::Wide)
            {
                constexpr int minute = 60;
                constexpr Point status{.x = 800, .y = 32};
                constexpr Point indicator{.x = 706, .y = 32};
                const int ticks = static_cast<int>(instruments.time());
                const auto color = paused ? Amber : Mint;
                target.draw(fungl::Circle{.center = indicator, .radius = 4, .color = color});
                Label(target, status, std::format("{}  {:02}:{:02}", paused ? "PAUSED" : "LIVE", ticks / minute, ticks % minute), color);
            }

            Button(target, layout.pauseButton(), paused ? "RESUME" : "PAUSE", paused ? Amber : White, paused);
            Button(target, layout.resetButton(), "RESET", White);
        }

        auto Frame(RenderTarget& target, Point origin, std::string_view title, Color accent) -> void
        {
            constexpr int bar = 48;
            constexpr fungl::Size body{.width = 560, .height = 480};
            constexpr Point offset{.x = 15, .y = -24};
            constexpr float advance = 6;
            const auto top = origin - Point{.y = bar};
            Box(target, top, {.width = body.width, .height = body.height + (2 * bar)}, Panel);
            Box(target, origin, body, Glass);
            Box(target, top, {.width = 4, .height = bar}, accent);
            Label(target, origin + offset + Point{.x = advance * static_cast<float>(std::size(title))}, title, White);

            for (const auto y : {0, body.height})
            {
                const auto start = origin + Point{.y = static_cast<float>(y)};
                Line(target, start, start + Point{.x = static_cast<float>(body.width)}, Rule);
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
            const auto origin = layout.radarOrigin;
            Frame(target, origin, "TRAFFIC RADAR", Mint);
            Label(target, origin + rangeLabel, "RANGE", Muted, Small);
            Label(target, origin + unit, "NM", Muted);
            Label(target, origin + north, "NORTH UP", Muted, Small);
            Compass(target, origin + PanelLayout::Center);

            for (const auto& [i, range] : std::views::zip(std::views::iota(0UZ), PanelLayout::Ranges))
            {
                Button(target, layout.rangeButton(i), std::to_string(range), Mint, range == instruments.range());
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
                Label(target, origin + status, std::format("{}   BRG {:03}   {:.1f} NM{}", track.callSign, bearing, distance, note), Amber);
            }
            else
            {
                Label(target, origin + status, "SELECT A TRACK FOR BEARING AND RANGE", Muted);
            }
        }

        auto FlightFrame(RenderTarget& target, const PanelLayout& layout, const InstrumentPanel& instruments) -> void
        {
            constexpr Point left{.x = 91, .y = 504};
            constexpr Point right{.x = 469, .y = 504};
            constexpr Point center{.x = 280, .y = 504};
            const auto origin = layout.flightOrigin;
            const auto flight = instruments.flight();
            Frame(target, origin, "PRIMARY FLIGHT DISPLAY", Cyan);
            Button(target, layout.autoButton(), instruments.automatic() ? "AUTO" : "MANUAL", instruments.automatic() ? Cyan : Amber, true);
            Label(target, origin + left, std::format("PITCH {:+.1f}", flight.pitch), White);
            Label(target, origin + right, std::format("BANK {:+.1f}", flight.bank), White);
            Label(target, origin + center, "DRAG TO STEER", Muted, Small);
        }
    }

    auto DrawDashboard(fungl::RenderTarget& target, fungl::Size size, float density, const InstrumentPanel& instruments, Radar& radar) -> void
    {
        target.clear(Night);

        if (size.width <= 0 || size.height <= 0)
        {
            return;
        }

        const PanelLayout layout{size};
        {
            const fungl::RenderScope frame{target, layout.dashboard};
            Header(target, layout, instruments);
            RadarFrame(target, layout, instruments);
            FlightFrame(target, layout, instruments);
        }

        radar.draw(target, layout, instruments, density);
        const fungl::RenderScope horizon{target, layout.flight()};
        DrawFlight(target, instruments.flight());
    }
}
