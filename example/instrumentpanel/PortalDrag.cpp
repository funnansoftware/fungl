#include "PortalDrag.h"

namespace panel
{
    namespace
    {
        using fungl::Point;
        constexpr auto Frame = PanelLayout::FrameSize;

        [[nodiscard]] auto ResizedScale(fungl::Bounds area, Point origin, float scale, Point delta) -> float
        {
            constexpr float minimum = Placement::MinimumScale;
            const float maximum = std::min({1.0F, (area.right - origin.x) / Frame.x, (area.bottom - origin.y) / Frame.y});

            // Project motion along the diagonal to preserve the aspect ratio.
            const float change = fungl::Dot(delta, Frame) / fungl::LengthSquared(Frame);
            return std::clamp(scale + change, minimum, std::max(minimum, maximum));
        }

        [[nodiscard]] auto Destination(const PanelLayout& layout, Point point) -> Dock
        {
            const auto first = layout.dropTarget(Dock::First);
            const auto second = layout.dropTarget(Dock::Second);
            const bool wide = layout.design == PanelLayout::Wide;

            if (wide ? point.x < first.right : point.y < first.bottom)
            {
                return Dock::First;
            }

            if (wide ? point.x >= second.left : point.y >= second.top)
            {
                return Dock::Second;
            }

            return Dock::Free;
        }
    }

    auto PortalDrag::update(const PanelLayout& initial, Point pointer) -> void
    {
        constexpr float threshold = 4;
        const auto delta = pointer - start;
        preview.reset();

        if (fungl::LengthSquared(delta) < threshold * threshold)
        {
            return;
        }

        const auto frame = initial.bounds(portal);
        const Point origin{.x = frame.left, .y = frame.top};
        const auto index = std::to_underlying(portal);
        const auto& original = initial.placements[index];
        auto& positions = preview.emplace(initial.placements);

        if (kind == Kind::Resize)
        {
            const float scale = ResizedScale(initial.workspace, origin, original.scale, delta);

            if (scale != original.scale)
            {
                positions[index] = initial.floating(origin, scale);
            }

            return;
        }

        const auto target = Destination(initial, pointer);

        if (target != Dock::Free)
        {
            positions[index] = {.dock = target};
            auto& other = positions[std::to_underlying(Other(portal))];

            if (other.dock == target)
            {
                other.dock = target == Dock::First ? Dock::Second : Dock::First;
            }

            return;
        }

        // A docked frame fills a whole row or column. Leave room to move it
        // while keeping the grabbed point on the title under the pointer.
        constexpr float detached = 0.8F;
        const float scale = original.dock == Dock::Free ? original.scale : detached;
        const auto grab = (start - origin) / original.scale;
        positions[index] = initial.floating(pointer - grab * scale, scale);
    }
}
