#import <AppKit/AppKit.h>

#include "../src/CocoaTextInput.h"
#include "Test.h"

namespace
{
    [[nodiscard]] auto Panel(NSRect frame) -> NSPanel*
    {
        NSPanel* const panel = [[NSPanel alloc] initWithContentRect:frame
                                                          styleMask:NSWindowStyleMaskFullSizeContentView
                                                            backing:NSBackingStoreBuffered
                                                              defer:NO];
        panel.releasedWhenClosed = NO;
        panel.opaque = NO;
        panel.level = kCGDockWindowLevel;
        [panel orderFront:nil];
        return panel;
    }
}

GPU_TEST(CocoaTextInput, MovesOnlyAnUnambiguousStaleCandidatePanel)
{
    @autoreleasepool
    {
        [NSApplication sharedApplication];
        const auto screen = NSScreen.mainScreen.visibleFrame;
        const auto requested = NSMakeRect(NSMidX(screen), NSMidY(screen), 124, 140);
        NSPanel* const candidates = Panel(requested);
        NSPanel* const other = Panel(requested);

        // A screen midpoint can fall between pixels. Anchor the caret to the
        // frame AppKit actually placed, with both panels beside the same caret.
        const auto original = candidates.frame;
        ASSERT_TRUE(NSEqualRects(other.frame, original));
        const auto caret = NSMakeRect(NSMinX(original) - 2, NSMaxY(original) + 7, 1, 22);
        const auto zoomed = NSOffsetRect(caret, -95, 27);
        const auto expected = NSOffsetRect(original, -95, 27);
        fungl::detail::CocoaTextInput input;

        // Two plausible matches, then a named application panel and an IME panel.
        input.place(caret, false, screen);
        input.place(zoomed, true, screen);
        EXPECT_TRUE(NSEqualRects(candidates.frame, original));
        EXPECT_TRUE(NSEqualRects(other.frame, original));
        other.identifier = @"Inspector";
        input.place(caret, false, screen);
        input.place(NSOffsetRect(caret, -3, 1), true, screen);
        input.place(NSOffsetRect(zoomed, 3, 0), true, screen);
        input.place(NSOffsetRect(zoomed, 3, 0), false, screen);
        input.place(zoomed, true, screen);
        EXPECT_TRUE(NSEqualRects(candidates.frame, expected));
        EXPECT_TRUE(NSEqualRects(other.frame, original));

        // AppKit already followed a small movement. Never apply it twice.
        [candidates setFrameOrigin:NSOffsetRect(expected, 3, 0).origin];
        input.place(NSOffsetRect(zoomed, 3, 0), true, screen);
        EXPECT_TRUE(NSEqualRects(candidates.frame, NSOffsetRect(expected, 3, 0)));
        [candidates setFrameOrigin:expected.origin];
        input.place(zoomed, true, screen);
        EXPECT_TRUE(NSEqualRects(candidates.frame, expected));
        input.place(NSOffsetRect(zoomed, NSWidth(screen), 0), true, screen);
        EXPECT_TRUE(NSEqualRects(candidates.frame, expected));
        input.place(zoomed, false, screen);
        input.place(caret, true, screen);
        EXPECT_TRUE(NSEqualRects(candidates.frame, original));
        input.update(nullptr);
        input.place(zoomed, true, screen);
        EXPECT_TRUE(NSEqualRects(candidates.frame, original));
        [other close];
        [candidates close];
    }
}
