export module fungl:point;

export namespace fungl
{
    // Window coordinates are measured from the top left.
    struct Point
    {
        float x{};
        float y{};

        constexpr auto operator==(const Point&) const noexcept -> bool = default;
    };
}
