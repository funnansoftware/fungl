#ifndef FUNGL_EXAMPLE_FIREWORKS_SPARK_H
#define FUNGL_EXAMPLE_FIREWORKS_SPARK_H

import fungl;

struct Spark
{
    fungl::Point origin;
    fungl::Point velocity;
    fungl::Color color;
    float age{};
    float lifetime{};

    [[nodiscard]] auto position(float seconds) const -> fungl::Point;
    auto draw(fungl::DrawList& list) const -> void;
};

#endif
