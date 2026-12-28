export module fungl:texture_options;

export import :texture_filter;
export import :texture_wrap;

export namespace fungl
{
    struct TextureOptions
    {
        TextureFilter filter{TextureFilter::Nearest};
        TextureWrap wrap{TextureWrap::Clamp};

        constexpr auto operator==(const TextureOptions&) const noexcept -> bool = default;
    };
}
