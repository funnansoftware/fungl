export module fungl.ui:choice_item;

import std;
import fungl;
import :control_flags;

export extern "C++" namespace fungl::ui
{
    struct ChoiceItem
    {
        // Allow either field to be omitted in aggregate initialization.
        // NOLINTBEGIN(readability-redundant-member-init)
        std::string text{};
        std::string name{};
        // NOLINTEND(readability-redundant-member-init)
        std::optional<Color> swatch = std::nullopt;
        EnumFlags<ControlFlags> flags = ControlFlags::None;

        [[nodiscard]] constexpr auto operator==(const ChoiceItem&) const noexcept -> bool = default;
    };
}
