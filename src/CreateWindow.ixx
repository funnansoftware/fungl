export module fungl:createwindow;
export import :windowimpl;
import std;

#ifdef _WIN32
export import :windowwin32;
#elif __linux
export import :windowx11;
#endif

export namespace fungl
{
    auto CreateWindow() -> std::unique_ptr<WindowImpl>
    {
#ifdef _WIN32
        return std::make_unique<WindowWin32>();
#elif __linux
        return std::make_unique<WindowX11>();
#endif
    }
}