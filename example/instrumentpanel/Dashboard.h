#pragma once

import std;
import fungl;
import fungl.scene;
import fungl.ui;

#include "FlightDisplay.h"
#include "PanelControl.h"
#include "PanelLayout.h"
#include "Radar.h"

namespace panel
{
    class InstrumentPanel;

    class Dashboard
    {
    public:
        struct Buttons
        {
            fungl::ui::ControlId tile;
            fungl::ui::ControlId pause;
            fungl::ui::ControlId reset;
            fungl::ui::ControlId ranges;
            fungl::ui::ControlId automatic;
        };

        explicit Dashboard(const fungl::Font* font = nullptr);

        [[nodiscard]] auto buttons() const -> const Buttons&;
        [[nodiscard]] auto controls() -> fungl::ui::Controls&;
        [[nodiscard]] auto portal(fungl::scene::NodeId frame) const -> Portal;
        [[nodiscard]] auto control(const std::optional<fungl::ui::Target>& target) const -> PanelControl;
        [[nodiscard]] auto interaction() const -> fungl::ui::Interaction;
        [[nodiscard]] auto suspend() -> fungl::ui::InputSuspension;
        auto cancel() -> void;

        [[nodiscard]] auto route(const fungl::Event& event, fungl::Size size, const InstrumentPanel& instruments)
            -> std::expected<fungl::ui::Reply, fungl::Error>;
        [[nodiscard]] auto refresh(fungl::Size size, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>;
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
        auto attachPane(fungl::scene::Update& nodes, Pane& pane, Portal portal) -> void;
        [[nodiscard]] auto arrange(const PanelLayout& layout, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>;
        auto arrangePane(fungl::scene::Update& nodes, Portal portal, const PanelLayout& layout, const InstrumentPanel& instruments) -> void;
        auto updateHeader(fungl::scene::Update& nodes, const PanelLayout& layout, const InstrumentPanel& instruments) -> void;
        auto updateControls(fungl::ui::Update& widgets, const PanelLayout& layout, const InstrumentPanel& instruments) const -> void;

        fungl::scene::Scene scene_;
        fungl::ui::Controls controls_{scene_};
        Node header_;
        Node banner_;
        Node caption_;
        Buttons buttons_;
        std::array<Pane, 2> panes_;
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
