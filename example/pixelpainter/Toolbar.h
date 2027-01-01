#pragma once

import std;
import fungl;
import fungl.scene;
import fungl.ui;

#include "Layout.h"
#include "Stroke.h"

struct Painter;

struct Toolbar
{
    using Id = fungl::ui::ControlId;

    Id board, header, logo, title, commands, open, saveAs, undo, clear, save;
    Id body, canvas, sidebar;
    Id previewSection, previewRow, previewLabel, previewCommands, tile, savePreview, preview;
    Id inkSection, paletteLabel, ink, tools;

    Layout layout;
    bool metricsApplied{};
    std::optional<Stroke> stroke;

    // A minimized window or collapsed canvas has no area to lay out or draw.
    [[nodiscard]] static auto hasArea(const fungl::ui::View& view) -> bool;
    [[nodiscard]] static auto create(fungl::ui::Controls& controls, const Painter& painter) -> std::expected<Toolbar, fungl::Error>;
    // Keep the last placement while the view has no area.
    [[nodiscard]] auto arrange(fungl::ui::Controls& controls, const Painter& painter, const fungl::ui::View& view)
        -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto refresh(fungl::ui::Controls& controls, const Painter& painter) const -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto route(fungl::ui::Controls& controls, Painter& painter, const fungl::Event& event, const fungl::ui::View& view)
        -> std::expected<fungl::ui::Reply, fungl::Error>;

    auto apply(const fungl::ui::Reply& reply, Painter& painter) const -> void;

private:
    auto setMetrics(fungl::ui::Update& widgets, int unit) const -> void;
    auto endStroke(Painter& painter) -> void;
    auto mouse(fungl::ui::Controls& controls, Painter& painter, const fungl::EventMouse& event) -> void;
    auto touch(fungl::ui::Controls& controls, Painter& painter, const fungl::EventTouch& event) -> void;
};
