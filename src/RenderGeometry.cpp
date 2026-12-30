module fungl;

import std;

namespace fungl::detail
{
    auto RenderGeometry::count() const noexcept -> std::size_t
    {
        if (const auto* list = std::get_if<DrawList>(&data))
        {
            return std::size(list->triangles());
        }

        if (const auto* fan = std::get_if<Fan>(&data))
        {
            return std::empty(fan->contour) ? 0 : std::size(fan->contour) - 1;
        }

        return 2;
    }

    auto RenderGeometry::localBounds() const noexcept -> Bounds
    {
        // Inspect the capture only on demand, before any scene or view transform.
        constexpr float limit = std::numeric_limits<float>::max();
        Bounds box{.left = limit, .top = limit, .right = -limit, .bottom = -limit};
        const auto finite = [](const auto& point) { return std::isfinite(point.x) && std::isfinite(point.y); };
        // Pass values. With references, MSVC needs more than twice the time for a large capture.
        const auto extend = [](Bounds bounds, Point point) -> Bounds
        {
            return {.left = std::min(bounds.left, point.x),
                    .top = std::min(bounds.top, point.y),
                    .right = std::max(bounds.right, point.x),
                    .bottom = std::max(bounds.bottom, point.y)};
        };

        bool valid{true};

        if (const auto* list = std::get_if<DrawList>(&data))
        {
            // A triangle with a nonfinite corner is never drawn. Leave it out and keep the rest.
            for (const auto& triangle : list->triangles())
            {
                if (std::ranges::all_of(triangle, finite))
                {
                    for (const auto& vertex : triangle)
                    {
                        box = extend(box, {.x = vertex.x, .y = vertex.y});
                    }
                }
            }
        }
        else if (const auto* quad = std::get_if<Quad>(&data))
        {
            valid = std::ranges::all_of(quad->corners, finite);

            for (const auto corner : quad->corners)
            {
                box = extend(box, corner);
            }
        }
        else if (const auto* fan = std::get_if<Fan>(&data))
        {
            valid = finite(fan->center) && std::ranges::all_of(fan->contour, finite);
            box = extend(box, fan->center);

            for (const auto corner : fan->contour)
            {
                box = extend(box, corner);
            }
        }

        return valid && !box.empty() ? box : Bounds{};
    }

    auto RenderGeometry::materials() const noexcept -> std::span<const MaterialRun>
    {
        if (const auto* list = std::get_if<DrawList>(&data))
        {
            return MaterialRuns(*list);
        }

        return {};
    }

    auto RenderGeometry::sameLayout(const RenderGeometry& other) const -> bool
    {
        const auto sameRun = [](const MaterialRun& left, const MaterialRun& right)
        { return left.firstTriangle == right.firstTriangle && left.triangleCount == right.triangleCount && left.source == right.source; };
        return count() == other.count() && std::ranges::equal(materials(), other.materials(), sameRun);
    }

    namespace
    {
        // Write vertices directly to the page. Building an intermediate triangle
        // here adds a copy in the inner loop on MSVC.
        auto Fill(Triangle& triangle, Point a, Point b, Point c, Color color) noexcept -> void
        {
            auto& [first, second, third] = triangle;
            first = {.x = a.x, .y = a.y, .color = color};
            second = {.x = b.x, .y = b.y, .color = color};
            third = {.x = c.x, .y = c.y, .color = color};
        }

        auto WriteQuad(std::span<Triangle> destination, std::size_t first, const RenderGeometry::Quad& quad, const auto& project) noexcept -> void
        {
            const auto& [a, b, c, d] = quad.corners;
            const auto topLeft = project(a);
            const auto bottomRight = project(c);

            if (first == 0)
            {
                Fill(destination.front(), topLeft, project(b), bottomRight, quad.color);
            }

            if (first + std::size(destination) == 2)
            {
                Fill(destination.back(), topLeft, bottomRight, project(d), quad.color);
            }
        }

        auto WriteFan(std::span<Triangle> destination, std::size_t first, const RenderGeometry::Fan& fan, const auto& project) noexcept -> void
        {
            const auto contour = std::span{fan.contour}.subspan(first, std::size(destination) + 1);
            const auto center = project(fan.center);
            auto previous = project(contour.front());
            auto output = std::begin(destination);

            for (const auto point : contour.subspan(1))
            {
                const auto next = project(point);
                Fill(*output++, center, previous, next, fan.color);
                previous = next;
            }
        }
    }

    // A page boundary may split any primitive. Read only the local geometry
    // needed for this slice and write only the caller's preallocated span.
    auto RenderGeometry::write(std::span<Triangle> destination, std::size_t first, const Transform2D& transform) const noexcept -> void
    {
        const auto project = [&](Point point)
        {
            return Point{.x = (transform.xx * point.x) + (transform.xy * point.y) + transform.tx,
                         .y = (transform.yx * point.x) + (transform.yy * point.y) + transform.ty};
        };
        const bool identity = transform == Transform2D{};

        if (const auto* list = std::get_if<DrawList>(&data))
        {
            const auto source = list->triangles().subspan(first, std::size(destination));

            if (identity)
            {
                std::ranges::copy(source, std::begin(destination));
                return;
            }

            const auto projectVertex = [&](const Vertex& vertex)
            {
                const auto point = project({.x = vertex.x, .y = vertex.y});
                return Vertex{.x = point.x, .y = point.y, .color = vertex.color, .texCoord = vertex.texCoord};
            };
            auto output = std::begin(destination);

            for (const auto& triangle : source)
            {
                std::ranges::transform(triangle, std::begin(*output++), projectVertex);
            }

            return;
        }

        const auto expand = [&](const auto& position)
        {
            if (const auto* quad = std::get_if<Quad>(&data))
            {
                WriteQuad(destination, first, *quad, position);
            }
            else if (const auto* fan = std::get_if<Fan>(&data))
            {
                WriteFan(destination, first, *fan, position);
            }
        };

        if (identity)
        {
            expand(std::identity{});
        }
        else
        {
            expand(project);
        }
    }
}
