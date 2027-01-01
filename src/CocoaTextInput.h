#pragma once

#include <CoreGraphics/CGGeometry.h>
#include <SDL3/SDL_video.h>

namespace fungl::detail
{
    class CocoaTextInput
    {
    public:
        auto update(SDL_Window* window) -> void;
        auto place(CGRect caret, bool movingComposition, CGRect visibleFrame) -> void;

    private:
        CGPoint contentOrigin_{};
        CGRect caret_{};
        CGRect placedPanel_{};
    };
}
