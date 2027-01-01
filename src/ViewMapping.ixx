export module fungl:view_mapping;

import std;
import :bounds;
import :clip_rect;
import :point;
import :render_state;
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
        [[nodiscard]] auto scissor(const std::optional<ClipRect>& clip, Size pixels) const noexcept -> std::array<int, 4>;
        [[nodiscard]] auto maskPixels(const ClipRect::Mask& mask, Size pixels) const noexcept -> std::array<double, 4>;
        [[nodiscard]] auto toRoot(Point point, const std::optional<ClipRect>& clip) const noexcept -> std::optional<Point>;
        [[nodiscard]] auto toWindow(Bounds bounds, const std::optional<ClipRect>& clip) const noexcept -> Bounds;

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
        // A root view for queries that do not need an open render target.
        explicit ViewMapping(Size windowSize, std::optional<Size> logicalSize = std::nullopt) noexcept;
        [[nodiscard]] auto operator==(const ViewMapping&) const noexcept -> bool = default;

        // The original logical extent, even if a parent clips part of this viewport.
        [[nodiscard]] auto size() const noexcept -> Size
        {
            return extent_;
        }

        // The root's fixed extent, independent of this viewport and the current window size.
        [[nodiscard]] auto logicalSize() const noexcept -> std::optional<Size>
        {
            return logicalSize_;
        }

        // Unclipped placement, including the current root fit, for drawing scale and captured input.
        [[nodiscard]] auto windowTransform(Size currentWindowSize) const noexcept -> Transform2D;

        // Map a pointer in window units through the recorded placement and camera.
        [[nodiscard]] auto toLocal(Point point, Size currentWindowSize) const noexcept -> std::optional<Point>;

        // Follow the same placement, viewport and camera rules as a nested RenderScope.
        [[nodiscard]] auto nested(RenderState state) const -> ViewMapping;
        // Enclose the transformed corners in window units and clip to the visible view.
        [[nodiscard]] auto toWindow(Bounds box, Size currentWindowSize, Transform2D transform = {}) const noexcept -> Bounds;

    private:
        friend auto detail::MakeViewMapping(const detail::ResolvedState& state, std::optional<Size> logicalSize) noexcept -> ViewMapping;

        Size extent_{};
        std::optional<Size> logicalSize_;
        std::optional<detail::ClipRect> clip_;
        double x_{};
        double y_{};
        Transform2D view_;
        Transform2D model_;
        Transform2D transform_;
        std::optional<Transform2D> inverse_;
    };
}
