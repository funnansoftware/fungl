export module fungl.ui:axis_policy;

import std;

export extern "C++" namespace fungl::ui
{
    struct AxisPolicy
    {
        float minimum{};
        std::optional<float> preferred = std::nullopt;
        std::optional<float> maximum = std::nullopt;
        float weight{};

        [[nodiscard]] constexpr auto operator==(const AxisPolicy&) const noexcept -> bool = default;
    };

    // These helpers follow the public layout API.
    // NOLINTBEGIN(readability-identifier-naming)
    [[nodiscard]] constexpr auto fixed(float length) -> AxisPolicy
    {
        return {.minimum = length, .preferred = length, .maximum = length};
    }

    [[nodiscard]] constexpr auto content(float minimum = 0, std::optional<float> maximum = {}) -> AxisPolicy
    {
        return {.minimum = minimum, .maximum = maximum};
    }

    [[nodiscard]] constexpr auto expand(float weight = 1, float minimum = 0, std::optional<float> maximum = {}) -> AxisPolicy
    {
        // Preserve an invalid expansion request for validation by setSizePolicy.
        return {.minimum = minimum, .maximum = maximum, .weight = weight > 0 ? weight : -1.0F};
    }
    // NOLINTEND(readability-identifier-naming)
}
