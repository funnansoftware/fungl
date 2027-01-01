export module fungl.ui:interaction;

import std;
import :target;

export extern "C++" namespace fungl::ui
{
    struct Interaction
    {
        std::optional<Target> hovered = std::nullopt;
        std::optional<Target> focused = std::nullopt;
        std::optional<Target> pressed = std::nullopt;
        bool armed{};
    };
}
