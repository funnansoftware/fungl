export module fungl.vector:path;

import std;
import fungl;

export extern "C++" namespace fungl::vector
{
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
        friend class Stroke;

        struct Segment
        {
            Point end;
            std::variant<std::monostate, Point, std::array<Point, 2>> controls;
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
