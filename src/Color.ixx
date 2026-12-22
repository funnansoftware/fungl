export module fungl:color;

export namespace fungl
{
    // RGBA components range from 0 to 1.
    struct Color
    {
        float r{};
        float g{};
        float b{};
        float a{1.0F};

        constexpr auto operator==(const Color&) const noexcept -> bool = default;
    };
}
