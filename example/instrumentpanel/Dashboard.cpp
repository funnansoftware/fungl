#include "Dashboard.h"

#include "Drawing.h"
#include "InstrumentPanel.h"
#include "PanelButton.h"
#include "Track.h"

namespace panel
{
    namespace
    {
        using fungl::Color;
        using fungl::DrawList;
        using fungl::Point;
        using fungl::scene::NodeId;
        using fungl::scene::Update;
        namespace ui = fungl::ui;
        using fungl::scene::TransformEdit;
        constexpr float Small = 10.5F;
        constexpr Color Glass{.r = 0.03F, .g = 0.075F, .b = 0.105F};

        auto Header(DrawList& target, const PanelLayout& layout, const InstrumentPanel& instruments) -> void
        {
            constexpr int height = PanelLayout::HeaderHeight;
            constexpr float titleHeight = 21;
            constexpr Point crest{.x = 36, .y = height / 2.0F};
            constexpr float half = 15;
            constexpr float drop = 10;
            const auto width = static_cast<float>(layout.design.width);
            const bool paused = instruments.paused();
            Box(target, {}, {.width = layout.design.width, .height = height}, Panel);
            Line(target, {.y = height}, {.x = width, .y = height}, Rule);

            for (const float side : {-1.0F, 1.0F})
            {
                Line(target, crest + Point{.y = -drop}, crest + Point{.x = side * half, .y = drop}, Mint, 4);
                Line(target, crest, crest + Point{.x = side * half, .y = drop}, Mint, 4);
            }

            if (layout.design == PanelLayout::Wide)
            {
                constexpr int minute = 60;
                const auto& header = layout.header();
                Label(target, header.title, "INSTRUMENT PANEL", White, titleHeight);
                const int ticks = static_cast<int>(instruments.time());
                const auto color = paused ? Amber : Mint;
                target.draw(fungl::Circle{.center = header.indicator, .radius = 4, .color = color});
                Label(target, header.clock, std::format("{}  {:02}:{:02}", paused ? "PAUSED" : "LIVE", ticks / minute, ticks % minute), color);
            }
        }

        auto Frame(DrawList& target, std::string_view title, Color accent, bool focused, bool floating) -> void
        {
            constexpr auto bar = static_cast<int>(PanelLayout::Bar);
            constexpr fungl::Size body{.width = 560, .height = 480};
            constexpr fungl::Size frame{.width = body.width, .height = body.height + (2 * bar)};
            constexpr Point top{.y = -PanelLayout::Bar};
            constexpr Point offset{.x = 43, .y = -24};
            constexpr float advance = 6;
            const auto handle = focused ? accent : Muted;

            if (floating)
            {
                constexpr Color shadow{.a = 0.42F};
                constexpr Point shift{.x = 5, .y = 8};
                Box(target, top + shift, frame, shadow);
            }

            Box(target, top, frame, Panel);
            Box(target, {}, body, Glass);
            Box(target, top, {.width = 4, .height = bar}, accent);
            Label(target, offset + Point{.x = advance * static_cast<float>(std::size(title))}, title, White);

            constexpr std::array columns{18.0F, 26.0F};
            constexpr std::array rows{-32.0F, -24.0F, -16.0F};

            for (const float x : columns)
            {
                for (const float y : rows)
                {
                    target.draw(fungl::Circle{.center = {.x = x, .y = y}, .radius = 2, .color = handle});
                }
            }

            for (const auto y : {0, body.height})
            {
                const Point start{.y = static_cast<float>(y)};
                Line(target, start, start + Point{.x = static_cast<float>(body.width)}, Rule);
            }

            constexpr Point corner{.x = 552, .y = 520};
            constexpr std::array strokes{7.0F, 14.0F, 21.0F};

            for (const auto length : strokes)
            {
                Line(target, corner - Point{.x = length}, corner - Point{.y = length}, handle, 2);
            }

            if (focused)
            {
                constexpr Point edge{.x = PanelLayout::FrameSize.x};
                Line(target, top, top + edge, accent, 2);
            }
        }

        auto AddLabel(Update& nodes, NodeId parent, Point center, std::string_view text, Color color, float height) -> void
        {
            fungl::Text label;
            label.text = text;
            label.color = color;
            const auto node = nodes.add(parent, label);
            nodes.setTransform(node, LabelTransform(center, text, height));
        }

        auto RadarLabels(Update& nodes, NodeId parent) -> void
        {
            constexpr Point rangeLabel{.x = 277, .y = -24};
            constexpr Point north{.x = 44, .y = 24};
            AddLabel(nodes, parent, rangeLabel, "RANGE", Muted, Small);
            AddLabel(nodes, parent, north, "NORTH UP", Muted, Small);
            constexpr float labels = PanelLayout::Radius + 16;
            constexpr int step = 30;
            constexpr std::array names{"N", "030", "060", "E", "120", "150", "S", "210", "240", "W", "300", "330"};

            for (const auto& [i, name] : std::views::zip(std::views::iota(0), names))
            {
                const auto offset = fungl::Transform2D::rotation(static_cast<float>(i * step)).apply({.y = -labels});
                const bool cardinal = i % 3 == 0;

                AddLabel(nodes, parent, PanelLayout::Center + offset, name, cardinal ? White : Muted, cardinal ? LabelHeight : Small);
            }
        }

        auto RadarReadout(DrawList& target, const InstrumentPanel& instruments) -> void
        {
            constexpr Point status{.x = 280, .y = 504};

            if (const auto selected = instruments.selected())
            {
                constexpr int turn = 360;
                constexpr float toDegrees = 180 / std::numbers::pi_v<float>;
                const auto& track = Traffic()[*selected];
                const auto p = track.position(instruments.time());
                const auto bearing = (std::lround(std::atan2(p.x, -p.y) * toDegrees) + turn) % turn;
                const auto distance = fungl::Length(p);
                const auto* note = distance > static_cast<float>(instruments.range()) ? "  OUTSIDE" : "";
                Label(target, status, std::format("{}   BRG {:03}   {:.1f} NM{}", track.callSign, bearing, distance, note), Amber);
            }
            else
            {
                Label(target, status, "SELECT A TRACK FOR BEARING AND RANGE", Muted);
            }
        }

        auto FlightReadout(DrawList& target, const InstrumentPanel& instruments) -> void
        {
            constexpr Point left{.x = 91, .y = 504};
            constexpr Point right{.x = 450, .y = 504};
            const auto flight = instruments.flight();
            Label(target, left, std::format("PITCH {:+.1f}", flight.pitch), White);
            Label(target, right, std::format("BANK {:+.1f}", flight.bank), White);
        }

        auto DropGuides(fungl::RenderTarget& target, const PanelLayout& layout, Dock destination, Color accent) -> void
        {
            const bool wide = layout.design == PanelLayout::Wide;

            for (const auto dock : {Dock::First, Dock::Second})
            {
                const auto area = layout.dropTarget(dock);
                const Point center{.x = (area.left + area.right) / 2, .y = (area.top + area.bottom) / 2};
                const bool active = dock == destination;
                const float sign = dock == Dock::First ? -1.0F : 1.0F;
                const Point direction = wide ? Point{.x = sign} : Point{.y = sign};
                const auto ink = active ? Night : accent;
                constexpr float radius = 31;
                constexpr float depth = 8;
                constexpr float span = 11;
                constexpr Point textOffset{.y = 12};
                constexpr Point iconOffset{.y = -10};
                const Point normal{.x = -direction.y, .y = direction.x};
                const auto tip = center + iconOffset + direction * (depth / 2);

                if (active)
                {
                    constexpr float tint = 0.13F;
                    auto color = accent;
                    color.a = tint;
                    const auto slot = layout.slot(dock);
                    constexpr fungl::Size size{.width = static_cast<int>(PanelLayout::FrameSize.x),
                                               .height = static_cast<int>(PanelLayout::FrameSize.y)};
                    target.draw(fungl::Rectangle{
                        .position = {.x = slot.left, .y = slot.top}, .size = size, .color = color, .outline = {.color = accent, .thickness = 3}});
                }

                target.draw(fungl::Circle{
                    .center = center, .radius = radius, .color = active ? accent : Panel, .outline = {.color = accent, .thickness = 2}});
                const auto end = tip - direction * depth;
                target.draw(fungl::Line{.start = tip, .end = end + normal * span, .thickness = 3, .color = ink});
                target.draw(fungl::Line{.start = tip, .end = end - normal * span, .thickness = 3, .color = ink});
                fungl::Text label;
                label.text = "DOCK";
                label.color = ink;
                target.draw(label, {.transform = LabelTransform(center + textOffset, label.text, Small)});
            }
        }

        [[nodiscard]] auto RangeSelector() -> ui::ChoiceGroup
        {
            ui::ChoiceGroup selector{.name = "Radar range", .items = {}, .mode = ui::ChoiceMode::Buttons};

            for (const auto range : PanelLayout::Ranges)
            {
                selector.items.push_back({.text = std::to_string(range), .name = std::format("{} nautical miles", range)});
            }

            return selector;
        }

        constexpr Artwork Empty{[](DrawList&) {}};
    }

    Dashboard::Dashboard(const fungl::Font* font) : radar_{font}
    {
    }

    auto Dashboard::attach() -> std::expected<void, fungl::Error>
    {
        const auto build = [&](Update& nodes, ui::Update& widgets)
        {
            header_ = nodes.addGroup(scene_.root());
            banner_ = nodes.add(header_, Empty);
            caption_ = nodes.add(header_, Empty);
            attachPane(nodes, panes_.front(), Portal::Radar);
            attachPane(nodes, panes_.back(), Portal::Flight);

            // Tree order sets keyboard traversal independently of the front portal.
            Buttons ids;
            const auto toolbar = widgets.add(header_, ui::Group{});
            ids.tile = widgets.add(toolbar, ui::Button{.text = "TILE", .name = "Tile"});
            ids.pause = widgets.add(toolbar, ui::Toggle{.text = "PAUSE", .name = "Pause"});
            ids.reset = widgets.add(toolbar, ui::Button{.text = "RESET", .name = "Reset"});
            ids.ranges = widgets.add(panes_.front().group, RangeSelector());
            ids.automatic = widgets.add(panes_.back().group, ui::Toggle{.text = "AUTO", .name = "Automatic flight"});

            widgets.setPainter(ids.tile, PanelButton{.normal = Cyan});
            widgets.setPainter(ids.pause, PanelButton{.normal = White, .selected = Amber});
            widgets.setPainter(ids.reset, PanelButton{.normal = White});
            widgets.setPainter(ids.ranges, PanelButton{.normal = Mint, .selected = Mint});
            widgets.setPainter(ids.automatic, PanelButton{.normal = Amber, .selected = Cyan, .alwaysHighlighted = true});
            widgets.setItemLayout(ids.ranges, ui::Row{.spacing = PanelLayout::RangeSpacing});
            widgets.arrange(ids.ranges, PanelLayout::rangeSelector());
            widgets.arrange(ids.automatic, PanelLayout::autoButton());

            // Only the solid frame blocks input. Pass through instrument artwork and shadows.
            widgets.setHitTest(
                [this](Node id, Point local)
                {
                    constexpr fungl::Bounds body{
                        .top = -PanelLayout::Bar, .right = PanelLayout::FrameSize.x, .bottom = PanelLayout::FrameSize.y - PanelLayout::Bar};
                    return body.contains(local) && (id == panes_.front().frame || id == panes_.back().frame);
                });
            return ids;
        };

        auto buttons = fungl::update(scene_, controls_, build);

        if (!buttons)
        {
            return std::unexpected{std::move(buttons.error())};
        }

        buttons_ = *buttons;

        if (auto result = radar_.attach(scene_, panes_.front().content); !result)
        {
            return result;
        }

        return flight_.attach(scene_, panes_.back().content);
    }

    auto Dashboard::attachPane(Update& nodes, Pane& pane, Portal portal) -> void
    {
        pane.group = nodes.addGroup(scene_.root());
        pane.frame = nodes.add(pane.group, Empty);
        pane.readout = nodes.add(pane.group, Empty);

        if (portal == Portal::Radar)
        {
            RadarLabels(nodes, pane.group);
        }
        else
        {
            constexpr Point center{.x = 280, .y = 504};
            AddLabel(nodes, pane.group, center, "DRAG TO STEER", Muted, Small);
        }

        pane.content = nodes.addGroup(pane.group);
    }

    auto Dashboard::updateHeader(Update& nodes, const PanelLayout& layout, const InstrumentPanel& instruments) -> void
    {
        const bool docking = instruments.dropTarget().has_value();

        if (design_ != layout.design || docking_ != docking)
        {
            constexpr float compactHeight = 12.25F;
            const bool wide = layout.design == PanelLayout::Wide;
            const auto* hint = docking ? "DROP AT EDGE TO DOCK" : "DRAG TITLE TO MOVE";
            fungl::Text caption;
            caption.text = wide ? hint : "INSTRUMENT PANEL";
            caption.color = wide ? Muted : White;
            nodes.update(caption_, caption);
            nodes.setTransform(caption_, LabelTransform(layout.header().caption, caption.text, wide ? Small : compactHeight));
        }

        if (design_ != layout.design || paused_ != instruments.paused() || ticks_ != static_cast<int>(instruments.time()))
        {
            nodes.update(banner_, Artwork{[&](DrawList& list) { Header(list, layout, instruments); }});
        }
    }

    auto Dashboard::updateControls(ui::Update& widgets, const PanelLayout& layout, const InstrumentPanel& instruments) const -> void
    {
        if (design_ != layout.design)
        {
            const auto& header = layout.header();
            widgets.arrange(buttons_.tile, header.tile);
            widgets.arrange(buttons_.pause, header.pause);
            widgets.arrange(buttons_.reset, header.reset);
        }

        widgets.setChecked(buttons_.pause, instruments.paused());
        widgets.setText(buttons_.pause, instruments.paused() ? "RESUME" : "PAUSE");
        widgets.setSelected(buttons_.ranges, instruments.rangeIndex());
        widgets.setChecked(buttons_.automatic, instruments.automatic());
        widgets.setText(buttons_.automatic, instruments.automatic() ? "AUTO" : "MANUAL");
    }

    auto Dashboard::arrange(const PanelLayout& layout, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>
    {
        // Input can arrive before the first frame and after a resize or a portal raise.
        if (scene_.empty())
        {
            if (auto result = attach(); !result)
            {
                scene_.clear();
                return result;
            }
        }

        const auto front = instruments.front();
        const auto place = [&](Update& nodes, ui::Update& widgets)
        {
            updateHeader(nodes, layout, instruments);
            updateControls(widgets, layout, instruments);
            const std::array placement{TransformEdit{.id = header_, .local = layout.dashboard.transform},
                                       TransformEdit{.id = panes_.front().group, .local = layout.frame(Portal::Radar).transform},
                                       TransformEdit{.id = panes_.back().group, .local = layout.frame(Portal::Flight).transform}};
            nodes.setTransforms(placement);

            for (const auto portal : {Portal::Radar, Portal::Flight})
            {
                arrangePane(nodes, portal, layout, instruments);
            }

            if (front_ != front)
            {
                nodes.moveBefore(panes_[std::to_underlying(front)].group, std::nullopt);
            }
        };

        auto result = fungl::update(scene_, controls_, place);

        if (result)
        {
            front_ = front;
            placements_ = layout.placements;
            ticks_ = static_cast<int>(instruments.time());
            paused_ = instruments.paused();
            docking_ = instruments.dropTarget().has_value();
            design_ = layout.design;
        }

        return result;
    }

    auto Dashboard::arrangePane(Update& nodes, Portal portal, const PanelLayout& layout, const InstrumentPanel& instruments) -> void
    {
        const auto front = instruments.front();
        const auto index = std::to_underlying(portal);
        const auto& pane = panes_[index];
        const bool radar = portal == Portal::Radar;
        const auto dock = layout.placements[index].dock;

        if (front != front_ || dock != placements_[index].dock)
        {
            const auto frame = Artwork{
                [&](DrawList& list)
                {
                    Frame(list, radar ? "TRAFFIC RADAR" : "PRIMARY FLIGHT DISPLAY", radar ? Mint : Cyan, front == portal, dock == Dock::Free);

                    if (radar)
                    {
                        constexpr Point unit{.x = 534, .y = -24};
                        constexpr float turn = 360;
                        Label(list, unit, "NM", Muted);
                        list.draw(fungl::Arc{
                            .center = PanelLayout::Center, .radius = PanelLayout::Radius + 1, .sweepAngle = turn, .thickness = 2, .color = Cyan});
                    }
                }};

            nodes.update(pane.frame, frame);
        }

        // The viewport starts a fresh coordinate system. PanelLayout places
        // it in window coordinates and also supplies its camera for input.
        const auto view = radar ? layout.radar(static_cast<float>(instruments.range())) : layout.flight();

        nodes.setViewport(pane.content, view.viewport);
        nodes.setCamera(pane.content, view.camera);
    }

    auto Dashboard::buttons() const -> const Buttons&
    {
        return buttons_;
    }

    auto Dashboard::portal(Node frame) const -> Portal
    {
        return frame == panes_.front().frame ? Portal::Radar : Portal::Flight;
    }

    auto Dashboard::controls() -> ui::Controls&
    {
        return controls_;
    }

    auto Dashboard::interaction() const -> ui::Interaction
    {
        return controls_.interaction();
    }

    auto Dashboard::control(const std::optional<ui::Target>& target) const -> PanelControl
    {
        if (!target)
        {
            return PanelControl::None;
        }

        if (target->id == buttons_.ranges && target->item && *target->item < std::size(RangeControls))
        {
            return RangeControls[*target->item];
        }

        if (target->id == buttons_.tile)
        {
            return PanelControl::Tile;
        }

        if (target->id == buttons_.pause)
        {
            return PanelControl::Pause;
        }

        if (target->id == buttons_.reset)
        {
            return PanelControl::Reset;
        }

        return target->id == buttons_.automatic ? PanelControl::Automatic : PanelControl::None;
    }

    auto Dashboard::suspend() -> ui::InputSuspension
    {
        return controls_.suspend();
    }

    auto Dashboard::cancel() -> void
    {
        controls_.cancel();
    }

    auto Dashboard::route(const fungl::Event& event, fungl::Size size, const InstrumentPanel& instruments) -> std::expected<ui::Reply, fungl::Error>
    {
        if (!std::holds_alternative<fungl::EventWindow>(event))
        {
            if (auto result = arrange(instruments.layout(size), instruments); !result)
            {
                controls_.cancel();
                return std::unexpected{std::move(result.error())};
            }
        }

        return controls_.route(event, {.size = size, .mapping = fungl::ViewMapping{size}});
    }

    auto Dashboard::refresh(fungl::Size size, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>
    {
        if (auto result = arrange(instruments.layout(size), instruments); !result)
        {
            return result;
        }

        return controls_.layout({.size = size, .mapping = fungl::ViewMapping{size}});
    }

    auto Dashboard::draw(fungl::RenderTarget& target, fungl::Size size, float density, const InstrumentPanel& instruments)
        -> std::expected<void, fungl::Error>
    {
        target.clear(Night);

        if (size.width <= 0 || size.height <= 0)
        {
            return {};
        }

        const auto layout = instruments.layout(size);

        if (auto result = arrange(layout, instruments); !result)
        {
            return result;
        }

        if (auto result = radar_.update(scene_, instruments, layout.frame(Portal::Radar).transform.xx * density); !result)
        {
            return result;
        }

        if (auto result = flight_.update(scene_, instruments.flight()); !result)
        {
            return result;
        }

        if (auto result = scene_.update(panes_.front().readout, Artwork{[&](DrawList& list) { RadarReadout(list, instruments); }}); !result)
        {
            return result;
        }

        if (auto result = scene_.update(panes_.back().readout, Artwork{[&](DrawList& list) { FlightReadout(list, instruments); }}); !result)
        {
            return result;
        }

        auto report = controls_.sync({.size = size, .mapping = fungl::ViewMapping{size}, .pixelDensity = density});

        if (!report)
        {
            return std::unexpected{std::move(report.error())};
        }

        if (!std::empty(report->unplaced))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Unplaced Instrument Panel control"}};
        }

        for (const auto& failure : report->failures)
        {
            std::cerr << failure.name << ": " << failure.error.message << '\n';
        }

        target.draw(scene_, {.edges = fungl::EdgeMode::Smooth});

        if (const auto destination = instruments.dropTarget())
        {
            const fungl::RenderScope guides{target, layout.dashboard};
            DropGuides(target, layout, *destination, instruments.front() == Portal::Radar ? Mint : Cyan);
        }

        return {};
    }
}
