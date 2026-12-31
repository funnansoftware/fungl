#include "FlightDisplay.h"

#include "Drawing.h"

namespace panel
{
    namespace
    {
        using fungl::Color;
        using fungl::DrawList;
        using fungl::Point;
        using fungl::Transform2D;
        using fungl::scene::TransformEdit;

        constexpr Point Center{.x = 280, .y = 216};
        constexpr float PitchStep = 7;
        constexpr int PitchInterval = 5;
        constexpr float RollRadius = 164;
        constexpr float PointerWidth = 9;
        constexpr float PointerHeight = 15;
        constexpr Color Yellow{.r = 1, .g = 0.84F, .b = 0.16F};

        // Keep the gradient anchored to the horizon as the entire plane rolls.
        auto Horizon(DrawList& target) -> void
        {
            constexpr Color sky{.r = 0.035F, .g = 0.21F, .b = 0.44F};
            constexpr Color haze{.r = 0.21F, .g = 0.57F, .b = 0.81F};
            constexpr Color earth{.r = 0.72F, .g = 0.42F, .b = 0.22F};
            constexpr Color soil{.r = 0.35F, .g = 0.17F, .b = 0.12F};
            constexpr int span = 512;
            constexpr int depth = 240;
            const auto gradient = [&](Color nearColor, float y, Color farColor)
            {
                const fungl::Vertex a{.x = -span, .color = nearColor};
                const fungl::Vertex b{.x = span, .color = nearColor};
                const fungl::Vertex c{.x = span, .y = y, .color = farColor};
                const fungl::Vertex d{.x = -span, .y = y, .color = farColor};
                target.draw(fungl::Triangle{a, b, c});
                target.draw(fungl::Triangle{a, c, d});
            };
            Box(target, {.x = -span, .y = -depth - span}, {.width = 2 * span, .height = span}, sky);
            Box(target, {.x = -span, .y = depth}, {.width = 2 * span, .height = span}, soil);
            gradient(haze, -depth, sky);
            gradient(earth, depth, soil);
            Line(target, {.x = -span}, {.x = span}, White, 3);
        }

        // Moving the horizon only changes the geometry when a tick enters or leaves the ladder.
        [[nodiscard]] auto VisibleSteps(float pitch) -> std::pair<int, int>
        {
            constexpr float reach = 114;
            constexpr float spacing = PitchInterval * PitchStep;
            const float offset = pitch * PitchStep;
            return {static_cast<int>(std::ceil((offset - reach) / spacing)), static_cast<int>(std::floor((offset + reach) / spacing))};
        }

        auto PitchLadder(DrawList& target, std::pair<int, int> steps) -> void
        {
            constexpr float labelX = 78;
            constexpr float hook = 7;
            constexpr float halfWidth = 54;

            for (const int step : std::views::iota(steps.first, steps.second + 1))
            {
                const int degrees = step * PitchInterval;
                const float y = -static_cast<float>(degrees) * PitchStep;

                if (step == 0)
                {
                    continue;
                }

                if (step % 2 != 0)
                {
                    constexpr float halfTick = 22;
                    Line(target, {.x = -halfTick, .y = y}, {.x = halfTick, .y = y}, White, 2);
                    continue;
                }

                const auto text = std::to_string(std::abs(degrees));

                for (const float side : {-1.0F, 1.0F})
                {
                    const Point end{.x = side * halfWidth, .y = y};
                    Line(target, end, {.x = end.x, .y = y + (degrees > 0 ? hook : -hook)}, White, 2);
                    Label(target, {.x = side * labelX, .y = y}, text, White);

                    // Below the horizon, break the bar into three dashes.
                    constexpr float gap = 12;

                    if (degrees > 0)
                    {
                        Line(target, {.x = side * gap, .y = y}, end, White, 2);
                    }
                    else
                    {
                        constexpr float dash = 10;
                        constexpr float stride = 16;

                        for (const float x : {gap, gap + stride, gap + (2 * stride)})
                        {
                            Line(target, {.x = side * x, .y = y}, {.x = side * (x + dash), .y = y}, White, 2);
                        }
                    }
                }
            }
        }

        auto RollScale(DrawList& target) -> void
        {
            constexpr float longTick = 17;
            constexpr float shortTick = 9;
            constexpr fungl::Arc scale{.radius = RollRadius, .startAngle = -150, .sweepAngle = 120, .thickness = 2, .color = White};
            target.draw(scale);

            for (const int angle : {-60, -45, -30, -20, -10, 10, 20, 30, 45, 60})
            {
                constexpr int major = 30;
                const float length = angle % major == 0 ? longTick : shortTick;
                const auto tilt = Transform2D::rotation(static_cast<float>(angle));
                Line(target, tilt.apply({.y = -RollRadius}), tilt.apply({.y = -RollRadius - length}), White, 2);
            }

            target.draw(fungl::Triangle{{.y = -RollRadius},
                                        {.x = -PointerWidth, .y = -RollRadius - PointerHeight},
                                        {.x = PointerWidth, .y = -RollRadius - PointerHeight},
                                        White});
        }

        auto Aircraft(DrawList& target) -> void
        {
            constexpr float shoulder = 46;
            constexpr float tip = 112;
            constexpr float drop = 16;
            constexpr float border = 10;
            constexpr float core = 5;

            for (const float side : {-1.0F, 1.0F})
            {
                const float x = side * shoulder;
                const auto wing = [&](Color color, float width)
                {
                    Line(target, {.x = side * tip}, {.x = x - (side * width / 2)}, color, width);
                    Line(target, {.x = x}, {.x = x, .y = drop}, color, width);
                };
                wing(Night, border);
                wing(Yellow, core);
            }

            constexpr fungl::Rectangle surround{.position = {.x = -9, .y = -9}, .size = {.width = 18, .height = 18}, .color = Night};
            constexpr fungl::Rectangle sight{
                .position = {.x = -6, .y = -6}, .size = {.width = 12, .height = 12}, .color = Night, .outline = {.color = Yellow, .thickness = 3}};
            target.draw(surround);
            target.draw(sight);
        }

        auto Tapes(DrawList& target, const Flight& flight) -> void
        {
            constexpr Color glass{.r = 0.02F, .g = 0.06F, .b = 0.11F, .a = 0.81F};
            constexpr int spacing = 10;
            constexpr int divisions = 5;
            constexpr int ticks = 15;
            constexpr int knots = 2;
            constexpr int feet = 20;
            constexpr float offset = 224;
            constexpr fungl::Size strip{.width = 82, .height = 368};
            constexpr Point inset{.x = strip.width * 0.5F, .y = strip.height * 0.5F};
            constexpr float caption = 168;
            constexpr float padding = 8;
            constexpr float major = 15;
            constexpr float minor = 7;
            constexpr float clearance = 30;
            constexpr float valueHeight = 21;

            for (const float side : {-1.0F, 1.0F})
            {
                const bool speed = side < 0;
                const float value = speed ? flight.speed : flight.altitude;
                const int step = speed ? knots : feet;
                const float tick = value / static_cast<float>(step);
                const int current = static_cast<int>(std::floor(tick));
                const float x = Center.x + (side * offset);
                const float edge = x - (side * inset.x);
                Box(target, {.x = x - inset.x, .y = Center.y - inset.y}, strip, glass);
                Label(target, {.x = x, .y = Center.y - caption}, speed ? "IAS" : "ALT", Cyan);
                Label(target, {.x = x, .y = Center.y + caption}, speed ? "KT" : "FT", Muted);

                for (const int i : std::views::iota(-ticks, ticks + 1))
                {
                    const int index = current + i;
                    const float y = Center.y + ((tick - static_cast<float>(index)) * spacing);

                    if (y > Center.y + (spacing * ticks))
                    {
                        continue;
                    }

                    const bool numbered = index % divisions == 0;
                    Line(target, {.x = edge, .y = y}, {.x = edge + (side * (numbered ? major : minor)), .y = y}, White);

                    if (numbered && std::abs(y - Center.y) > clearance)
                    {
                        Label(target, {.x = x + (side * padding), .y = y}, std::to_string(index * step), White);
                    }
                }

                constexpr int half = 48;
                constexpr int height = 42;
                constexpr float top = Center.y - (height * 0.5F);
                constexpr float tip = 59;
                const float base = x - (side * half);
                target.draw(fungl::Rectangle{.position = {.x = x - half, .y = top},
                                             .size = {.width = 2 * half, .height = height},
                                             .color = Night,
                                             .outline = {.color = Cyan, .thickness = 2}});
                target.draw(fungl::Triangle{
                    {.x = base, .y = Center.y - padding}, {.x = x - (side * tip), .y = Center.y}, {.x = base, .y = Center.y + padding}, Cyan});
                Label(target, {.x = x, .y = Center.y}, std::to_string(std::lround(value)), White, valueHeight);
            }
        }

        auto Compass(DrawList& target, float heading) -> void
        {
            constexpr int turn = 360;
            constexpr int interval = 2;
            constexpr int labelInterval = 10;
            constexpr int quadrant = 90;
            constexpr float scale = 6;
            constexpr float half = 248;
            constexpr float top = 435;
            constexpr float longTick = 13;
            constexpr float shortTick = 6;
            constexpr float numbers = 462;
            constexpr int count = 21;
            constexpr std::array cardinal{"N", "E", "S", "W"};
            constexpr fungl::Rectangle strip{.position = {.y = 406}, .size = {.width = 560, .height = 74}, .color = Panel};
            constexpr Point left{.x = 56, .y = 420};
            constexpr Point right{.x = 504, .y = 420};
            const float course = std::remainder(heading, static_cast<float>(turn));
            const int current = static_cast<int>(std::floor(course / interval));
            target.draw(strip);
            Line(target, {.y = top}, {.x = static_cast<float>(strip.size.width), .y = top}, Rule);
            Label(target, left, "HDG", Muted);
            Label(target, right, "MAG", Muted);

            for (const int i : std::views::iota(-count, count + 1))
            {
                const int mark = (current + i) * interval;
                const float delta = (static_cast<float>(mark) - course) * scale;

                if (std::abs(delta) > half)
                {
                    continue;
                }

                const float x = Center.x + delta;
                const bool numbered = mark % labelInterval == 0;
                Line(target, {.x = x, .y = top}, {.x = x, .y = top + (numbered ? longTick : shortTick)}, numbered ? White : Muted);

                if (numbered)
                {
                    const int bearing = (mark + turn) % turn;
                    const bool principal = bearing % quadrant == 0;
                    const auto name = principal ? cardinal[static_cast<std::size_t>(bearing / quadrant)] : std::format("{:03}", bearing);
                    Label(target, {.x = x, .y = numbers}, name, principal ? Cyan : White);
                }
            }

            constexpr float valueHeight = 21;
            constexpr Point readout{.x = Center.x, .y = 415};
            constexpr fungl::Rectangle bezel{.position = {.x = 242, .y = 397}, .size = {.width = 76, .height = 36}, .color = Night};
            constexpr fungl::Triangle pointer{{.x = 271, .y = 433}, {.x = 289, .y = 433}, {.x = Center.x, .y = 445}, Amber};
            target.draw(bezel);
            target.draw(pointer);
            Label(target, readout, std::format("{:03}", (std::lround(course) + turn) % turn), Cyan, valueHeight);
        }
    }

    auto FlightDisplay::attach(fungl::scene::Scene& scene, fungl::scene::NodeId parent) -> std::expected<void, fungl::Error>
    {
        auto horizon = scene.add(parent, Artwork{Horizon});

        if (!horizon)
        {
            return std::unexpected{std::move(horizon.error())};
        }

        // Reserve the dynamic leaves in painter order before the first update.
        constexpr auto empty = Artwork{[](DrawList&) {}};
        auto ladder = scene.add(parent, empty);

        if (!ladder)
        {
            return std::unexpected{std::move(ladder.error())};
        }

        auto scale = scene.add(parent, Artwork{RollScale});

        if (!scale)
        {
            return std::unexpected{std::move(scale.error())};
        }

        constexpr fungl::Triangle bankPointer{
            {.y = -RollRadius}, {.x = -PointerWidth, .y = PointerHeight - RollRadius}, {.x = PointerWidth, .y = PointerHeight - RollRadius}, Yellow};
        auto pointer = scene.add(parent, bankPointer);

        if (!pointer)
        {
            return std::unexpected{std::move(pointer.error())};
        }

        auto aircraft = scene.add(parent, Artwork{Aircraft});

        if (!aircraft)
        {
            return std::unexpected{std::move(aircraft.error())};
        }

        auto readings = scene.add(parent, empty);

        if (!readings)
        {
            return std::unexpected{std::move(readings.error())};
        }

        constexpr auto center = Transform2D::translation(Center);
        const std::array fixed{TransformEdit{.id = *scale, .local = center}, TransformEdit{.id = *aircraft, .local = center}};

        if (auto result = scene.setTransforms(fixed); !result)
        {
            return result;
        }

        horizon_ = *horizon;
        ladder_ = *ladder;
        pointer_ = *pointer;
        readings_ = *readings;
        previous_.reset();
        return {};
    }

    auto FlightDisplay::update(fungl::scene::Scene& scene, const Flight& flight) -> std::expected<void, fungl::Error>
    {
        if (!previous_ || previous_->pitch != flight.pitch || previous_->bank != flight.bank)
        {
            constexpr auto center = Transform2D::translation(Center);
            const auto attitude = center * Transform2D::rotation(-flight.bank) * Transform2D::translation({.y = flight.pitch * PitchStep});
            const std::array pose{TransformEdit{.id = horizon_, .local = attitude}, TransformEdit{.id = ladder_, .local = attitude},
                                  TransformEdit{.id = pointer_, .local = center * Transform2D::rotation(flight.bank)}};

            if (auto result = scene.setTransforms(pose); !result)
            {
                return result;
            }

            const auto steps = VisibleSteps(flight.pitch);

            if (!previous_ || steps != VisibleSteps(previous_->pitch))
            {
                if (auto result = scene.update(ladder_, Artwork{[steps](DrawList& target) { PitchLadder(target, steps); }}); !result)
                {
                    return result;
                }
            }
        }

        if (!previous_ || previous_->speed != flight.speed || previous_->altitude != flight.altitude || previous_->heading != flight.heading)
        {
            const auto readings = Artwork{[&](DrawList& target)
                                          {
                                              Tapes(target, flight);
                                              Compass(target, flight.heading);
                                          }};

            if (auto result = scene.update(readings_, readings); !result)
            {
                return result;
            }
        }

        previous_ = flight;
        return {};
    }
}
