export module fungl:transform_2d;

import std;
import :point;

export namespace fungl
{
    struct Transform2D
    {
        float xx{1.0F};
        float xy{};
        float yx{};
        float yy{1.0F};
        float tx{};
        float ty{};

        [[nodiscard]] static constexpr auto translation(Point offset) noexcept -> Transform2D
        {
            return {.tx = offset.x, .ty = offset.y};
        }

        [[nodiscard]] static constexpr auto scaling(float x, float y) noexcept -> Transform2D
        {
            return {.xx = x, .yy = y};
        }

        // Positive degrees turn clockwise in window coordinates.
        [[nodiscard]] static auto rotation(float degrees) noexcept -> Transform2D
        {
            const auto angle = std::remainder(static_cast<double>(degrees), 360.0) * std::numbers::pi / 180.0;
            const auto cosine = static_cast<float>(std::cos(angle));
            const auto sine = static_cast<float>(std::sin(angle));
            return {.xx = cosine, .xy = -sine, .yx = sine, .yy = cosine};
        }

        [[nodiscard]] constexpr auto apply(Point point) const noexcept -> Point
        {
            return {.x = (xx * point.x) + (xy * point.y) + tx, .y = (yx * point.x) + (yy * point.y) + ty};
        }

        [[nodiscard]] auto inverse() const noexcept -> std::optional<Transform2D>;
        [[nodiscard]] auto operator==(const Transform2D&) const noexcept -> bool = default;
    };

    // Apply the local transform first, then the parent's transform.
    [[nodiscard]] constexpr auto operator*(const Transform2D& parent, const Transform2D& local) noexcept -> Transform2D
    {
        return {
            .xx = (parent.xx * local.xx) + (parent.xy * local.yx),
            .xy = (parent.xx * local.xy) + (parent.xy * local.yy),
            .yx = (parent.yx * local.xx) + (parent.yy * local.yx),
            .yy = (parent.yx * local.xy) + (parent.yy * local.yy),
            .tx = (parent.xx * local.tx) + (parent.xy * local.ty) + parent.tx,
            .ty = (parent.yx * local.tx) + (parent.yy * local.ty) + parent.ty,
        };
    }
}

namespace fungl::detail
{
    [[nodiscard]] extern constexpr auto IsFinite(const Transform2D& t) noexcept -> bool
    {
        return std::isfinite(t.xx) && std::isfinite(t.xy) && std::isfinite(t.yx) && std::isfinite(t.yy) && std::isfinite(t.tx) && std::isfinite(t.ty);
    }
}
