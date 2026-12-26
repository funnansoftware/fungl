#pragma once

import std;
import fungl;

#include "Spark.h"

class Fireworks
{
public:
    Fireworks();

    // A positive age starts the burst partway through its flight.
    auto launch(fungl::Point origin, float age = 0.0F) -> void;
    auto update(float seconds, fungl::Size size) -> void;
    auto draw(fungl::DrawList& list) const -> void;

private:
    static constexpr std::size_t StarCount = 120;

    std::mt19937 random_;
    std::array<fungl::Point, StarCount> stars_{};
    std::vector<Spark> sparks_;
    fungl::Size size_{};
    std::size_t nextColor_{};
    float idle_{};

    [[nodiscard]] auto toPixels(fungl::Point point) const -> fungl::Point;
};
