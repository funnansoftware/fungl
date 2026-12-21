#include "Artwork.h"

namespace
{
    constexpr std::string_view Swatches = "0123456789ABCDEFGH.";
}

const std::array<fungl::Pixel, 18> Palette{
    fungl::Pixel{.r = 31, .g = 30, .b = 53},    fungl::Pixel{.r = 70, .g = 68, .b = 102},   fungl::Pixel{.r = 128, .g = 130, .b = 164},
    fungl::Pixel{.r = 192, .g = 200, .b = 225}, fungl::Pixel{.r = 255, .g = 250, .b = 241}, fungl::Pixel{.r = 164, .g = 97, .b = 74},
    fungl::Pixel{.r = 182, .g = 45, .b = 88},   fungl::Pixel{.r = 255, .g = 89, .b = 100},  fungl::Pixel{.r = 255, .g = 142, .b = 62},
    fungl::Pixel{.r = 255, .g = 204, .b = 72},  fungl::Pixel{.r = 255, .g = 240, .b = 161}, fungl::Pixel{.r = 255, .g = 152, .b = 196},
    fungl::Pixel{.r = 23, .g = 139, .b = 122},  fungl::Pixel{.r = 68, .g = 222, .b = 163},  fungl::Pixel{.r = 74, .g = 224, .b = 239},
    fungl::Pixel{.r = 59, .g = 134, .b = 243},  fungl::Pixel{.r = 117, .g = 82, .b = 210},  fungl::Pixel{.r = 184, .g = 149, .b = 255},
};

// Each character selects a swatch. Dots leave the background transparent.
auto MakeRocket() -> std::expected<fungl::Image, fungl::Error>
{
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

    static_assert(std::size(rocket) == static_cast<std::size_t>(CanvasSide) * CanvasSide && std::size(Swatches) == std::size(Palette) + 1);
    static_assert(rocket.find_first_not_of(Swatches) == std::string_view::npos);
    std::array<fungl::Pixel, std::size(rocket)> pixels{};
    std::ranges::transform(rocket, std::begin(pixels),
                           [](char symbol) { return symbol == '.' ? fungl::Pixel{.a = 0} : Palette.at(Swatches.find(symbol)); });

    return fungl::Image::create({.width = CanvasSide, .height = CanvasSide}, pixels);
}
