#include "LinearLayout.h"

namespace panel
{
    namespace
    {
        using fungl::Point;
        using Align = LinearLayout::Align;
        using Direction = LinearLayout::Direction;

        // Work in main and cross coordinates. Swapping axes again converts
        // the result back to the parent's coordinates.
        [[nodiscard]] auto Axes(Point point, Direction direction) -> Point
        {
            return direction == Direction::Row ? point : Point{.x = point.y, .y = point.x};
        }

        [[nodiscard]] auto Content(const LinearLayout& layout, std::span<const LayoutSize> children) -> LayoutSize
        {
            const float gaps = std::empty(children) ? 0 : layout.spacing * static_cast<float>(std::size(children) - 1);
            const auto extent = [&](Point LayoutSize::* size)
            {
                Point total{.x = gaps};

                for (const auto& child : children)
                {
                    const auto item = Axes(child.*size, layout.direction);
                    total.x += item.x;
                    total.y = std::max(total.y, item.y);
                }

                return total;
            };

            return {.minimum = extent(&LayoutSize::minimum), .preferred = extent(&LayoutSize::preferred), .maximum = extent(&LayoutSize::maximum)};
        }

        [[nodiscard]] auto Offset(Align alignment, float extra) -> float
        {
            if (alignment == Align::Center)
            {
                return extra / 2;
            }

            return alignment == Align::End ? extra : 0;
        }

        // Each child takes the same fraction of its available growth or
        // shrinkage. Fixed children keep their size as long as the minima fit.
        [[nodiscard]] auto Length(float available, const LayoutSize& total, float minimum, float preferred, float maximum) -> float
        {
            if (available <= total.minimum.x)
            {
                return total.minimum.x > 0 ? minimum * (available / total.minimum.x) : minimum;
            }

            if (available >= total.maximum.x)
            {
                return maximum;
            }

            if (available < total.preferred.x)
            {
                return std::lerp(minimum, preferred, (available - total.minimum.x) / (total.preferred.x - total.minimum.x));
            }

            return std::lerp(preferred, maximum, (available - total.preferred.x) / (total.maximum.x - total.preferred.x));
        }
    }

    auto LinearLayout::measure(std::span<const LayoutSize> children) const -> LayoutSize
    {
        const auto total = Content(*this, children);
        const Point inset{.x = padding.left + padding.right, .y = padding.top + padding.bottom};
        return {.minimum = Axes(total.minimum, direction) + inset,
                .preferred = Axes(total.preferred, direction) + inset,
                .maximum = Axes(total.maximum, direction) + inset};
    }

    auto LinearLayout::arrange(fungl::Bounds area, std::span<const LayoutSize> children, std::span<fungl::Bounds> boxes) const -> void
    {
        const fungl::Bounds inner{.left = area.left + padding.left,
                                  .top = area.top + padding.top,
                                  .right = area.right - padding.right,
                                  .bottom = area.bottom - padding.bottom};

        if (inner.empty() || std::empty(children))
        {
            return;
        }

        const auto origin = Axes({.x = inner.left, .y = inner.top}, direction);
        const auto space = Axes({.x = inner.right - inner.left, .y = inner.bottom - inner.top}, direction);
        const auto total = Content(*this, children);

        // Below the minimum, compress gaps and children together so the last
        // child stays inside the padded area even in a very small container.
        const float gap = space.x < total.minimum.x ? spacing * (space.x / total.minimum.x) : spacing;
        float cursor = origin.x + Offset(main, std::max(0.0F, space.x - total.maximum.x));

        for (auto&& [child, box] : std::views::zip(children, boxes))
        {
            const auto minimum = Axes(child.minimum, direction);
            const auto preferred = Axes(child.preferred, direction);
            const auto maximum = Axes(child.maximum, direction);
            const float length = Length(space.x, total, minimum.x, preferred.x, maximum.x);
            const float breadth = std::min(space.y, maximum.y);
            const float across = origin.y + Offset(cross, space.y - breadth);
            const auto start = Axes({.x = cursor, .y = across}, direction);
            const float next = cursor + length;
            const auto end = Axes({.x = next, .y = across + breadth}, direction);

            // Fractional widths can round past the last edge. A pick at the
            // parent's right or bottom edge must still miss every child.
            box = inner.intersection({.left = start.x, .top = start.y, .right = end.x, .bottom = end.y});
            cursor = next + gap;
        }
    }
}
