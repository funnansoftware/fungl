#pragma once

#include "InstrumentPanel.h"

namespace panel
{
    class PanelInput
    {
    public:
        [[nodiscard]] auto mouse(InstrumentPanel& instruments, const fungl::EventMouse& event, fungl::Size size) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto touch(InstrumentPanel& instruments, const fungl::EventTouch& event, fungl::Size size) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto keyboard(InstrumentPanel& instruments, const fungl::EventKeyboard& event, fungl::Size size)
            -> std::expected<void, fungl::Error>;
        auto window(InstrumentPanel& instruments, fungl::EventWindow::Type change) -> void;

    private:
        using Finger = std::pair<std::uint64_t, std::uint64_t>;
        using Pointer = std::variant<std::uint32_t, Finger>;
        using KeyPress = std::pair<std::uint32_t, fungl::EventKeyboard::Key>;
        [[nodiscard]] auto route(InstrumentPanel& instruments, const Pointer& source, fungl::EventTouch::Type phase, fungl::Point point,
                                 fungl::Size size) -> std::expected<void, fungl::Error>;
        auto cancel(InstrumentPanel& instruments) -> void;

        std::optional<Pointer> owner_;
        std::optional<KeyPress> activation_;
    };
}
