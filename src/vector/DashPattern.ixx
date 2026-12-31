export module fungl.vector:dash_pattern;

import std;

export extern "C++" namespace fungl::vector
{
    class DashPattern
    {
    public:
        constexpr DashPattern() noexcept = default;

        DashPattern(std::initializer_list<float> lengths) : lengths_{std::in_place, lengths}
        {
        }

        explicit DashPattern(std::span<const float> lengths) : lengths_{std::in_place, std::begin(lengths), std::end(lengths)}
        {
        }

        [[nodiscard]] constexpr auto lengths() const& noexcept -> std::span<const float>
        {
            return lengths_ ? std::span<const float>{*lengths_} : std::span<const float>{};
        }

        [[nodiscard]] auto lengths() const&& -> std::span<const float> = delete;

    private:
        // A solid style stays constexpr even on debug libraries where an
        // empty vector allocates an iterator proxy.
        std::optional<std::vector<float>> lengths_;
    };
}
