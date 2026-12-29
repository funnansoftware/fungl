#include "Brush.h"

#include "Sand.h"

namespace
{
    [[nodiscard]] auto CellAt(fungl::Point point, const fungl::Rectangle& field, fungl::Size grid) -> std::optional<std::pair<int, int>>
    {
        const float u = (point.x - field.position.x) / static_cast<float>(field.size.width);
        const float v = (point.y - field.position.y) / static_cast<float>(field.size.height);

        if (u >= 0 && u < 1 && v >= 0 && v < 1)
        {
            return std::pair{static_cast<int>(u * static_cast<float>(grid.width)), static_cast<int>(v * static_cast<float>(grid.height))};
        }

        return std::nullopt;
    }
}

auto Brush::press(Button button, fungl::Point position) -> void
{
    // Preserve earlier taps in order when several presses arrive before a step.
    if (pressed_)
    {
        pending_.push_back(current_);
    }

    current_ = {.button = button, .start = position, .position = position};
    held_ = true;
    pressed_ = true;
}

auto Brush::handle(const fungl::EventMouse& event) -> void
{
    using Type = fungl::EventMouse::Type;

    if (event.synthetic || finger_)
    {
        return;
    }

    if (event.type == Type::ButtonPressed && (event.button == Button::Left || event.button == Button::Right))
    {
        press(event.button, event.position);
    }
    else if (event.type == Type::Moved && held_)
    {
        current_.position = event.position;
    }
    else if (event.type == Type::ButtonReleased && event.button == current_.button)
    {
        if (held_ && current_.button == Button::Right)
        {
            current_.position = event.position;
            pressed_ = true;
        }

        held_ = false;
    }
    else if (event.type == Type::Left)
    {
        reset();
    }
}

auto Brush::handle(const fungl::EventTouch& event) -> void
{
    using Type = fungl::EventTouch::Type;

    if (event.synthetic)
    {
        return;
    }

    if (event.type == Type::Pressed && !finger_)
    {
        press(Button::Left, event.position);
        finger_ = event;
    }
    else if (finger_ && finger_->device == event.device && finger_->finger == event.finger)
    {
        if (event.type == Type::Canceled)
        {
            finger_.reset();
            held_ = false;
            pressed_ = false;
        }
        else if (event.type == Type::Released)
        {
            finger_.reset();
            held_ = false;
        }
        else
        {
            current_.position = event.position;
        }
    }
}

auto Brush::reset() -> void
{
    finger_.reset();
    pending_.clear();
    held_ = false;
    pressed_ = false;
}

auto Brush::apply(Sand& sand, const fungl::Rectangle& field) -> void
{
    for (const auto& stroke : pending_)
    {
        paint(sand, field, stroke);
    }

    pending_.clear();

    if (std::exchange(pressed_, false) || held_)
    {
        paint(sand, field, current_);
        current_.start = current_.position;
    }
}

auto Brush::paint(Sand& sand, const fungl::Rectangle& field, const Stroke& stroke) -> void
{
    if (field.size.width <= 0 || field.size.height <= 0)
    {
        return;
    }

    const auto grid = sand.image().size();
    const auto cell = CellAt(stroke.position, field, grid);

    if (!cell)
    {
        return;
    }

    const auto [x, y] = *cell;

    if (stroke.button == Button::Left)
    {
        sand.pour(x, y);
        return;
    }

    // Overlap the eraser footprints even when the pointer skips many cells.
    const auto [startX, startY] = CellAt(stroke.start, field, grid).value_or(*cell);
    const int dx = x - startX;
    const int dy = y - startY;
    const int distance = std::max(std::abs(dx), std::abs(dy));
    const int steps = (distance + Sand::EraseRadius - 1) / Sand::EraseRadius;

    for (int i = 0; i < steps; ++i)
    {
        sand.erase(startX + ((dx * i) / steps), startY + ((dy * i) / steps));
    }

    sand.erase(x, y);
}
