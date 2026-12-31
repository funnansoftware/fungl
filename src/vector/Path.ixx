export module fungl.vector:path;

import std;
import fungl;

export extern "C++" namespace fungl::vector
{
    class Fill;
    class Stroke;

    class Path
    {
    public:
        auto moveTo(Point point) -> Path&
        {
            contours_.push_back({.start = point, .segments = {}});
            return *this;
        }

        // With no open contour the endpoint starts a new one.
        auto lineTo(Point point) -> Path&
        {
            return append({.end = point, .controls = {}});
        }

        auto quadraticTo(Point control, Point end) -> Path&
        {
            return append({.end = end, .controls = control});
        }

        auto cubicTo(Point firstControl, Point secondControl, Point end) -> Path&
        {
            return append({.end = end, .controls = std::array{firstControl, secondControl}});
        }

        auto close() noexcept -> Path&
        {
            if (!std::empty(contours_))
            {
                contours_.back().closed = true;
            }

            return *this;
        }

    private:
        friend class Fill;
        friend class Stroke;

        struct Segment
        {
            Point end;
            std::variant<std::monostate, Point, std::array<Point, 2>> controls;

            [[nodiscard]] auto controlPoints() const noexcept -> std::span<const Point>
            {
                if (const auto* control = std::get_if<Point>(&controls))
                {
                    return {control, 1};
                }

                if (const auto* pair = std::get_if<std::array<Point, 2>>(&controls))
                {
                    return *pair;
                }

                return {};
            }

            [[nodiscard]] auto cubic(Point start) const noexcept -> std::optional<std::array<Point, 4>>
            {
                const auto finite = [](Point point) { return std::isfinite(point.x) && std::isfinite(point.y); };
                const auto points = controlPoints();

                if (!finite(end) || !std::ranges::all_of(points, finite))
                {
                    return std::nullopt;
                }

                if (std::size(points) == 2)
                {
                    return std::array{start, points.front(), points.back(), end};
                }

                // An endpoint control traces the line at varying speed.
                // Otherwise elevate to a cubic with the same point at every t.
                if (!std::empty(points) && points.front() != start && points.front() != end)
                {
                    constexpr float weight = 2.0F / 3.0F;
                    return std::array{start, Lerp(start, points.front(), weight), Lerp(end, points.front(), weight), end};
                }

                return std::array{start, start, end, end};
            }
        };

        struct Contour
        {
            Point start;
            std::vector<Segment> segments;
            bool closed{};
        };

        auto append(Segment segment) -> Path&
        {
            if (std::empty(contours_) || contours_.back().closed)
            {
                return moveTo(segment.end);
            }

            auto& [start, segments, closed] = contours_.back();
            const auto current = std::empty(segments) ? start : segments.back().end;

            // A curve can return to its starting point and still enclose a loop.
            if (current != segment.end || !std::holds_alternative<std::monostate>(segment.controls))
            {
                segments.push_back(segment);
            }

            return *this;
        }

        std::vector<Contour> contours_;
    };
}
