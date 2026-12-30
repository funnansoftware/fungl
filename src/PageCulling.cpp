module fungl:page_culling;

import std;
import :bounds;
import :clip_rect;
import :graphics;
import :render_snapshot;
import :transform_2d;

namespace fungl::detail
{
    // TriangleRenderer stores these bounds with its vertex buffer across window redraws.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class PageCulling
    {
    public:
        auto update(const RenderSnapshot& snapshot, std::uint64_t previous) -> void
        {
            const auto count = std::size(snapshot.pages);

            if (count < 2 || !std::empty(snapshot.layout->materials))
            {
                pages_.clear();
                return;
            }

            const bool rebuild = previous == 0 || previous > snapshot.revision || count != std::size(pages_);
            pages_.resize(count);

            // A hidden page can move into view. Refresh it before testing either camera.
            for (const auto i : std::views::iota(0UZ, count))
            {
                if (rebuild || snapshot.modified[i] > previous)
                {
                    pages_[i] = measure(*snapshot.pages[i]);
                }
            }
        }

        [[nodiscard]] auto supports(const Transform2D& view, Size size) const noexcept -> bool
        {
            // Use the integer scissor edges only when the half-pixel margin to
            // sample centers comfortably covers float projection rounding.
            constexpr auto margin = 0.25;
            constexpr auto rounding = 8.0 * std::numeric_limits<float>::epsilon();
            const auto width = std::abs(static_cast<double>(view.tx)) + size.width;
            const auto height = std::abs(static_cast<double>(view.ty)) + size.height;
            return !std::empty(pages_) && view.xy == 0 && view.yx == 0 && view.xx > 0 && view.yy > 0 && std::isnormal(view.xx)
                   && std::isnormal(view.yy) && width * rounding < margin && height * rounding < margin;
        }

        auto draw(const Transform2D& view, const std::array<int, 4>& scissor, std::size_t triangles, auto&& submit) const noexcept -> void
        {
            const auto [x, y, width, height] = scissor;
            const auto left = static_cast<double>(x) - view.tx;
            const auto top = static_cast<double>(y) - view.ty;
            const ClipRect visible{
                .left = left / view.xx, .top = top / view.yy, .right = (left + width) / view.xx, .bottom = (top + height) / view.yy};
            constexpr auto pageSize = RenderSnapshot::PageSize;
            std::size_t first{};

            // Split only at rejected pages. The final page can be short.
            for (const auto i : std::views::iota(0UZ, std::size(pages_)))
            {
                const auto& box = pages_[i];

                if (box.left < visible.right && box.right > visible.left && box.top < visible.bottom && box.bottom > visible.top)
                {
                    continue;
                }

                const auto end = i * pageSize;

                if (first < end)
                {
                    submit(first, end);
                }

                first = end + pageSize;
            }

            if (first < triangles)
            {
                submit(first, triangles);
            }
        }

    private:
        [[nodiscard]] static auto measure(const RenderSnapshot::Page& page) noexcept -> Bounds
        {
            constexpr auto limit = std::numeric_limits<float>::infinity();
            Bounds box{.left = limit, .top = limit, .right = -limit, .bottom = -limit};

            for (const auto& triangle : page)
            {
                for (const auto& vertex : triangle)
                {
                    if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y))
                    {
                        return {.left = -limit, .top = -limit, .right = limit, .bottom = limit};
                    }

                    box.left = std::min(box.left, vertex.x);
                    box.top = std::min(box.top, vertex.y);
                    box.right = std::max(box.right, vertex.x);
                    box.bottom = std::max(box.bottom, vertex.y);
                }
            }

            return box;
        }

        std::vector<Bounds> pages_;
    };
}
