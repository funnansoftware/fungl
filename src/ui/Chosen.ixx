export module fungl.ui:chosen;

import std;
import :control_id;

export extern "C++" namespace fungl::ui
{
    struct Chosen
    {
        ControlId id;
        std::optional<std::size_t> previous = std::nullopt;
        std::size_t selected{};
    };
}
