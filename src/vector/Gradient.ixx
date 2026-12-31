export module fungl.vector:gradient;

import std;
import fungl;
import :gradient_stop;

export extern "C++" namespace fungl::vector
{
    class Fill;
    class Stroke;

    // Coordinates are local to the path. Fill and Stroke validate the style
    // when they prepare geometry, just as they do for solid colors.
    class Gradient
    {
    public:
        [[nodiscard]] static auto linear(Point start, Point end, std::span<const GradientStop> stops) -> Gradient;
        [[nodiscard]] static auto linear(Point start, Point end, std::initializer_list<GradientStop> stops) -> Gradient;
        [[nodiscard]] static auto radial(Point center, float radius, std::span<const GradientStop> stops) -> Gradient;
        [[nodiscard]] static auto radial(Point center, float radius, std::initializer_list<GradientStop> stops) -> Gradient;

    private:
        friend class Fill;
        friend class Stroke;

        Gradient(Point origin, std::variant<Point, float> extent, std::span<const GradientStop> stops);
        [[nodiscard]] auto appendTo(detail::PathRecords& records, ErrorCode code) const -> std::expected<void, Error>;

        Point origin_;
        std::variant<Point, float> extent_;
        std::vector<GradientStop> stops_;
    };
}
