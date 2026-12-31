export module fungl:clip_rect;

import std;

namespace fungl::detail
{
    // Half-open edges in logical root coordinates, before fitting to a window.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ClipRect
    {
        // Keep the original circles in root coordinates for fitting on replay.
        // A rectangular child reuses the entire chain without allocating.
        struct Mask
        {
            double x{};
            double y{};
            double radius{};
            std::shared_ptr<const Mask> parent;

            [[nodiscard]] auto sameCircle(const Mask& other) const noexcept -> bool
            {
                return x == other.x && y == other.y && radius == other.radius;
            }
        };

        double left{};
        double top{};
        double right{};
        double bottom{};
        std::shared_ptr<const Mask> mask = nullptr;

        // Replay can grow the root to the right and down. Only these clips
        // are guaranteed to stay empty at every window size and pixel density.
        [[nodiscard]] constexpr auto empty() const noexcept -> bool
        {
            return right <= left || bottom <= top || right <= 0 || bottom <= 0;
        }

        [[nodiscard]] auto operator==(const ClipRect& other) const noexcept -> bool
        {
            if (left != other.left || top != other.top || right != other.right || bottom != other.bottom)
            {
                return false;
            }

            const auto* a = mask.get();
            const auto* b = other.mask.get();

            while (a != b)
            {
                if (a == nullptr || b == nullptr || !a->sameCircle(*b))
                {
                    return false;
                }

                a = a->parent.get();
                b = b->parent.get();
            }

            return true;
        }
    };

    [[nodiscard]] extern constexpr auto IsFinite(const ClipRect& clip) noexcept -> bool
    {
        return std::isfinite(clip.left) && std::isfinite(clip.top) && std::isfinite(clip.right) && std::isfinite(clip.bottom);
    }
}
