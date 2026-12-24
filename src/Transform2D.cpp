module fungl;

import std;
import :transform_2d;

namespace fungl
{
    auto Transform2D::inverse() const noexcept -> std::optional<Transform2D>
    {
        if (!detail::IsFinite(*this))
        {
            return std::nullopt;
        }

        // Products of finite float coefficients fit in double even for tiny or very large scales.
        const double determinant = (double{xx} * yy) - (double{xy} * yx);

        if (determinant == 0)
        {
            return std::nullopt;
        }

        const auto a = yy / determinant;
        const auto b = -xy / determinant;
        const auto c = -yx / determinant;
        const auto d = xx / determinant;
        const auto x = ((double{xy} * ty) - (double{yy} * tx)) / determinant;
        const auto y = ((double{yx} * tx) - (double{xx} * ty)) / determinant;

        if (std::max({std::abs(a), std::abs(b), std::abs(c), std::abs(d), std::abs(x), std::abs(y)}) > std::numeric_limits<float>::max())
        {
            return std::nullopt;
        }

        return Transform2D{.xx = static_cast<float>(a),
                           .xy = static_cast<float>(b),
                           .yx = static_cast<float>(c),
                           .yy = static_cast<float>(d),
                           .tx = static_cast<float>(x),
                           .ty = static_cast<float>(y)};
    }
}
