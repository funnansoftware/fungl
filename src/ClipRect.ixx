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

        constexpr auto operator==(const ClipRect&) const noexcept -> bool = default;
    };

    [[nodiscard]] extern constexpr auto IsFinite(const ClipRect& clip) noexcept -> bool
    {
        return std::isfinite(clip.left) && std::isfinite(clip.top) && std::isfinite(clip.right) && std::isfinite(clip.bottom);
    }
}
