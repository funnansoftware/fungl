module;

#include <X11/Xlib.h>

export module fungl:windowx11;

import :events;
import :overloaded;
import :windowimpl;

export namespace fungl
{
    class WindowX11 : public WindowImpl
    {
    public:
        WindowX11()
        {
            display_ = XOpenDisplay(nullptr);

            if (display_ == nullptr)
            {
                isOpen_ = false;
                return;
            }

            screen_ = DefaultScreen(display_);
            root_ = RootWindow(display_, screen_);

            handle_ = XCreateSimpleWindow(display_, root_, x_, y_, width_, height_, 1,
                                          BlackPixel(display_, screen_), WhitePixel(display_, screen_));
            isOpen_ = handle_ != 0;

            XStoreName(display_, handle_, "X11 Window");
            XSelectInput(display_, handle_, ExposureMask | KeyPressMask);
            
            Atom wm_delete = XInternAtom(display_, "WM_DELETE_WINDOW", False);
            XSetWMProtocols(display_, handle_, &wm_delete, 1);

            XMapWindow(display_, handle_);
        }

        ~WindowX11() override
        {
            if (display_ != nullptr)
            {
                XDestroyWindow(display_, handle_);
                XCloseDisplay(display_);
            }
        }

        [[nodiscard]] auto isOpen() const -> bool override
        {
            return isOpen_;
        }

        auto close() -> void override
        {
            isOpen_ = false;
        }

        [[nodiscard]] auto takeEvents() -> std::vector<Event> override
        {
            XEvent event{};
            while (XPending(display_))
            {
                XNextEvent(display_, &event);

                switch(event.type)
                {
                    case ClientMessage:
                        if (static_cast<Atom>(event.xclient.data.l[0]) == XInternAtom(display_, "WM_DELETE_WINDOW", False))
                        {
                            fungl::EventWindow e;
                            e.type = fungl::EventWindow::Type::Closed;
                            sendEvent(e);
                        }
                        break;
                    case KeyPress:
                        // Handle key press events if needed
                        break;
                    case Expose:
                        // Handle expose events if needed
                        break;
                }
            }

            return std::move(events_);
        }

        auto sendEvent(const Event& e) -> void override
        {
            events_.emplace_back(e);
        }

    private:
        std::vector<Event> events_;

        Display* display_{};
        int screen_{};
        Window root_{};
        Window handle_{};

        int x_{80};
        int y_{80};
        int width_{1280};
        int height_{720};

        bool isOpen_{};
    };
}
