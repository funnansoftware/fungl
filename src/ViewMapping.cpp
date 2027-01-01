module fungl;

import std;
import :bounds;
import :clip_rect;
import :point;
import :render_state;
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

    auto RootMapping::scissor(const std::optional<ClipRect>& clip, Size pixels) const noexcept -> std::array<int, 4>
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

    auto RootMapping::maskPixels(const ClipRect::Mask& mask, Size pixels) const noexcept -> std::array<double, 4>
    {
        if (!Positive(window_) || !Positive(extent_) || !Positive(pixels))
        {
            return {};
        }

        // A circle in window units can have different horizontal and vertical pixel radii.
        const auto width = denominator_ * window_.width;
        const auto height = denominator_ * window_.height;
        return {((mask.x * numerator_) + x_) * pixels.width / width, ((mask.y * numerator_) + y_) * pixels.height / height,
                mask.radius * numerator_ * pixels.width / width, mask.radius * numerator_ * pixels.height / height};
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

        if (clip)
        {
            if (!IsFinite(*clip) || x < clip->left || y < clip->top || x >= clip->right || y >= clip->bottom)
            {
                return std::nullopt;
            }

            for (const auto* mask = clip->mask.get(); mask != nullptr; mask = mask->parent.get())
            {
                if (std::hypot(x - mask->x, y - mask->y) > mask->radius)
                {
                    return std::nullopt;
                }
            }
        }

        return Point{.x = static_cast<float>(x), .y = static_cast<float>(y)};
    }

    auto RootMapping::toWindow(Bounds bounds, const std::optional<ClipRect>& clip) const noexcept -> Bounds
    {
        if (!Positive(window_) || !Positive(extent_) || bounds.empty() || (clip && !IsFinite(*clip)))
        {
            return {};
        }

        // Clip before fitting. Even a finite offscreen coordinate can overflow when scaled.
        const double width = extent_.width;
        const double height = extent_.height;
        const ClipRect root{.right = width, .bottom = height};
        const auto& pane = clip ? *clip : root;
        auto left = std::max<double>({0, pane.left, bounds.left});
        auto top = std::max<double>({0, pane.top, bounds.top});
        const auto rightLimit = std::min<double>({width, pane.right, bounds.right});
        const auto bottomLimit = std::min<double>({height, pane.bottom, bounds.bottom});
        auto right = rightLimit;
        auto bottom = bottomLimit;

        if (right <= left || bottom <= top)
        {
            return {};
        }

        // The widest chord across each axis is at the nearest point to the center.
        for (const auto* mask = pane.mask.get(); mask != nullptr; mask = mask->parent.get())
        {
            const auto dx = std::max({left - mask->x, mask->x - right, 0.0});
            const auto dy = std::max({top - mask->y, mask->y - bottom, 0.0});
            const auto radius = mask->radius;

            if (std::hypot(dx, dy) > radius)
            {
                return {};
            }

            const auto halfWidth = std::sqrt((radius - dy) * (radius + dy));
            const auto halfHeight = std::sqrt((radius - dx) * (radius + dx));
            left = std::max(left, mask->x - halfWidth);
            right = std::min(right, mask->x + halfWidth);
            top = std::max(top, mask->y - halfHeight);
            bottom = std::min(bottom, mask->y + halfHeight);
        }

        const auto horizontal = [&](double x) { return static_cast<float>(((x * numerator_) + x_) / denominator_); };
        const auto vertical = [&](double y) { return static_cast<float>(((y * numerator_) + y_) / denominator_); };
        Bounds result{.left = horizontal(left), .top = vertical(top), .right = horizontal(right), .bottom = vertical(bottom)};

        // A circle includes its rim, even at a single tangent point. Advance the
        // half-open edges one float toward the original box, never beyond it.
        if (pane.mask)
        {
            result.right = std::nextafter(result.right, horizontal(rightLimit));
            result.bottom = std::nextafter(result.bottom, vertical(bottomLimit));
        }

        return result.empty() ? Bounds{} : result;
    }

    auto MakeViewMapping(const ResolvedState& state, std::optional<Size> logicalSize) noexcept -> ViewMapping
    {
        ViewMapping result{state.extent};
        result.logicalSize_ = logicalSize;
        result.clip_ = state.clip;
        result.x_ = state.x;
        result.y_ = state.y;
        result.view_ = state.view;
        result.model_ = state.model;
        result.transform_ = state.transform;
        result.inverse_ = state.transform.inverse();
        return result;
    }
}

namespace fungl
{
    ViewMapping::ViewMapping(Size windowSize, std::optional<Size> logicalSize) noexcept
        : extent_{logicalSize.value_or(windowSize)}, logicalSize_{logicalSize}, inverse_{Transform2D{}}
    {
    }

    auto ViewMapping::windowTransform(Size currentWindowSize) const noexcept -> Transform2D
    {
        return detail::RootMapping{currentWindowSize, logicalSize_}.transform() * transform_;
    }

    auto ViewMapping::nested(RenderState state) const -> ViewMapping
    {
        // Keep the factors separate so a replacement camera preserves the model.
        const detail::ResolvedState parent{
            .transform = transform_, .clip = clip_, .extent = extent_, .x = x_, .y = y_, .view = view_, .model = model_, .shader = {}};
        return detail::MakeViewMapping(detail::ResolveState(parent, std::move(state)), logicalSize_);
    }

    auto ViewMapping::toWindow(Bounds box, Size currentWindowSize, Transform2D transform) const noexcept -> Bounds
    {
        if (box.empty() || !inverse_ || !transform.inverse())
        {
            return {};
        }

        const auto project = [&](float x, float y) { return transform_.apply(transform.apply({.x = x, .y = y})); };
        const std::array corners{project(box.left, box.top), project(box.right, box.top), project(box.right, box.bottom),
                                 project(box.left, box.bottom)};

        if (!std::ranges::all_of(corners, [](Point point) { return std::isfinite(point.x) && std::isfinite(point.y); }))
        {
            return {};
        }

        const auto [left, right] = std::ranges::minmax(corners, {}, &Point::x);
        const auto [top, bottom] = std::ranges::minmax(corners, {}, &Point::y);
        return detail::RootMapping{currentWindowSize, logicalSize_}.toWindow({.left = left.x, .top = top.y, .right = right.x, .bottom = bottom.y},
                                                                             clip_);
    }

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
