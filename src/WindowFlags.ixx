export module fungl:window_flags;

import std;

export namespace fungl
{
    // Combine with | to choose a window's creation behavior.
    enum class WindowFlags : std::uint8_t
    {
        None = 0,
        Resizable = 1U << 0U,
        Fullscreen = 1U << 1U
    };

    // std::bit_cast builds combinations that have no enumerator of their own.
    [[nodiscard]] constexpr auto operator|(WindowFlags lhs, WindowFlags rhs) noexcept -> WindowFlags
    {
        return std::bit_cast<WindowFlags>(static_cast<std::uint8_t>(std::to_underlying(lhs) | std::to_underlying(rhs)));
    }

    [[nodiscard]] constexpr auto operator&(WindowFlags lhs, WindowFlags rhs) noexcept -> WindowFlags
    {
        return std::bit_cast<WindowFlags>(static_cast<std::uint8_t>(std::to_underlying(lhs) & std::to_underlying(rhs)));
    }

    [[nodiscard]] constexpr auto operator~(WindowFlags flags) noexcept -> WindowFlags
    {
        return std::bit_cast<WindowFlags>(static_cast<std::uint8_t>(~std::to_underlying(flags)));
    }

    constexpr auto operator|=(WindowFlags& lhs, WindowFlags rhs) noexcept -> WindowFlags&
    {
        lhs = lhs | rhs;
        return lhs;
    }

    constexpr auto operator&=(WindowFlags& lhs, WindowFlags rhs) noexcept -> WindowFlags&
    {
        lhs = lhs & rhs;
        return lhs;
    }
}
