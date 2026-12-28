#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

#include "Input.h"

#ifdef __EMSCRIPTEN__
// clang-format off
EM_JS(char*, NextPaste, (), {
    const pastes = Module['pastes'];
    return pastes.length ? stringToNewUTF8(pastes.shift()) : 0;
});
// clang-format on
#endif

auto Input::start(fungl::Window& window, Redraw redraw) -> std::expected<void, fungl::Error>
{
    if (auto started = window.setTextInput(true); !started)
    {
        return started;
    }

    window.handleEvent(
        [this](const fungl::EventText& event)
        {
            drainPastes();
            text(event);
        },
        [this](const fungl::EventKeyboard& event)
        {
            drainPastes();
            key(event);
        },
        [this](const fungl::EventMouse& event)
        {
            drainPastes();
            mouse(event);
        },
        [this, &window, redraw = std::move(redraw)](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                return redraw();
            }

            drainPastes();
            focus(window, event);
            return {};
        });

    return {};
}

// A DOM paste can fall between any two events, or be the last input this frame.
auto Input::drainPastes() -> void
{
#ifdef __EMSCRIPTEN__
    while (auto* bytes = NextPaste())
    {
        const std::unique_ptr<char, decltype(&std::free)> pasted{bytes, std::free};
        actions_.emplace_back(Paste{.text = pasted.get()});
    }
#endif
}

auto Input::text(const fungl::EventText& event) -> void
{
    actions_.emplace_back(event.text);
}

auto Input::key(const fungl::EventKeyboard& event) -> void
{
    if (event.type == fungl::EventKeyboard::Type::Pressed)
    {
        actions_.emplace_back(event);
    }
}

auto Input::mouse(const fungl::EventMouse& event) -> void
{
    using Mouse = fungl::EventMouse;
    const bool left = event.button == Mouse::Button::Left;

    if (event.type == Mouse::Type::WheelScrolled || (event.type == Mouse::Type::Moved && dragging_))
    {
        actions_.emplace_back(event);
    }
    else if (event.type == Mouse::Type::ButtonPressed && left)
    {
        dragging_ = true;
        actions_.emplace_back(event);
    }
    else if (event.type == Mouse::Type::ButtonReleased && left)
    {
        dragging_ = false;
        actions_.emplace_back(Release{});
    }
}

auto Input::focus(fungl::Window& window, const fungl::EventWindow& event) -> void
{
    if (event.type == fungl::EventWindow::Type::Closed)
    {
        window.close();
    }
    else if (event.type == fungl::EventWindow::Type::LostFocus)
    {
        dragging_ = false;
        actions_.emplace_back(Release{});
    }
}

auto Input::take([[maybe_unused]] const fungl::Window& window) -> std::vector<Action>
{
    drainPastes();
    auto actions = std::exchange(actions_, {});
#ifndef __EMSCRIPTEN__
    using enum fungl::EventKeyboard::Modifiers;

    // Read the clipboard once per paste, outside event dispatch. AltGr can also set Ctrl.
    for (auto& action : actions)
    {
        const auto* pressed = std::get_if<fungl::EventKeyboard>(&action);

        if (pressed != nullptr && pressed->character == U'v' && pressed->modifiers.test({Control, Super}, fungl::FlagMatch::Any)
            && !pressed->modifiers.test({Alt, AltGr}, fungl::FlagMatch::Any))
        {
            action = Paste{.text = window.getClipboardText().value_or("")};
        }
    }
#endif
    return actions;
}
