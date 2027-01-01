export module fungl.ui:accessible_node;

import std;
import fungl;
import :role;
import :target;
import :accessible_state;

export extern "C++" namespace fungl::ui
{
    struct AccessibleNode
    {
        Target target;
        std::optional<Target> parent;
        Role role;
        std::string name;
        Bounds bounds;
        EnumFlags<AccessibleState> state;

        [[nodiscard]] auto operator==(const AccessibleNode&) const -> bool = default;
    };
}
