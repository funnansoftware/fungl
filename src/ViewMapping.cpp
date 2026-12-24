module fungl;

import std;
import :clip_rect;
import :point;
import :resolved_state;
import :size;
import :transform_2d;
import :view_mapping;

namespace fungl::detail
{
    namespace
    {
        [[nodiscard]] auto Positive(Size size) noexcept -> bool
        {
            return size.width > 0 && size.height > 0;
        }
    }

    RootMapping::RootMapping(Size windowSize, std::optional<Size> logicalSize) noexcept
        : window_{windowSize}, extent_{logicalSize.value_or(windowSize)}
    {
        if (!logicalSize || !Positive(window_) || !Positive(extent_))
        {
            return;
        }

        const bool widthLimits = static_cast<double>(window_.width) * extent_.height <= static_cast<double>(window_.height) * extent_.width;
        numerator_ = widthLimits ? window_.width : window_.height;
        denominator_ = widthLimits ? extent_.width : extent_.height;
        x_ = ((window_.width * denominator_) - (extent_.width * numerator_)) / 2;
        y_ = ((window_.height * denominator_) - (extent_.height * numerator_)) / 2;
    }

    auto RootMapping::transform() const noexcept -> Transform2D
    {
        const auto scale = static_cast<float>(numerator_ / denominator_);
        return {.xx = scale, .yy = scale, .tx = static_cast<float>(x_ / denominator_), .ty = static_cast<float>(y_ / denominator_)};
    }

    auto RootMapping::scissor(std::optional<ClipRect> clip, Size pixels) const noexcept -> std::array<int, 4>
    {
        if (!Positive(window_) || !Positive(extent_) || !Positive(pixels) || (clip && !IsFinite(*clip)))
        {
            return {};
        }

        if (!clip && x_ == 0 && y_ == 0)
        {
            return {0, 0, pixels.width, pixels.height};
        }

        // Pixel centers on an edge belong to the pane starting there. Use the same
        // operation on each edge and divide once to preserve exact half-pixel ties.
        struct Axis
        {
            double offset;
            int extent;
            int window;
            int pixels;
        };

        const auto edge = [&](double value, const Axis& axis)
        {
            constexpr double pixelCenter = 0.5;
            const auto logical = std::clamp(value, 0.0, static_cast<double>(axis.extent));
            const auto pixel = (((logical * numerator_) + axis.offset) * axis.pixels) / (denominator_ * axis.window);
            return static_cast<int>(std::clamp(std::ceil(pixel - pixelCenter), 0.0, static_cast<double>(axis.pixels)));
        };
        const Axis x{.offset = x_, .extent = extent_.width, .window = window_.width, .pixels = pixels.width};
        const Axis y{.offset = y_, .extent = extent_.height, .window = window_.height, .pixels = pixels.height};
        const auto left = edge(clip ? clip->left : 0, x);
        const auto top = edge(clip ? clip->top : 0, y);
        const auto right = edge(clip ? clip->right : extent_.width, x);
        const auto bottom = edge(clip ? clip->bottom : extent_.height, y);
        return {left, top, std::max(right - left, 0), std::max(bottom - top, 0)};
    }

    auto RootMapping::toRoot(Point point, const std::optional<ClipRect>& clip) const noexcept -> std::optional<Point>
    {
        if (!Positive(window_) || !Positive(extent_) || !std::isfinite(point.x) || !std::isfinite(point.y))
        {
            return std::nullopt;
        }

        const auto x = ((point.x * denominator_) - x_) / numerator_;
        const auto y = ((point.y * denominator_) - y_) / numerator_;

        if (x < 0 || y < 0 || x >= extent_.width || y >= extent_.height)
        {
            return std::nullopt;
        }

        if (clip && (!IsFinite(*clip) || x < clip->left || y < clip->top || x >= clip->right || y >= clip->bottom))
        {
            return std::nullopt;
        }

        return Point{.x = static_cast<float>(x), .y = static_cast<float>(y)};
    }

    auto MakeViewMapping(const ResolvedState& state, std::optional<Size> logicalSize) noexcept -> ViewMapping
    {
        ViewMapping result;
        result.extent_ = state.extent;
        result.logicalSize_ = logicalSize;
        result.clip_ = state.clip;
        result.inverse_ = state.transform.inverse();
        return result;
    }
}

namespace fungl
{
    auto ViewMapping::toLocal(Point point, Size currentWindowSize) const noexcept -> std::optional<Point>
    {
        const auto root = detail::RootMapping{currentWindowSize, logicalSize_}.toRoot(point, clip_);

        if (!inverse_ || !root)
        {
            return std::nullopt;
        }

        const auto local = inverse_->apply(*root);

        if (!std::isfinite(local.x) || !std::isfinite(local.y))
        {
            return std::nullopt;
        }

        return local;
    }
}
