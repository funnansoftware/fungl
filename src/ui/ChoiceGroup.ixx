export module fungl.ui:choice_group;

import std;
import :choice_mode;
import :choice_item;

export extern "C++" namespace fungl::ui
{
    struct ChoiceGroup
    {
        std::string name;
        std::vector<ChoiceItem> items;
        std::optional<std::size_t> selected{0};
        ChoiceMode mode{ChoiceMode::Radio};
    };
}
