export module fungl:input_state;

import std;
import :error;
import :events;
import :gamepad_axis_state;
import :gamepad_dead_zones;
import :point;
import :touch_state;

export namespace fungl
{
    class InputState
    {
    public:
        // Windows do this automatically. A standalone state can follow a custom event stream.
        auto beginFrame() noexcept -> void;
        auto handleEvent(const Event& event) -> void;
        // Replace aggregate keys, mouse buttons and connected gamepad readings and clear their transitions.
        // Keep this state's device list and apply its dead zones to the snapshot's raw axes.
        auto restoreHeld(const InputState& snapshot) noexcept -> void;

        // Transitions accumulate until beginFrame(), so a tap can report both pressed and released.
        [[nodiscard]] auto held(EventKeyboard::Key key) const noexcept -> bool;
        [[nodiscard]] auto pressed(EventKeyboard::Key key) const noexcept -> bool;
        [[nodiscard]] auto released(EventKeyboard::Key key) const noexcept -> bool;

        // Each key or button occurs once per list. Read the spans before processing more events.
        [[nodiscard]] auto keysHeld() const& noexcept -> std::span<const EventKeyboard::Key>;
        [[nodiscard]] auto keysHeld() const&& -> std::span<const EventKeyboard::Key> = delete;
        [[nodiscard]] auto keysPressed() const& noexcept -> std::span<const EventKeyboard::Key>;
        [[nodiscard]] auto keysPressed() const&& -> std::span<const EventKeyboard::Key> = delete;
        [[nodiscard]] auto keysReleased() const& noexcept -> std::span<const EventKeyboard::Key>;
        [[nodiscard]] auto keysReleased() const&& -> std::span<const EventKeyboard::Key> = delete;

        [[nodiscard]] auto held(EventMouse::Button button) const noexcept -> bool;
        [[nodiscard]] auto pressed(EventMouse::Button button) const noexcept -> bool;
        [[nodiscard]] auto released(EventMouse::Button button) const noexcept -> bool;

        [[nodiscard]] auto mouseButtonsHeld() const& noexcept -> std::span<const EventMouse::Button>;
        [[nodiscard]] auto mouseButtonsHeld() const&& -> std::span<const EventMouse::Button> = delete;
        [[nodiscard]] auto mouseButtonsPressed() const& noexcept -> std::span<const EventMouse::Button>;
        [[nodiscard]] auto mouseButtonsPressed() const&& -> std::span<const EventMouse::Button> = delete;
        [[nodiscard]] auto mouseButtonsReleased() const& noexcept -> std::span<const EventMouse::Button>;
        [[nodiscard]] auto mouseButtonsReleased() const&& -> std::span<const EventMouse::Button> = delete;

        // The last reported window position, or {0, 0} before the first mouse event with coordinates.
        [[nodiscard]] auto mousePosition() const noexcept -> Point;
        // Motion in window units and wheel amounts accumulate separately until beginFrame().
        [[nodiscard]] auto mouseDelta() const noexcept -> Point;
        [[nodiscard]] auto wheelDelta() const noexcept -> Point;

        // Read the active contacts before processing more events, or copy one by its ID pair.
        [[nodiscard]] auto touches() const& noexcept -> std::span<const TouchState>;
        [[nodiscard]] auto touches() const&& -> std::span<const TouchState> = delete;
        [[nodiscard]] auto touch(std::uint64_t device, std::uint64_t finger) const noexcept -> std::optional<TouchState>;

        // Each transition keeps its own snapshot, even if a finger ID is reused within a frame.
        [[nodiscard]] auto touchesPressed() const& noexcept -> std::span<const TouchState>;
        [[nodiscard]] auto touchesPressed() const&& -> std::span<const TouchState> = delete;
        [[nodiscard]] auto touchesReleased() const& noexcept -> std::span<const TouchState>;
        [[nodiscard]] auto touchesReleased() const&& -> std::span<const TouchState> = delete;
        [[nodiscard]] auto touchesCanceled() const& noexcept -> std::span<const TouchState>;
        [[nodiscard]] auto touchesCanceled() const&& -> std::span<const TouchState> = delete;
        [[nodiscard]] auto pressed(std::uint64_t device, std::uint64_t finger) const noexcept -> bool;
        [[nodiscard]] auto released(std::uint64_t device, std::uint64_t finger) const noexcept -> bool;
        [[nodiscard]] auto canceled(std::uint64_t device, std::uint64_t finger) const noexcept -> bool;

        // Device IDs match EventGamepad::device. Missing controls return false or zero.
        [[nodiscard]] auto gamepads() const& noexcept
        {
            return gamepads_ | std::views::transform(&Gamepad::device);
        }

        [[nodiscard]] auto gamepads() const&& = delete;

        [[nodiscard]] auto held(std::uint32_t device, EventGamepad::Button button) const noexcept -> bool;
        [[nodiscard]] auto pressed(std::uint32_t device, EventGamepad::Button button) const noexcept -> bool;
        [[nodiscard]] auto released(std::uint32_t device, EventGamepad::Button button) const noexcept -> bool;
        // The defaults apply to every gamepad without an override.
        [[nodiscard]] auto setGamepadDeadZones(GamepadDeadZones zones) -> std::expected<void, Error>;
        [[nodiscard]] auto getGamepadDeadZones() const noexcept -> GamepadDeadZones;
        // The device getter returns the effective thresholds. Clearing an override restores the current defaults.
        [[nodiscard]] auto setGamepadDeadZones(std::uint32_t device, GamepadDeadZones zones) -> std::expected<void, Error>;
        [[nodiscard]] auto getGamepadDeadZones(std::uint32_t device) const noexcept -> GamepadDeadZones;
        [[nodiscard]] auto hasGamepadDeadZoneOverride(std::uint32_t device) const noexcept -> bool;
        auto clearGamepadDeadZones(std::uint32_t device) noexcept -> void;
        [[nodiscard]] auto axis(std::uint32_t device, EventGamepad::Axis axis) const noexcept -> float;

        [[nodiscard]] auto gamepadButtonsHeld(std::uint32_t device) const& noexcept -> std::span<const EventGamepad::Button>;
        [[nodiscard]] auto gamepadButtonsHeld(std::uint32_t device) const&& -> std::span<const EventGamepad::Button> = delete;
        [[nodiscard]] auto gamepadButtonsPressed(std::uint32_t device) const& noexcept -> std::span<const EventGamepad::Button>;
        [[nodiscard]] auto gamepadButtonsPressed(std::uint32_t device) const&& -> std::span<const EventGamepad::Button> = delete;
        [[nodiscard]] auto gamepadButtonsReleased(std::uint32_t device) const& noexcept -> std::span<const EventGamepad::Button>;
        [[nodiscard]] auto gamepadButtonsReleased(std::uint32_t device) const&& -> std::span<const EventGamepad::Button> = delete;

        // Active axes are nonzero. Changed axes include returns to zero and keep the latest value.
        [[nodiscard]] auto gamepadAxesActive(std::uint32_t device) const& noexcept -> std::span<const GamepadAxisState>;
        [[nodiscard]] auto gamepadAxesActive(std::uint32_t device) const&& -> std::span<const GamepadAxisState> = delete;
        [[nodiscard]] auto gamepadAxesChanged(std::uint32_t device) const& noexcept -> std::span<const GamepadAxisState>;
        [[nodiscard]] auto gamepadAxesChanged(std::uint32_t device) const&& -> std::span<const GamepadAxisState> = delete;

    private:
        // The mask provides fast membership checks and counts the occupied prefix of the array.
        template <typename Button, Button Last>
        struct ButtonSet
        {
            static constexpr auto Capacity = static_cast<std::size_t>(Last);
            std::bitset<Capacity + 1> mask;
            std::array<Button, Capacity> order{};

            [[nodiscard]] auto contains(Button button) const noexcept -> bool;
            [[nodiscard]] auto values() const noexcept -> std::span<const Button>;
            auto clear() noexcept -> void;
            auto set(Button button, bool present) noexcept -> bool;
        };

        template <typename Button, Button Last>
        struct Buttons
        {
            ButtonSet<Button, Last> held;
            ButtonSet<Button, Last> pressed;
            ButtonSet<Button, Last> released;

            auto beginFrame() noexcept -> void;
            auto set(Button button, bool down) noexcept -> void;
        };

        // Keyboards and mice share their controls across devices.
        template <typename Button, Button Last>
        struct SharedButtons
        {
            using Source = std::pair<Button, std::uint32_t>;
            std::vector<Source> sources;
            // SDL restores these at focus gain without a device ID. The next release ends them.
            ButtonSet<Button, Last> restored;
            Buttons<Button, Last> buttons;

            auto set(std::uint32_t device, Button button, bool down) -> void;
        };

        struct Gamepad
        {
            static constexpr auto LastButton = EventGamepad::Button::Misc6;
            static constexpr auto LastAxis = EventGamepad::Axis::RightTrigger;

            struct AxisList
            {
                std::array<GamepadAxisState, std::to_underlying(LastAxis)> entries{};
                std::size_t count{};

                [[nodiscard]] auto values() const noexcept -> std::span<const GamepadAxisState>;
                auto set(GamepadAxisState state) noexcept -> void;
                auto erase(EventGamepad::Axis axis) noexcept -> void;
            };

            std::uint32_t device{};
            Buttons<EventGamepad::Button, LastButton> buttons{};
            using Axes = std::array<float, std::to_underlying(LastAxis) + 1UZ>;
            Axes rawAxes{};
            Axes axes{};
            AxisList axesActive{};
            AxisList axesChanged{};

            auto applyDeadZones(const GamepadDeadZones& zones, std::optional<EventGamepad::Axis> moved = std::nullopt) noexcept -> void;
            auto applyStick(EventGamepad::Axis horizontal, EventGamepad::Axis vertical, float threshold) noexcept -> void;
            auto setAxis(GamepadAxisState state) noexcept -> void;
        };

        struct DeadZoneOverride
        {
            std::uint32_t device{};
            GamepadDeadZones zones{};
        };

        [[nodiscard]] auto gamepad(std::uint32_t device) const noexcept -> const Gamepad&;
        auto refreshGamepadAxes(std::uint32_t device, const GamepadDeadZones& zones) noexcept -> void;
        auto handleMouse(const EventMouse& event) -> void;
        auto clearTouchTransitions() noexcept -> void;
        auto handleTouch(const EventTouch& event) -> void;
        auto handleGamepad(const EventGamepad& event) -> void;

        SharedButtons<EventKeyboard::Key, EventKeyboard::Key::MediaPreviousTrack> keyboard_;
        SharedButtons<EventMouse::Button, EventMouse::Button::X2> mouse_;
        Point mousePosition_{};
        Point mouseDelta_{};
        Point wheelDelta_{};
        std::vector<TouchState> touches_;
        std::vector<TouchState> touchesPressed_;
        std::vector<TouchState> touchesReleased_;
        std::vector<TouchState> touchesCanceled_;
        GamepadDeadZones gamepadDeadZones_{};
        // Configuring a device before its first event must not add it to gamepads().
        std::vector<DeadZoneOverride> deadZoneOverrides_;
        std::vector<Gamepad> gamepads_;
    };
}
