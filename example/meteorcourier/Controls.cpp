#include "Controls.h"

auto Controls::getBindings() const -> const Bindings&
{
    return bindings_;
}

auto Controls::setBindings(Bindings bindings) -> void
{
    bindings_ = std::move(bindings);
    reset();
}

auto Controls::reset() -> void
{
    device_.reset();
}

auto Controls::rumbleTarget(FlightEvents events) const -> std::optional<std::uint32_t>
{
    return events.hit ? device_ : std::nullopt;
}

auto Controls::handle(const fungl::EventGamepad& event, const fungl::InputState& input) -> void
{
    using Type = fungl::EventGamepad::Type;

    if (event.type == Type::Disconnected || event.type == Type::Remapped)
    {
        if (device_ == event.device)
        {
            reset();
        }

        return;
    }

    // Only intentional steering can take over. A command on another pad
    // or stick drift inside its dead zone leaves the current pilot in control.
    if (event.type == Type::AxisMoved && (event.axis == bindings_.horizontal || event.axis == bindings_.vertical)
        && input.axis(event.device, event.axis) != 0.0F)
    {
        device_ = event.device;
    }
    else if (event.type == Type::ButtonPressed && input.pressed(event.device, event.button))
    {
        const auto matches = [&](const Bindings::Digital& binding) { return std::ranges::contains(binding.buttons, event.button); };

        if (matches(bindings_.left) || matches(bindings_.right) || matches(bindings_.up) || matches(bindings_.down))
        {
            device_ = event.device;
        }
    }
}

auto Controls::direction(const fungl::InputState& input) const -> fungl::Point
{
    const auto held = [&](const Bindings::Digital& binding)
    {
        return std::ranges::any_of(binding.keys, [&](auto key) { return input.held(key); })
               || (device_ && std::ranges::any_of(binding.buttons, [&](auto button) { return input.held(*device_, button); }));
    };

    const bool left = held(bindings_.left);
    const bool right = held(bindings_.right);
    const bool up = held(bindings_.up);
    const bool down = held(bindings_.down);
    float x{};
    float y{};

    // Opposite directions cancel even if a stick is tilted.
    if (left || right || up || down)
    {
        x = static_cast<float>(right) - static_cast<float>(left);
        y = static_cast<float>(down) - static_cast<float>(up);
    }
    else if (device_)
    {
        x = input.axis(*device_, bindings_.horizontal);
        y = input.axis(*device_, bindings_.vertical);
    }

    // Preserve partial tilt and cap diagonals, even for axes from different sticks.
    const float scale = std::max(1.0F, std::hypot(x, y));
    return {.x = x / scale, .y = y / scale};
}

auto Controls::read(const fungl::InputState& input) const -> Actions
{
    // Read transitions from every pad, including a tap that finished before
    // another controller took over steering in the same poll.
    const auto pressed = [&](const Bindings::Digital& binding)
    {
        if (std::ranges::any_of(binding.keys, [&](auto key) { return input.pressed(key); }))
        {
            return true;
        }

        for (const auto device : input.gamepads())
        {
            if (std::ranges::any_of(binding.buttons, [&](auto button) { return input.pressed(device, button); }))
            {
                return true;
            }
        }

        return false;
    };

    return {.move = direction(input),
            .start = pressed(bindings_.start),
            .pause = pressed(bindings_.pause),
            .musicVolume = pressed(bindings_.musicVolume),
            .effectsVolume = pressed(bindings_.effectsVolume),
            .loadShip = pressed(bindings_.loadShip),
            .chooseMusic = pressed(bindings_.chooseMusic)};
}
