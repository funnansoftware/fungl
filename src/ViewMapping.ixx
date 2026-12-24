export module fungl:view_mapping;

import std;
import :clip_rect;
import :point;
export import :resolved_state;
import :size;
import :transform_2d;

export namespace fungl
{
    class ViewMapping;
}

namespace fungl::detail
{
    // Presentation and input share the same fit. Keep the ratio and centered offsets
    // in numerator units until converting the final edges to window or pixel units.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class RootMapping
    {
    public:
        RootMapping(Size windowSize, std::optional<Size> logicalSize) noexcept;

        [[nodiscard]] auto transform() const noexcept -> Transform2D;
        [[nodiscard]] auto scissor(std::optional<ClipRect> clip, Size pixels) const noexcept -> std::array<int, 4>;
        [[nodiscard]] auto toRoot(Point point, const std::optional<ClipRect>& clip) const noexcept -> std::optional<Point>;

    private:
        Size window_{};
        Size extent_{};
        double numerator_{1};
        double denominator_{1};
        double x_{};
        double y_{};
    };

    [[nodiscard]] extern auto MakeViewMapping(const ResolvedState& state, std::optional<Size> logicalSize) noexcept -> ViewMapping;
}

export namespace fungl
{
    class ViewMapping
    {
    public:
        // The original logical extent, even if a parent clips part of this viewport.
        [[nodiscard]] auto size() const noexcept -> Size
        {
            return extent_;
        }

        // Map a pointer in window units through the recorded placement and camera.
        [[nodiscard]] auto toLocal(Point point, Size currentWindowSize) const noexcept -> std::optional<Point>;

    private:
        friend auto detail::MakeViewMapping(const detail::ResolvedState& state, std::optional<Size> logicalSize) noexcept -> ViewMapping;

        ViewMapping() = default;
        Size extent_{};
        std::optional<Size> logicalSize_;
        std::optional<detail::ClipRect> clip_;
        std::optional<Transform2D> inverse_;
    };
}
