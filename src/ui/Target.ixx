export module fungl.ui:target;

import std;
import :control_id;

export extern "C++" namespace fungl::ui
{
    struct Target
    {
        ControlId id;
        std::optional<std::size_t> item = std::nullopt;

        [[nodiscard]] auto operator==(const Target&) const noexcept -> bool = default;
    };

    inline ControlId::operator Target() const noexcept
    {
        return Target{.id = *this};
    }
}

export template <>
struct std::hash<fungl::ui::Target>
{
    [[nodiscard]] auto operator()(fungl::ui::Target target) const noexcept -> std::size_t
    {
        return std::hash<fungl::ui::ControlId>{}(target.id) ^ (std::hash<std::optional<std::size_t>>{}(target.item) << 1);
    }
};
