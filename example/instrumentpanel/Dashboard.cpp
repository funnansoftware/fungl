#include "Dashboard.h"

#include "Drawing.h"
#include "InstrumentPanel.h"
#include "Track.h"

namespace panel
{
    namespace
    {
        using fungl::Color;
        using fungl::DrawList;
        using fungl::Point;
        using fungl::scene::NodeId;
        using fungl::scene::Scene;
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

        [[nodiscard]] auto AddLabel(Scene& scene, NodeId parent, Point center, std::string_view text, Color color, float height)
            -> std::expected<void, fungl::Error>
        {
            fungl::Text label;
            label.text = text;
            label.color = color;
            auto node = scene.add(parent, label);

            if (!node)
            {
                return std::unexpected{std::move(node.error())};
            }

            return scene.setTransform(*node, LabelTransform(center, text, height));
        }

        [[nodiscard]] auto RadarLabels(Scene& scene, NodeId parent) -> std::expected<void, fungl::Error>
        {
            constexpr Point rangeLabel{.x = 277, .y = -24};
            constexpr Point north{.x = 44, .y = 24};

            if (auto result = AddLabel(scene, parent, rangeLabel, "RANGE", Muted, Small); !result)
            {
                return result;
            }

            if (auto result = AddLabel(scene, parent, north, "NORTH UP", Muted, Small); !result)
            {
                return result;
            }

            constexpr float labels = PanelLayout::Radius + 16;
            constexpr int step = 30;
            constexpr std::array names{"N", "030", "060", "E", "120", "150", "S", "210", "240", "W", "300", "330"};

            for (const auto& [i, name] : std::views::zip(std::views::iota(0), names))
            {
                const auto offset = fungl::Transform2D::rotation(static_cast<float>(i * step)).apply({.y = -labels});
                const bool cardinal = i % 3 == 0;

                if (auto result =
                        AddLabel(scene, parent, PanelLayout::Center + offset, name, cardinal ? White : Muted, cardinal ? LabelHeight : Small);
                    !result)
                {
                    return result;
                }
            }

            return {};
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

        // Reserve a painter position for each changing part. Its node stays
        // stable while the caption, frame or readout changes.
        [[nodiscard]] auto AddLeaves(Scene& scene, NodeId parent, std::initializer_list<NodeId*> leaves) -> std::expected<void, fungl::Error>
        {
            for (auto* id : leaves)
            {
                auto leaf = scene.add(parent, Artwork{[](DrawList&) {}});

                if (!leaf)
                {
                    return std::unexpected{std::move(leaf.error())};
                }

                *id = *leaf;
            }

            return {};
        }
    }

    Dashboard::Dashboard(const fungl::Font* font) : radar_{font}
    {
    }

    auto Dashboard::attach() -> std::expected<void, fungl::Error>
    {
        auto header = scene_.addGroup(scene_.root());

        if (!header)
        {
            return std::unexpected{std::move(header.error())};
        }

        header_ = *header;

        if (auto result = AddLeaves(scene_, header_, {&banner_, &caption_}); !result)
        {
            return result;
        }

        for (const auto portal : {Portal::Radar, Portal::Flight})
        {
            if (auto result = attachPane(panes_[std::to_underlying(portal)], portal); !result)
            {
                return result;
            }
        }

        return {};
    }

    auto Dashboard::attachPane(Pane& pane, Portal portal) -> std::expected<void, fungl::Error>
    {
        auto group = scene_.addGroup(scene_.root());

        if (!group)
        {
            return std::unexpected{std::move(group.error())};
        }

        pane.group = *group;

        if (auto result = AddLeaves(scene_, pane.group, {&pane.frame, &pane.readout}); !result)
        {
            return result;
        }

        if (portal == Portal::Radar)
        {
            if (auto result = RadarLabels(scene_, pane.group); !result)
            {
                return result;
            }
        }
        else
        {
            constexpr Point center{.x = 280, .y = 504};

            if (auto result = AddLabel(scene_, pane.group, center, "DRAG TO STEER", Muted, Small); !result)
            {
                return result;
            }
        }

        auto content = scene_.addGroup(pane.group);

        if (!content)
        {
            return std::unexpected{std::move(content.error())};
        }

        pane.content = *content;
        return portal == Portal::Radar ? radar_.attach(scene_, pane.content) : flight_.attach(scene_, pane.content);
    }

    auto Dashboard::arrangeButton(const InstrumentPanel& instruments, PanelControl control, Node parent, fungl::Bounds bounds, std::string_view text,
                                  Color color, bool active) -> std::expected<void, fungl::Error>
    {
        auto& button = buttons_[std::to_underlying(control)];
        return button.arrange(scene_, parent, bounds, text, color, active, instruments.state(control));
    }

    auto Dashboard::updateHeader(const PanelLayout& layout, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>
    {
        const bool paused = instruments.paused();
        const bool docking = instruments.dropTarget().has_value();
        const int ticks = static_cast<int>(instruments.time());
        const auto& header = layout.header();

        if (auto result = arrangeButton(instruments, PanelControl::Tile, header_, header.tile, "TILE", Cyan); !result)
        {
            return result;
        }

        if (auto result = arrangeButton(instruments, PanelControl::Reset, header_, header.reset, "RESET", White); !result)
        {
            return result;
        }

        if (auto result =
                arrangeButton(instruments, PanelControl::Pause, header_, header.pause, paused ? "RESUME" : "PAUSE", paused ? Amber : White, paused);
            !result)
        {
            return result;
        }

        if (design_ != layout.design || docking_ != docking)
        {
            constexpr float compactHeight = 12.25F;
            const bool wide = layout.design == PanelLayout::Wide;
            const auto* hint = docking ? "DROP AT EDGE TO DOCK" : "DRAG TITLE TO MOVE";
            fungl::Text caption;
            caption.text = wide ? hint : "INSTRUMENT PANEL";
            caption.color = wide ? Muted : White;

            if (auto result = scene_.update(caption_, caption); !result)
            {
                return result;
            }

            const auto transform = LabelTransform(header.caption, caption.text, wide ? Small : compactHeight);

            if (auto result = scene_.setTransform(caption_, transform); !result)
            {
                return result;
            }
        }

        if (design_ != layout.design || paused_ != paused || ticks_ != ticks)
        {
            if (auto result = scene_.update(banner_, Artwork{[&](DrawList& list) { Header(list, layout, instruments); }}); !result)
            {
                return result;
            }
        }

        ticks_ = ticks;
        paused_ = paused;
        docking_ = docking;
        design_ = layout.design;
        return {};
    }

    auto Dashboard::updateControls(const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>
    {
        static_assert(std::size(PanelLayout::Ranges) == std::size(RangeControls));

        for (const auto& [bounds, range, control] : std::views::zip(PanelLayout::rangeButtons(), PanelLayout::Ranges, RangeControls))
        {
            const bool active = range == instruments.range();

            if (auto result = arrangeButton(instruments, control, panes_.front().group, bounds, std::to_string(range), Mint, active); !result)
            {
                return result;
            }
        }

        const bool automatic = instruments.automatic();
        return arrangeButton(instruments, PanelControl::Automatic, panes_.back().group, PanelLayout::autoButton(), automatic ? "AUTO" : "MANUAL",
                             automatic ? Cyan : Amber, true);
    }

    auto Dashboard::arrange(const PanelLayout& layout, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>
    {
        // A pointer event can arrive before the first frame, or immediately
        // after raising a portal, resizing the window or resetting the layout.
        if (scene_.empty())
        {
            if (auto result = attach(); !result)
            {
                scene_.clear();
                return result;
            }
        }

        if (auto result = updateHeader(layout, instruments); !result)
        {
            return result;
        }

        if (auto result = updateControls(instruments); !result)
        {
            return result;
        }

        const std::array placement{TransformEdit{.id = header_, .local = layout.dashboard.transform},
                                   TransformEdit{.id = panes_.front().group, .local = layout.frame(Portal::Radar).transform},
                                   TransformEdit{.id = panes_.back().group, .local = layout.frame(Portal::Flight).transform}};

        if (auto result = scene_.setTransforms(placement); !result)
        {
            return result;
        }

        const auto front = instruments.front();

        for (const auto portal : {Portal::Radar, Portal::Flight})
        {
            if (auto result = arrangePane(portal, layout, instruments); !result)
            {
                return result;
            }
        }

        if (front_ != front)
        {
            if (auto result = scene_.moveBefore(panes_[std::to_underlying(front)].group, std::nullopt); !result)
            {
                return result;
            }
        }

        front_ = front;
        placements_ = layout.placements;
        return {};
    }

    auto Dashboard::arrangePane(Portal portal, const PanelLayout& layout, const InstrumentPanel& instruments) -> std::expected<void, fungl::Error>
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

            if (auto result = scene_.update(pane.frame, frame); !result)
            {
                return result;
            }
        }

        // The viewport starts a fresh coordinate system. PanelLayout places
        // it in window coordinates and also supplies its camera for input.
        const auto view = radar ? layout.radar(static_cast<float>(instruments.range())) : layout.flight();

        if (auto result = scene_.setViewport(pane.content, view.viewport); !result)
        {
            return result;
        }

        return scene_.setCamera(pane.content, view.camera);
    }

    auto Dashboard::hit(Node id, Point local) const -> PanelHit
    {
        for (const auto& [index, button] : std::views::zip(std::views::iota(0UZ), buttons_))
        {
            if (id == button.node())
            {
                return {.control = static_cast<PanelControl>(index), .frame = std::nullopt};
            }
        }

        // Only the solid frame blocks input. Decorative shadows, strokes and
        // instrument artwork must not intercept a control behind the portal.
        constexpr fungl::Bounds body{
            .top = -PanelLayout::Bar, .right = PanelLayout::FrameSize.x, .bottom = PanelLayout::FrameSize.y - PanelLayout::Bar};

        if (body.contains(local) && (id == panes_.front().frame || id == panes_.back().frame))
        {
            return {.frame = id == panes_.front().frame ? Portal::Radar : Portal::Flight, .local = local};
        }

        return {};
    }

    auto Dashboard::pick(Point point, fungl::Size size, const InstrumentPanel& instruments) -> std::expected<PanelHit, fungl::Error>
    {
        if (size.width <= 0 || size.height <= 0)
        {
            return PanelHit{};
        }

        if (auto result = arrange(instruments.layout(size), instruments); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        return pickArranged(point, size);
    }

    auto Dashboard::pickArranged(Point point, fungl::Size size) const -> PanelHit
    {
        PanelHit result;
        const auto accepts = [&](Node id, Point local)
        {
            result = hit(id, local);
            return result.control != PanelControl::None || result.frame.has_value();
        };
        std::ignore = scene_.pick(point, size, fungl::ViewMapping{size}, accepts);
        return result;
    }

    auto Dashboard::focusTarget(fungl::Size size, const InstrumentPanel& instruments, FocusMove move) -> std::expected<PanelControl, fungl::Error>
    {
        if (size.width <= 0 || size.height <= 0)
        {
            return PanelControl::None;
        }

        if (auto result = arrange(instruments.layout(size), instruments); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        const auto count = std::size(buttons_);
        const bool reverse = move == FocusMove::Previous;
        const auto start = reverse ? 0UZ : count - 1;
        const auto step = reverse ? count - 1 : 1UZ;
        const auto current = instruments.focused();
        std::size_t index = current == PanelControl::None ? start : std::to_underlying(current);
        const fungl::ViewMapping view{size};

        for (auto remaining = move == FocusMove::Validate ? 1UZ : count; remaining != 0; --remaining)
        {
            if (move != FocusMove::Validate)
            {
                index = (index + step) % count;
            }

            auto box = scene_.bounds(buttons_[index].node(), size, view);

            if (!box)
            {
                return std::unexpected{std::move(box.error())};
            }

            if (box->empty())
            {
                continue;
            }

            // A covered control still has scene bounds. Use the same pick
            // as a pointer at its center before giving it keyboard focus.
            const Point center{.x = std::midpoint(box->left, box->right), .y = std::midpoint(box->top, box->bottom)};
            const auto candidate = static_cast<PanelControl>(index);

            if (pickArranged(center, size).control == candidate)
            {
                return candidate;
            }
        }

        return PanelControl::None;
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

        target.draw(scene_, {.edges = fungl::EdgeMode::Smooth});

        if (const auto destination = instruments.dropTarget())
        {
            const fungl::RenderScope guides{target, layout.dashboard};
            DropGuides(target, layout, *destination, instruments.front() == Portal::Radar ? Mint : Cyan);
        }

        return {};
    }
}
