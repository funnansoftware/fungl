module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :gamepad_event;
import :keyboard_event;
import :pointer_events;
import :sdl_deleter;
import :sdl_error;
import :surface;
import :video;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto NextEvent(SDL_Event& event, std::optional<std::chrono::milliseconds> timeout) -> std::expected<bool, Error>
        {
            if (!timeout)
            {
                if (!SDL_WaitEvent(&event))
                {
                    return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_WaitEvent");
                }

                return true;
            }

            if (*timeout <= std::chrono::milliseconds::zero())
            {
                return SDL_PollEvent(&event);
            }

            // Only narrow durations that fit SDL's signed millisecond count.
            constexpr std::chrono::milliseconds limit{std::numeric_limits<Sint32>::max()};

            while (*timeout > limit)
            {
                if (SDL_WaitEventTimeout(&event, std::numeric_limits<Sint32>::max()))
                {
                    return true;
                }

                *timeout -= limit;
            }

            return SDL_WaitEventTimeout(&event, static_cast<Sint32>(timeout->count()));
        }

        // SDL_IsGamepad() remembers a controller that is gone, so look for it among the current ones.
        [[nodiscard]] auto IsConnected(SDL_JoystickID device) -> bool
        {
            int count{};
            const std::unique_ptr<SDL_JoystickID, detail::SDLDeleter<SDL_free>> devices{SDL_GetGamepads(&count)};
            return devices && std::ranges::contains(std::span{devices.get(), static_cast<std::size_t>(count)}, device);
        }

        [[nodiscard]] auto WindowStateType(Uint32 type) noexcept -> std::optional<EventWindow::Type>
        {
            using enum EventWindow::Type;

            switch (type)
            {
                case SDL_EVENT_WINDOW_MOVED:
                    return Moved;
                case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                    return DisplayChanged;
                case SDL_EVENT_WINDOW_MINIMIZED:
                    return Minimized;
                case SDL_EVENT_WINDOW_MAXIMIZED:
                    return Maximized;
                case SDL_EVENT_WINDOW_RESTORED:
                    return Restored;
                case SDL_EVENT_WINDOW_SHOWN:
                    return Shown;
                case SDL_EVENT_WINDOW_HIDDEN:
                    return Hidden;
                case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                    return EnteredFullscreen;
                case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                    return LeftFullscreen;
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    return ScaleChanged;
                case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
                    return SafeAreaChanged;
                default:
                    return std::nullopt;
            }
        }
    }

    auto detail::Context::findWindow(SDL_WindowID id) const -> Surface*
    {
        const auto it = windows.find(id);
        return it == std::end(windows) || it->second->closeRequested ? nullptr : it->second;
    }

    auto detail::Context::routeGamepad(EventGamepad event) -> std::expected<void, Error>
    {
        using enum EventGamepad::Type;
        const auto existing = gamepads.find(event.device);

        // A late remap or input event must not restore a disconnected device.
        if (event.type != Connected && existing == std::end(gamepads))
        {
            return {};
        }

        if (event.type == ButtonPressed || event.type == ButtonReleased || event.type == AxisMoved)
        {
            gamepadInput.handleEvent(event);

            if (auto* target = findWindow(focused))
            {
                target->events.emplace_back(event);
            }

            return {};
        }

        if (event.type == Connected)
        {
            if (existing != std::end(gamepads))
            {
                return {};
            }

            // SDL only reports button and axis changes for open controllers.
            Gamepad gamepad{SDL_OpenGamepad(event.device)};

            if (!gamepad)
            {
                auto error = detail::SDLError(ErrorCode::GamepadOpenFailed, "SDL_OpenGamepad");

                // A controller can disappear before its connection event is polled.
                if (!IsConnected(event.device))
                {
                    return {};
                }

                return error;
            }

            gamepadInput.handleEvent(event);
            detail::ReadGamepad(gamepadInput, event.device, gamepad.get());
            gamepads.emplace(event.device, std::move(gamepad));
        }
        else
        {
            // Remapping clears the old readings. Polling here could include presses later in this batch.
            gamepadInput.handleEvent(event);

            if (event.type == Disconnected)
            {
                gamepads.erase(existing);
            }
        }

        for (auto* target : windows | std::views::values)
        {
            if (!target->closeRequested)
            {
                target->events.emplace_back(event);
            }
        }

        return {};
    }

    auto detail::Context::connectExistingGamepads() -> std::expected<void, Error>
    {
        int count{};
        const std::unique_ptr<SDL_JoystickID, detail::SDLDeleter<SDL_free>> devices{SDL_GetGamepads(&count)};

        if (!devices)
        {
            return detail::SDLError(ErrorCode::GamepadOpenFailed, "SDL_GetGamepads");
        }

        for (const auto id : std::span{devices.get(), static_cast<std::size_t>(count)})
        {
            if (auto result = routeGamepad({.type = EventGamepad::Type::Connected, .device = id}); !result)
            {
                return result;
            }
        }

        return {};
    }

    auto detail::Context::requestQuit() -> void
    {
        // SDL may also send a close request for the last window.
        for (auto* target : windows | std::views::values)
        {
            if (!std::ranges::any_of(target->events, detail::IsCloseRequest, &detail::QueuedEvent::event))
            {
                target->events.emplace_back(EventWindow{EventWindow::Type::Closed});
            }
        }
    }

    auto detail::Context::routeResize(SDL_WindowID id) const -> std::expected<void, Error>
    {
        if (auto* target = findWindow(id))
        {
            // Refresh the root and the active stack before dispatching resize callbacks.
            if (auto dimensions = target->size(); !dimensions)
            {
                return std::unexpected{std::move(dimensions.error())};
            }

            target->events.emplace_back(EventWindow{EventWindow::Type::Resized});
        }

        return {};
    }

    auto detail::Context::routeFocus(const SDL_WindowEvent& event) -> void
    {
        // Follow queue order even if several windows gained focus before polling.
        focused = event.windowID;
        auto* target = findWindow(focused);

        if (target == nullptr)
        {
            return;
        }

        std::shared_ptr<InputState> held;

        if (target->restoreHeldInput)
        {
            // A different window may pump more events before this one dispatches its callback.
            held = std::make_shared<InputState>(gamepadInput);
            auto& states = target->focusStates;
            const auto state = std::ranges::find(states, event.timestamp, &detail::FocusState::timestamp);

            if (state != std::end(states))
            {
                detail::ReadKeys(*held, state->keys);
                detail::ReadMouseButtons(*held, state->buttons);
                states.erase(std::begin(states), std::next(state));
            }
        }

        target->events.emplace_back(EventWindow{EventWindow::Type::Focused}, std::move(held));
    }

    auto detail::Context::routeDrop(const SDL_DropEvent& event) const -> void
    {
        auto* target = findWindow(event.windowID);

        if (target == nullptr)
        {
            return;
        }

        // SDL owns both strings only until the next poll. A drag that leaves
        // the window before delivering any payload also ends with COMPLETE.
        using enum EventDrop::Type;
        EventDrop drop{.position = {.x = event.x, .y = event.y}, .path = {}, .text = {}};

        switch (event.type)
        {
            case SDL_EVENT_DROP_BEGIN:
                target->dropHasPayload = false;
                drop.type = Began;
                break;
            case SDL_EVENT_DROP_POSITION:
                drop.type = Moved;
                break;
            case SDL_EVENT_DROP_FILE:
            {
                if (event.data == nullptr || *event.data == '\0')
                {
                    return;
                }

                const std::string_view bytes{event.data};
                drop.path = std::u8string{std::begin(bytes), std::end(bytes)};
                drop.type = File;
                target->dropHasPayload = true;
                break;
            }
            case SDL_EVENT_DROP_TEXT:
                if (event.data == nullptr)
                {
                    return;
                }

                drop.text = event.data;
                drop.type = Text;
                target->dropHasPayload = true;
                break;
            case SDL_EVENT_DROP_COMPLETE:
                drop.type = std::exchange(target->dropHasPayload, false) ? Completed : Cancelled;
                break;
            default:
                return;
        }

        target->events.emplace_back(std::move(drop));
    }

    auto detail::Context::routeLifecycle(const SDL_UserEvent& event) -> void
    {
        using enum EventWindow::Type;
        auto* target = findWindow(event.windowID);

        if (target == nullptr)
        {
            return;
        }

        constexpr std::array transitions{Backgrounding, Backgrounded, Resuming, Resumed};
        const auto index = static_cast<std::size_t>(event.code) - SDL_EVENT_WILL_ENTER_BACKGROUND;

        if (index < std::size(transitions))
        {
            const EventWindow change{transitions[index]};
            gamepadInput.handleEvent(change);
            target->enqueue(change);
        }
    }

    auto detail::Context::routeText(const SDL_TextInputEvent& event) const -> void
    {
        // SDL owns these bytes only for the duration of the event.
        if (auto* target = findWindow(event.windowID); target != nullptr && event.text != nullptr)
        {
            target->events.emplace_back(EventText{.text = event.text});
        }
    }

    auto detail::Context::routeTextEditing(const SDL_TextEditingEvent& event) const -> void
    {
        auto* target = findWindow(event.windowID);

        if (target == nullptr || event.text == nullptr)
        {
            return;
        }

        // Copy the temporary string even when another window is polling.
        EventTextEditing update{.text = event.text};

        if (!std::empty(update.text) && event.start >= 0)
        {
            update.start = static_cast<std::size_t>(event.start);
            update.length = event.length > 0 ? static_cast<std::size_t>(event.length) : 0;
        }

        target->events.emplace_back(std::move(update));
    }

    auto detail::Context::routeUnhandled(const SDL_Event& event) const -> std::expected<void, Error>
    {
        if (!unhandledHandler || findWindow(unhandledOwner) == nullptr)
        {
            return {};
        }

        // SDL owns pointer payloads. Invoke the fallback before polling again, even for another window.
        // A copy keeps the callback alive if it clears its registration or closes its window.
        const auto handler = unhandledHandler;

        try
        {
            return (*handler)(NativeEvent{event});
        }
        catch (const std::exception& error)
        {
            return std::unexpected{Error{.code = ErrorCode::EventHandlerFailed, .message = error.what()}};
        }
        catch (...)
        {
            return std::unexpected{Error{.code = ErrorCode::EventHandlerFailed, .message = "Native event handler threw an unknown exception"}};
        }
    }

    auto detail::Context::routeEvent(const SDL_Event& event) -> std::expected<void, Error>
    {
        const auto enqueue = [this](SDL_WindowID id, const Event& value)
        {
            if (auto* target = findWindow(id))
            {
                target->enqueue(value);
            }
        };

        if (Video::isWakeEvent(event))
        {
            if (event.user.windowID != 0)
            {
                routeLifecycle(event.user);
            }

            return {};
        }

        if (event.type >= SDL_EVENT_DISPLAY_FIRST && event.type <= SDL_EVENT_DISPLAY_LAST)
        {
            for (const auto id : windows | std::views::keys)
            {
                enqueue(id, EventWindow{EventWindow::Type::DisplaysChanged});
            }

            return {};
        }

        switch (event.type)
        {
            case SDL_EVENT_WILL_ENTER_BACKGROUND:
            case SDL_EVENT_DID_ENTER_BACKGROUND:
            case SDL_EVENT_WILL_ENTER_FOREGROUND:
            case SDL_EVENT_DID_ENTER_FOREGROUND:
                // SDL_PushEvent also queues the original after the watches run.
                break;
            case SDL_EVENT_DROP_BEGIN:
            case SDL_EVENT_DROP_POSITION:
            case SDL_EVENT_DROP_FILE:
            case SDL_EVENT_DROP_TEXT:
            case SDL_EVENT_DROP_COMPLETE:
                routeDrop(event.drop);
                break;
            case SDL_EVENT_QUIT:
                requestQuit();
                break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                enqueue(event.window.windowID, EventWindow{EventWindow::Type::Closed});
                break;
            case SDL_EVENT_WINDOW_RESIZED:
                return routeResize(event.window.windowID);
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                routeFocus(event.window);
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                if (focused == event.window.windowID)
                {
                    focused = 0;
                }

                enqueue(event.window.windowID, EventWindow{EventWindow::Type::LostFocus});
                break;
            case SDL_EVENT_WINDOW_MOUSE_ENTER:
            case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                enqueue(event.window.windowID, detail::MouseEvent(event));
                break;
            case SDL_EVENT_MOUSE_MOTION:
                enqueue(event.motion.windowID, detail::MouseEvent(event));
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                enqueue(event.button.windowID, detail::MouseEvent(event));
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                enqueue(event.wheel.windowID, detail::MouseEvent(event));
                break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                enqueue(event.key.windowID, detail::KeyboardEvent(event.key));
                break;
            case SDL_EVENT_TEXT_INPUT:
                routeText(event.text);
                break;
            case SDL_EVENT_TEXT_EDITING:
                routeTextEditing(event.edit);
                break;
            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_MOTION:
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
                if (auto* target = findWindow(event.tfinger.windowID))
                {
                    auto dimensions = target->size();

                    if (!dimensions)
                    {
                        return std::unexpected{std::move(dimensions.error())};
                    }

                    target->events.emplace_back(detail::TouchEvent(event.tfinger, *dimensions));
                }

                break;
            case SDL_EVENT_GAMEPAD_ADDED:
            case SDL_EVENT_GAMEPAD_REMOVED:
            case SDL_EVENT_GAMEPAD_REMAPPED:
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                return routeGamepad(detail::GamepadEvent(event));
            case SDL_EVENT_WINDOW_EXPOSED:
                // The event watch already handled a synchronous resize.
                if (event.window.data1 == Surface::SynchronousRedraw)
                {
                    break;
                }

                return routeUnhandled(event);
            default:
                if (const auto type = WindowStateType(event.type))
                {
                    enqueue(event.window.windowID, EventWindow{*type});
                    break;
                }

                return routeUnhandled(event);
        }

        return {};
    }

    auto detail::Context::pumpEvents(std::optional<std::chrono::milliseconds> timeout) -> std::expected<bool, Error>
    {
        // A host that initialized gamepads before fungl may have consumed the initial connection events.
        if (std::exchange(scanGamepads, false))
        {
            if (auto result = connectExistingGamepads(); !result)
            {
                return std::unexpected{std::move(result.error())};
            }
        }

        for (auto* target : windows | std::views::values)
        {
            if (target->missedLifecycle.exchange(false))
            {
                return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "Failed to queue a lifecycle event"}};
            }
        }

        // Another window may already have routed the event that should wake us.
        const bool pending = std::ranges::any_of(windows | std::views::values, [](const Surface* target)
                                                 { return !target->closeRequested && (!std::empty(target->events) || !target->redrawResult); });

        SDL_Event event{};
        auto ready = NextEvent(event, pending ? std::chrono::milliseconds::zero() : timeout);

        if (!ready)
        {
            return std::unexpected{std::move(ready.error())};
        }

        // Route the event removed by the wait before polling for the rest of this batch.
        for (bool available = *ready; available; available = SDL_PollEvent(&event))
        {
            if (auto result = routeEvent(event); !result)
            {
                return std::unexpected{std::move(result.error())};
            }
        }

        return pending || *ready;
    }

    auto RenderWindow::wakeEventLoop() -> std::expected<void, Error>
    {
        return detail::Video::wakeEventLoop();
    }
}
