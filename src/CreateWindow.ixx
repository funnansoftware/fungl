export module fungl:createwindow;

import std;
import :windowimpl;
import :windowwin32;

export namespace fungl
{
    auto CreateWindow() -> std::unique_ptr<WindowImpl>
    {
        return std::make_unique<WindowWin32>();
    }
}