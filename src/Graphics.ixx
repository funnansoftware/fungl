export module fungl:graphics;

import std;

export import :color;
export import :size;
export import :vertex;

namespace fungl::detail
{
    // The draw list and renderer share this primitive independently of the public shapes.
    using Triangle = std::array<Vertex, 3>;
}
