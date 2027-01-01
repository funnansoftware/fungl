#import <AppKit/AppKit.h>

#include <utility>

#include "CocoaTextInput.h"

namespace fungl::detail
{
    namespace
    {
        [[nodiscard]] auto BesideCaret(NSRect panel, NSRect caret) -> bool
        {
            // The Japanese list normally opens 2–4 points to the right and 7 below.
            constexpr CGFloat margin = 12;
            const CGFloat below = NSMinY(caret) - NSMaxY(panel);
            const CGFloat above = NSMinY(panel) - NSMaxY(caret);
            return fabs(NSMinX(panel) - NSMinX(caret)) <= margin && ((below >= 0 && below <= margin) || (above >= 0 && above <= margin));
        }
    }

    auto CocoaTextInput::place(CGRect caret, bool movingComposition, CGRect visibleFrame) -> void
    {
        if (NSEqualPoints(caret.origin, caret_.origin) && !NSIsEmptyRect(caret_))
        {
            return;
        }

        const auto previous = std::exchange(caret_, caret);
        const auto lastPanel = std::exchange(placedPanel_, CGRectZero);

        if (!movingComposition || NSIsEmptyRect(previous) || NSIsEmptyRect(caret))
        {
            return;
        }

        // AppKit has no candidate panel accessor. Limit the workaround to a single
        // matching panel in this process still anchored at the previous insertion rect.
        NSWindow* match = nil;

        // Objective-C fast enumeration initializes the loop variable.
        // NOLINTNEXTLINE(cppcoreguidelines-init-variables)
        for (NSWindow* panel in NSApp.windows)
        {
            if (![panel isKindOfClass:NSPanel.class] || !panel.visible || panel.parentWindow != nil || panel.canBecomeKeyWindow || panel.opaque
                || panel.identifier != nil || panel.level != kCGDockWindowLevel || panel.styleMask != NSWindowStyleMaskFullSizeContentView)
            {
                continue;
            }

            // Zoom animates in small steps. Keep moving a panel we just placed
            // unless AppKit has already moved it to follow the caret.
            if (BesideCaret(panel.frame, caret) && !NSEqualRects(panel.frame, lastPanel))
            {
                // Until the panel leaves one of the two positions, retain the
                // initial anchor so small steps don't accumulate an offset.
                if (BesideCaret(panel.frame, previous))
                {
                    caret_ = previous;
                }

                return;
            }

            if (BesideCaret(panel.frame, previous))
            {
                if (match != nil)
                {
                    return;
                }

                match = panel;
            }
        }

        if (match != nil)
        {
            const NSRect target = NSOffsetRect(match.frame, NSMinX(caret) - NSMinX(previous), NSMinY(caret) - NSMinY(previous));

            if (NSContainsRect(visibleFrame, target))
            {
                [match setFrameOrigin:target.origin];
                placedPanel_ = match.frame;
            }
        }
    }

    auto CocoaTextInput::update(SDL_Window* window) -> void
    {
        if (window == nullptr)
        {
            *this = {};
            return;
        }

        @autoreleasepool
        {
            auto* handle = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
            const auto owner = (__bridge NSWindow*)handle;
            const id responder = owner.firstResponder;

            if (!owner.keyWindow || ![responder conformsToProtocol:@protocol(NSTextInputClient)])
            {
                *this = {};
                return;
            }

            const id<NSTextInputClient> client = responder;
            const NSRect content = [owner contentRectForFrameRect:owner.frame];
            const auto origin = NSMakePoint(NSMinX(content), NSMaxY(content));
            const bool moved = !NSEqualPoints(std::exchange(contentOrigin_, origin), origin);
            const auto caret = [client firstRectForCharacterRange:client.selectedRange actualRange:nullptr];
            place(caret, moved && client.hasMarkedText, owner.screen.visibleFrame);
        }
    }
}
