export module fungl:size;

export namespace fungl
{
    struct Size
    {
        int width{};
        int height{};

        constexpr auto operator==(const Size&) const noexcept -> bool = default;
    };

    [[nodiscard]] constexpr auto operator/(const Size& lhs, int rhs) noexcept -> Size
    {
        return Size{.width = lhs.width / rhs, .height = lhs.height / rhs};
    }
}
