module fungl;

import std;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto FindTouch(auto& touches, std::uint64_t device, std::uint64_t finger) noexcept
        {
            return std::ranges::find_if(touches,
                                        [device, finger](const TouchState& touch) { return touch.device == device && touch.finger == finger; });
        }

        [[nodiscard]] auto FilterTravel(float travel, float threshold) noexcept -> float
        {
            if (threshold == 0.0F)
            {
                return travel;
            }

            return (std::clamp(travel, threshold, 1.0F) - threshold) / (1.0F - threshold);
        }

        [[nodiscard]] auto ValidateDeadZones(const GamepadDeadZones& zones) -> std::expected<void, Error>
        {
            const auto valid = [](float threshold) { return threshold >= 0.0F && threshold < 1.0F; };

            if (!valid(zones.leftStick) || !valid(zones.rightStick) || !valid(zones.leftTrigger) || !valid(zones.rightTrigger))
            {
                return std::unexpected{
                    Error{.code = ErrorCode::InvalidOperation, .message = "Gamepad dead zones must be at least zero and less than one"}};
            }

            return {};
        }
    }

    template <typename Button, Button Last>
    auto InputState::ButtonSet<Button, Last>::contains(Button button) const noexcept -> bool
    {
        const auto index = std::to_underlying(button);
        return index <= Capacity && mask[index];
    }

    template <typename Button, Button Last>
    auto InputState::ButtonSet<Button, Last>::values() const noexcept -> std::span<const Button>
    {
        return std::span{order}.first(mask.count());
    }

    template <typename Button, Button Last>
    auto InputState::ButtonSet<Button, Last>::clear() noexcept -> void
    {
        mask.reset();
    }

    template <typename Button, Button Last>
    auto InputState::ButtonSet<Button, Last>::set(Button button, bool present) noexcept -> bool
    {
        if (button == Button::Unknown || button > Last || contains(button) == present)
        {
            return false;
        }

        const auto count = mask.count();

        if (present)
        {
            // A missing valid button guarantees that at least one slot is free.
            order[count] = button;
        }
        else
        {
            std::ignore = std::ranges::remove(std::span{order}.first(count), button);
        }

        mask[std::to_underlying(button)] = present;
        return true;
    }

    template <typename Button, Button Last>
    auto InputState::Buttons<Button, Last>::beginFrame() noexcept -> void
    {
        pressed.clear();
        released.clear();
    }

    template <typename Button, Button Last>
    auto InputState::Buttons<Button, Last>::set(Button button, bool down) noexcept -> void
    {
        if (held.set(button, down))
        {
            auto& transitions = down ? pressed : released;
            std::ignore = transitions.set(button, true);
        }
    }

    template <typename Button, Button Last>
    auto InputState::SharedButtons<Button, Last>::set(std::uint32_t device, Button button, bool down) -> void
    {
        if (button == Button::Unknown || button > Last)
        {
            return;
        }

        const Source source{button, device};

        if (down)
        {
            if (!std::ranges::contains(sources, source))
            {
                sources.push_back(source);
                buttons.set(button, true);
            }
        }
        else
        {
            // SDL can report a release under another ID than its press, for example when relative mouse mode changes. One that
            // matches no press still ends a hold: a restored one, whose device is unknown, or that of another device.
            const bool restoredEnded = restored.set(button, false);

            if (std::erase(sources, source) == 0 && !restoredEnded)
            {
                if (const auto other = std::ranges::find(sources, button, &Source::first); other != std::end(sources))
                {
                    sources.erase(other);
                }
            }

            if (!std::ranges::contains(sources, button, &Source::first))
            {
                buttons.set(button, false);
            }
        }
    }

    auto InputState::restoreHeld(const InputState& snapshot) noexcept -> void
    {
        keyboard_.sources.clear();
        keyboard_.restored = snapshot.keyboard_.buttons.held;
        keyboard_.buttons.held = snapshot.keyboard_.buttons.held;
        keyboard_.buttons.beginFrame();
        mouse_.sources.clear();
        mouse_.restored = snapshot.mouse_.buttons.held;
        mouse_.buttons.held = snapshot.mouse_.buttons.held;
        mouse_.buttons.beginFrame();

        for (auto& pad : gamepads_)
        {
            const auto& reading = snapshot.gamepad(pad.device);
            pad.buttons.held = reading.buttons.held;
            pad.buttons.beginFrame();
            pad.rawAxes = reading.rawAxes;
            pad.applyDeadZones(getGamepadDeadZones(pad.device));
            pad.axesChanged.count = 0;
        }
    }

    auto InputState::beginFrame() noexcept -> void
    {
        keyboard_.buttons.beginFrame();
        mouse_.buttons.beginFrame();
        mouseDelta_ = {};
        wheelDelta_ = {};
        clearTouchTransitions();

        for (auto& contact : touches_)
        {
            contact.delta = {};
        }

        for (auto& pad : gamepads_)
        {
            pad.buttons.beginFrame();
            pad.axesChanged.count = 0;
        }
    }

    auto InputState::handleEvent(const Event& event) -> void
    {
        if (const auto* key = std::get_if<EventKeyboard>(&event))
        {
            using enum EventKeyboard::Type;

            if (key->type == Released || (key->type == Pressed && !key->repeat))
            {
                keyboard_.set(key->device, key->key, key->type == Pressed);
            }
        }
        else if (const auto* mouse = std::get_if<EventMouse>(&event))
        {
            handleMouse(*mouse);
        }
        else if (const auto* contact = std::get_if<EventTouch>(&event))
        {
            handleTouch(*contact);
        }
        else if (const auto* gamepadEvent = std::get_if<EventGamepad>(&event))
        {
            handleGamepad(*gamepadEvent);
        }
        else if (const auto* window = std::get_if<EventWindow>(&event);
                 window != nullptr
                 && (window->type == EventWindow::Type::LostFocus || window->type == EventWindow::Type::Backgrounding
                     || window->type == EventWindow::Type::Backgrounded || window->type == EventWindow::Type::Resumed))
        {
            keyboard_ = {};
            mouse_ = {};
            mouseDelta_ = {};
            wheelDelta_ = {};
            touches_.clear();
            clearTouchTransitions();

            for (auto& pad : gamepads_)
            {
                pad = {.device = pad.device};
            }
        }
    }

    auto InputState::handleMouse(const EventMouse& event) -> void
    {
        using enum EventMouse::Type;

        switch (event.type)
        {
            case Moved:
                mouseDelta_.x += event.delta.x;
                mouseDelta_.y += event.delta.y;
                break;
            case WheelScrolled:
                wheelDelta_.x += event.delta.x;
                wheelDelta_.y += event.delta.y;
                break;
            case ButtonPressed:
            case ButtonReleased:
                mouse_.set(event.device, event.button, event.type == ButtonPressed);
                break;
            default:
                // Entering and leaving the window do not report coordinates.
                return;
        }

        mousePosition_ = event.position;
    }

    auto InputState::clearTouchTransitions() noexcept -> void
    {
        touchesPressed_.clear();
        touchesReleased_.clear();
        touchesCanceled_.clear();
    }

    auto InputState::handleTouch(const EventTouch& event) -> void
    {
        using enum EventTouch::Type;
        const auto contact = FindTouch(touches_, event.device, event.finger);

        if (event.type == Pressed)
        {
            const TouchState state{
                .device = event.device, .finger = event.finger, .position = event.position, .pressure = event.pressure, .synthetic = event.synthetic};
            touchesPressed_.push_back(state);

            if (contact != std::end(touches_))
            {
                *contact = state;
                return;
            }

            try
            {
                touches_.push_back(state);
            }
            catch (...)
            {
                // The window will retry this event if adding the contact failed.
                touchesPressed_.pop_back();
                throw;
            }
        }
        else if (contact != std::end(touches_) && event.type == Moved)
        {
            contact->position = event.position;
            contact->pressure = event.pressure;
            contact->delta.x += event.delta.x;
            contact->delta.y += event.delta.y;
        }
        else if (contact != std::end(touches_) && (event.type == Released || event.type == Canceled))
        {
            // Keep the motion accumulated before the finger left the surface.
            auto ended = *contact;
            ended.position = event.position;
            ended.pressure = event.pressure;
            auto& transitions = event.type == Released ? touchesReleased_ : touchesCanceled_;
            transitions.push_back(ended);
            touches_.erase(contact);
        }
    }

    auto InputState::Gamepad::AxisList::values() const noexcept -> std::span<const GamepadAxisState>
    {
        return std::span{entries}.first(count);
    }

    auto InputState::Gamepad::AxisList::set(GamepadAxisState state) noexcept -> void
    {
        const auto used = std::span{entries}.first(count);
        const auto found = std::ranges::find(used, state.axis, &GamepadAxisState::axis);

        if (found == std::end(used))
        {
            // Each known axis can occupy at most one slot.
            entries[count++] = state;
        }
        else
        {
            *found = state;
        }
    }

    auto InputState::Gamepad::AxisList::erase(EventGamepad::Axis axis) noexcept -> void
    {
        const auto removed = std::ranges::remove(std::span{entries}.first(count), axis, &GamepadAxisState::axis);
        count -= std::size(removed);
    }

    auto InputState::Gamepad::applyStick(EventGamepad::Axis horizontal, EventGamepad::Axis vertical, float threshold) noexcept -> void
    {
        const float x = rawAxes[std::to_underlying(horizontal)];
        const float y = rawAxes[std::to_underlying(vertical)];
        float scale = 1.0F;

        if (threshold > 0.0F)
        {
            const float radius = std::hypot(x, y);
            scale = radius > threshold ? FilterTravel(radius, threshold) / radius : 0.0F;
        }

        setAxis({.axis = horizontal, .value = x * scale});
        setAxis({.axis = vertical, .value = y * scale});
    }

    auto InputState::Gamepad::applyDeadZones(const GamepadDeadZones& zones, std::optional<EventGamepad::Axis> moved) noexcept -> void
    {
        using enum EventGamepad::Axis;

        // Either component can change the filtered value of both axes of a stick.
        if (!moved || moved == LeftX || moved == LeftY)
        {
            applyStick(LeftX, LeftY, zones.leftStick);
        }

        if (!moved || moved == RightX || moved == RightY)
        {
            applyStick(RightX, RightY, zones.rightStick);
        }

        if (!moved || moved == LeftTrigger)
        {
            setAxis({.axis = LeftTrigger, .value = FilterTravel(rawAxes[std::to_underlying(LeftTrigger)], zones.leftTrigger)});
        }

        if (!moved || moved == RightTrigger)
        {
            setAxis({.axis = RightTrigger, .value = FilterTravel(rawAxes[std::to_underlying(RightTrigger)], zones.rightTrigger)});
        }
    }

    auto InputState::Gamepad::setAxis(GamepadAxisState state) noexcept -> void
    {
        auto& value = axes[std::to_underlying(state.axis)];

        if (value == state.value)
        {
            return;
        }

        value = state.value;
        axesChanged.set(state);

        if (value == 0.0F)
        {
            axesActive.erase(state.axis);
        }
        else
        {
            axesActive.set(state);
        }
    }

    auto InputState::handleGamepad(const EventGamepad& event) -> void
    {
        using enum EventGamepad::Type;
        auto pad = std::ranges::find(gamepads_, event.device, &Gamepad::device);

        if (event.type == Disconnected)
        {
            if (pad != std::end(gamepads_))
            {
                gamepads_.erase(pad);
            }

            clearGamepadDeadZones(event.device);
            return;
        }

        const bool button = (event.type == ButtonPressed || event.type == ButtonReleased) && event.button > EventGamepad::Button::Unknown
                            && event.button <= Gamepad::LastButton;
        const bool motion = event.type == AxisMoved && event.axis > EventGamepad::Axis::Unknown && event.axis <= Gamepad::LastAxis;

        if (!button && !motion && event.type != Connected && event.type != Remapped)
        {
            return;
        }

        // A custom event stream may start with input from an already connected device.
        if (pad == std::end(gamepads_))
        {
            if (event.type == ButtonReleased || event.type == Remapped)
            {
                return;
            }

            gamepads_.push_back({.device = event.device});
            pad = std::prev(std::end(gamepads_));
        }

        if (button)
        {
            pad->buttons.set(event.button, event.type == ButtonPressed);
        }
        else if (motion)
        {
            pad->rawAxes[std::to_underlying(event.axis)] = event.value;
            pad->applyDeadZones(getGamepadDeadZones(event.device), event.axis);
        }
        else
        {
            *pad = {.device = event.device};
        }
    }

    auto InputState::gamepad(std::uint32_t device) const noexcept -> const Gamepad&
    {
        static const Gamepad empty;
        const auto pad = std::ranges::find(gamepads_, device, &Gamepad::device);
        return pad == std::end(gamepads_) ? empty : *pad;
    }

    auto InputState::held(EventKeyboard::Key key) const noexcept -> bool
    {
        return keyboard_.buttons.held.contains(key);
    }

    auto InputState::pressed(EventKeyboard::Key key) const noexcept -> bool
    {
        return keyboard_.buttons.pressed.contains(key);
    }

    auto InputState::released(EventKeyboard::Key key) const noexcept -> bool
    {
        return keyboard_.buttons.released.contains(key);
    }

    auto InputState::keysHeld() const& noexcept -> std::span<const EventKeyboard::Key>
    {
        return keyboard_.buttons.held.values();
    }

    auto InputState::keysPressed() const& noexcept -> std::span<const EventKeyboard::Key>
    {
        return keyboard_.buttons.pressed.values();
    }

    auto InputState::keysReleased() const& noexcept -> std::span<const EventKeyboard::Key>
    {
        return keyboard_.buttons.released.values();
    }

    auto InputState::held(EventMouse::Button button) const noexcept -> bool
    {
        return mouse_.buttons.held.contains(button);
    }

    auto InputState::pressed(EventMouse::Button button) const noexcept -> bool
    {
        return mouse_.buttons.pressed.contains(button);
    }

    auto InputState::released(EventMouse::Button button) const noexcept -> bool
    {
        return mouse_.buttons.released.contains(button);
    }

    auto InputState::mouseButtonsHeld() const& noexcept -> std::span<const EventMouse::Button>
    {
        return mouse_.buttons.held.values();
    }

    auto InputState::mouseButtonsPressed() const& noexcept -> std::span<const EventMouse::Button>
    {
        return mouse_.buttons.pressed.values();
    }

    auto InputState::mouseButtonsReleased() const& noexcept -> std::span<const EventMouse::Button>
    {
        return mouse_.buttons.released.values();
    }

    auto InputState::mousePosition() const noexcept -> Point
    {
        return mousePosition_;
    }

    auto InputState::mouseDelta() const noexcept -> Point
    {
        return mouseDelta_;
    }

    auto InputState::wheelDelta() const noexcept -> Point
    {
        return wheelDelta_;
    }

    auto InputState::touches() const& noexcept -> std::span<const TouchState>
    {
        return touches_;
    }

    auto InputState::touch(std::uint64_t device, std::uint64_t finger) const noexcept -> std::optional<TouchState>
    {
        const auto contact = FindTouch(touches_, device, finger);

        if (contact == std::end(touches_))
        {
            return std::nullopt;
        }

        return *contact;
    }

    auto InputState::touchesPressed() const& noexcept -> std::span<const TouchState>
    {
        return touchesPressed_;
    }

    auto InputState::touchesReleased() const& noexcept -> std::span<const TouchState>
    {
        return touchesReleased_;
    }

    auto InputState::touchesCanceled() const& noexcept -> std::span<const TouchState>
    {
        return touchesCanceled_;
    }

    auto InputState::pressed(std::uint64_t device, std::uint64_t finger) const noexcept -> bool
    {
        return FindTouch(touchesPressed_, device, finger) != std::end(touchesPressed_);
    }

    auto InputState::released(std::uint64_t device, std::uint64_t finger) const noexcept -> bool
    {
        return FindTouch(touchesReleased_, device, finger) != std::end(touchesReleased_);
    }

    auto InputState::canceled(std::uint64_t device, std::uint64_t finger) const noexcept -> bool
    {
        return FindTouch(touchesCanceled_, device, finger) != std::end(touchesCanceled_);
    }

    auto InputState::held(std::uint32_t device, EventGamepad::Button button) const noexcept -> bool
    {
        return gamepad(device).buttons.held.contains(button);
    }

    auto InputState::pressed(std::uint32_t device, EventGamepad::Button button) const noexcept -> bool
    {
        return gamepad(device).buttons.pressed.contains(button);
    }

    auto InputState::released(std::uint32_t device, EventGamepad::Button button) const noexcept -> bool
    {
        return gamepad(device).buttons.released.contains(button);
    }

    auto InputState::gamepadButtonsHeld(std::uint32_t device) const& noexcept -> std::span<const EventGamepad::Button>
    {
        return gamepad(device).buttons.held.values();
    }

    auto InputState::gamepadButtonsPressed(std::uint32_t device) const& noexcept -> std::span<const EventGamepad::Button>
    {
        return gamepad(device).buttons.pressed.values();
    }

    auto InputState::gamepadButtonsReleased(std::uint32_t device) const& noexcept -> std::span<const EventGamepad::Button>
    {
        return gamepad(device).buttons.released.values();
    }

    auto InputState::setGamepadDeadZones(GamepadDeadZones zones) -> std::expected<void, Error>
    {
        if (auto valid = ValidateDeadZones(zones); !valid)
        {
            return valid;
        }

        gamepadDeadZones_ = zones;

        for (auto& pad : gamepads_)
        {
            if (!hasGamepadDeadZoneOverride(pad.device))
            {
                pad.applyDeadZones(zones);
            }
        }

        return {};
    }

    auto InputState::getGamepadDeadZones() const noexcept -> GamepadDeadZones
    {
        return gamepadDeadZones_;
    }

    auto InputState::setGamepadDeadZones(std::uint32_t device, GamepadDeadZones zones) -> std::expected<void, Error>
    {
        if (auto valid = ValidateDeadZones(zones); !valid)
        {
            return valid;
        }

        const auto current = std::ranges::find(deadZoneOverrides_, device, &DeadZoneOverride::device);

        if (current == std::end(deadZoneOverrides_))
        {
            deadZoneOverrides_.push_back({.device = device, .zones = zones});
        }
        else
        {
            current->zones = zones;
        }

        refreshGamepadAxes(device, zones);
        return {};
    }

    auto InputState::getGamepadDeadZones(std::uint32_t device) const noexcept -> GamepadDeadZones
    {
        const auto current = std::ranges::find(deadZoneOverrides_, device, &DeadZoneOverride::device);
        return current == std::end(deadZoneOverrides_) ? gamepadDeadZones_ : current->zones;
    }

    auto InputState::hasGamepadDeadZoneOverride(std::uint32_t device) const noexcept -> bool
    {
        return std::ranges::contains(deadZoneOverrides_, device, &DeadZoneOverride::device);
    }

    auto InputState::clearGamepadDeadZones(std::uint32_t device) noexcept -> void
    {
        if (std::erase_if(deadZoneOverrides_, [device](const DeadZoneOverride& entry) { return entry.device == device; }) != 0)
        {
            refreshGamepadAxes(device, gamepadDeadZones_);
        }
    }

    auto InputState::refreshGamepadAxes(std::uint32_t device, const GamepadDeadZones& zones) noexcept -> void
    {
        const auto pad = std::ranges::find(gamepads_, device, &Gamepad::device);

        if (pad != std::end(gamepads_))
        {
            pad->applyDeadZones(zones);
        }
    }

    auto InputState::axis(std::uint32_t device, EventGamepad::Axis axis) const noexcept -> float
    {
        const auto& axes = gamepad(device).axes;
        const auto index = std::to_underlying(axis);
        return index < std::size(axes) ? axes[index] : 0.0F;
    }

    auto InputState::gamepadAxesActive(std::uint32_t device) const& noexcept -> std::span<const GamepadAxisState>
    {
        return gamepad(device).axesActive.values();
    }

    auto InputState::gamepadAxesChanged(std::uint32_t device) const& noexcept -> std::span<const GamepadAxisState>
    {
        return gamepad(device).axesChanged.values();
    }
}
