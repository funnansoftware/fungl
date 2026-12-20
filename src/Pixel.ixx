export module fungl:pixel;

import std;

export namespace fungl
{
    // Straight-alpha RGBA bytes in memory order.
    struct Pixel
    {
        std::uint8_t r{};
        std::uint8_t g{};
        std::uint8_t b{};
        std::uint8_t a{std::numeric_limits<std::uint8_t>::max()};

        constexpr auto operator==(const Pixel&) const noexcept -> bool = default;
    };
}
