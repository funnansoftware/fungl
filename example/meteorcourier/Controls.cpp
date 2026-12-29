#include "Controls.h"

namespace
{
    using Axis = fungl::EventGamepad::Axis;
    using Button = fungl::EventGamepad::Button;
}

auto Controls::takeStart() -> bool
{
    return std::exchange(start_, false);
}

auto Controls::takePause() -> bool
{
    return std::exchange(pause_, false);
}

auto Controls::handle(const fungl::EventGamepad& event, const fungl::InputState& input) -> void
{
    using Type = fungl::EventGamepad::Type;
    const bool leftStick = event.type == Type::AxisMoved && (event.axis == Axis::LeftX || event.axis == Axis::LeftY);

    if (event.type == Type::ButtonPressed)
    {
        device_ = event.device;
        start_ = start_ || event.button == Button::South;
        pause_ = pause_ || event.button == Button::Start;
    }
    else if (leftStick && input.axis(event.device, event.axis) != 0.0F)
    {
        // Only motion outside the window's dead zone can take over steering.
        device_ = event.device;
    }
    else if (device_ == event.device && (event.type == Type::Disconnected || event.type == Type::Remapped))
    {
        device_.reset();
    }
}

auto Controls::direction(const fungl::InputState& input) const -> fungl::Point
{
    using Key = fungl::EventKeyboard::Key;
    const auto held = [&](Button button) { return device_ && input.held(*device_, button); };
    const bool left = input.held(Key::A) || input.held(Key::Left) || held(Button::DPadLeft);
    const bool right = input.held(Key::D) || input.held(Key::Right) || held(Button::DPadRight);
    const bool up = input.held(Key::W) || input.held(Key::Up) || held(Button::DPadUp);
    const bool down = input.held(Key::S) || input.held(Key::Down) || held(Button::DPadDown);
    const float x = static_cast<float>(right) - static_cast<float>(left);
    const float y = static_cast<float>(down) - static_cast<float>(up);
    const float length = std::hypot(x, y);

    if (length > 0)
    {
        return {.x = x / length, .y = y / length};
    }

    if (!device_)
    {
        return {};
    }

    return {.x = input.axis(*device_, Axis::LeftX), .y = input.axis(*device_, Axis::LeftY)};
}

auto Controls::reset() -> void
{
    *this = {};
}
