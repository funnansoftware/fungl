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

auto Brush::handle(const fungl::EventMouse& event) -> void
{
    using Type = fungl::EventMouse::Type;

    if (event.synthetic || finger_)
    {
        return;
    }

    if (event.type == Type::ButtonPressed && (event.button == Button::Left || event.button == Button::Right))
    {
        position_ = event.position;
        eraseFrom_ = event.position;
        button_ = event.button;
        held_ = true;
        pressed_ = true;
    }
    else if (event.type == Type::Moved && held_)
    {
        position_ = event.position;
    }
    else if (event.type == Type::ButtonReleased && event.button == button_)
    {
        if (held_ && button_ == Button::Right)
        {
            position_ = event.position;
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
        position_ = event.position;
        finger_ = event;
        button_ = Button::Left;
        held_ = true;
        pressed_ = true;
    }
    else if (finger_ && finger_->device == event.device && finger_->finger == event.finger)
    {
        if (event.type == Type::Canceled)
        {
            reset();
        }
        else if (event.type == Type::Released)
        {
            finger_.reset();
            held_ = false;
        }
        else
        {
            position_ = event.position;
        }
    }
}

auto Brush::reset() -> void
{
    finger_.reset();
    held_ = false;
    pressed_ = false;
}

auto Brush::apply(Sand& sand, const fungl::Rectangle& field) -> void
{
    // A quick click may have been released between two simulation ticks.
    if ((!std::exchange(pressed_, false) && !held_) || field.size.width <= 0 || field.size.height <= 0)
    {
        return;
    }

    const auto grid = sand.image().size();
    const auto cell = CellAt(position_, field, grid);

    if (!cell)
    {
        eraseFrom_ = position_;
        return;
    }

    const auto [x, y] = *cell;

    if (button_ == Button::Left)
    {
        sand.pour(x, y);
        return;
    }

    // Overlap the eraser footprints even when the pointer skips many cells.
    const auto [startX, startY] = CellAt(eraseFrom_, field, grid).value_or(*cell);
    const int dx = x - startX;
    const int dy = y - startY;
    const int distance = std::max(std::abs(dx), std::abs(dy));
    const int steps = (distance + Sand::EraseRadius - 1) / Sand::EraseRadius;

    for (int i = 0; i < steps; ++i)
    {
        sand.erase(startX + ((dx * i) / steps), startY + ((dy * i) / steps));
    }

    sand.erase(x, y);
    eraseFrom_ = position_;
}
