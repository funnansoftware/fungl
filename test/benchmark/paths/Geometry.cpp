#include "Geometry.h"

namespace paths
{
    namespace
    {
        namespace fv = fungl::vector;

        auto AddRing(fv::Path& path, fungl::Point center, float radius) -> void
        {
            // Four cubic quarters with the midpoint of each on the circle.
            constexpr float handle = 4 * (std::numbers::sqrt2_v<float> - 1) / 3;
            const fungl::Point x{.x = radius};
            const fungl::Point y{.y = radius};
            const auto dx = x * handle;
            const auto dy = y * handle;
            path.moveTo(center + x)
                .cubicTo(center + x + dy, center + y + dx, center + y)
                .cubicTo(center + y - dx, center - x + dy, center - x)
                .cubicTo(center - x - dy, center - y - dx, center - y)
                .cubicTo(center - y + dx, center + x - dy, center + x)
                .close();
        }

        [[nodiscard]] auto Stroke(const Contact& contact) -> std::expected<fv::Stroke, fungl::Error>
        {
            const auto& [ring, line] = contact;
            fv::Path path;
            AddRing(path, ring.start, ring.radius);
            path.moveTo(line.start).lineTo(line.end);
            return fv::Stroke::create(path, {.thickness = ring.width, .color = ring.color, .edges = fungl::EdgeMode::Smooth});
        }

        [[nodiscard]] auto Fill(const Contact& contact) -> std::expected<fv::Fill, fungl::Error>
        {
            const auto& [ring, line] = contact;
            fv::Path path;
            AddRing(path, ring.start, ring.radius + (ring.width / 2));
            AddRing(path, ring.start, ring.radius - (ring.width / 2));
            const auto direction = fungl::Normalize(line.end - line.start);
            const auto offset = fungl::Point{.x = -direction.y, .y = direction.x} * (line.width / 2);
            path.moveTo(line.start - offset).lineTo(line.end - offset).lineTo(line.end + offset).lineTo(line.start + offset).close();
            return fv::Fill::create(path, {.color = ring.color, .rule = fv::FillRule::EvenOdd, .edges = fungl::EdgeMode::Smooth});
        }
    }

    auto AnalyticContact::draw(fungl::DrawList& list) const -> void
    {
        // Request smooth edges at capture so the retained list only builds
        // the analytic quads. A circle's outline extends inward from its radius.
        const auto& [ring, line] = contact;
        list.draw(fungl::Circle{.center = ring.start,
                                .radius = ring.radius + (ring.width / 2),
                                .color = {.a = 0},
                                .outline = {.color = ring.color, .thickness = ring.width},
                                .edges = fungl::EdgeMode::Smooth});
        list.draw(fungl::Line{.start = line.start, .end = line.end, .thickness = line.width, .color = line.color, .edges = fungl::EdgeMode::Smooth});
    }

    auto Prepare(Method method, const Contact& contact) -> std::expected<Glyph, fungl::Error>
    {
        switch (method)
        {
            case Method::Analytic:
                return AnalyticContact{.contact = contact};
            case Method::Mesh:
                return aa::Instrument{.strokes = contact, .geometry = aa::Geometry::Fringe};
            case Method::Stroke:
                return Stroke(contact);
            case Method::Fill:
                return Fill(contact);
        }

        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Unknown path benchmark method"}};
    }
}
