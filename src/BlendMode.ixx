export module fungl:blend_mode;

import std;

export namespace fungl
{
    enum class BlendMode : std::uint8_t
    {
        // Source over destination with straight alpha.
        Alpha,
        // Adds the source color, scaled by its alpha, to the destination.
        Additive
    };
}

export namespace fungl::detail
{
    inline constexpr auto BlendModeCount = 2UZ;

    // Check a mode before using it to index a pipeline.
    [[nodiscard]] constexpr auto IsRecognized(BlendMode mode) noexcept -> bool
    {
        return mode == BlendMode::Alpha || mode == BlendMode::Additive;
    }
}
