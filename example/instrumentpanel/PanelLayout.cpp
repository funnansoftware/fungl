#include "PanelLayout.h"

namespace panel
{
    namespace
    {
        [[nodiscard]] auto Fit(fungl::Size size, fungl::Size design) -> float
        {
            return std::min(static_cast<float>(size.width) / static_cast<float>(design.width),
                            static_cast<float>(size.height) / static_cast<float>(design.height));
        }

        [[nodiscard]] auto Button(fungl::Point center, float width) -> fungl::Bounds
        {
            constexpr float halfHeight = 17;
            const float halfWidth = width * 0.5F;
            return {.left = center.x - halfWidth, .top = center.y - halfHeight, .right = center.x + halfWidth, .bottom = center.y + halfHeight};
        }
    }

    PanelLayout::PanelLayout(fungl::Size size) : design{Fit(size, Wide) >= Fit(size, Tall) ? Wide : Tall}, zoom{Fit(size, design)}
    {
        const bool wide = design == Wide;
        constexpr fungl::Point left{.x = 22, .y = 128};
        constexpr fungl::Point right{.x = 602, .y = 128};
        constexpr fungl::Point top{.x = 20, .y = 128};
        constexpr fungl::Point bottom{.x = 20, .y = 720};
        radarOrigin = wide ? left : top;
        flightOrigin = wide ? right : bottom;
        const float x = (static_cast<float>(size.width) - (static_cast<float>(design.width) * zoom)) * 0.5F;
        const float y = (static_cast<float>(size.height) - (static_cast<float>(design.height) * zoom)) * 0.5F;
        dashboard = {.transform = {.xx = zoom, .yy = zoom, .tx = x, .ty = y}, .edges = fungl::EdgeMode::Smooth};
    }

    auto PanelLayout::viewport(fungl::Point origin) const -> fungl::Viewport
    {
        const auto center = dashboard.transform.apply(origin + Center);
        const int width = std::max(1, static_cast<int>(std::round(2 * Center.x * zoom)));
        const int height = std::max(1, static_cast<int>(std::round(2 * Center.y * zoom)));
        const fungl::Point half{.x = static_cast<float>(width) * 0.5F, .y = static_cast<float>(height) * 0.5F};
        return {.position = center - half, .size = {.width = width, .height = height}};
    }

    auto PanelLayout::radar(float range) const -> fungl::RenderState
    {
        auto pane = viewport(radarOrigin);
        const auto center = dashboard.transform.apply(radarOrigin + Center);
        pane.mask = fungl::CircleMask{.center = center - pane.position, .radius = Radius * zoom};
        return {
            .viewport = pane, .camera = fungl::Camera{.position = fungl::Point{}, .zoom = Radius * zoom / range}, .edges = fungl::EdgeMode::Smooth};
    }

    auto PanelLayout::flight() const -> fungl::RenderState
    {
        return {.viewport = viewport(flightOrigin), .camera = fungl::Camera{.position = Center, .zoom = zoom}, .edges = fungl::EdgeMode::Smooth};
    }

    auto PanelLayout::rangeButton(std::size_t index) const -> fungl::Bounds
    {
        constexpr fungl::Point first{.x = 342, .y = -24};
        constexpr float step = 49;
        constexpr float width = 44;
        return Button(radarOrigin + first + fungl::Point{.x = step * static_cast<float>(index)}, width);
    }

    auto PanelLayout::autoButton() const -> fungl::Bounds
    {
        constexpr fungl::Point offset{.x = 482, .y = -24};
        constexpr float width = 132;
        return Button(flightOrigin + offset, width);
    }

    auto PanelLayout::pauseButton() const -> fungl::Bounds
    {
        constexpr float width = 110;
        constexpr fungl::Point offset{.x = -192, .y = 32};
        return Button(fungl::Point{.x = static_cast<float>(design.width)} + offset, width);
    }

    auto PanelLayout::resetButton() const -> fungl::Bounds
    {
        constexpr float width = 108;
        constexpr fungl::Point offset{.x = -75, .y = 32};
        return Button(fungl::Point{.x = static_cast<float>(design.width)} + offset, width);
    }
}
