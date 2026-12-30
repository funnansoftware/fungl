export module fungl.vector:stroke;

import std;
import fungl;
import :path;
import :stroke_style;

export extern "C++" namespace fungl::vector
{
    class Stroke final
    {
    public:
        // Copies share prepared geometry and have independent tints.
        // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
        Color color;

        [[nodiscard]] static auto create(const Path& path, StrokeStyle style = {}) -> std::expected<Stroke, Error>;

        auto draw(DrawList& list) const -> void
        {
            geometry_.draw(list, color);
        }

    private:
        friend class fungl::RenderList;

        Stroke(detail::PreparedStroke geometry, Color tint) noexcept : color{tint}, geometry_{std::move(geometry)}
        {
        }

        [[nodiscard]] auto preparedStroke() const noexcept -> const detail::PreparedStroke&
        {
            return geometry_;
        }

        detail::PreparedStroke geometry_;
    };
}
