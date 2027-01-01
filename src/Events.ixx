export module fungl:events;

import std;

export import :event_drop;
export import :event_gamepad;
export import :event_keyboard;
export import :event_mouse;
export import :event_text;
export import :event_text_editing;
export import :event_touch;
export import :event_window;

export namespace fungl
{
    using Event = std::variant<EventWindow, EventMouse, EventKeyboard, EventGamepad, EventTouch, EventText, EventTextEditing, EventDrop>;
}

namespace fungl::detail
{
    [[nodiscard]] extern constexpr auto IsCloseRequest(const Event& event) noexcept -> bool
    {
        const auto* window = std::get_if<EventWindow>(&event);
        return window != nullptr && window->type == EventWindow::Type::Closed;
    }
}
