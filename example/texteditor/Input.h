#ifndef FUNGL_EXAMPLE_TEXTEDITOR_INPUT_H
#define FUNGL_EXAMPLE_TEXTEDITOR_INPUT_H

#include <SDL3/SDL.h>

import std;
import fungl;

// Keep committed text and editing commands in their original event order.
class Input
{
public:
    struct Paste
    {
        std::string text;
    };

    struct Release
    {
    };

    using Action = std::variant<std::string, SDL_KeyboardEvent, SDL_MouseWheelEvent, SDL_MouseButtonEvent, SDL_MouseMotionEvent, Release, Paste>;

    Input() = default;
    ~Input();
    Input(const Input&) = delete;
    Input(Input&&) = delete;
    auto operator=(const Input&) -> Input& = delete;
    auto operator=(Input&&) -> Input& = delete;

    [[nodiscard]] auto start() -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto take() -> std::vector<Action>;

private:
    static auto SDLCALL watch(void* userdata, SDL_Event* event) noexcept -> bool;

    SDL_WindowID window_{};
    std::vector<Action> actions_;
    std::exception_ptr failure_;
};

#endif
