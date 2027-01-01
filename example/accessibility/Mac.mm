#import <AppKit/AppKit.h>

#include <span>

#include "Platform.h"

// A transparent sibling of the renderer handles accessibility only. SDL keeps
// handling the original mouse and keyboard events on its own window.
@class FunglElement;

@interface FunglAccessibilityView : NSView
@property(nonatomic) void* owner;
@property(nonatomic) accessibility::Request request;
@property(nonatomic, strong) NSDictionary<NSNumber*, FunglElement*>* elements;
@property(nonatomic, weak) FunglElement* focused;
@end

@interface FunglElement : NSAccessibilityElement
@property(nonatomic, weak) FunglAccessibilityView* host;
@property(nonatomic) unsigned target;
@property(nonatomic) NSRect box;
@property(nonatomic) BOOL interactive;
@end

static auto HitTest(id<NSAccessibility> parent, NSPoint point) -> id
{
    for (FunglElement* item in [parent.accessibilityChildren reverseObjectEnumerator])
    {
        if (NSPointInRect(point, item.accessibilityFrame))
        {
            return HitTest(item, point);
        }
    }

    return parent;
}

@implementation FunglAccessibilityView

- (BOOL)isFlipped
{
    return YES;
}

// Let AppKit hit this view during VoiceOver pointer exploration. Ordinary
// events continue up the responder chain to SDL's content view.
- (BOOL)acceptsFirstMouse:(NSEvent*)event
{
    return [self.superview acceptsFirstMouse:event];
}

- (void)rightMouseDown:(NSEvent*)event
{
    [self.nextResponder rightMouseDown:event];
}

- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (id)accessibilityFocusedUIElement
{
    return self.focused ? self.focused : [super accessibilityFocusedUIElement];
}

- (id)accessibilityHitTest:(NSPoint)point
{
    return HitTest(self, point);
}

@end

@implementation FunglElement

- (NSRect)accessibilityFrame
{
    // Convert at query time so moving the window never leaves stale coordinates.
    return self.host ? NSAccessibilityFrameInView(self.host, self.box) : NSZeroRect;
}

- (BOOL)isAccessibilityFocused
{
    return self.host.focused == self;
}

- (BOOL)isAccessibilitySelectorAllowed:(SEL)selector
{
    if (selector == @selector(accessibilityPerformPress) || selector == @selector(setAccessibilityFocused:))
    {
        return self.host.request && self.interactive && self.accessibilityEnabled;
    }

    return [super isAccessibilitySelectorAllowed:selector];
}

- (void)setAccessibilityFocused:(BOOL)focused
{
    if (focused && !self.accessibilityFocused && [self isAccessibilitySelectorAllowed:_cmd])
    {
        self.host.request(self.host.owner, self.target, false);
    }
}

- (BOOL)accessibilityPerformPress
{
    if (![self isAccessibilitySelectorAllowed:_cmd])
    {
        return NO;
    }

    self.host.request(self.host.owner, self.target, true);
    return YES;
}

- (id)accessibilityHitTest:(NSPoint)point
{
    return HitTest(self, point);
}

@end

namespace accessibility
{
    auto Create(void* window, void* owner, Request request) -> void*
    {
        @autoreleasepool
        {
            NSView* content = ((__bridge NSWindow*)window).contentView;

            if (!content)
            {
                return nullptr;
            }

            auto* view = [[FunglAccessibilityView alloc] initWithFrame:content.bounds];
            view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            view.allowedTouchTypes = content.allowedTouchTypes;
            view.accessibilityElement = YES;
            view.accessibilityRole = NSAccessibilityGroupRole;
            view.owner = owner;
            view.request = request;
            [content addSubview:view];
            return (__bridge_retained void*)view;
        }
    }

    auto Destroy(void* platform) -> void
    {
        @autoreleasepool
        {
            auto* view = (__bridge_transfer FunglAccessibilityView*)platform;
            view.request = nullptr;
            [view removeFromSuperview];
        }
    }

    auto Publish(void* platform, const Node* nodes, unsigned count, float width, float height) -> void
    {
        @autoreleasepool
        {
            auto* view = (__bridge FunglAccessibilityView*)platform;

            if (!view.window || width <= 0 || height <= 0)
            {
                return;
            }

            const auto x = NSWidth(view.bounds) / width;
            const auto y = NSHeight(view.bounds) / height;
            // Same order as ui::Role. A toggle has a name, a Boolean value and a press action.
            const NSAccessibilityRole roles[] = {NSAccessibilityStaticTextRole, NSAccessibilityButtonRole,     NSAccessibilityCheckBoxRole,
                                                 NSAccessibilityGroupRole,      NSAccessibilityRadioGroupRole, NSAccessibilityRadioButtonRole};
            constexpr unsigned disabled = 1, focused = 2, checkable = 4, checked = 8;
            auto* elements = [NSMutableDictionary<NSNumber*, FunglElement*> dictionaryWithCapacity:count];
            auto* children = [NSMutableDictionary<NSNumber*, NSMutableArray*> dictionary];
            auto* values = [NSMutableArray array];
            auto* names = [NSMutableArray array];
            FunglElement* focus = nil;
            bool layout = view.elements.count != count;

            for (const auto& node : std::span{nodes, count})
            {
                auto* item = view.elements[@(node.id)];
                auto* name = [NSString stringWithUTF8String:node.name];
                const NSRect box = NSMakeRect(node.left * x, node.top * y, (node.right - node.left) * x, (node.bottom - node.top) * y);
                const BOOL enabled = !(node.state & disabled);
                id value = node.state & checkable ? @((node.state & checked) != 0) : nil;

                if (!item)
                {
                    item = [[FunglElement alloc] init];
                    item.host = view;
                    item.target = node.id;
                    item.accessibilityElement = YES;
                    item.accessibilityRole = roles[node.role];
                    item.accessibilityWindow = view.window;
                    item.accessibilityTopLevelUIElement = view.window;
                    item.interactive = [item.accessibilityRole isEqual:NSAccessibilityButtonRole] || (node.state & checkable);
                    layout = true;
                }
                else
                {
                    if (![item.accessibilityLabel isEqualToString:name])
                    {
                        [names addObject:item];
                    }

                    if (value && ![value isEqual:item.accessibilityValue])
                    {
                        [values addObject:item];
                    }

                    layout |= !NSEqualRects(item.box, box) || item.accessibilityEnabled != enabled;
                }

                item.box = box;
                item.accessibilityLabel = name;
                item.accessibilityEnabled = enabled;
                item.accessibilityValue = [item.accessibilityRole isEqual:NSAccessibilityStaticTextRole] ? name : value;
                item.accessibilityParent = node.parent ? (id)elements[@(node.parent)] : view;
                elements[@(node.id)] = item;
                auto* siblings = children[@(node.parent)];

                if (!siblings)
                {
                    siblings = [NSMutableArray array];
                    children[@(node.parent)] = siblings;
                }

                [siblings addObject:item];

                if (node.state & focused)
                {
                    focus = item;
                }
            }

            for (NSNumber* key in elements)
            {
                auto* item = elements[key];
                auto* list = children[key];

                if (list != item.accessibilityChildren && ![list isEqual:item.accessibilityChildren])
                {
                    item.accessibilityChildren = list;
                    layout = true;
                }
            }

            // Publish a consistent tree before notifying the reader. Its next
            // request can arrive synchronously, even for a removed element.
            auto* previous = view.elements;
            const bool changed = view.focused != focus;
            view.elements = elements;
            view.focused = focus;
            NSArray* roots = children[@0] ? children[@0] : @[];

            if (![roots isEqual:view.accessibilityChildren])
            {
                view.accessibilityChildren = roots;
                layout = true;
            }

            for (NSNumber* key in previous)
            {
                if (!elements[key])
                {
                    auto* removed = previous[key];
                    removed.host = nil;
                    removed.accessibilityParent = nil;
                    NSAccessibilityPostNotification(removed, NSAccessibilityUIElementDestroyedNotification);
                }
            }

            if (layout)
            {
                NSAccessibilityPostNotification(view, NSAccessibilityLayoutChangedNotification);
            }

            for (id item in names)
            {
                NSAccessibilityPostNotification(item, NSAccessibilityTitleChangedNotification);
            }

            for (id item in values)
            {
                NSAccessibilityPostNotification(item, NSAccessibilityValueChangedNotification);
            }

            if (changed)
            {
                if (focus)
                {
                    [view.window makeFirstResponder:view];
                }

                NSAccessibilityPostNotification(focus ? (id)focus : view, NSAccessibilityFocusedUIElementChangedNotification);
            }
        }
    }

    auto Announce(void* platform, const char* message) -> void
    {
        @autoreleasepool
        {
            auto* view = (__bridge FunglAccessibilityView*)platform;

            if (view.window)
            {
                NSAccessibilityPostNotificationWithUserInfo(
                    view.window, NSAccessibilityAnnouncementRequestedNotification, @{
                        NSAccessibilityAnnouncementKey : [NSString stringWithUTF8String:message],
                        NSAccessibilityPriorityKey : @(NSAccessibilityPriorityHigh)
                    });
            }
        }
    }

    auto Leave(void*, bool) -> void
    {
        // Standalone windows wrap Tab traversal.
    }
}
