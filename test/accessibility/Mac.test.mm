#import <AppKit/AppKit.h>

#include <memory>
#include <utility>
#include <vector>

#include "../../example/accessibility/Platform.h"
#include "Test.h"

GPU_TEST(MacAccessibility, MirrorsControlsAndRejectsStaleRequests)
{
    @autoreleasepool
    {
        [NSApplication sharedApplication];
        auto* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(20, 40, 320, 200)
                                                   styleMask:NSWindowStyleMaskTitled
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
        using Requests = std::vector<std::pair<unsigned, bool>>;
        Requests requests;
        auto request = [](void* owner, unsigned target, bool activate) { static_cast<Requests*>(owner)->emplace_back(target, activate); };
        std::unique_ptr<void, decltype(&accessibility::Destroy)> bridge{accessibility::Create((__bridge void*)window, &requests, request),
                                                                        accessibility::Destroy};
        ASSERT_NE(bridge, nullptr);

        accessibility::Node nodes[] = {
            {1, 0, 4, 0, "Color", 0, 0, 40, 20},
            {2, 1, 5, 12, "Red", 0, 0, 20, 20},
            {3, 1, 5, 4, "Blue", 20, 0, 40, 20},
            {4, 0, 1, 1, "Undo", 40, 0, 60, 20},
        };
        accessibility::Publish(bridge.get(), nodes, 4, 160, 100);
        auto* host = window.contentView.subviews.lastObject;
        ASSERT_TRUE([window.accessibilityChildren containsObject:host]);
        ASSERT_EQ(host.accessibilityChildren.count, 2U);
        NSAccessibilityElement* colors = host.accessibilityChildren[0];
        NSAccessibilityElement* undo = host.accessibilityChildren[1];
        EXPECT_TRUE([colors.accessibilityRole isEqual:NSAccessibilityRadioGroupRole]);
        ASSERT_EQ(colors.accessibilityChildren.count, 2U);
        NSAccessibilityElement* red = colors.accessibilityChildren[0];
        NSAccessibilityElement* blue = colors.accessibilityChildren[1];
        EXPECT_TRUE([red.accessibilityRole isEqual:NSAccessibilityRadioButtonRole]);
        EXPECT_TRUE([red.accessibilityLabel isEqual:@"Red"]);
        EXPECT_TRUE([red.accessibilityValue boolValue]);
        EXPECT_FALSE([blue.accessibilityValue boolValue]);
        EXPECT_EQ(blue.accessibilityParent, colors);
        EXPECT_FALSE(undo.accessibilityEnabled);
        EXPECT_FALSE([undo accessibilityPerformPress]);
        EXPECT_FALSE([colors accessibilityPerformPress]);
        const auto expected = [window convertRectToScreen:NSMakeRect(40, 160, 40, 40)];
        EXPECT_TRUE(NSEqualRects(blue.accessibilityFrame, expected));
        EXPECT_EQ([window accessibilityHitTest:NSMakePoint(NSMidX(expected), NSMidY(expected))], blue);

        blue.accessibilityFocused = YES;
        EXPECT_TRUE([blue accessibilityPerformPress]);
        EXPECT_EQ(requests, (Requests{{3, false}, {3, true}}));
        nodes[1].state = 4;
        nodes[2].state = 14;
        accessibility::Publish(bridge.get(), nodes, 4, 160, 100);
        EXPECT_EQ(window.accessibilityFocusedUIElement, blue);
        EXPECT_TRUE(blue.accessibilityFocused);
        EXPECT_TRUE([blue.accessibilityValue boolValue]);
        EXPECT_FALSE([red.accessibilityValue boolValue]);

        accessibility::Publish(bridge.get(), nodes, 2, 160, 100);
        EXPECT_EQ(colors.accessibilityChildren.count, 1U);
        EXPECT_FALSE([blue accessibilityPerformPress]);
        EXPECT_FALSE(blue.accessibilityFocused);
        bridge.reset();
        EXPECT_FALSE([red accessibilityPerformPress]);
        EXPECT_EQ(std::size(requests), 2U);
    }
}
