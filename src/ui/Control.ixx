export module fungl.ui:control;

import std;
import :group;
import :panel;
import :label;
import :button;
import :toggle;
import :choice_group;

export extern "C++" namespace fungl::ui
{
    using Control = std::variant<Group, Panel, Label, Button, Toggle, ChoiceGroup>;
}
