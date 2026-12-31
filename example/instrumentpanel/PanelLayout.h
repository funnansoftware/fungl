#pragma once

import std;
import fungl;

namespace panel
{
    // The two windows into the simulation share a scale, but each has its own camera.
    struct PanelLayout
    {
        static constexpr fungl::Size Wide{.width = 1184, .height = 680};
        static constexpr fungl::Size Tall{.width = 600, .height = 1272};
        static constexpr fungl::Point Center{.x = 280, .y = 240};
        static constexpr float Radius = 210;
        static constexpr std::array Ranges{10, 20, 40, 80};

        explicit PanelLayout(fungl::Size size);
        [[nodiscard]] auto radar(float range) const -> fungl::RenderState;
        [[nodiscard]] auto flight() const -> fungl::RenderState;
        [[nodiscard]] auto rangeButton(std::size_t index) const -> fungl::Bounds;
        [[nodiscard]] auto autoButton() const -> fungl::Bounds;
        [[nodiscard]] auto pauseButton() const -> fungl::Bounds;
        [[nodiscard]] auto resetButton() const -> fungl::Bounds;

        fungl::Size design;
        fungl::Point radarOrigin;
        fungl::Point flightOrigin;
        fungl::RenderState dashboard;
        float zoom{};

    private:
        [[nodiscard]] auto viewport(fungl::Point origin) const -> fungl::Viewport;
    };
}
