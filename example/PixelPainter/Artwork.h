#pragma once

import std;
import fungl;

inline constexpr fungl::Pixel transparent{0, 0, 0, 0};
inline constexpr std::array<fungl::Pixel, 18> palette{{
    {31, 30, 53},
    {70, 68, 102},
    {128, 130, 164},
    {192, 200, 225},
    {255, 250, 241},
    {164, 97, 74},
    {182, 45, 88},
    {255, 89, 100},
    {255, 142, 62},
    {255, 204, 72},
    {255, 240, 161},
    {255, 152, 196},
    {23, 139, 122},
    {68, 222, 163},
    {74, 224, 239},
    {59, 134, 243},
    {117, 82, 210},
    {184, 149, 255},
}};

// Each character selects a swatch. Dots leave the background transparent.
[[nodiscard]] inline auto makeRocket() -> std::expected<fungl::Image, fungl::Error>
{
    constexpr std::string_view swatches = "0123456789ABCDEFGH.";
    constexpr std::string_view rocket =
        "................"
        ".......00......."
        "......0B70......"
        ".....0B7760..9.."
        "....044443309A9."
        "....04000030.9.."
        "....00AEEF00...."
        "..E.00EEFF00...."
        ".EAE04000030...."
        "..E0744443370..."
        "..077033330760.."
        "..076000000660.."
        "..060.0110.060.."
        "..00..8998..00.."
        ".......88......."
        "................";

    static_assert(std::size(rocket) == 16 * 16 && rocket.find_first_not_of(swatches) == std::string_view::npos);
    std::array<fungl::Pixel, std::size(rocket)> pixels{};

    for (std::size_t i = 0; i < std::size(rocket); ++i)
    {
        pixels[i] = rocket[i] == '.' ? transparent : palette[swatches.find(rocket[i])];
    }

    return fungl::Image::create({16, 16}, pixels);
}
