#pragma once

import std;
import fungl;
import fungl.scene;

struct SceneEditor
{
    static constexpr int Radius = 76;

    fungl::scene::Scene scene;
    fungl::scene::NodeId sticker;
    std::optional<fungl::scene::NodeId> selected;
    std::optional<fungl::Point> grab;

    auto press(fungl::Point pointer, fungl::Size size, const fungl::ViewMapping& view) -> void;
    [[nodiscard]] auto drag(fungl::Point pointer, fungl::Size size, const fungl::ViewMapping& view) -> std::expected<void, fungl::Error>;
    auto endDrag() -> void;
    [[nodiscard]] auto command(fungl::EventKeyboard::Key key) -> std::expected<void, fungl::Error>;
};
