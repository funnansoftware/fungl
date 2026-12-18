export module fungl:windowimpl;

import :events;

export namespace fungl
{
    class WindowImpl
    {
    public:
        virtual ~WindowImpl() = default;
        [[nodiscard]] virtual auto isOpen() const -> bool = 0;
        virtual auto close() -> void = 0;
        virtual auto takeEvents() -> std::vector<Event> = 0;
        virtual auto sendEvent(const Event& e) -> void = 0;
    };
}