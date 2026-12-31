#pragma once

#include "InstrumentPanel.h"

namespace panel
{
    class PanelInput
    {
    public:
        auto mouse(InstrumentPanel& instruments, const fungl::EventMouse& event, fungl::Size size) -> void;
        auto touch(InstrumentPanel& instruments, const fungl::EventTouch& event, fungl::Size size) -> void;
        auto keyboard(InstrumentPanel& instruments, const fungl::EventKeyboard& event) -> void;
        auto window(InstrumentPanel& instruments, fungl::EventWindow::Type change) -> void;

    private:
        using Finger = std::pair<std::uint64_t, std::uint64_t>;
        using Pointer = std::variant<std::uint32_t, Finger>;
        auto route(InstrumentPanel& instruments, const Pointer& source, fungl::EventTouch::Type phase, fungl::Point point, fungl::Size size) -> void;
        auto cancel(InstrumentPanel& instruments) -> void;

        std::optional<Pointer> owner_;
    };
}
