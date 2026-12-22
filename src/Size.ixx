export module fungl:size;

export namespace fungl
{
    struct Size
    {
        int width{};
        int height{};

        constexpr auto operator==(const Size&) const noexcept -> bool = default;
    };
}
