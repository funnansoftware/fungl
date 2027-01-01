#include "Controls.h"

auto Controls::getBindings() const -> const Bindings&
{
    return bindings_;
}

auto Controls::setBindings(Bindings bindings) -> void
{
    bindings_ = std::move(bindings);
    device_.reset();
}

auto Controls::drop(const fungl::EventDrop& event) -> void
{
    using enum fungl::EventDrop::Type;

    if (event.type == Began || event.type == Cancelled)
    {
        candidate_.reset();
    }
    else if (event.type == File && !candidate_)
    {
        auto extension = event.path.extension().u8string();

        for (auto& letter : extension)
        {
            if (letter >= u8'A' && letter <= u8'Z')
            {
                letter = static_cast<char8_t>(letter - u8'A' + u8'a');
            }
        }

        if (extension == u8".png")
        {
            candidate_ = event.path;
        }
    }
    else if (event.type == Completed && candidate_)
    {
        ship_ = std::exchange(candidate_, std::nullopt);
    }
}

auto Controls::takeShip() -> std::optional<std::filesystem::path>
{
    return std::exchange(ship_, std::nullopt);
}

auto Controls::loseFocus() -> void
{
    focused_ = false;
}

auto Controls::steers(Bindings::Button button) const -> bool
{
    const auto matches = [&](const Bindings::Digital& binding) { return std::ranges::contains(binding.buttons, button); };
    return matches(bindings_.left) || matches(bindings_.right) || matches(bindings_.up) || matches(bindings_.down);
}

auto Controls::gainFocus(const fungl::InputState& input) -> void
{
    focused_ = true;
    const auto steering = [&](std::uint32_t device)
    {
        return input.axis(device, bindings_.horizontal) != 0.0F || input.axis(device, bindings_.vertical) != 0.0F
               || std::ranges::any_of(input.gamepadButtonsHeld(device), [this](auto button) { return steers(button); });
    };

    // The snapshot has no press order. Prefer the last pilot, then connection order.
    if (device_ && steering(*device_))
    {
        return;
    }

    device_.reset();

    for (const auto device : input.gamepads())
    {
        if (steering(device))
        {
            device_ = device;
            break;
        }
    }
}

auto Controls::rumbleTarget(FlightEvents events) const -> std::optional<std::uint32_t>
{
    return focused_ && events.hit ? device_ : std::nullopt;
}

auto Controls::handle(const fungl::EventGamepad& event, const fungl::InputState& input) -> void
{
    using Type = fungl::EventGamepad::Type;

    if (event.type == Type::Disconnected || event.type == Type::Remapped)
    {
        if (device_ == event.device)
        {
            device_.reset();
        }

        return;
    }

    if (!focused_)
    {
        return;
    }

    // Only intentional steering can take over. A command on another pad
    // or stick drift inside its dead zone leaves the current pilot in control.
    const bool moved = event.type == Type::AxisMoved && (event.axis == bindings_.horizontal || event.axis == bindings_.vertical)
                       && input.axis(event.device, event.axis) != 0.0F;
    const bool pressed = event.type == Type::ButtonPressed && input.pressed(event.device, event.button) && steers(event.button);

    if (moved || pressed)
    {
        device_ = event.device;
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
    fungl::Point movement{};

    // Opposite directions cancel even if a stick is tilted.
    if (left || right || up || down)
    {
        movement.x = static_cast<float>(right) - static_cast<float>(left);
        movement.y = static_cast<float>(down) - static_cast<float>(up);
    }
    else if (device_)
    {
        movement.x = input.axis(*device_, bindings_.horizontal);
        movement.y = input.axis(*device_, bindings_.vertical);
    }

    // Preserve partial tilt and cap diagonals, even for axes from different sticks.
    return fungl::ClampLength(movement, 1.0F);
}

auto Controls::read(const fungl::InputState& input) const -> Actions
{
    if (!focused_)
    {
        return {};
    }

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
