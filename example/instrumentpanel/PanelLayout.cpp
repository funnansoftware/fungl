#include "PanelLayout.h"

namespace panel
{
    namespace
    {
        using fungl::Bounds;
        using fungl::Point;
        using fungl::Size;

        [[nodiscard]] auto Fit(Size size, Size design) -> float
        {
            return std::min(static_cast<float>(size.width) / static_cast<float>(design.width),
                            static_cast<float>(size.height) / static_cast<float>(design.height));
        }

        [[nodiscard]] auto Button(Point center, float width) -> Bounds
        {
            constexpr float halfHeight = 17;
            const float halfWidth = width * 0.5F;
            return {.left = center.x - halfWidth, .top = center.y - halfHeight, .right = center.x + halfWidth, .bottom = center.y + halfHeight};
        }
    }

    auto Other(Portal portal) -> Portal
    {
        return portal == Portal::Radar ? Portal::Flight : Portal::Radar;
    }

    PanelLayout::PanelLayout(Size size, Placements positions)
        : design{Fit(size, Wide) >= Fit(size, Tall) ? Wide : Tall}, zoom{Fit(size, design)}, placements{positions}
    {
        const auto width = static_cast<float>(design.width);
        const auto height = static_cast<float>(design.height);
        const float x = (static_cast<float>(size.width) - (width * zoom)) * 0.5F;
        const float y = (static_cast<float>(size.height) - (height * zoom)) * 0.5F;
        dashboard = {.transform = {.xx = zoom, .yy = zoom, .tx = x, .ty = y}, .edges = fungl::EdgeMode::Smooth};
        constexpr float inset = 12;
        constexpr float header = 64;
        const float side = zoom > 0 ? x / zoom : 0;
        const float extra = zoom > 0 ? y / zoom : 0;
        workspace = {.left = inset - side, .top = header + inset, .right = width + side - inset, .bottom = height + extra - inset};
    }

    auto PanelLayout::slot(Dock dock) const -> Bounds
    {
        constexpr Point left{.x = 22, .y = 80};
        constexpr Point right{.x = 602, .y = 80};
        constexpr Point top{.x = 20, .y = 80};
        constexpr Point bottom{.x = 20, .y = 672};
        const bool first = dock == Dock::First;
        const auto horizontal = first ? left : right;
        const auto vertical = first ? top : bottom;
        const auto start = design == Wide ? horizontal : vertical;
        return {.left = start.x, .top = start.y, .right = start.x + FrameSize.x, .bottom = start.y + FrameSize.y};
    }

    auto PanelLayout::dropTarget(Dock dock) const -> Bounds
    {
        constexpr float reach = 72;
        auto area = workspace;
        const bool first = dock == Dock::First;

        if (design == Wide)
        {
            area.left = first ? area.left : area.right - reach;
            area.right = first ? area.left + reach : area.right;
        }
        else
        {
            area.top = first ? area.top : area.bottom - reach;
            area.bottom = first ? area.top + reach : area.bottom;
        }

        return area;
    }

    auto PanelLayout::floating(Point origin, float scale) const -> Placement
    {
        const auto size = FrameSize * scale;
        const auto x = std::clamp((origin.x - workspace.left) / (workspace.right - workspace.left - size.x), 0.0F, 1.0F);
        const auto y = std::clamp((origin.y - workspace.top) / (workspace.bottom - workspace.top - size.y), 0.0F, 1.0F);
        const auto fraction = design == Wide ? Point{.x = x, .y = y} : Point{.x = y, .y = x};
        return {.fraction = fraction, .scale = scale};
    }

    auto PanelLayout::bounds(Portal portal) const -> Bounds
    {
        const auto& position = placements[std::to_underlying(portal)];

        if (position.dock != Dock::Free)
        {
            return slot(position.dock);
        }

        const auto size = FrameSize * position.scale;
        const auto [along, across] = position.fraction;
        const float x = std::lerp(workspace.left, workspace.right - size.x, design == Wide ? along : across);
        const float y = std::lerp(workspace.top, workspace.bottom - size.y, design == Wide ? across : along);
        return {.left = x, .top = y, .right = x + size.x, .bottom = y + size.y};
    }

    auto PanelLayout::hit(Point local, Portal front) const -> std::optional<Portal>
    {
        for (const auto portal : {front, Other(front)})
        {
            if (bounds(portal).contains(local))
            {
                return portal;
            }
        }

        return std::nullopt;
    }

    auto PanelLayout::frame(Portal portal) const -> fungl::RenderState
    {
        const auto box = bounds(portal);
        const float scale = placements[std::to_underlying(portal)].scale;
        const fungl::Transform2D local{.xx = scale, .yy = scale, .tx = box.left, .ty = box.top + (Bar * scale)};
        return {.transform = dashboard.transform * local, .edges = fungl::EdgeMode::Smooth};
    }

    auto PanelLayout::viewport(Portal portal) const -> fungl::Viewport
    {
        const auto transform = frame(portal).transform;
        const auto center = transform.apply(Center);
        const int width = std::max(1, static_cast<int>(std::round(2 * Center.x * transform.xx)));
        const int height = std::max(1, static_cast<int>(std::round(2 * Center.y * transform.yy)));
        const Point half{.x = static_cast<float>(width) * 0.5F, .y = static_cast<float>(height) * 0.5F};
        return {.position = center - half, .size = {.width = width, .height = height}};
    }

    auto PanelLayout::radar(float range) const -> fungl::RenderState
    {
        auto pane = viewport(Portal::Radar);
        const auto transform = frame(Portal::Radar).transform;
        const float radius = Radius * transform.xx;
        pane.mask = fungl::CircleMask{.center = transform.apply(Center) - pane.position, .radius = radius};
        return {.viewport = pane, .camera = fungl::Camera{.position = Point{}, .zoom = radius / range}, .edges = fungl::EdgeMode::Smooth};
    }

    auto PanelLayout::flight() const -> fungl::RenderState
    {
        const float scale = frame(Portal::Flight).transform.xx;
        return {.viewport = viewport(Portal::Flight), .camera = fungl::Camera{.position = Center, .zoom = scale}, .edges = fungl::EdgeMode::Smooth};
    }

    auto PanelLayout::rangeButton(std::size_t index) -> Bounds
    {
        constexpr Point first{.x = 342, .y = -24};
        constexpr float step = 49;
        constexpr float width = 44;
        return Button(first + Point{.x = step * static_cast<float>(index)}, width);
    }

    auto PanelLayout::autoButton() -> Bounds
    {
        constexpr Point offset{.x = 482, .y = -24};
        constexpr float width = 132;
        return Button(offset, width);
    }

    auto PanelLayout::tileButton() const -> Bounds
    {
        constexpr float width = 88;
        constexpr Point offset{.x = -301, .y = 32};
        return Button(Point{.x = static_cast<float>(design.width)} + offset, width);
    }

    auto PanelLayout::pauseButton() const -> Bounds
    {
        constexpr float width = 110;
        constexpr Point offset{.x = -192, .y = 32};
        return Button(Point{.x = static_cast<float>(design.width)} + offset, width);
    }

    auto PanelLayout::resetButton() const -> Bounds
    {
        constexpr float width = 108;
        constexpr Point offset{.x = -75, .y = 32};
        return Button(Point{.x = static_cast<float>(design.width)} + offset, width);
    }
}
