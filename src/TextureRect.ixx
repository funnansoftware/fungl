export module fungl:texture_rect;

export namespace fungl
{
    // Integer texels measured from the top-left of a texture.
    struct TextureRect
    {
        int x{};
        int y{};
        int width{};
        int height{};

        constexpr auto operator==(const TextureRect&) const noexcept -> bool = default;
    };
}
