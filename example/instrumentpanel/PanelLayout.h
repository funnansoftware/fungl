#pragma once

#include "Placement.h"

namespace panel
{
    [[nodiscard]] auto Other(Portal portal) -> Portal;

    struct PanelLayout
    {
        static constexpr fungl::Size Wide{.width = 1184, .height = 680};
        static constexpr fungl::Size Tall{.width = 600, .height = 1272};
        static constexpr fungl::Point Center{.x = 280, .y = 240};
        static constexpr float Radius = 210;
        static constexpr std::array Ranges{10, 20, 40, 80};
        static constexpr float RangeSpacing = 5;
        static constexpr int HeaderHeight = 64;
        static constexpr float Bar = 48;
        static constexpr fungl::Point FrameSize{.x = Center.x * 2, .y = (Center.y + Bar) * 2};
        static constexpr float Grip = 40;

        struct Header
        {
            fungl::Point title;
            fungl::Point caption;
            fungl::Point indicator;
            fungl::Point clock;
            fungl::Bounds tile;
            fungl::Bounds pause;
            fungl::Bounds reset;
        };

        explicit PanelLayout(fungl::Size size, Placements positions = Tiled);

        // Frames and drop targets are in dashboard units. Each instrument's
        // local origin is the top left of its display, below the title bar.
        [[nodiscard]] auto header() const -> const Header&;
        [[nodiscard]] auto floating(fungl::Point origin, float scale) const -> Placement;
        [[nodiscard]] auto bounds(Portal portal) const -> fungl::Bounds;
        [[nodiscard]] auto slot(Dock dock) const -> fungl::Bounds;
        [[nodiscard]] auto dropTarget(Dock dock) const -> fungl::Bounds;
        [[nodiscard]] auto frame(Portal portal) const -> fungl::RenderState;
        [[nodiscard]] auto radar(float range) const -> fungl::RenderState;
        [[nodiscard]] auto flight() const -> fungl::RenderState;
        [[nodiscard]] static auto rangeSelector() -> fungl::Bounds;
        [[nodiscard]] static auto autoButton() -> fungl::Bounds;

        fungl::Size design;
        fungl::RenderState dashboard;
        float zoom{};
        fungl::Bounds workspace;
        Placements placements;

    private:
        [[nodiscard]] auto viewport(Portal portal) const -> fungl::Viewport;
    };
}
