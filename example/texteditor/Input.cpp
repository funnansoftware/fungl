#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#include <emscripten/em_macros.h>
#endif

#include "Input.h"

#include "Document.h"
#include "View.h"

#ifdef __EMSCRIPTEN__
// A DOM paste may be the only event while SDL is waiting indefinitely.
extern "C" EMSCRIPTEN_KEEPALIVE auto WakeForPaste() noexcept -> bool
{
    try
    {
        return fungl::Window::wakeEventLoop().has_value();
    }
    catch (...)
    {
        return false;
    }
}

// clang-format off
EM_JS(char*, NextPaste, (), {
    const pastes = Module['pastes'];
    return pastes.length ? stringToNewUTF8(pastes.shift()) : 0;
});
// clang-format on
#endif

namespace
{
    constexpr float WheelLines = 3;

    [[nodiscard]] auto Key(Document& document, View& view, const fungl::EventKeyboard& key, std::string_view paste) -> std::string_view
    {
        using Keys = fungl::EventKeyboard::Key;
        using enum fungl::EventKeyboard::Modifiers;
        const auto [row, column] = document.caret();
        const bool shortcut = key.modifiers.test({Control, Super}, fungl::FlagMatch::Any);
        constexpr auto end = std::string_view::npos;

        switch (key.key)
        {
            case Keys::Backspace:
                document.backspace();
                return "Backspace";
            case Keys::Delete:
                document.erase();
                return "Delete";
            case Keys::Enter:
            case Keys::NumpadEnter:
                document.insert("\n");
                return "New line";
            case Keys::Tab:
                document.insert("\t");
                return "Tab";
            case Keys::F2:
                if (key.repeat)
                {
                    return {};
                }

                document.insert(paste);
                return "Paste 1k";
            case Keys::Left:
                document.left();
                break;
            case Keys::Right:
                document.right();
                break;
            case Keys::Up:
                document.moveTo({.row = row == 0 ? 0 : row - 1, .column = column});
                break;
            case Keys::Down:
                document.moveTo({.row = row + 1, .column = column});
                break;
            case Keys::PageUp:
            case Keys::PageDown:
                view.movePage(document, key.key == Keys::PageDown);
                break;
            case Keys::Home:
                document.moveTo({.row = shortcut ? 0 : row, .column = 0});
                break;
            case Keys::End:
                document.moveTo({.row = shortcut ? end : row, .column = end});
                break;
            default:
                return {};
        }

        return "Move";
    }

    // The input adapter passes on wheel motion, left presses and drags.
    [[nodiscard]] auto Mouse(Document& document, View& view, const fungl::EventMouse& mouse) -> std::string_view
    {
        if (mouse.type == fungl::EventMouse::Type::WheelScrolled)
        {
            // Positive wheel motion is up, toward the first line.
            view.scroll(document, -mouse.delta.y * WheelLines);
            return "Scroll";
        }

        if (view.composing())
        {
            return {};
        }

        if (mouse.type == fungl::EventMouse::Type::ButtonPressed)
        {
            view.press(document, mouse.position);
            return "Click";
        }

        return view.drag(document, mouse.position.y) ? "Scroll" : "";
    }

    auto WindowEvent(const Document& document, View& view, const fungl::EventWindow& event) -> void
    {
        using Type = fungl::EventWindow::Type;

        if (event.type == Type::LostFocus)
        {
            view.release();

            if (view.composing())
            {
                view.compose(document, {});
            }

            view.focus(false);
        }
        else if (event.type == Type::Focused)
        {
            view.focus(true);
        }
        else if (event.type == Type::ScaleChanged)
        {
            view.invalidateTextInputArea();
        }
    }

    [[nodiscard]] auto Apply(Document& document, View& view, const Input::Action& action, std::string_view paste) -> std::string_view
    {
        if (const auto* editing = std::get_if<fungl::EventTextEditing>(&action))
        {
            view.compose(document, *editing);
            return "Compose";
        }

        if (const auto* event = std::get_if<fungl::EventWindow>(&action))
        {
            WindowEvent(document, view, *event);
            return {};
        }

        if (const auto* mouse = std::get_if<fungl::EventMouse>(&action))
        {
            return Mouse(document, view, *mouse);
        }

        if (std::holds_alternative<Input::Release>(action))
        {
            view.release();
            return {};
        }

        std::string_view operation;

        if (const auto* typed = std::get_if<std::string>(&action))
        {
            if (view.composing())
            {
                view.compose(document, {});
            }

            document.insert(*typed);
            operation = "Type";
        }
        else if (view.composing())
        {
            // The input method owns navigation, deletion and candidate acceptance.
            return {};
        }
        else if (const auto* key = std::get_if<fungl::EventKeyboard>(&action))
        {
            operation = Key(document, view, *key, paste);
        }
        else if (const auto* clipboard = std::get_if<Input::Paste>(&action))
        {
            document.insert(clipboard->text);
            operation = "Paste";
        }

        if (!std::empty(operation))
        {
            view.reveal(document);
        }

        return operation;
    }
}

auto Input::start(fungl::Window& window, Redraw redraw) -> std::expected<void, fungl::Error>
{
    if (auto started = window.setTextInput(true); !started)
    {
        return started;
    }

    window.handleEvent(
        [this](fungl::EventText event)
        {
            drainPastes();
            actions_.emplace_back(std::move(event.text));
        },
        [this](fungl::EventTextEditing event)
        {
            drainPastes();
            actions_.emplace_back(std::move(event));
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
    using Type = fungl::EventWindow::Type;

    if (event.type == Type::Closed)
    {
        window.close();
    }
    else if (event.type == Type::LostFocus || event.type == Type::Focused || event.type == Type::ScaleChanged)
    {
        if (event.type == Type::LostFocus)
        {
            dragging_ = false;
        }

        actions_.emplace_back(event);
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

// Report the last action that edited the document or moved the view.
auto Input::apply(Document& document, View& view, std::span<const Input::Action> actions, std::string_view paste) -> std::string_view
{
    std::string_view operation;

    for (const auto& action : actions)
    {
        const auto name = Apply(document, view, action, paste);

        if (!std::empty(name))
        {
            operation = name;
        }
    }

    return operation;
}
