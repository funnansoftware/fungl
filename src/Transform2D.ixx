export module fungl:transform_2d;

export namespace fungl
{
    struct Transform2D
    {
        float xx{1.0F};
        float xy{};
        float yx{};
        float yy{1.0F};
        float tx{};
        float ty{};

        [[nodiscard]] auto operator==(const Transform2D&) const noexcept -> bool = default;
    };
}
