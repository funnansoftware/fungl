#include "PanelLayout.h"

#include "LinearLayout.h"

namespace panel
{
    namespace
    {
        using fungl::Bounds;
        using fungl::Point;
        using fungl::Size;
        using Align = LinearLayout::Align;
        using Direction = LinearLayout::Direction;
        constexpr Bounds TitleBar{.top = -PanelLayout::Bar, .right = PanelLayout::FrameSize.x};

        [[nodiscard]] auto Fit(Size size, Size design) -> float
        {
            return std::min(static_cast<float>(size.width) / static_cast<float>(design.width),
                            static_cast<float>(size.height) / static_cast<float>(design.height));
        }

        [[nodiscard]] constexpr auto Button(float width) -> LayoutSize
        {
            constexpr float height = 34;
            return LayoutSize::fixed({.x = width, .y = height});
        }

        [[nodiscard]] auto CenterOf(Bounds box) -> Point
        {
            return {.x = std::midpoint(box.left, box.right), .y = std::midpoint(box.top, box.bottom)};
        }

        [[nodiscard]] auto ArrangeHeader(Size design) -> PanelLayout::Header
        {
            // Leave the crest on the left. The caption takes the space left
            // between the fixed labels and the two groups of controls.
            constexpr LinearLayout row{.padding = {.left = 63, .right = 21}, .spacing = 10};
            constexpr LinearLayout playback{.spacing = 8};
            constexpr std::array buttons{Button(110), Button(108)};
            constexpr auto tile = Button(88);
            constexpr LayoutSize caption{.minimum = {.x = 170, .y = 21}, .preferred = {.x = 200, .y = 21}, .maximum = {.x = 240, .y = 21}};
            const auto controls = playback.measure(buttons);
            const Bounds bar{.right = static_cast<float>(design.width), .bottom = PanelLayout::HeaderHeight};
            PanelLayout::Header header;
            Bounds group;

            if (design == PanelLayout::Wide)
            {
                constexpr auto title = LayoutSize::fixed({.x = 284, .y = 21});
                constexpr auto status = LayoutSize::fixed({.x = 240, .y = 14});
                const auto [name, hint, clock, item, actions] = row.arrange(bar, std::array{title, caption, status, tile, controls});
                header.title = CenterOf(name);
                header.caption = CenterOf(hint);
                constexpr float indicatorInset = 23;
                constexpr float timeInset = 117;
                header.indicator = {.x = clock.left + indicatorInset, .y = CenterOf(clock).y};
                header.clock = {.x = clock.left + timeInset, .y = CenterOf(clock).y};
                header.tile = item;
                group = actions;
            }
            else
            {
                const auto [name, item, actions] = row.arrange(bar, std::array{caption, tile, controls});
                header.caption = CenterOf(name);
                header.tile = item;
                group = actions;
            }

            const auto [pause, reset] = playback.arrange(group, buttons);
            header.pause = pause;
            header.reset = reset;
            return header;
        }

        [[nodiscard]] auto ArrangeSlots(Size design) -> std::array<Bounds, 2>
        {
            constexpr auto frame = LayoutSize::fixed(PanelLayout::FrameSize);
            constexpr LinearLayout row{.spacing = 20, .main = Align::Center};
            constexpr LinearLayout column{.direction = Direction::Column, .spacing = 16, .main = Align::Center};
            constexpr float above = 16;
            constexpr float below = 24;
            const Bounds area{.top = PanelLayout::HeaderHeight + above,
                              .right = static_cast<float>(design.width),
                              .bottom = static_cast<float>(design.height) - below};
            return (design == PanelLayout::Wide ? row : column).arrange(area, std::array{frame, frame});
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
        const float side = zoom > 0 ? x / zoom : 0;
        const float extra = zoom > 0 ? y / zoom : 0;
        workspace = {.left = inset - side, .top = HeaderHeight + inset, .right = width + side - inset, .bottom = height + extra - inset};
    }

    // Only the design changes these bounds. Resizing within a design changes
    // the dashboard transform, and dragging changes the portal placements.
    auto PanelLayout::header() const -> const Header&
    {
        static const auto wide = ArrangeHeader(Wide);
        static const auto tall = ArrangeHeader(Tall);
        return design == Wide ? wide : tall;
    }

    auto PanelLayout::slot(Dock dock) const -> Bounds
    {
        static const auto row = ArrangeSlots(Wide);
        static const auto column = ArrangeSlots(Tall);
        const auto& slots = design == Wide ? row : column;
        return dock == Dock::First ? slots.front() : slots.back();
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

    auto PanelLayout::rangeButtons() -> const std::array<Bounds, std::size(Ranges)>&
    {
        constexpr LinearLayout row{.padding = {.right = 49}, .spacing = 5, .main = Align::End};
        constexpr auto sizes = []
        {
            constexpr auto button = Button(44);
            std::array<LayoutSize, std::size(Ranges)> items;
            items.fill(button);
            return items;
        }();
        static const auto buttons = row.arrange(TitleBar, sizes);
        return buttons;
    }

    auto PanelLayout::autoButton() -> Bounds
    {
        constexpr LinearLayout row{.padding = {.right = 12}, .main = Align::End};
        static const auto buttons = row.arrange(TitleBar, std::array{Button(132)});
        return buttons.front();
    }
}
