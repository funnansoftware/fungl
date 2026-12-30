#pragma once

import std;
import fungl;
import fungl.scene;

struct SceneEditor
{
    static constexpr int Radius = 76;

    struct Finger
    {
        std::uint64_t id{};
        fungl::Point position{};
    };

    fungl::scene::Scene scene;
    fungl::scene::NodeId sticker;
    std::optional<fungl::scene::NodeId> selected;
    std::optional<fungl::Point> grab;
    std::optional<fungl::Point> secondGrab;
    // Keep press order across polls. Only the first two fingers move the selection.
    std::uint64_t device{};
    std::vector<Finger> fingers;

    auto press(fungl::Point pointer, fungl::Size size, const fungl::ViewMapping& view) -> void;
    [[nodiscard]] auto drag(fungl::Point pointer, fungl::Size size, const fungl::ViewMapping& view) -> std::expected<void, fungl::Error>;
    auto endDrag() -> void;
    [[nodiscard]] auto command(fungl::EventKeyboard::Key key) -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto mouse(const fungl::EventMouse& event, fungl::Size size, const fungl::ViewMapping& view) -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto touch(const fungl::EventTouch& event, const fungl::InputState& input, fungl::Size size, const fungl::ViewMapping& view)
        -> std::expected<void, fungl::Error>;

private:
    [[nodiscard]] auto reanchor(const fungl::InputState& input, fungl::Size size, const fungl::ViewMapping& view)
        -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto updateTouches(fungl::Size size, const fungl::ViewMapping& view) -> std::expected<void, fungl::Error>;
};
