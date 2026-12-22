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

namespace
{
    // A DOM paste can fall between any two SDL events, or be the last input this frame.
    auto DrainPastes(std::vector<Input::Action>& actions) -> void
    {
        while (auto* bytes = NextPaste())
        {
            const std::unique_ptr<char, decltype(&std::free)> text{bytes, std::free};
            actions.emplace_back(Input::Paste{.text = text.get()});
        }
    }
}
#endif

auto Input::start() -> std::expected<void, fungl::Error>
{
    if (window_ != 0)
    {
        return {};
    }

    // The example owns a single window, which may not have keyboard focus yet.
    int count{};
    const std::unique_ptr<SDL_Window*, decltype(&SDL_free)> windows{SDL_GetWindows(&count), SDL_free};
    constexpr auto code = fungl::ErrorCode::WindowOperationFailed;

    if (!windows || count != 1)
    {
        return std::unexpected{fungl::Error{.code = code, .message = "Text Editor needs one SDL window"}};
    }

    const auto id = SDL_GetWindowID(*windows);

    if (id == 0 || !SDL_StartTextInput(*windows))
    {
        return std::unexpected{fungl::Error{.code = code, .message = SDL_GetError()}};
    }

    if (!SDL_AddEventWatch(watch, this))
    {
        fungl::Error error{.code = code, .message = SDL_GetError()};
        SDL_StopTextInput(*windows);
        return std::unexpected{std::move(error)};
    }

    window_ = id;
    return {};
}

Input::~Input()
{
    // Closing the window during processEvents can already have shut down SDL.
    if (window_ != 0 && SDL_WasInit(SDL_INIT_EVENTS) != 0)
    {
        SDL_RemoveEventWatch(watch, this);

        if (auto* window = SDL_GetWindowFromID(window_))
        {
            SDL_StopTextInput(window);
        }
    }
}

auto SDLCALL Input::watch(void* userdata, SDL_Event* event) noexcept -> bool
{
    if (!SDL_IsMainThread())
    {
        return true;
    }

    auto& input = *static_cast<Input*>(userdata);

    try
    {
#ifdef __EMSCRIPTEN__
        DrainPastes(input.actions_);
#endif
        if (event->type == SDL_EVENT_TEXT_INPUT && event->text.windowID == input.window_)
        {
            // SDL owns these bytes only for the duration of the event.
            input.actions_.emplace_back(event->text.text);
        }
        else if (event->type == SDL_EVENT_KEY_DOWN && event->key.windowID == input.window_)
        {
            input.actions_.emplace_back(event->key);
        }
        else if (event->type == SDL_EVENT_MOUSE_WHEEL && event->wheel.windowID == input.window_)
        {
            input.actions_.emplace_back(event->wheel);
        }
        else if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.windowID == input.window_ && event->button.button == SDL_BUTTON_LEFT)
        {
            input.actions_.emplace_back(event->button);
        }
        else if (event->type == SDL_EVENT_MOUSE_MOTION && event->motion.windowID == input.window_ && (event->motion.state & SDL_BUTTON_LMASK) != 0)
        {
            input.actions_.emplace_back(event->motion);
        }
        else if ((event->type == SDL_EVENT_MOUSE_BUTTON_UP && event->button.windowID == input.window_ && event->button.button == SDL_BUTTON_LEFT)
                 || (event->type == SDL_EVENT_WINDOW_FOCUS_LOST && event->window.windowID == input.window_))
        {
            input.actions_.emplace_back(Release{});
        }
    }
    catch (...)
    {
        input.failure_ = std::current_exception();
    }

    return true;
}

auto Input::take() -> std::vector<Action>
{
    if (failure_)
    {
        std::rethrow_exception(failure_);
    }

#ifdef __EMSCRIPTEN__
    DrainPastes(actions_);
#endif
    auto actions = std::exchange(actions_, {});
#ifndef __EMSCRIPTEN__
    // Read the clipboard outside the SDL callback. AltGr can also set Ctrl.
    for (auto& action : actions)
    {
        const auto* key = std::get_if<SDL_KeyboardEvent>(&action);

        if (key != nullptr && key->key == SDLK_V && (key->mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0
            && (key->mod & (SDL_KMOD_ALT | SDL_KMOD_MODE)) == 0)
        {
            const std::unique_ptr<char, decltype(&SDL_free)> text{SDL_GetClipboardText(), SDL_free};
            action = Paste{.text = text ? text.get() : ""};
        }
    }
#endif
    return actions;
}
