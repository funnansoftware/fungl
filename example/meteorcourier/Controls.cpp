#include "Controls.h"

namespace
{
    constexpr float DeadZone = 0.2F;
}

auto Controls::takeStart() -> bool
{
    return std::exchange(start_, false);
}

auto Controls::takePause() -> bool
{
    return std::exchange(pause_, false);
}

auto Controls::handle(const fungl::EventKeyboard& event) -> void
{
    if (event.type == fungl::EventKeyboard::Type::Released)
    {
        keys_.erase(event.key);
    }
    else if (!event.repeat)
    {
        keys_.insert(event.key);
        start_ = start_ || event.key == Key::Space || event.key == Key::Enter;
        pause_ = pause_ || event.key == Key::P || event.key == Key::Escape;
    }
}

auto Controls::handle(const fungl::EventGamepad& event) -> void
{
    using Type = fungl::EventGamepad::Type;
    using Axis = fungl::EventGamepad::Axis;
    const bool leftStick = event.type == Type::AxisMoved && (event.axis == Axis::LeftX || event.axis == Axis::LeftY);

    if (device_ != event.device)
    {
        // A controller can take over on a press or deliberate stick motion.
        // Ignore releases, connection events and drift from other devices.
        const bool steering = leftStick && (!device_ || std::abs(event.value) > DeadZone);

        if (event.type != Type::ButtonPressed && !steering)
        {
            return;
        }

        selectGamepad(event.device);
    }

    if (leftStick)
    {
        auto& axis = event.axis == Axis::LeftX ? stick_.x : stick_.y;
        axis = event.value;
    }
    else if (event.type == Type::ButtonPressed)
    {
        buttons_.insert(event.button);
        start_ = start_ || event.button == Button::South;
        pause_ = pause_ || event.button == Button::Start;
    }
    else if (event.type == Type::ButtonReleased)
    {
        buttons_.erase(event.button);
    }
    else if (event.type == Type::Disconnected || event.type == Type::Remapped)
    {
        selectGamepad(std::nullopt);
    }
}

auto Controls::direction() const -> fungl::Point
{
    const bool left = keys_.contains(Key::A) || keys_.contains(Key::Left) || buttons_.contains(Button::DPadLeft);
    const bool right = keys_.contains(Key::D) || keys_.contains(Key::Right) || buttons_.contains(Button::DPadRight);
    const bool up = keys_.contains(Key::W) || keys_.contains(Key::Up) || buttons_.contains(Button::DPadUp);
    const bool down = keys_.contains(Key::S) || keys_.contains(Key::Down) || buttons_.contains(Button::DPadDown);
    const float x = static_cast<float>(right) - static_cast<float>(left);
    const float y = static_cast<float>(down) - static_cast<float>(up);
    const float length = std::hypot(x, y);

    if (length > 0)
    {
        return {.x = x / length, .y = y / length};
    }

    const float radius = std::hypot(stick_.x, stick_.y);

    if (radius <= DeadZone)
    {
        return {};
    }

    // Map the remaining stick travel to the full speed range.
    const float speed = (std::min(radius, 1.0F) - DeadZone) / (1.0F - DeadZone);
    return {.x = stick_.x / radius * speed, .y = stick_.y / radius * speed};
}

auto Controls::reset() -> void
{
    *this = {};
}

auto Controls::selectGamepad(std::optional<std::uint32_t> id) -> void
{
    device_ = id;
    buttons_.clear();
    stick_ = {};
}
