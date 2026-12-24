export module fungl:clip_rect;

import std;

namespace fungl::detail
{
    // Half-open edges in logical root coordinates, before fitting to a window.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ClipRect
    {
        double left{};
        double top{};
        double right{};
        double bottom{};

        // Replay can grow the root to the right and down. Only these clips
        // are guaranteed to stay empty at every window size and pixel density.
        [[nodiscard]] constexpr auto empty() const noexcept -> bool
        {
            return right <= left || bottom <= top || right <= 0 || bottom <= 0;
        }

        constexpr auto operator==(const ClipRect&) const noexcept -> bool = default;
    };

    [[nodiscard]] extern constexpr auto IsFinite(const ClipRect& clip) noexcept -> bool
    {
        return std::isfinite(clip.left) && std::isfinite(clip.top) && std::isfinite(clip.right) && std::isfinite(clip.bottom);
    }
}
