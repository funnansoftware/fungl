export module fungl.vector:fill;

import std;
import fungl;
import :path;
import :fill_style;

export extern "C++" namespace fungl::vector
{
    class Fill final
    {
    public:
        // Open contours close implicitly. Copies share geometry and have independent tints.
        // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
        Color color;

        [[nodiscard]] static auto create(const Path& path, const FillStyle& style = {}) -> std::expected<Fill, Error>;

        auto draw(DrawList& list) const -> void
        {
            geometry_.draw(list, color);
        }

    private:
        friend class fungl::RenderList;

        Fill(detail::PreparedPath geometry, Color tint) noexcept : color{tint}, geometry_{std::move(geometry)}
        {
        }

        [[nodiscard]] auto preparedPath() const noexcept -> const detail::PreparedPath&
        {
            return geometry_;
        }

        detail::PreparedPath geometry_;
    };
}
