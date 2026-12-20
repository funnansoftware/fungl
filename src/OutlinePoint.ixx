export module fungl:outline_point;

import :outline;
import :point;

namespace fungl::detail
{
    struct OutlinePoint
    {
        Point outer{};
        Point inner{};
    };
}
