#pragma once

import std;
import fungl;

// Paint the distant scenery once at low resolution. Nearest-neighbor sampling
// keeps the stepped edges when the background sprite fills the playfield.
[[nodiscard]] inline auto makeSky() -> std::expected<fungl::Texture, fungl::Error>
{
    constexpr fungl::Size size{320, 180};
    auto sky = fungl::Image::create(size);

    if (!sky)
    {
        return std::unexpected{std::move(sky.error())};
    }

    constexpr std::array<fungl::Pixel, 6> twilight{{
        {10, 11, 34},
        {14, 15, 44},
        {20, 18, 56},
        {29, 23, 70},
        {39, 28, 84},
        {49, 33, 95},
    }};
    constexpr std::array<fungl::Pixel, 6> sunset{{
        {255, 199, 138},
        {251, 139, 116},
        {203, 82, 117},
        {134, 60, 116},
        {78, 43, 105},
        {49, 32, 83},
    }};

    for (int y = 0; y < size.height; ++y)
    {
        for (int x = 0; x < size.width; ++x)
        {
            const double height = y + 0.42 * x + 5 * std::sin(x * 0.08) + 2 * std::sin(x * 0.19);
            const int band = static_cast<int>(std::abs(height - 210) / 14);
            auto color = twilight[std::max(0, 5 - band)];

            // The back half of the tilted ring is hidden by the planet.
            const int dx = x - 42;
            const int dy = y - 63;
            const bool planet = dx * dx + dy * dy <= 27 * 27;
            const double tilt = dy + dx * 0.32;
            const double ring = std::hypot(dx, tilt * 4);

            if (planet)
            {
                const int shade = static_cast<int>(std::hypot(dx + 16, dy + 22) / 9);
                const int stripe = static_cast<int>(tilt + 30) % 11;
                color = sunset[std::clamp(shade - (stripe < 3 ? 1 : 0), 0, 5)];
            }

            if ((!planet || tilt > 0) && ((ring > 33 && ring < 38) || std::abs(ring - 41) < 1))
            {
                color = ring < 37 ? sunset[1] : sunset[3];
            }

            sky->pixels()[static_cast<std::size_t>(y * size.width + x)] = color;
        }
    }

    return fungl::Texture::create(*sky);
}
