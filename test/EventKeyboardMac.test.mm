#import <AppKit/AppKit.h>
#include <SDL3/SDL.h>
#include <memory>
#include <vector>

#include "Test.h"

namespace
{
    // Exercise the Cocoa backend. Pushing an SDL event directly would bypass
    // the conversion that can turn a held key into a second launch command.
    auto PostSpace(NSWindow* window, bool down, bool repeat = false) -> void
    {
        constexpr unsigned short space = 49;
        auto* event = [NSEvent keyEventWithType:down ? NSEventTypeKeyDown : NSEventTypeKeyUp
                                       location:NSZeroPoint
                                  modifierFlags:0
                                      timestamp:NSProcessInfo.processInfo.systemUptime
                                   windowNumber:window.windowNumber
                                        context:nil
                                     characters:@" "
                    charactersIgnoringModifiers:@" "
                                      isARepeat:repeat
                                        keyCode:space];
        [NSApp postEvent:event atStart:NO];
    }

    auto SpaceRepeats() -> std::vector<bool>
    {
        std::vector<bool> repeats;
        SDL_Event event{};

        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_SPACE)
            {
                repeats.push_back(event.key.repeat);
            }
        }

        return repeats;
    }

    class CocoaKeyboard : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_VIDEO)) << SDL_GetError();
        }

        auto TearDown() -> void override
        {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
    };
}

GPU_TEST_F(CocoaKeyboard, RepeatAfterFocusLossCannotStartANewPress)
{
    @autoreleasepool
    {
        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{SDL_CreateWindow("Keyboard focus", 320, 200, 0), SDL_DestroyWindow};
        ASSERT_TRUE(window) << SDL_GetError();
        const auto properties = SDL_GetWindowProperties(window.get());
        auto* host = (__bridge NSWindow*)SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
        ASSERT_NE(host, nil);
        [host becomeKeyWindow];
        SDL_PumpEvents();
        ASSERT_EQ(SDL_GetKeyboardFocus(), window.get());
        PostSpace(host, true);
        PostSpace(host, true, true);
        EXPECT_EQ(SpaceRepeats(), (std::vector<bool>{false, true}));

        [host resignKeyWindow];
        SDL_PumpEvents();
        ASSERT_FALSE(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE]);
        [host becomeKeyWindow];
        SDL_PumpEvents();
        ASSERT_EQ(SDL_GetKeyboardFocus(), window.get());
        PostSpace(host, true, true);
        EXPECT_TRUE(SpaceRepeats().empty());
        PostSpace(host, false);
        PostSpace(host, true);
        PostSpace(host, false);
        EXPECT_EQ(SpaceRepeats(), std::vector<bool>{false});
    }
}
