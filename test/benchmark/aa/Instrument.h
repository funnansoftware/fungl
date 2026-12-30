#pragma once

import std;
import fungl;

namespace aa
{
    enum class Geometry : std::uint8_t
    {
        Plain,
        Fine,
        Fringe,
        Analytic
    };

    struct Stroke
    {
        fungl::Point start{};
        fungl::Point end{};
        // A positive radius describes the centerline of a ring around start. Otherwise draw a flat-ended segment.
        float radius{};
        float width{};
        fungl::Color color{};
    };

    [[nodiscard]] auto Panel(fungl::Size size, std::size_t frame) -> std::vector<Stroke>;

    struct Instrument
    {
        std::span<const Stroke> strokes;
        Geometry geometry;

        auto draw(fungl::DrawList& list) const -> void;
    };
}
