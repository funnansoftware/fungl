#pragma once

import std;
import fungl;

struct Controls
{
    // The game consumes these requests once, even if the button is still held.
    bool start{};
    bool pause{};

    auto handle(const fungl::EventKeyboard& event) -> void
    {
        if (event.type == fungl::EventKeyboard::Type::Released)
        {
            keys.erase(event.key);
        }
        else if (!event.repeat)
        {
            keys.insert(event.key);
            start = start || event.key == Key::Space || event.key == Key::Enter;
            pause = pause || event.key == Key::P || event.key == Key::Escape;
        }
    }

    auto handle(const fungl::EventGamepad& event) -> void
    {
        using Type = fungl::EventGamepad::Type;
        using Axis = fungl::EventGamepad::Axis;
        const bool leftStick = event.type == Type::AxisMoved && (event.axis == Axis::LeftX || event.axis == Axis::LeftY);

        if (device != event.device)
        {
            // A controller can take over on a press or deliberate stick motion.
            // Ignore releases, connection events and drift from other devices.
            const bool steering = leftStick && (!device || std::abs(event.value) > deadZone);

            if (event.type != Type::ButtonPressed && !steering)
            {
                return;
            }

            selectGamepad(event.device);
        }

        if (leftStick)
        {
            auto& axis = event.axis == Axis::LeftX ? stick.x : stick.y;
            axis = event.value;
        }
        else if (event.type == Type::ButtonPressed)
        {
            buttons.insert(event.button);
            start = start || event.button == Button::South;
            pause = pause || event.button == Button::Start;
        }
        else if (event.type == Type::ButtonReleased)
        {
            buttons.erase(event.button);
        }
        else if (event.type == Type::Disconnected || event.type == Type::Remapped)
        {
            selectGamepad(std::nullopt);
        }
    }

    [[nodiscard]] auto direction() const -> fungl::Point
    {
        const bool left = keys.contains(Key::A) || keys.contains(Key::Left) || buttons.contains(Button::DPadLeft);
        const bool right = keys.contains(Key::D) || keys.contains(Key::Right) || buttons.contains(Button::DPadRight);
        const bool up = keys.contains(Key::W) || keys.contains(Key::Up) || buttons.contains(Button::DPadUp);
        const bool down = keys.contains(Key::S) || keys.contains(Key::Down) || buttons.contains(Button::DPadDown);
        const float x = static_cast<float>(right - left);
        const float y = static_cast<float>(down - up);
        const float length = std::hypot(x, y);

        if (length > 0)
        {
            return {x / length, y / length};
        }

        const float radius = std::hypot(stick.x, stick.y);

        if (radius <= deadZone)
        {
            return {};
        }

        // Map the remaining stick travel to the full speed range.
        const float speed = (std::min(radius, 1.0f) - deadZone) / (1.0f - deadZone);
        return {stick.x / radius * speed, stick.y / radius * speed};
    }

    auto reset() -> void
    {
        *this = {};
    }

private:
    using Key = fungl::EventKeyboard::Key;
    using Button = fungl::EventGamepad::Button;
    static constexpr float deadZone = 0.2f;

    std::set<Key> keys;
    std::set<Button> buttons;
    std::optional<std::uint32_t> device;
    fungl::Point stick{};

    auto selectGamepad(std::optional<std::uint32_t> id) -> void
    {
        device = id;
        buttons.clear();
        stick = {};
    }
};
