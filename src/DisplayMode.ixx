export module fungl:display_mode;

import :size;

export namespace fungl
{
    struct DisplayMode
    {
        // Screen coordinates. Multiply by pixelDensity for the pixel extent.
        Size size{};
        float pixelDensity{};
        // Hertz, or zero when the driver does not report a rate.
        float refreshRate{};

        constexpr auto operator==(const DisplayMode&) const noexcept -> bool = default;
    };
}
