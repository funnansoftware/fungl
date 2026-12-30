#include "SceneEditor.h"

auto SceneEditor::press(fungl::Point pointer, fungl::Size size, const fungl::ViewMapping& view) -> void
{
    // The sticker sprite is centered at the origin. Pass its transparent corners through to the cards below.
    const auto accepts = [this](fungl::scene::NodeId id, fungl::Point local)
    { return id != sticker || fungl::LengthSquared(local) < Radius * Radius; };
    selected.reset();
    grab.reset();

    if (const auto hit = scene.pick(pointer, size, view, accepts))
    {
        selected = hit->id;
        grab = hit->local;
    }
}

auto SceneEditor::drag(fungl::Point pointer, fungl::Size size, const fungl::ViewMapping& view) -> std::expected<void, fungl::Error>
{
    if (!grab || !selected)
    {
        return {};
    }

    // All three sprites live directly under the root. Ignore motion outside the clipped board.
    const auto target = view.toLocal(pointer, size);

    if (!target)
    {
        return {};
    }

    auto node = scene.node(*selected);

    if (!node)
    {
        return std::unexpected{std::move(node.error())};
    }

    const auto transform = node->localTransform;
    const auto offset = *target - transform.apply(*grab);
    return scene.setTransform(*selected, fungl::Transform2D::translation(offset) * transform);
}

auto SceneEditor::endDrag() -> void
{
    grab.reset();
}

auto SceneEditor::command(fungl::EventKeyboard::Key key) -> std::expected<void, fungl::Error>
{
    using Key = fungl::EventKeyboard::Key;

    if (key == Key::A)
    {
        auto layers = scene.children(scene.root());

        if (!layers)
        {
            return std::unexpected{std::move(layers.error())};
        }

        for (const auto id : *layers)
        {
            if (auto result = scene.setVisible(id, true); !result)
            {
                return result;
            }
        }
    }

    if (!selected)
    {
        return {};
    }

    if (key == Key::F)
    {
        return scene.moveBefore(*selected, std::nullopt);
    }

    if (key == Key::H)
    {
        const auto id = *selected;
        endDrag();
        selected.reset();
        return scene.setVisible(id, false);
    }

    if (key == Key::R)
    {
        constexpr float turn = 15;
        auto node = scene.node(*selected);

        if (!node)
        {
            return std::unexpected{std::move(node.error())};
        }

        return scene.setTransform(*selected, node->localTransform * fungl::Transform2D::rotation(turn));
    }

    return {};
}
