export module fungl.ui:control_id;

import std;

extern "C++" namespace fungl::ui
{
    struct Registry;
}

export extern "C++" namespace fungl::ui
{
    struct Target;

    class ControlId
    {
    public:
        ControlId() noexcept = default;
        [[nodiscard]] auto operator==(const ControlId&) const noexcept -> bool = default;
        [[nodiscard]] operator Target() const noexcept;

    private:
        friend struct Registry;
        friend struct std::hash<ControlId>;
        std::size_t slot_{};
        std::uint64_t generation_{};
    };
}

export template <>
struct std::hash<fungl::ui::ControlId>
{
    [[nodiscard]] auto operator()(fungl::ui::ControlId id) const noexcept -> std::size_t
    {
        return std::hash<std::uint64_t>{}(id.generation_);
    }
};
