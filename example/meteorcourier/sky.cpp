#include "sky.h"

namespace
{
    constexpr std::array<fungl::Pixel, 6> Twilight{{
        {.r = 10, .g = 11, .b = 34},
        {.r = 14, .g = 15, .b = 44},
        {.r = 20, .g = 18, .b = 56},
        {.r = 29, .g = 23, .b = 70},
        {.r = 39, .g = 28, .b = 84},
        {.r = 49, .g = 33, .b = 95},
    }};
    constexpr std::array<fungl::Pixel, 6> Sunset{{
        {.r = 255, .g = 199, .b = 138},
        {.r = 251, .g = 139, .b = 116},
        {.r = 203, .g = 82, .b = 117},
        {.r = 134, .g = 60, .b = 116},
        {.r = 78, .g = 43, .b = 105},
        {.r = 49, .g = 32, .b = 83},
    }};

    [[nodiscard]] auto SkyPixel(int x, int y) -> fungl::Pixel
    {
        constexpr double slope = 0.42;
        constexpr double waveAmplitude = 5;
        constexpr double waveFrequency = 0.08;
        constexpr double rippleFrequency = 0.19;
        constexpr int horizon = 210;
        constexpr int bandHeight = 14;
        const double height = y + (slope * x) + (waveAmplitude * std::sin(x * waveFrequency)) + (2 * std::sin(x * rippleFrequency));
        const int band = static_cast<int>(std::abs(height - horizon) / bandHeight);
        constexpr int lastBand = static_cast<int>(std::size(Twilight)) - 1;
        auto color = Twilight.at(static_cast<std::size_t>(std::max(0, lastBand - band)));

        // The back half of the tilted ring is hidden by the planet.
        constexpr int planetX = 42;
        constexpr int planetY = 63;
        constexpr int radius = 27;
        constexpr double ringSlope = 0.32;
        const int dx = x - planetX;
        const int dy = y - planetY;
        const bool planet = (dx * dx) + (dy * dy) <= radius * radius;
        const double tilt = dy + (dx * ringSlope);
        const double ring = std::hypot(dx, tilt * 4);

        if (planet)
        {
            constexpr int lightX = -16;
            constexpr int lightY = -22;
            constexpr int falloff = 9;
            constexpr int stripeOffset = 30;
            constexpr int stripeSpacing = 11;
            constexpr int darkest = static_cast<int>(std::size(Sunset)) - 1;
            const int shade = static_cast<int>(std::hypot(dx - lightX, dy - lightY) / falloff);
            const int stripe = static_cast<int>(tilt + stripeOffset) % stripeSpacing;
            color = Sunset.at(static_cast<std::size_t>(std::clamp(shade - (stripe < 3 ? 1 : 0), 0, darkest)));
        }

        constexpr int innerEdge = 33;
        constexpr int outerEdge = 38;
        constexpr int outerRing = 41;

        if ((!planet || tilt > 0) && ((ring > innerEdge && ring < outerEdge) || std::abs(ring - outerRing) < 1))
        {
            color = ring < outerEdge - 1 ? Sunset.at(1) : Sunset.at(3);
        }

        return color;
    }
}

// Paint the distant scenery once at low resolution. Nearest-neighbor sampling
// keeps the stepped edges when the background sprite fills the playfield.
auto MakeSky() -> std::expected<fungl::Texture, fungl::Error>
{
    constexpr fungl::Size size{.width = 320, .height = 180};
    auto sky = fungl::Image::create(size);

    if (!sky)
    {
        return std::unexpected{std::move(sky.error())};
    }

    const auto pixels = sky->pixels();
    auto pixel = std::begin(pixels);

    for (int y = 0; y < size.height; ++y)
    {
        for (int x = 0; x < size.width; ++x)
        {
            *pixel = SkyPixel(x, y);
            ++pixel;
        }
    }

    return fungl::Texture::create(*sky);
}
