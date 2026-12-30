#include "SceneEditor.h"

namespace
{
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using Point = fungl::Point;
    using Transform = fungl::Transform2D;

    // Map the original sprite-local segment onto the fingers in board coordinates.
    // Always start from the grabs so a long series of moves cannot accumulate skew.
    [[nodiscard]] auto FitToFingers(Point firstGrab, Point secondGrab, Point first, Point second) -> Transform
    {
        constexpr float minScale = 0.25F;
        constexpr float maxScale = 4;
        const auto local = secondGrab - firstGrab;
        const auto board = second - first;
        const auto scale = std::clamp(fungl::Length(board) / fungl::Length(local), minScale, maxScale);
        const auto from = fungl::Normalize(local);
        const auto to = fungl::Normalize(board);
        const auto x = scale * fungl::Dot(from, to);
        const auto y = scale * fungl::Cross(from, to);
        const Transform turn{.xx = x, .xy = -y, .yx = y, .yy = x};
        const auto midpoint = (first + second) / 2;
        return Transform::translation(midpoint - turn.apply((firstGrab + secondGrab) / 2)) * turn;
    }
}

auto SceneEditor::mouse(const Mouse& event, fungl::Size size, const fungl::ViewMapping& view) -> std::expected<void, fungl::Error>
{
    if (event.synthetic || !std::empty(fingers))
    {
        return {};
    }

    if (event.type == Mouse::Type::ButtonPressed && event.button == Mouse::Button::Left)
    {
        press(event.position, size, view);
    }
    else if (event.type == Mouse::Type::Moved)
    {
        return drag(event.position, size, view);
    }
    else if (event.type == Mouse::Type::ButtonReleased && event.button == Mouse::Button::Left)
    {
        endDrag();
    }

    return {};
}

auto SceneEditor::touch(const Touch& event, const fungl::InputState& input, fungl::Size size, const fungl::ViewMapping& view)
    -> std::expected<void, fungl::Error>
{
    using enum Touch::Type;

    if (event.synthetic || (!std::empty(fingers) && event.device != device))
    {
        return {};
    }

    if (std::empty(fingers))
    {
        // A real mouse drag owns the selection until the button goes up.
        if (event.type != Pressed || grab)
        {
            return {};
        }

        press(event.position, size, view);

        if (grab)
        {
            device = event.device;
            fingers.push_back({.id = event.finger, .position = event.position});
        }

        return {};
    }

    auto finger = std::ranges::find(fingers, event.finger, &Finger::id);

    if (finger == std::end(fingers))
    {
        if (event.type != Pressed || !view.toLocal(event.position, size))
        {
            return {};
        }

        finger = fingers.insert(std::end(fingers), {.id = event.finger, .position = event.position});
    }

    if (finger - std::begin(fingers) >= 2)
    {
        if (event.type == Released || event.type == Canceled)
        {
            fingers.erase(finger);
        }

        return {};
    }

    if (event.type == Canceled)
    {
        endDrag();
        return {};
    }

    if (event.type == Pressed)
    {
        return reanchor(input, size, view);
    }

    // A release can include the last movement. Leave the transform exactly
    // as drawn when a finger lifts in place, even after a change of grabs.
    if (finger->position != event.position)
    {
        finger->position = event.position;

        if (auto moved = updateTouches(size, view); !moved)
        {
            return moved;
        }
    }

    if (event.type == Released)
    {
        fingers.erase(finger);
        return reanchor(input, size, view);
    }

    return {};
}

auto SceneEditor::reanchor(const fungl::InputState& input, fungl::Size size, const fungl::ViewMapping& view) -> std::expected<void, fungl::Error>
{
    grab.reset();
    secondGrab.reset();

    // A waiting finger may have moved since it went down. Get the current
    // pair from the window after the released contact has left InputState.
    for (auto& finger : fingers | std::views::take(2))
    {
        const auto contact = input.touch(device, finger.id);

        if (!contact)
        {
            endDrag();
            return {};
        }

        finger.position = contact->position;
    }

    return updateTouches(size, view);
}

auto SceneEditor::updateTouches(fungl::Size size, const fungl::ViewMapping& view) -> std::expected<void, fungl::Error>
{
    if (std::empty(fingers) || !selected)
    {
        return {};
    }

    const auto pointer = fingers.front().position;

    if (std::size(fingers) == 1 && grab)
    {
        return drag(pointer, size, view);
    }

    const auto first = view.toLocal(pointer, size);

    if (!first)
    {
        return {};
    }

    std::optional<Point> second;

    if (std::size(fingers) >= 2)
    {
        const auto other = fingers[1].position;
        second = view.toLocal(other, size);

        if (!second)
        {
            return {};
        }

        // A tiny span gives no reliable direction. Reanchor when the fingers separate.
        constexpr float minSpan = 4;

        if (fungl::Distance(pointer, other) < minSpan || *first == *second)
        {
            secondGrab.reset();
            return {};
        }

        if (grab && secondGrab && *grab != *secondGrab)
        {
            return scene.setTransform(*selected, FitToFingers(*grab, *secondGrab, *first, *second));
        }
    }

    auto node = scene.node(*selected);

    if (!node)
    {
        return std::unexpected{std::move(node.error())};
    }

    if (const auto inverse = node->localTransform.inverse())
    {
        grab = inverse->apply(*first);
        secondGrab = second.transform([&](Point point) { return inverse->apply(point); });
    }

    return {};
}

auto SceneEditor::press(fungl::Point pointer, fungl::Size size, const fungl::ViewMapping& view) -> void
{
    // The sticker sprite is centered at the origin. Pass its transparent corners through to the cards below.
    const auto accepts = [this](fungl::scene::NodeId id, fungl::Point local)
    { return id != sticker || fungl::LengthSquared(local) < Radius * Radius; };
    selected.reset();
    endDrag();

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
    secondGrab.reset();
    fingers.clear();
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

        secondGrab.reset();
        return scene.setTransform(*selected, node->localTransform * fungl::Transform2D::rotation(turn));
    }

    return {};
}
