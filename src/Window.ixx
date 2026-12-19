export module fungl:window;

import std;
import :events;
import :graphics;

export namespace fungl
{
    class Window
    {
    public:
        Window();
        ~Window();

        [[nodiscard]] auto isOpen() const -> bool;
        auto close() -> void;
        [[nodiscard]] auto getSize() const -> Size;

        auto processEvents() -> void;
        auto sendEvent(const Event& e) -> void;

        auto handleEvent(auto&& f) -> void
        {
            handlerEventWindow_ = std::forward<decltype(f)>(f);
        }

        auto clear(Color color = {}) -> void;
        auto draw(const Triangle& triangle) -> void;
        auto display() -> void;

    private:
        struct Surface;
        std::unique_ptr<Surface> surface_;
        std::move_only_function<void(EventWindow)> handlerEventWindow_;
        std::vector<Event> events_;
        Color clearColor_;
        std::vector<Triangle> triangles_;
    };
}
