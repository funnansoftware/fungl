#pragma once

import std;
import fungl;
import fungl.scene;

#include "FlightDisplay.h"
#include "PanelButton.h"
#include "PanelHit.h"
#include "PanelLayout.h"
#include "Radar.h"

namespace panel
{
    class InstrumentPanel;

    class Dashboard
    {
    public:
        explicit Dashboard(const fungl::Font* font = nullptr);

        [[nodiscard]] auto pick(fungl::Point point, fungl::Size size, const InstrumentPanel& instruments) -> std::expected<PanelHit, fungl::Error>;
        [[nodiscard]] auto draw(fungl::RenderTarget& target, fungl::Size size, float density, const InstrumentPanel& instruments)
            -> std::expected<void, fungl::Error>;

    private:
        using Node = fungl::scene::NodeId;

        struct Pane
        {
            Node group;
            Node frame;
            Node readout;
            Node content;
        };

        [[nodiscard]] auto attach() -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto attachPane(Pane& pane, Portal portal) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto arrange(const PanelLayout& layout, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto arrangePane(Portal portal, const PanelLayout& layout, const InstrumentPanel& instruments)
            -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto updateHeader(const PanelLayout& layout, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto updateControls(const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto hit(Node id, fungl::Point local) const -> PanelHit;

        fungl::scene::Scene scene_;
        Node header_;
        Node banner_;
        Node caption_;
        PanelButton tile_;
        PanelButton pause_;
        PanelButton reset_;
        std::array<Pane, 2> panes_;
        std::array<PanelButton, std::size(PanelLayout::Ranges)> ranges_;
        PanelButton automatic_;
        Radar radar_;
        FlightDisplay flight_;
        fungl::Size design_{};
        int ticks_{-1};
        bool paused_{};
        bool docking_{};
        std::optional<Portal> front_;
        Placements placements_{};
    };
}
