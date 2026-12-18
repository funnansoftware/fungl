export module fungl:window;
import :events;
import :overloaded;
import :createwindow;

export namespace fungl
{
    class Window
    {
    public:
        Window() : impl_{CreateWindow()}
        {
        }

        ~Window() = default;

        [[nodiscard]] auto isOpen() const -> bool
        {
            return impl_->isOpen();
        }

        auto close() -> void
        {
            impl_->close();
        }

        auto processEvents() -> void
        {
            auto events = impl_->takeEvents();

            for (auto& e : events)
            {
                std::visit(Overloaded{[this](const EventWindow& ev) { handlerEventWindow_(ev); }}, e);
            }
        }

        auto sendEvent(const Event& e) -> void
        {
            impl_->sendEvent(e);
        }

        auto handleEvent(auto&& f) -> void
        {
            handlerEventWindow_ = std::forward<decltype(f)>(f);
        }

    private:
        std::move_only_function<void(EventWindow)> handlerEventWindow_;
        std::unique_ptr<WindowImpl> impl_;
    };
}