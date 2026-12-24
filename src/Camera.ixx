export module fungl:camera;

import std;
import :point;

export namespace fungl
{
    struct Camera
    {
        // The world point at the center of the viewport. Unset follows its midpoint.
        std::optional<Point> position = std::nullopt;
        float rotation{}; // Clockwise camera rotation in degrees.
        float zoom{1.0F};

        constexpr auto operator==(const Camera&) const noexcept -> bool = default;
    };
}
