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
            contours_.push_back({.points = {point}});
            return *this;
        }

        // With no open contour this point starts a new one.
        auto lineTo(Point point) -> Path&
        {
            if (std::empty(contours_) || contours_.back().closed)
            {
                return moveTo(point);
            }

            auto& points = contours_.back().points;

            if (points.back() != point)
            {
                points.push_back(point);
            }

            return *this;
        }

        auto close() noexcept -> Path&
        {
            if (!std::empty(contours_))
            {
                auto& [points, closed] = contours_.back();

                if (std::size(points) > 1 && points.front() == points.back())
                {
                    points.pop_back();
                }

                closed = true;
            }

            return *this;
        }

    private:
        friend class Stroke;

        struct Contour
        {
            std::vector<Point> points;
            bool closed{};

            [[nodiscard]] auto segmentCount() const noexcept -> std::size_t
            {
                // Closing a two-point contour should not paint the same line twice.
                const auto count = std::size(points);
                return closed && count > 2 ? count : count - 1;
            }
        };

        std::vector<Contour> contours_;
    };
}
