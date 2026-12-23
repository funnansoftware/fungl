export module fungl:graphics;

import std;

export import :color;
export import :size;
export import :vertex;

namespace fungl::detail
{
    // The draw list and renderer share this primitive independently of the public shapes.
    using Triangle = std::array<Vertex, 3>;

    inline constexpr int MaxSegmentsPerQuadrant = 256;

    [[nodiscard]] extern constexpr auto SegmentsPerQuadrant(float radius) noexcept -> int
    {
        constexpr float minimum = 3;
        constexpr float maximum = MaxSegmentsPerQuadrant;
        return static_cast<int>(std::clamp(std::ceil(std::sqrt(radius)), minimum, maximum));
    }
}
