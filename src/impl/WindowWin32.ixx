module;

#include <windows.h>

export module fungl:windowwin32;

import :events;
import :overloaded;
import :windowimpl;

LRESULT CALLBACK MainWndProc(HWND handle, UINT message, WPARAM wParam, LPARAM lParam);

export namespace fungl
{
    class WindowWin32 : public WindowImpl
    {
    public:
        WindowWin32()
        {
            registerWindowClass();
            createWindow();
        }

        ~WindowWin32() override
        {
            DestroyWindow(handle_);
            UnregisterClass(wcx_.lpszClassName, wcx_.hInstance);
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
            MSG msg{};
            while (PeekMessage(&msg, handle_, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }

            return std::move(events_);
        }

        auto sendEvent(const Event& e) -> void override
        {
            events_.emplace_back(e);
        }

    private:
        auto registerWindowClass() -> void
        {
            wcx_.cbSize = sizeof(wcx_);
            wcx_.style = CS_HREDRAW | CS_VREDRAW;
            wcx_.lpfnWndProc = MainWndProc;
            wcx_.cbClsExtra = 0;
            wcx_.cbWndExtra = 0;
            wcx_.hInstance = GetModuleHandle(nullptr);
            wcx_.hIcon = LoadIcon(NULL, IDI_APPLICATION);
            wcx_.hCursor = LoadCursor(NULL, IDC_ARROW);
            wcx_.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
            wcx_.lpszMenuName = "MainMenu";
            wcx_.lpszClassName = "MainWClass";

            auto image = LoadImage(GetModuleHandle(nullptr), MAKEINTRESOURCE(5), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
            wcx_.hIconSm = static_cast<HICON>(image);
            isOpen_ = RegisterClassEx(&wcx_) != 0;
        }

        auto createWindow() -> void
        {
            handle_ = CreateWindow(wcx_.lpszClassName, "Main Window", WS_OVERLAPPEDWINDOW, x_, y_, width_, height_, nullptr, nullptr,
                                   GetModuleHandle(nullptr), nullptr);
            isOpen_ &= handle_ != nullptr;

            if (isOpen_)
            {
                SetWindowLongPtr(handle_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
                ShowWindow(handle_, SW_SHOW);
            }
        }

        std::vector<Event> events_;

        WNDCLASSEX wcx_{};
        HWND handle_{};
        std::unique_ptr<WindowImpl> impl_;

        int x_{80};
        int y_{80};
        int width_{1280};
        int height_{720};

        bool isOpen_{};
    };
}

LRESULT CALLBACK MainWndProc(HWND handle, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* window = reinterpret_cast<fungl::WindowWin32*>(GetWindowLongPtr(handle, GWLP_USERDATA));

    (void)handle;

    switch (message)
    {
        case WM_CLOSE:
            fungl::EventWindow e;
            e.type = fungl::EventWindow::Type::Closed;
            window->sendEvent(e);
            break;
    }

    (void)wParam;

    return DefWindowProc(handle, message, wParam, lParam);
}