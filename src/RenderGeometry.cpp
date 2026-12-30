module fungl;

import std;

namespace fungl::detail
{
    auto RenderGeometry::inheritsCurveEdges() const noexcept -> bool
    {
        if (const auto* list = std::get_if<DrawList>(&data))
        {
            return !std::empty(list->curves_);
        }

        const auto* fan = std::get_if<Fan>(&data);
        return fan != nullptr && fan->inheritedRadius > 0;
    }

    // Build a compact alternative only on first smooth replay. Preserve the
    // hard mesh for custom fill shaders and never replay user callbacks.
    auto RenderGeometry::prepareSmooth() -> void
    {
        if (smooth || !inheritsCurveEdges())
        {
            return;
        }

        DrawList result;

        if (const auto* fan = std::get_if<Fan>(&data))
        {
            result.draw(Circle{.center = fan->center, .radius = fan->inheritedRadius, .color = fan->color, .edges = EdgeMode::Smooth});
        }
        else if (const auto* list = std::get_if<DrawList>(&data))
        {
            const auto source = list->triangles();
            auto runs = MaterialRuns(*list);
            auto error = ErrorTriangle(*list);
            std::size_t first{};
            const auto copyUntil = [&](std::size_t end)
            {
                const auto skipped = first - std::size(result.triangles_);
                const auto range = source.subspan(first, end - first);
                result.triangles_.insert(std::end(result.triangles_), std::begin(range), std::end(range));

                while (!std::empty(runs) && runs.front().firstTriangle < end)
                {
                    auto run = runs.front();
                    run.firstTriangle -= skipped;
                    result.materials_.push_back(std::move(run));
                    runs = runs.subspan(1);
                }
            };

            for (const auto& curve : list->curves_)
            {
                copyUntil(curve.first);
                result.drawAnalytic(curve.quad, {.edges = EdgeMode::Smooth});
                first = curve.end;

                if (first <= ErrorTriangle(*list))
                {
                    error = ErrorTriangle(*list) - first + std::size(result.triangles_);
                }
            }

            copyUntil(std::size(source));

            if (list->error_)
            {
                result.error_ = std::make_shared<const DrawList::RecordedError>(
                    DrawList::RecordedError{.diagnostic = list->error_->diagnostic, .triangle = error});
            }
        }

        smooth = std::make_unique<RenderGeometry>(RenderGeometry{.data = std::move(result)});
    }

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

        if (const auto* stroke = std::get_if<Stroke>(&data))
        {
            return 2 * std::size(stroke->geometry.quads());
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
        else if (const auto* stroke = std::get_if<Stroke>(&data))
        {
            // The last two vertices span the local bounding box of each segment.
            for (const auto& [start, end, c, d] : stroke->geometry.quads())
            {
                box = extend(box, {.x = c.x, .y = c.y});
                box = extend(box, {.x = d.x, .y = d.y});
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

        if (const auto* stroke = std::get_if<Stroke>(&data); stroke != nullptr && stroke->geometry.data_)
        {
            return {&stroke->geometry.data_->run, 1};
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

        if (const auto* stroke = std::get_if<Stroke>(&data))
        {
            const auto quads = stroke->geometry.quads();

            for (auto& triangle : destination)
            {
                const auto& [a, b, c, d] = quads[first / 2];
                triangle = first % 2 == 0 ? Triangle{a, b, c} : Triangle{a, c, d};
                triangle.front().color = stroke->color;
                ++first;
            }

            if (!identity)
            {
                DrawList::project(destination, transform);
            }

            return;
        }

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
