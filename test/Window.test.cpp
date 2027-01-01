#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/CopyOnlyHandler.h"
#include "support/InputWindow.h"
#include "support/RecordCount.h"
#include "support/TestFont.h"

namespace
{
    using namespace std::chrono_literals;

    constexpr int SynchronousRedraw = 1;
    constexpr fungl::Size ScreenshotSize{.width = 321, .height = 160};

    struct ListSource
    {
        fungl::RenderList items;
        mutable int reads{};

        [[nodiscard]] auto renderList() const noexcept -> const fungl::RenderList&
        {
            ++reads;
            return items;
        }
    };

    struct ImmediateClear : ListSource
    {
        static auto draw(fungl::DrawList& list) -> void
        {
            list.clear();
        }
    };

    struct TemporarySource
    {
        [[nodiscard]] auto renderList() const -> fungl::RenderList;
    };

    static_assert(fungl::RenderListSource<ListSource>);
    static_assert(!fungl::RenderListSource<TemporarySource>);
    static_assert(fungl::Drawable<ImmediateClear> && !fungl::RenderListSource<ImmediateClear>);

    constexpr std::size_t BoxCount = 465;
    using BoxIds = std::array<fungl::RenderId, BoxCount>;

    [[nodiscard]] auto AddBoxes(fungl::RenderList& items) -> BoxIds
    {
        BoxIds boxes{};
        constexpr std::size_t columns = 32;
        constexpr float pitch = 10;
        constexpr fungl::Size boxSize{.width = 8, .height = 8};

        for (auto&& [i, id] : std::views::zip(std::views::iota(0UZ), boxes))
        {
            const auto row = i / columns;
            const fungl::Point position{.x = static_cast<float>(i % columns) * pitch, .y = static_cast<float>(row) * pitch};
            id = items.add(fungl::Rectangle{.position = position, .size = boxSize});
        }

        return boxes;
    }

    auto PresentSparseEdits(fungl::Window& window, fungl::RenderList& items, const BoxIds& boxes) -> void
    {
        // Exercise disjoint ranges, repeated edits to one page and the short final page.
        constexpr std::size_t middle = 193;
        constexpr fungl::Rectangle resized{.position = {.x = 10, .y = 60}, .size = {.width = 9, .height = 9}};
        ASSERT_TRUE(items.setTransform(boxes.front(), {.tx = 1}));
        ASSERT_TRUE(items.setTransform(boxes.front(), {.tx = 2}));
        ASSERT_TRUE(items.update(boxes[middle], resized));
        ASSERT_TRUE(items.setTransform(boxes.back(), {.ty = 1}));
        window.draw(items);
        ASSERT_TRUE(window.display());
        window.draw(items);
        ASSERT_TRUE(window.display());
    }

    auto ReorderDirtyBoxes(fungl::RenderList& items, const BoxIds& boxes) -> void
    {
        // Removing the first entry relocates the last while both have pending edits.
        ASSERT_TRUE(items.setTransform(boxes.front(), {}));
        ASSERT_TRUE(items.setTransform(boxes.back(), {.tx = 1}));
        ASSERT_TRUE(items.remove(boxes.front()));
        ASSERT_TRUE(items.moveBefore(boxes.back(), boxes[1]));
    }

    auto PresentReorderedBoxes(fungl::Window& window, fungl::RenderList& items, const BoxIds& boxes) -> void
    {
        ReorderDirtyBoxes(items, boxes);
        const auto replacement = items.add(fungl::Circle{.radius = 5});
        EXPECT_FALSE(items.contains(boxes.front()));
        window.draw(items);
        ASSERT_TRUE(items.setTransform(boxes.back(), {}));
        ASSERT_TRUE(items.setTransform(replacement, {.tx = 20, .ty = 20}));
        window.draw(items);
        items.clear();
        ASSERT_TRUE(window.display());
    }

    auto PresentLayers(fungl::Window& window, std::span<const fungl::RenderList* const> layers, fungl::RenderList& edited, fungl::RenderId id) -> void
    {
        float offset{};

        for (const auto* items : layers)
        {
            window.draw(*items);
            // A list drawn twice in one frame then has two revisions.
            ASSERT_TRUE(edited.setTransform(id, {.tx = ++offset}));
        }

        ASSERT_TRUE(window.display());
    }

    auto DisplayRepeatedly(fungl::Window& window, int calls) -> void
    {
        for (const auto call : std::views::iota(0, calls))
        {
            const auto shown = window.display();
            ASSERT_TRUE(shown) << "Call " << call << ": " << shown.error().message;
        }
    }

    auto ExpectNoScaleOrSafeArea(const fungl::Window& window) -> void
    {
        const auto density = window.pixelDensity();
        ASSERT_TRUE(density) << density.error().message;
        EXPECT_EQ(*density, 0.0F);
        const auto scale = window.displayScale();
        ASSERT_TRUE(scale) << scale.error().message;
        EXPECT_EQ(*scale, 0.0F);
        const auto area = window.safeArea();
        ASSERT_TRUE(area) << area.error().message;
        EXPECT_EQ(*area, fungl::Viewport{});
    }

    auto ExpectNoScreenshot(const fungl::Window& target) -> void
    {
        const auto result = target.capture();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidOperation);
        EXPECT_FALSE(std::empty(result.error().message));
    }

    // Put back the user's clipboard text, even when an assertion returns early.
    class ClipboardGuard
    {
    public:
        ClipboardGuard() = default;

        ~ClipboardGuard()
        {
            if (previous_)
            {
                SDL_SetClipboardText(previous_.get());
            }
        }

        ClipboardGuard(const ClipboardGuard&) = delete;
        ClipboardGuard(ClipboardGuard&&) = delete;
        auto operator=(const ClipboardGuard&) -> ClipboardGuard& = delete;
        auto operator=(ClipboardGuard&&) -> ClipboardGuard& = delete;

    private:
        std::unique_ptr<char, decltype(&SDL_free)> previous_{SDL_GetClipboardText(), SDL_free};
    };

    // Keep real input and window-system notifications from waking an idle test.
    class QuietEventQueue
    {
    public:
        QuietEventQueue()
        {
            std::ignore = SDL_GetEventFilter(&previous_, &data_);
            SDL_SetEventFilter(allowUserEvents, nullptr);
        }

        ~QuietEventQueue()
        {
            SDL_SetEventFilter(previous_, data_);
        }

        QuietEventQueue(const QuietEventQueue&) = delete;
        QuietEventQueue(QuietEventQueue&&) = delete;
        auto operator=(const QuietEventQueue&) -> QuietEventQueue& = delete;
        auto operator=(QuietEventQueue&&) -> QuietEventQueue& = delete;

    private:
        static auto SDLCALL allowUserEvents(void* /*userdata*/, SDL_Event* event) noexcept -> bool
        {
            return event->type == SDL_EVENT_POLL_SENTINEL || event->type >= SDL_EVENT_USER;
        }

        SDL_EventFilter previous_{};
        void* data_{};
    };

    class Window : public test::InputWindow
    {
    protected:
        struct UserEvent
        {
            Uint32 type{};
            Sint32 code{};
        };

        [[nodiscard]] static auto pushUserEvent(UserEvent user) -> bool
        {
            SDL_Event event{.user = {}};
            event.user.type = user.type;
            event.user.code = user.code;
            return SDL_PushEvent(&event);
        }

        static auto recordUnhandled(const fungl::NativeEvent& native, std::vector<Sint32>& received) -> void
        {
            const auto* event = native.as<SDL_Event>();
            ASSERT_NE(event, nullptr);
            EXPECT_EQ(native.as<SDL_UserEvent>(), nullptr);

            if (event->type >= SDL_EVENT_USER)
            {
                received.push_back(event->user.code);
            }

            EXPECT_NE(event->type, SDL_EVENT_WINDOW_MINIMIZED);
            EXPECT_FALSE(event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == SynchronousRedraw);
        }

        [[nodiscard]] auto pushWindowEvent(SDL_EventType type, Sint32 data1 = 0) const -> bool
        {
            SDL_Event event{};
            event.window.type = type;
            event.window.windowID = windowId();
            event.window.data1 = data1;
            return SDL_PushEvent(&event);
        }

        [[nodiscard]] static auto countUnknownEvents(int& delivered)
        {
            return [&delivered](fungl::EventWindow event)
            {
                if (event.type == fungl::EventWindow::Type::Unknown)
                {
                    ++delivered;
                }
            };
        }
    };
}

static_assert(!std::default_initializable<fungl::Window>);
static_assert(!std::is_copy_constructible_v<fungl::Window>);
static_assert(!std::is_copy_assignable_v<fungl::Window>);
static_assert(std::is_nothrow_move_constructible_v<fungl::Window>);
static_assert(std::is_nothrow_move_assignable_v<fungl::Window>);

UNIT_TEST(Window, ReportsVideoInitializationFailureWithoutOpeningAWindow)
{
    ASSERT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "fungl-invalid-driver", SDL_HINT_OVERRIDE));
    const auto failed = fungl::Window::create();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::InitializationFailed);
    EXPECT_FALSE(std::empty(failed.error().message));
    EXPECT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
}

UNIT_TEST(Window, RejectsNonPositiveSizeBeforeInitializingVideo)
{
    ASSERT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));

    for (const auto invalid : {fungl::Size{.width = 0, .height = 360}, fungl::Size{.width = 640, .height = -1}})
    {
        const auto failed = fungl::Window::create({.size = invalid});
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, fungl::ErrorCode::WindowCreationFailed);
        EXPECT_FALSE(std::empty(failed.error().message));
    }

    EXPECT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
}

UNIT_TEST(Window, RejectsInvalidGamepadDeadZonesBeforeInitializingVideo)
{
    ASSERT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
    const auto failed = fungl::Window::create({.gamepadDeadZones = {.leftStick = 1}});
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::WindowCreationFailed);
    EXPECT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
}

UNIT_TEST(Window, RejectsATitleWithAnEmbeddedNullBeforeInitializingVideo)
{
    ASSERT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
    const auto failed = fungl::Window::create({.title = std::string{"a\0b", 3}});
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::WindowCreationFailed);
    EXPECT_FALSE(std::empty(failed.error().message));
    EXPECT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
}

GPU_TEST_F(Window, OpensWithDefaultOptions)
{
    constexpr fungl::Size requested{.width = 1280, .height = 720};
    static_assert(fungl::WindowOptions{}.size == requested);

    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    EXPECT_STREQ(SDL_GetWindowTitle(handle), "fungl");
    EXPECT_NE(SDL_GetWindowFlags(handle) & SDL_WINDOW_RESIZABLE, 0U);

    // The window manager may shrink the requested size to fit the display.
    fungl::Size actual{};
    ASSERT_TRUE(SDL_GetWindowSize(handle, &actual.width, &actual.height)) << SDL_GetError();
    const auto size = window().size();
    ASSERT_TRUE(size) << size.error().message;
    EXPECT_EQ(*size, actual);
}

#ifdef SDL_PLATFORM_MACOS
GPU_TEST_F(Window, BorrowsTheOwningCocoaWindowUntilClose)
{
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    auto* const native = SDL_GetPointerProperty(SDL_GetWindowProperties(handle), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    ASSERT_NE(native, nullptr);
    EXPECT_EQ(window().cocoaWindow(), native);
    auto second = fungl::Window::create();
    ASSERT_TRUE(second);
    EXPECT_NE(second->cocoaWindow(), native);
    auto moved = std::move(*second);
    EXPECT_EQ(second->cocoaWindow(), nullptr);
    EXPECT_NE(moved.cocoaWindow(), nullptr);
    moved.close();
    EXPECT_EQ(moved.cocoaWindow(), nullptr);
    EXPECT_EQ(window().cocoaWindow(), native);
}
#endif

GPU_TEST_F(Window, AppliesCreationOptions)
{
    constexpr fungl::Size requested{.width = 640, .height = 360};
    auto other = fungl::Window::create({.title = "Options", .size = requested, .flags = fungl::WindowFlags::None});
    ASSERT_TRUE(other) << other.error().message;
    int count{};
    const WindowList windows{SDL_GetWindows(&count), SDL_free};
    ASSERT_TRUE(windows) << SDL_GetError();
    ASSERT_EQ(count, 2);
    const std::span handles{windows.get(), 2};
    auto* const fixture = SDL_GetWindowFromID(windowId());
    auto* const handle = handles.front() == fixture ? handles.back() : handles.front();
    ASSERT_NE(handle, nullptr);
    EXPECT_STREQ(SDL_GetWindowTitle(handle), "Options");
    const auto size = other->size();
    ASSERT_TRUE(size) << size.error().message;
    EXPECT_EQ(*size, requested);
    EXPECT_EQ(SDL_GetWindowFlags(handle) & SDL_WINDOW_RESIZABLE, 0U);
}

GPU_TEST_F(Window, ReportsPixelDensityAndDisplayScale)
{
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    const auto density = window().pixelDensity();
    ASSERT_TRUE(density) << density.error().message;
    EXPECT_GT(*density, 0.0F);
    EXPECT_FLOAT_EQ(*density, SDL_GetWindowPixelDensity(handle));

    const auto scale = window().displayScale();
    ASSERT_TRUE(scale) << scale.error().message;
    EXPECT_GT(*scale, 0.0F);
    EXPECT_FLOAT_EQ(*scale, SDL_GetWindowDisplayScale(handle));
}

GPU_TEST_F(Window, ReportsASafeAreaWithinTheWindow)
{
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    const auto area = window().safeArea();
    ASSERT_TRUE(area) << area.error().message;
    SDL_Rect expected{};
    ASSERT_TRUE(SDL_GetWindowSafeArea(handle, &expected)) << SDL_GetError();
    const fungl::Point position{.x = static_cast<float>(expected.x), .y = static_cast<float>(expected.y)};
    EXPECT_EQ(*area, (fungl::Viewport{.position = position, .size = {.width = expected.w, .height = expected.h}}));

    const auto size = window().size();
    ASSERT_TRUE(size) << size.error().message;
    EXPECT_GT(area->size.width, 0);
    EXPECT_GT(area->size.height, 0);
    EXPECT_GE(area->position.x, 0.0F);
    EXPECT_GE(area->position.y, 0.0F);
    EXPECT_LE(area->position.x + static_cast<float>(area->size.width), static_cast<float>(size->width));
    EXPECT_LE(area->position.y + static_cast<float>(area->size.height), static_cast<float>(size->height));
}

GPU_TEST_F(Window, ReportsNoScaleOrSafeAreaOnceClosed)
{
    auto moved = std::move(window());
    moved.close();

    // Cover both a moved-from window and a closed one.
    ExpectNoScaleOrSafeArea(window());
    ExpectNoScaleOrSafeArea(moved);
}

GPU_TEST_F(Window, ScreenshotsRequireAnEnabledWindowWithAPresentedFrame)
{
    ASSERT_TRUE(window().display());
    ExpectNoScreenshot(window());
    auto enabled = fungl::Window::create({.size = ScreenshotSize, .enableScreenshots = true});
    ASSERT_TRUE(enabled) << enabled.error().message;
    ExpectNoScreenshot(*enabled);
    ASSERT_TRUE(enabled->display());

    auto moved = std::move(*enabled);
    ExpectNoScreenshot(*enabled);
    EXPECT_TRUE(moved.capture());
    moved.close();
    ExpectNoScreenshot(moved);
}

GPU_TEST_F(Window, ScreenshotsKeepPresentedPixelsAcrossTextureEditsAndPendingDraws)
{
    constexpr fungl::Size logical{.width = 2, .height = 2};
    constexpr fungl::Pixel red{.r = 255};
    constexpr fungl::Pixel green{.g = 255};
    constexpr fungl::Pixel blue{.b = 255};
    auto target = fungl::Window::create({.size = ScreenshotSize, .logicalSize = logical, .enableScreenshots = true});
    ASSERT_TRUE(target) << target.error().message;
    auto image = fungl::Image::create({.width = 2, .height = 1}, red);
    ASSERT_TRUE(image) << image.error().message;
    auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    const fungl::Sprite sprite{.texture = *texture};
    target->clear({.g = 1, .a = 0});
    target->draw(sprite);
    ASSERT_TRUE(target->display());

    // A replay would sample blue. The pending clear and sprite must survive capture.
    std::ranges::fill(image->pixels(), blue);
    ASSERT_TRUE(texture->update(*image));
    target->clear();
    target->draw(sprite);
    const auto first = target->capture();
    ASSERT_TRUE(first) << first.error().message;
    ASSERT_TRUE(target->display());

    fungl::Text invalid;
    invalid.scale = 0;
    target->draw(invalid);
    ASSERT_FALSE(target->display());
    const auto second = target->capture();
    ASSERT_TRUE(second) << second.error().message;
    ASSERT_EQ(first->size(), second->size());

    // The square layout fills the height. Its side bars and lower half show the opaque window background.
    const auto [width, height] = first->size();
    EXPECT_EQ(first->getPixel(width / 2, height / 4), red);
    EXPECT_EQ(first->getPixel(0, height / 4), green);
    EXPECT_EQ(first->getPixel(width / 2, height - 1), green);
    EXPECT_EQ(second->getPixel(width / 2, height / 4), blue);
    EXPECT_EQ(second->getPixel(width / 2, height - 1), fungl::Pixel{});
}

GPU_TEST_F(Window, ScreenshotsFollowTheDrawablePixelSizeOnResize)
{
    auto target = fungl::Window::create({.size = ScreenshotSize, .enableScreenshots = true});
    ASSERT_TRUE(target) << target.error().message;
    window().close();
    int count{};
    const WindowList windows{SDL_GetWindows(&count), SDL_free};
    ASSERT_TRUE(windows) << SDL_GetError();
    ASSERT_EQ(count, 1);
    auto* const native = *windows;
    ASSERT_TRUE(target->display());
    const auto original = target->capture();
    ASSERT_TRUE(original) << original.error().message;
    fungl::Size pixels{};
    ASSERT_TRUE(SDL_GetWindowSizeInPixels(native, &pixels.width, &pixels.height)) << SDL_GetError();
    EXPECT_EQ(original->size(), pixels);

    constexpr fungl::Size requested{.width = 405, .height = 213};
    ASSERT_TRUE(SDL_SetWindowSize(native, requested.width, requested.height)) << SDL_GetError();
    // The window manager may decline the request or time out. Check the resulting drawable.
    std::ignore = SDL_SyncWindow(native);
    ASSERT_TRUE(SDL_GetWindowSizeInPixels(native, &pixels.width, &pixels.height)) << SDL_GetError();

    if (pixels == original->size())
    {
        GTEST_SKIP() << "The window manager denied the resize";
    }

    target->clear({.b = 1});
    ASSERT_TRUE(target->display());
    const auto resized = target->capture();
    ASSERT_TRUE(resized) << resized.error().message;
    EXPECT_EQ(resized->size(), pixels);
    constexpr fungl::Pixel blue{.b = 255};
    EXPECT_EQ(resized->getPixel(pixels.width - 1, pixels.height - 1), blue);
}

GPU_TEST_F(Window, ChangesTheTitle)
{
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    ASSERT_TRUE(window().setTitle("Renamed"));
    EXPECT_STREQ(SDL_GetWindowTitle(handle), "Renamed");

    const auto failed = window().setTitle(std::string_view{"a\0b", 3});
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::WindowOperationFailed);
    EXPECT_STREQ(SDL_GetWindowTitle(handle), "Renamed");
}

GPU_TEST_F(Window, IgnoresSettersOnAClosedWindow)
{
    // Keep SDL running so the live window can show that nothing changed.
    auto moved = std::move(window());
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    const bool cursorVisible = SDL_CursorVisible();

    EXPECT_TRUE(window().setTitle("Ignored"));
    EXPECT_TRUE(window().setTitle(std::string_view{"a\0b", 3}));
    EXPECT_TRUE(window().setFullscreen(true));
    EXPECT_TRUE(window().setCursorVisible(!cursorVisible));
    EXPECT_TRUE(window().setRelativeMouse(true));
    EXPECT_TRUE(window().setTextInput(true));
    EXPECT_FALSE(window().supportsPresentMode(fungl::PresentMode::VSync));
    EXPECT_TRUE(window().setPresentMode(fungl::PresentMode::Immediate));

    EXPECT_STREQ(SDL_GetWindowTitle(handle), "fungl");
    EXPECT_EQ(SDL_GetWindowFlags(handle) & SDL_WINDOW_FULLSCREEN, 0U);
    EXPECT_EQ(SDL_CursorVisible(), cursorVisible);
    EXPECT_FALSE(SDL_GetWindowRelativeMouseMode(handle));
    EXPECT_FALSE(SDL_TextInputActive(handle));

    moved.close();
    EXPECT_TRUE(moved.setTitle("Ignored"));
    EXPECT_TRUE(moved.setFullscreen(true));
    EXPECT_TRUE(moved.setCursorVisible(false));
    EXPECT_TRUE(moved.setRelativeMouse(true));
    EXPECT_TRUE(moved.setTextInput(true));
    EXPECT_FALSE(moved.supportsPresentMode(fungl::PresentMode::VSync));
    EXPECT_TRUE(moved.setPresentMode(fungl::PresentMode::Immediate));
}

GPU_TEST_F(Window, SwitchesBetweenSupportedPresentModes)
{
    using fungl::PresentMode;
    constexpr fungl::Size boxSize{.width = 16, .height = 16};
    EXPECT_TRUE(window().supportsPresentMode(PresentMode::VSync));

    // Which of the other modes exist depends on the graphics backend and the window system.
    for (const auto mode : {PresentMode::Immediate, PresentMode::Mailbox, PresentMode::VSync})
    {
        SCOPED_TRACE(std::to_underlying(mode));
        const bool supported = window().supportsPresentMode(mode);
        const auto changed = window().setPresentMode(mode);
        ASSERT_EQ(changed.has_value(), supported) << (changed ? "" : changed.error().message);

        if (!changed)
        {
            EXPECT_EQ(changed.error().code, fungl::ErrorCode::WindowOperationFailed);
            EXPECT_FALSE(std::empty(changed.error().message));
        }

        window().draw(fungl::Rectangle{.size = boxSize});
        const auto shown = window().display();
        EXPECT_TRUE(shown) << shown.error().message;
    }
}

GPU_TEST_F(Window, PacesDisplayWhileHidden)
{
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    constexpr int calls = 10;
    ASSERT_NO_FATAL_FAILURE(DisplayRepeatedly(window(), calls));
    ASSERT_TRUE(SDL_HideWindow(handle)) << SDL_GetError();
    SDL_SyncWindow(handle);

    if ((SDL_GetWindowFlags(handle) & SDL_WINDOW_HIDDEN) == 0)
    {
        GTEST_SKIP() << "The window system did not hide the window";
    }

    constexpr float fallbackRate = 60;
    const auto* const mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(handle));
    const float rate = mode != nullptr && mode->refresh_rate > 0 ? mode->refresh_rate : fallbackRate;
    const std::chrono::duration<double> interval{1.0 / rate};

    const auto start = std::chrono::steady_clock::now();

    ASSERT_NO_FATAL_FAILURE(DisplayRepeatedly(window(), calls));

    // Only a lower bound, so a slow machine cannot fail. The first call may not wait.
    // Each later call lasts at least the pacing target, however long presenting itself takes.
    constexpr double target = 0.9;
    constexpr double tolerance = 0.9;
    EXPECT_GE(std::chrono::steady_clock::now() - start, interval * (calls - 1) * target * tolerance);
}

GPU_TEST_F(Window, RejectsAPresentModeOutsideTheEnum)
{
    const auto unknown = std::bit_cast<fungl::PresentMode>(std::uint8_t{7});
    EXPECT_FALSE(window().supportsPresentMode(unknown));

    const auto failed = window().setPresentMode(unknown);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::WindowOperationFailed);
    EXPECT_FALSE(std::empty(failed.error().message));
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(Window, RoundTripsClipboardText)
{
    // The fixture window keeps SDL video running until the guard restores the text.
    const ClipboardGuard guard;
    ASSERT_TRUE(window().setClipboardText("fungl \xC3\xA9"));
    auto text = window().getClipboardText();
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(*text, "fungl \xC3\xA9");

    const auto failed = window().setClipboardText(std::string_view{"a\0b", 3});
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::WindowOperationFailed);

    auto closed = fungl::Window::create();
    ASSERT_TRUE(closed) << closed.error().message;
    closed->close();
    EXPECT_TRUE(closed->setClipboardText("ignored"));
    const auto ignored = closed->getClipboardText();
    ASSERT_TRUE(ignored) << ignored.error().message;
    EXPECT_TRUE(std::empty(*ignored));

    text = window().getClipboardText();
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(*text, "fungl \xC3\xA9");

    ASSERT_TRUE(window().setClipboardText(""));
    text = window().getClipboardText();
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_TRUE(std::empty(*text));
}

GPU_TEST_F(Window, KeepsAWindowedWindowWindowed)
{
    // Entering fullscreen is asynchronous and depends on the window manager.
    EXPECT_TRUE(window().setFullscreen(false));
}

GPU_TEST_F(Window, TogglesCursorVisibility)
{
    EXPECT_TRUE(window().setCursorVisible(false));
    EXPECT_FALSE(SDL_CursorVisible());
    EXPECT_TRUE(window().setCursorVisible(true));
    EXPECT_TRUE(SDL_CursorVisible());
}

GPU_TEST_F(Window, TogglesRelativeMouseMode)
{
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    EXPECT_TRUE(window().setRelativeMouse(true));
    EXPECT_TRUE(SDL_GetWindowRelativeMouseMode(handle));
    EXPECT_TRUE(window().setRelativeMouse(false));
    EXPECT_FALSE(SDL_GetWindowRelativeMouseMode(handle));
}

GPU_TEST_F(Window, CreatesAnOpenWindowAndClosesIdempotently)
{
    ASSERT_TRUE(window().isOpen());
    ASSERT_TRUE(window().display());
    window().close();
    window().close();
    EXPECT_FALSE(window().isOpen());
    const auto size = window().size();
    ASSERT_TRUE(size);
    EXPECT_EQ(size->width, 0);
    EXPECT_EQ(size->height, 0);
    EXPECT_TRUE(window().processEvents());
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(Window, InputOnlyHandlerPreservesDefaultCloseBehavior)
{
    int presses{};
    window().handleEvent(
        [&presses](const fungl::EventKeyboard& event)
        {
            if (event.key == fungl::EventKeyboard::Key::Escape)
            {
                ++presses;
            }
        });
    window().sendEvent(fungl::EventKeyboard{.type = fungl::EventKeyboard::Type::Pressed, .key = fungl::EventKeyboard::Key::Escape});
    window().sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(presses, 1);
    EXPECT_FALSE(window().isOpen());
}

GPU_TEST_F(Window, InputUpdatesBeforeEachHandler)
{
    const QuietEventQueue quiet;
    using Keyboard = fungl::EventKeyboard;
    constexpr auto key = Keyboard::Key::Space;
    const auto& input = window().input();
    std::vector<fungl::InputState> snapshots;
    window().handleEvent([&](const Keyboard&) { snapshots.push_back(input); });

    window().sendEvent(Keyboard{.type = Keyboard::Type::Pressed, .key = key});
    window().sendEvent(Keyboard{.type = Keyboard::Type::Released, .key = key});
    EXPECT_FALSE(input.pressed(key));
    ASSERT_TRUE(window().processEvents());
    ASSERT_EQ(std::size(snapshots), 2U);
    EXPECT_TRUE(snapshots.front().held(key));
    EXPECT_FALSE(snapshots.front().released(key));
    EXPECT_TRUE(snapshots.back().released(key));
}

GPU_TEST_F(Window, InputTracksMouseAcrossPollsAndWaitsWithoutAHandler)
{
    const QuietEventQueue quiet;
    using Mouse = fungl::EventMouse;
    constexpr auto button = Mouse::Button::Left;
    const auto& input = window().input();
    window().sendEvent(Mouse{.type = Mouse::Type::ButtonPressed, .button = button});
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(input.pressed(button));
    ASSERT_EQ(window().waitEvents(0ms), false);
    EXPECT_FALSE(input.pressed(button));
    EXPECT_TRUE(input.held(button));
    EXPECT_TRUE(std::empty(input.mouseButtonsPressed()));
    EXPECT_TRUE(std::ranges::equal(input.mouseButtonsHeld(), std::array{button}));

    window().sendEvent(Mouse{.type = Mouse::Type::ButtonReleased, .button = button});
    ASSERT_EQ(window().waitEvents(0ms), true);
    EXPECT_TRUE(input.released(button));
    EXPECT_FALSE(input.held(button));
    ASSERT_TRUE(window().processEvents());
    EXPECT_FALSE(input.released(button));
}

GPU_TEST_F(Window, InputKeepsMousePositionButClearsDeltasOnAnIdleWait)
{
    const QuietEventQueue quiet;
    using Mouse = fungl::EventMouse;
    constexpr fungl::Point position{.x = 32, .y = 12};
    constexpr fungl::Point motion{.x = -2, .y = 1};
    constexpr fungl::Point wheel{.x = 0.5F, .y = -1};
    const auto& input = window().input();
    window().sendEvent(Mouse{.type = Mouse::Type::Moved, .position = position, .delta = motion});
    window().sendEvent(Mouse{.type = Mouse::Type::WheelScrolled, .position = position, .delta = wheel});
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(input.mousePosition(), position);
    EXPECT_EQ(input.mouseDelta(), motion);
    EXPECT_EQ(input.wheelDelta(), wheel);

    ASSERT_EQ(window().waitEvents(0ms), false);
    EXPECT_EQ(input.mousePosition(), position);
    EXPECT_EQ(input.mouseDelta(), fungl::Point{});
    EXPECT_EQ(input.wheelDelta(), fungl::Point{});
}

GPU_TEST_F(Window, InputRetainsCompletedTouchesUntilTheNextWait)
{
    const QuietEventQueue quiet;
    using Touch = fungl::EventTouch;
    const auto& input = window().input();
    window().sendEvent(Touch{.type = Touch::Type::Pressed, .finger = 1});
    window().sendEvent(Touch{.type = Touch::Type::Pressed, .finger = 2});
    window().sendEvent(Touch{.type = Touch::Type::Released, .finger = 1});
    window().sendEvent(Touch{.type = Touch::Type::Canceled, .finger = 2});
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::empty(input.touches()));
    EXPECT_TRUE(input.pressed(0, 1));
    EXPECT_TRUE(input.released(0, 1));
    EXPECT_TRUE(input.canceled(0, 2));

    ASSERT_EQ(window().waitEvents(0ms), false);
    EXPECT_TRUE(std::empty(input.touchesPressed()));
    EXPECT_TRUE(std::empty(input.touchesReleased()));
    EXPECT_TRUE(std::empty(input.touchesCanceled()));
}

GPU_TEST_F(Window, InputDefersTheRestOfTheBatchAfterAHandlerError)
{
    const QuietEventQueue quiet;
    using Keyboard = fungl::EventKeyboard;
    constexpr auto key = Keyboard::Key::Enter;
    window().handleEvent([](const Keyboard&) -> std::expected<void, fungl::Error>
                         { return std::unexpected{fungl::Error{.code = fungl::ErrorCode::EventHandlerFailed, .message = "failed"}}; });
    window().sendEvent(Keyboard{.key = key});
    window().sendEvent(Keyboard{.type = Keyboard::Type::Released, .key = key});
    EXPECT_FALSE(window().processEvents());
    EXPECT_TRUE(window().input().held(key));
    EXPECT_FALSE(window().input().released(key));

    window().handleEvent(nullptr);
    ASSERT_TRUE(window().processEvents());
    EXPECT_FALSE(window().input().pressed(key));
    EXPECT_TRUE(window().input().released(key));
}

GPU_TEST_F(Window, InputOnlyAdvancesForThePollingWindow)
{
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    const QuietEventQueue quiet;
    constexpr auto key = fungl::EventKeyboard::Key::W;
    window().sendEvent(fungl::EventKeyboard{.key = key});
    ASSERT_TRUE(second->processEvents());
    EXPECT_FALSE(window().input().held(key));
    EXPECT_FALSE(second->input().held(key));

    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(window().input().pressed(key));
    EXPECT_FALSE(second->input().held(key));
}

GPU_TEST_F(Window, InputFiltersGamepadQueriesPerWindowAndPreservesEventValues)
{
    using Gamepad = fungl::EventGamepad;
    constexpr fungl::GamepadDeadZones zones{.leftStick = 0.5F};
    constexpr Gamepad motion{.type = Gamepad::Type::AxisMoved, .device = 42, .axis = Gamepad::Axis::LeftX, .value = 0.25F};
    auto filtered = fungl::Window::create({.gamepadDeadZones = zones});
    ASSERT_TRUE(filtered) << filtered.error().message;
    const QuietEventQueue quiet;
    float reported{};
    filtered->handleEvent([&](const Gamepad& event) { reported = event.value; });
    filtered->sendEvent(motion);
    window().sendEvent(motion);
    ASSERT_TRUE(filtered->processEvents());
    ASSERT_TRUE(window().processEvents());
    EXPECT_FLOAT_EQ(reported, motion.value);
    EXPECT_FLOAT_EQ(filtered->input().axis(motion.device, motion.axis), 0);
    EXPECT_FLOAT_EQ(window().input().axis(motion.device, motion.axis), motion.value);

    ASSERT_TRUE(filtered->setGamepadDeadZones({}));
    EXPECT_FLOAT_EQ(filtered->input().axis(motion.device, motion.axis), motion.value);
}

GPU_TEST_F(Window, InputOverridesGamepadDeadZonesOnlyInTheSelectedWindow)
{
    using Gamepad = fungl::EventGamepad;
    constexpr fungl::GamepadDeadZones defaults{.leftStick = 0.5F};
    constexpr Gamepad motion{.type = Gamepad::Type::AxisMoved, .device = 42, .axis = Gamepad::Axis::LeftX, .value = 0.25F};
    auto second = fungl::Window::create({.gamepadDeadZones = defaults});
    ASSERT_TRUE(second) << second.error().message;
    const QuietEventQueue quiet;
    ASSERT_TRUE(window().setGamepadDeadZones(defaults));
    window().sendEvent(motion);
    second->sendEvent(motion);
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(second->processEvents());

    const auto& input = window().input();
    ASSERT_TRUE(window().setGamepadDeadZones(motion.device, {}));
    EXPECT_TRUE(input.hasGamepadDeadZoneOverride(motion.device));
    EXPECT_EQ(input.getGamepadDeadZones(), defaults);
    EXPECT_FLOAT_EQ(input.axis(motion.device, motion.axis), motion.value);
    EXPECT_FLOAT_EQ(second->input().axis(motion.device, motion.axis), 0);

    window().clearGamepadDeadZones(motion.device);
    EXPECT_FALSE(input.hasGamepadDeadZoneOverride(motion.device));
    EXPECT_EQ(input.getGamepadDeadZones(motion.device), defaults);
    EXPECT_FLOAT_EQ(input.axis(motion.device, motion.axis), 0);
}

GPU_TEST_F(Window, InputKeepsAllActiveGamepadAxesAcrossAnIdleWait)
{
    const QuietEventQueue quiet;
    using Gamepad = fungl::EventGamepad;
    using enum Gamepad::Axis;
    constexpr std::uint32_t device = 42;
    constexpr std::array axes{LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger};
    const auto& input = window().input();

    for (const auto axis : axes)
    {
        window().sendEvent(Gamepad{.type = Gamepad::Type::AxisMoved, .device = device, .axis = axis, .value = 1});
    }

    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(device), axes, {}, &fungl::GamepadAxisState::axis));
    ASSERT_EQ(window().waitEvents(0ms), false);
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(device)));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesActive(device), axes, {}, &fungl::GamepadAxisState::axis));
}

GPU_TEST_F(Window, InputFollowsTheWindowAcrossMovesAndClearsOnClose)
{
    using Gamepad = fungl::EventGamepad;
    constexpr auto button = Gamepad::Button::South;
    constexpr std::uint32_t device = 42;

    {
        const QuietEventQueue quiet;
        window().sendEvent(Gamepad{.type = Gamepad::Type::ButtonPressed, .device = device, .button = button});
        ASSERT_TRUE(window().processEvents());
    }

    auto moved = std::move(window());
    EXPECT_FALSE(window().input().held(device, button));
    EXPECT_TRUE(moved.input().held(device, button));
    EXPECT_TRUE(moved.input().pressed(device, button));
    EXPECT_TRUE(std::ranges::equal(moved.input().gamepadButtonsHeld(device), std::array{button}));
    moved.close();
    EXPECT_FALSE(moved.input().held(device, button));
    EXPECT_FALSE(moved.input().pressed(device, button));
    EXPECT_TRUE(std::empty(moved.input().gamepadButtonsHeld(device)));
}

GPU_TEST_F(Window, WaitDispatchesTheNativeEventThatEndedIt)
{
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED)) << SDL_GetError();
    const auto ready = window().waitEvents();
    ASSERT_TRUE(ready) << ready.error().message;
    EXPECT_TRUE(*ready);
    EXPECT_FALSE(window().isOpen());
    EXPECT_EQ(window().waitEvents(), false);
}

GPU_TEST_F(Window, WaitTimesOutAndNonpositiveTimeoutsPoll)
{
    ASSERT_TRUE(window().processEvents());
    const QuietEventQueue quiet;
    EXPECT_EQ(window().waitEvents(0ms), false);
    EXPECT_EQ(window().waitEvents(-1ms), false);
    const auto start = std::chrono::steady_clock::now();
    const auto ready = window().waitEvents(20ms);
    ASSERT_TRUE(ready) << ready.error().message;
    EXPECT_FALSE(*ready);
    // A generous lower bound distinguishes waiting from just polling.
    EXPECT_GE(std::chrono::steady_clock::now() - start, 10ms);
}

GPU_TEST_F(Window, WaitSeesQueuedWorkButOnlyDispatchesItsOwnWindow)
{
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    const QuietEventQueue quiet;
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(second->processEvents());
    int delivered{};
    second->handleEvent(countUnknownEvents(delivered));
    second->sendEvent(fungl::EventWindow{});

    EXPECT_EQ(window().waitEvents(1s), true);
    EXPECT_EQ(delivered, 0);
    EXPECT_EQ(second->waitEvents(), true);
    EXPECT_EQ(delivered, 1);
    EXPECT_EQ(window().waitEvents(0ms), false);
}

GPU_TEST_F(Window, WorkerWakesWaitWithoutDispatchingAnInputEvent)
{
    ASSERT_TRUE(window().processEvents());
    const QuietEventQueue quiet;
    int delivered{};
    window().handleEvent([&delivered](const fungl::Event&) { ++delivered; });
    auto worker = std::async(std::launch::async, fungl::RenderWindow::wakeEventLoop);
    const auto ready = window().waitEvents(2s);
    const auto posted = worker.get();
    ASSERT_TRUE(posted) << posted.error().message;
    ASSERT_TRUE(ready) << ready.error().message;
    EXPECT_TRUE(*ready);
    EXPECT_EQ(window().waitEvents(0ms), false);

    // A wake posted before entering the wait must also be observed.
    ASSERT_TRUE(fungl::RenderWindow::wakeEventLoop());
    EXPECT_EQ(window().waitEvents(), true);
    EXPECT_EQ(delivered, 0);
}

GPU_TEST_F(Window, AssetLoaderWakesWaitAfterPublishingSuccessAndFailure)
{
    ASSERT_TRUE(window().processEvents());
    const QuietEventQueue quiet;
    auto loader = fungl::AssetLoader::create();
    ASSERT_TRUE(loader) << loader.error().message;
    ASSERT_TRUE(loader->load(test::FontPath()));
    ASSERT_EQ(window().waitEvents(2s), true);
    const auto loaded = loader->poll();
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_TRUE(*loaded && std::ranges::equal(**loaded, test::FontData()));

    ASSERT_TRUE(loader->load({}));
    ASSERT_EQ(window().waitEvents(2s), true);
    const auto failed = loader->poll();
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::AssetLoadFailed);
}

GPU_TEST_F(Window, WaitReportsDeferredRedrawFailureWithoutMoreInput)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other) << other.error().message;
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(other->processEvents());
    window().handleEvent(
        [this](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                window().close();
                throw std::runtime_error{"redraw failed"};
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    // Drop the queued expose. Only the error from the synchronous redraw remains.
    const QuietEventQueue quiet;
    EXPECT_EQ(other->waitEvents(0ms), false);
    const auto result = window().waitEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::EventHandlerFailed);
    EXPECT_EQ(result.error().message, "redraw failed");
    EXPECT_EQ(window().waitEvents(0ms), false);
}

GPU_TEST_F(Window, UnhandledEventsReachOneFallbackAcrossWindows)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other) << other.error().message;
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(other->processEvents());
    const auto type = SDL_RegisterEvents(1);
    ASSERT_NE(type, 0U);
    std::vector<Sint32> received;
    window().setUnhandledEventHandler([&received](const fungl::NativeEvent& event) { recordUnhandled(event, received); });

    ASSERT_TRUE(pushUserEvent({.type = type, .code = 1}));
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_MINIMIZED));
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw));
    ASSERT_TRUE(fungl::Window::wakeEventLoop());
    ASSERT_TRUE(pushUserEvent({.type = SDL_EVENT_USER, .code = 2}));
    EXPECT_EQ(other->waitEvents(1s), true);
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(received, (std::vector<Sint32>{1, 2}));

    auto moved = std::move(window());
    ASSERT_TRUE(pushUserEvent({.type = type, .code = 3}));
    ASSERT_TRUE(other->processEvents());
    moved.close();
    ASSERT_TRUE(pushUserEvent({.type = type, .code = 4}));
    ASSERT_TRUE(other->processEvents());
    EXPECT_EQ(received, (std::vector<Sint32>{1, 2, 3}));
}

GPU_TEST_F(Window, UnhandledEventCallbackCanReplaceAndClearItself)
{
    const auto type = SDL_RegisterEvents(1);
    ASSERT_NE(type, 0U);
    const QuietEventQueue quiet;
    std::vector<Sint32> received;
    window().setUnhandledEventHandler(
        [this, &received, first = std::make_unique<Sint32>()](const fungl::NativeEvent& event)
        {
            if (const auto* value = event.as<SDL_Event>())
            {
                *first = value->user.code;
            }

            window().setUnhandledEventHandler(
                [this, &received](const fungl::NativeEvent& next)
                {
                    window().setUnhandledEventHandler(nullptr);
                    recordUnhandled(next, received);
                });
            // The first callback's capture must survive replacement until it returns.
            received.push_back(*first);
        });

    for (const auto code : {1, 2, 3})
    {
        ASSERT_TRUE(pushUserEvent({.type = type, .code = code}));
    }

    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(received, (std::vector<Sint32>{1, 2}));
}

GPU_TEST_F(Window, UnhandledEventFailuresPreserveQueuedInput)
{
    const auto type = SDL_RegisterEvents(1);
    ASSERT_NE(type, 0U);
    ASSERT_TRUE(window().processEvents());
    const QuietEventQueue quiet;
    int delivered{};
    window().handleEvent(countUnknownEvents(delivered));
    window().setUnhandledEventHandler(
        [calls = 0](const fungl::NativeEvent&) mutable -> std::expected<void, fungl::Error>
        {
            if (++calls == 1)
            {
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "declined"}};
            }

            throw std::runtime_error{"callback failed"};
        });

    ASSERT_TRUE(pushUserEvent({.type = type, .code = 1}));
    ASSERT_TRUE(pushUserEvent({.type = type, .code = 2}));
    const auto first = window().waitEvents();
    ASSERT_FALSE(first);
    EXPECT_EQ(first.error().code, fungl::ErrorCode::InvalidOperation);
    EXPECT_EQ(first.error().message, "declined");
    window().sendEvent(fungl::EventWindow{});
    const auto second = window().processEvents();
    ASSERT_FALSE(second);
    EXPECT_EQ(second.error().code, fungl::ErrorCode::EventHandlerFailed);
    EXPECT_EQ(second.error().message, "callback failed");
    EXPECT_EQ(delivered, 0);
    EXPECT_EQ(window().waitEvents(), true);
    EXPECT_EQ(delivered, 1);
}

GPU_TEST_F(Window, QuitDoesNotDuplicateACloseQueuedAfterInput)
{
    int requests{};
    window().handleEvent(
        [&requests](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                ++requests;
            }
        });
    window().sendEvent(fungl::EventMouse{});
    window().sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    ASSERT_TRUE(SDL_PushEvent(&quit)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(requests, 1);
    EXPECT_TRUE(window().isOpen());
}

GPU_TEST_F(Window, RoutesInputToTheOwningWindowWhenAnotherPollsFirst)
{
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    std::vector<fungl::Event> received;
    int misrouted{};
    constexpr SDL_MouseID device = 0x11223344;
    window().handleEvent(
        [&received](const fungl::Event& event)
        {
            if (const auto* mouse = std::get_if<fungl::EventMouse>(&event); mouse && mouse->device == device)
            {
                received.push_back(event);
            }
        });
    second->handleEvent(
        [&misrouted](const fungl::EventMouse& event)
        {
            if (event.device == device)
            {
                ++misrouted;
            }
        });

    constexpr float motionX = 123;
    SDL_Event motion{};
    motion.motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.windowID = windowId();
    motion.motion.which = device;
    motion.motion.x = motionX;
    ASSERT_TRUE(SDL_PushEvent(&motion)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_EQ(misrouted, 0);
    EXPECT_TRUE(std::empty(received));
    auto moved = std::move(window());
    ASSERT_TRUE(moved.processEvents());
    ASSERT_EQ(std::size(received), 1U);
    EXPECT_FLOAT_EQ(std::get<fungl::EventMouse>(received.front()).position.x, motionX);
}

GPU_TEST_F(Window, DrawsImmediatelyIntoThePendingFrame)
{
    std::vector<std::size_t> counts;
    const test::RecordCount record{counts};
    const fungl::Rectangle rectangle{.size = {.width = 20, .height = 10}};
    window().draw(rectangle);
    window().draw(record);
    window().clear();
    window().draw(record);
    window().draw(rectangle);
    ASSERT_TRUE(window().display());
    window().draw(record);
    window().close();
    window().draw(record);
    EXPECT_EQ(counts, (std::vector<std::size_t>{2, 0, 0}));
}

GPU_TEST_F(Window, RetainedDrawsStartFreshImmediateSegmentsEvenWhenEmptyOrHidden)
{
    constexpr fungl::Rectangle box{.size = {.width = 20, .height = 10}};
    std::vector<std::size_t> counts;
    const test::RecordCount record{counts};
    fungl::RenderList items;
    window().draw(box);
    window().draw(record);
    window().draw(items);
    window().draw(record);

    const auto id = items.add(box);
    ASSERT_TRUE(items.setVisible(id, false));
    window().draw(box);
    window().draw(items);
    window().draw(record);
    ASSERT_TRUE(items.setVisible(id, true));
    window().draw(box);
    window().draw(items);
    window().draw(record);

    window().draw(box);
    window().draw(box);
    window().draw(record);
    const ImmediateClear reset;
    window().draw(reset);
    window().draw(record);
    EXPECT_EQ(reset.reads, 0);
    EXPECT_EQ(counts, (std::vector<std::size_t>{2, 0, 0, 0, 4, 0}));
    ASSERT_TRUE(window().display());
}

GPU_TEST_F(Window, ReusedImmediateSegmentsStartEmptyAsTheLayerCountChanges)
{
    constexpr fungl::Rectangle box{.size = {.width = 20, .height = 10}};
    std::vector<std::size_t> counts;
    std::vector<std::size_t> expected;
    const test::RecordCount record{counts};
    fungl::RenderList items;
    std::ignore = items.add(box);

    // Grow, shrink and regrow the frame. Alternate between presenting and discarding it.
    for (const std::size_t layers : {3U, 3U, 1U, 0U, 2U, 4U, 4U})
    {
        for (std::size_t i = 0; i <= layers; ++i)
        {
            window().draw(record);

            // Give each segment a different size so stale geometry cannot go unnoticed.
            for (std::size_t drawn = 0; drawn <= i; ++drawn)
            {
                window().draw(box);
            }

            window().draw(record);
            expected.insert(std::end(expected), {0, 2 * (i + 1)});

            if (i < layers)
            {
                window().draw(items);
            }
        }

        if (layers % 2 == 0)
        {
            window().clear();
        }
        else
        {
            ASSERT_TRUE(window().display());
        }
    }

    EXPECT_EQ(counts, expected);
}

GPU_TEST_F(Window, ReadsListSourcesOnlyAtSubmissionAndNeverAfterClose)
{
    ListSource source;
    std::vector<std::size_t> captures;
    const auto id = source.items.add(fungl::Rectangle{.size = {.width = 20, .height = 10}});
    const auto observer = source.items.add(test::RecordCount{captures});
    window().draw(source);
    EXPECT_EQ(source.reads, 1);
    window().clear();
    EXPECT_TRUE(source.items.contains(observer));
    ASSERT_TRUE(source.items.update(id, fungl::Circle{.radius = 12}));
    window().draw(source);
    EXPECT_EQ(source.reads, 2);
    ASSERT_TRUE(window().display());
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    window().close();
    window().draw(source);
    EXPECT_EQ(source.reads, 2);
    EXPECT_EQ(captures, (std::vector<std::size_t>{0}));
}

GPU_TEST_F(Window, PresentsSparseEditsAndReusesTheResultAcrossFrames)
{
    fungl::RenderList items;
    const auto boxes = AddBoxes(items);
    window().draw(items);
    ASSERT_TRUE(window().display());

    ASSERT_NO_FATAL_FAILURE(PresentSparseEdits(window(), items, boxes));
    PresentReorderedBoxes(window(), items, boxes);
}

GPU_TEST_F(Window, SwitchesCaptureForATransformedCircleSpanningMultiplePages)
{
    // Start the fan one triangle into a page. Its 256 triangles end on a short third page.
    constexpr fungl::Triangle prefix{fungl::Vertex{}, fungl::Vertex{.x = 10}, fungl::Vertex{.y = 10}};
    constexpr float radius = 4096;
    constexpr float scale = 1.0F / 256;
    constexpr fungl::Circle circle{.radius = radius};
    constexpr fungl::Ellipse ellipse{.radiusX = radius, .radiusY = radius, .color = {.g = 1}};
    fungl::RenderList items;
    std::ignore = items.add(prefix);
    const auto id = items.add(circle);
    ASSERT_TRUE(items.setTransform(id, {.xx = scale, .yy = scale, .tx = 30, .ty = 30}));
    window().draw(items);

    // Both forms have the same layout. Keep the first revision queued while rewriting all three pages.
    ASSERT_TRUE(items.update(id, ellipse));
    ASSERT_TRUE(items.setTransform(id, {.xx = -scale, .yy = scale, .tx = 70, .ty = 30}));
    window().draw(items);
    ASSERT_TRUE(window().display());
    ASSERT_TRUE(items.update(id, circle));
    window().draw(items);
    ASSERT_TRUE(window().display());
}

GPU_TEST_F(Window, PresentsAQueuedRevisionThenCatchesUpOnDisjointEdits)
{
    auto delayed = fungl::Window::create();
    ASSERT_TRUE(delayed) << delayed.error().message;
    fungl::RenderList items;
    const auto boxes = AddBoxes(items);
    delayed->draw(items);
    window().draw(items);
    ASSERT_TRUE(window().display());

    // The first edit forks the queued snapshot. The short last page is still shared.
    ASSERT_TRUE(items.setTransform(boxes.front(), {.tx = 2}));
    window().draw(items);
    ASSERT_TRUE(window().display());
    constexpr fungl::Rectangle replacement{.position = {.x = 20, .y = 150}, .size = {.width = 9, .height = 9}};
    ASSERT_TRUE(items.update(boxes.back(), replacement));
    window().draw(items);
    ASSERT_TRUE(window().display());

    // The delayed window first uploads the original pages, then needs both edits.
    ASSERT_TRUE(delayed->display());
    delayed->draw(items);
    items.clear();
    ASSERT_TRUE(delayed->display());
}

GPU_TEST_F(Window, RedrawsTwoRevisionsOfOneListInTheSameFrame)
{
    fungl::RenderList items;
    constexpr fungl::Rectangle box{.size = {.width = 20, .height = 10}};
    const auto id = items.add(box);
    constexpr std::array offsets{30.0F, 60.0F};

    for (const auto offset : offsets)
    {
        window().draw(items);
        ASSERT_TRUE(items.setTransform(id, {.tx = offset}));
        window().draw(items);
        ASSERT_TRUE(window().display());
    }

    items.clear();
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
}

GPU_TEST_F(Window, PresentsRetainedListsAsLayersAppearMoveAndDisappear)
{
    constexpr fungl::Rectangle box{.size = {.width = 20, .height = 10}};
    const fungl::RenderList empty;
    fungl::RenderList small;
    fungl::RenderList large;
    fungl::RenderList edited;
    std::ignore = small.add(box);
    std::ignore = AddBoxes(large);
    const auto id = edited.add(box);

    // Insert in front, remove from the middle, reorder, repeat one list and drop every layer.
    const std::vector<std::vector<const fungl::RenderList*>> frames{
        {&large},
        {&small, &large},
        {&large},
        {&small, &empty, &large, &edited},
        {&edited, &large, &small},
        {&edited, &edited, &large},
        {&small, &edited, &large},
        {},
        {&empty},
        {&large, &small, &edited, &edited},
    };

    for (const auto& layers : frames)
    {
        ASSERT_NO_FATAL_FAILURE(PresentLayers(window(), layers, edited, id));
        ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw) && window().processEvents());
    }
}

GPU_TEST_F(Window, RebuildsALayoutWhileAnotherWindowStillWaitsForTheOldPages)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other) << other.error().message;
    fungl::RenderList items;
    const auto boxes = AddBoxes(items);
    window().draw(items);

    // The other window releases its snapshot. The first one still shares all but the edited page.
    ASSERT_TRUE(items.setTransform(boxes.front(), {.tx = 1}));
    other->draw(items);
    ASSERT_TRUE(other->display());

    // Shrink to a partial page, then grow again.
    for (const bool visible : {false, true})
    {
        for (const auto id : boxes | std::views::drop(1))
        {
            ASSERT_TRUE(items.setVisible(id, visible));
        }

        other->draw(items);
        ASSERT_TRUE(other->display());
    }

    ASSERT_TRUE(window().display());
}

GPU_TEST_F(Window, PresentsRetainedRevisionsAcrossWindowsAfterTheirResourcesLeaveScope)
{
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;

    {
        const auto image = fungl::Image::create({.width = 2, .height = 2}, fungl::Pixel{.r = 255});
        ASSERT_TRUE(image) << image.error().message;
        const auto texture = fungl::Texture::create(*image);
        ASSERT_TRUE(texture) << texture.error().message;
        const auto font = fungl::Font::create(test::FontData(), 32);
        ASSERT_TRUE(font) << font.error().message;
        const auto label = fungl::Text::create(*font, "AB");
        ASSERT_TRUE(label) << label.error().message;

        ListSource source;
        constexpr fungl::Size size{.width = 20, .height = 20};
        const auto id = source.items.add(fungl::Rectangle{.size = size});
        ASSERT_TRUE(source.items.setVisible(id, false));
        window().draw(source);
        ASSERT_TRUE(source.items.update(id, fungl::Sprite{.texture = *texture, .size = size}));
        ASSERT_TRUE(source.items.setVisible(id, true));
        window().draw(source);
        constexpr fungl::Circle circle{.radius = 15};
        window().draw(circle);
        ASSERT_TRUE(source.items.update(id, *label));
        second->draw(source);
        ASSERT_TRUE(source.items.setTransform(id, {.tx = 40, .ty = 50}));
        window().draw(source);
        source.items.clear();
    }

    ASSERT_TRUE(second->display());
    ASSERT_TRUE(window().display());
    second->close();

    // A synchronous replay must leave both parts of the next frame pending.
    fungl::RenderList next;
    const auto nextId = next.add(fungl::Circle{.radius = 5});
    window().draw(next);
    ASSERT_TRUE(next.remove(nextId));
    constexpr fungl::Rectangle pending{.size = {.width = 10, .height = 10}};
    window().draw(pending);
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    std::vector<std::size_t> counts;
    window().draw(test::RecordCount{counts});
    EXPECT_EQ(counts, (std::vector<std::size_t>{2}));
    ASSERT_TRUE(window().display());
}

GPU_TEST_F(Window, RedrawKeepsTheNextBatchPending)
{
    constexpr fungl::Rectangle background{.size = {.width = 80, .height = 60}};
    constexpr fungl::Triangle pending{fungl::Vertex{.x = 0, .y = 0}, fungl::Vertex{.x = 40, .y = 0}, fungl::Vertex{.x = 0, .y = 40}};
    window().draw(background);
    ASSERT_TRUE(window().display());

    window().clear();
    window().draw(pending);
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());

    std::vector<std::size_t> counts;
    window().draw(test::RecordCount{counts});
    EXPECT_EQ(counts, (std::vector<std::size_t>{1}));
    ASSERT_TRUE(window().display());
}

GPU_TEST_F(Window, RetainsSpritesForPresentationAndResizeAfterTextureDestruction)
{
    {
        constexpr fungl::Pixel orange{.r = 255, .g = 128, .b = 0};
        constexpr fungl::Pixel green{.r = 0, .g = 255, .b = 0};
        auto image = fungl::Image::create({.width = 3, .height = 2}, orange);
        ASSERT_TRUE(image) << image.error().message;
        const auto first = fungl::Texture::create(*image);
        ASSERT_TRUE(first) << first.error().message;
        ASSERT_TRUE(image->setPixel(0, 0, green));
        const auto second = fungl::Texture::create(*image);
        ASSERT_TRUE(second) << second.error().message;
        constexpr fungl::Size spriteSize{.width = 60, .height = 40};
        constexpr fungl::Point middle{.x = 30, .y = 10};
        constexpr fungl::Point right{.x = 60, .y = 20};
        window().draw(fungl::Sprite{.texture = *first, .size = spriteSize});
        window().draw(fungl::Sprite{.texture = *second, .position = middle, .size = spriteSize});
        window().draw(fungl::Sprite{.texture = *first, .position = right, .size = spriteSize});
    }

    ASSERT_TRUE(window().display());
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    window().clear();
    ASSERT_TRUE(window().display());
}

GPU_TEST_F(Window, RetainsTextForPresentationAndResizeAfterLabelDestruction)
{
    {
        constexpr float pointSize = 32;
        constexpr fungl::Point left{.x = 20, .y = 50};
        constexpr fungl::Point right{.x = 80, .y = 50};
        const auto font = fungl::Font::create(test::FontData(), pointSize);
        ASSERT_TRUE(font) << font.error().message;
        auto title = fungl::Text::create(*font, "Hello fungl!");
        auto caption = fungl::Text::create(*font, "AB");
        ASSERT_TRUE(title) << title.error().message;
        ASSERT_TRUE(caption) << caption.error().message;
        window().draw(*title);
        caption->position = left;
        window().draw(*caption);
        caption->position = right;
        caption->color = {.r = 0, .g = 1, .b = 0};
        window().draw(*caption);
    }

    ASSERT_TRUE(window().display());
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    window().clear();
    ASSERT_TRUE(window().display());
}

GPU_TEST_F(Window, ReportsTheFirstTextFailureAcrossLayersAndDiscardsTheFailedFrame)
{
    fungl::Text label;
    label.text.assign("A\0B", 3);
    window().draw(label);
    const auto expected = label.prepare();
    ASSERT_FALSE(expected);
    window().draw(fungl::RenderList{});
    label.text = "A";
    label.scale = 0;
    window().draw(label);

    const auto failed = window().display();
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::TextRenderingFailed);
    EXPECT_EQ(failed.error().message, expected.error().message);

    label.scale = 1;
    window().draw(label);
    ASSERT_TRUE(window().display());

    label.text.front() = '\0';
    window().draw(label);
    window().clear();
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(Window, CapturesRetainedTextErrorsByRevisionEvenWithoutGeometry)
{
    fungl::Text label;
    label.text.assign("A\0B", 3);
    fungl::RenderList items;
    const auto id = items.add(label);
    ASSERT_TRUE(items.contains(id));
    window().draw(items);

    // Both captures have zero triangles. Only the pending revision contains the failure.
    ASSERT_TRUE(items.update(id, fungl::Text{}));
    const auto failed = window().display();
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::TextRenderingFailed);
    window().draw(items);
    ASSERT_TRUE(window().display());

    label.text = "valid";
    ASSERT_TRUE(items.update(id, label));
    label.text.front() = '\0';
    const auto rejected = items.update(id, label);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::TextRenderingFailed);
    window().draw(items);
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(Window, OnlyVisibleRetainedTextErrorsReachThePendingFrame)
{
    fungl::Text label;
    label.text.assign("A\0B", 3);
    fungl::RenderList items;
    const auto id = items.add(label);
    ASSERT_TRUE(items.setVisible(id, false));
    window().draw(items);
    ASSERT_TRUE(items.setVisible(id, true));
    ASSERT_TRUE(window().display());

    window().draw(items);
    ASSERT_TRUE(items.remove(id));
    const auto failed = window().display();
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::TextRenderingFailed);
    window().draw(items);
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(Window, MoveConstructionTransfersHandlerAndQueuedEvents)
{
    int delivered{};
    window().handleEvent(countUnknownEvents(delivered));

    window().sendEvent(fungl::EventWindow{});
    auto moved = std::move(window());
    EXPECT_FALSE(window().isOpen());
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(delivered, 0);
    ASSERT_TRUE(moved.isOpen());
    ASSERT_TRUE(moved.processEvents());
    EXPECT_EQ(delivered, 1);
    EXPECT_TRUE(moved.display());
}

GPU_TEST_F(Window, MovingDuringDispatchPreservesRemainingEvents)
{
    std::optional<fungl::Window> moved;
    int delivered{};
    window().handleEvent(
        [this, &moved, &delivered](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::Unknown && ++delivered == 1)
            {
                moved.emplace(std::move(window()));
            }
        });

    window().sendEvent(fungl::EventWindow{});
    window().sendEvent(fungl::EventWindow{});
    ASSERT_TRUE(window().processEvents());

    if (!moved)
    {
        FAIL() << "The handler did not move the window";
    }

    EXPECT_EQ(delivered, 1);
    ASSERT_TRUE(moved->processEvents());
    EXPECT_EQ(delivered, 2);
}

GPU_TEST_F(Window, MoveAssignmentReleasesDestinationAndRetainsEventRouting)
{
    auto destination = fungl::Window::create();
    ASSERT_TRUE(destination) << destination.error().message;
    int redraws{};
    window().handleEvent(
        [&redraws](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++redraws;
            }
        });

    *destination = std::move(window());
    EXPECT_FALSE(window().isOpen());
    window().close();
    ASSERT_TRUE(destination->isOpen());
    int count{};
    const WindowList windows{SDL_GetWindows(&count), SDL_free};
    ASSERT_TRUE(windows) << SDL_GetError();
    ASSERT_EQ(count, 1);
    EXPECT_EQ(SDL_GetWindowID(*windows), windowId());
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    EXPECT_EQ(redraws, 1);
    destination->handleEvent(nullptr);
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED)) << SDL_GetError();
    ASSERT_TRUE(destination->processEvents());
    EXPECT_FALSE(destination->isOpen());
}

GPU_TEST_F(Window, AcceptsCopyOnlyLvalueHandlers)
{
    const test::CopyOnlyHandler handler;
    window().handleEvent(handler);
    window().sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(window().isOpen());
}

GPU_TEST_F(Window, NullFunctionPointerRestoresDefaultCloseHandling)
{
    window().handleEvent([](fungl::EventWindow) {});
    void (*const handler)(fungl::EventWindow) = nullptr;
    window().handleEvent(handler);
    window().sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window().processEvents());
    EXPECT_FALSE(window().isOpen());
}

GPU_TEST_F(Window, EmptyFallibleHandlerRestoresDefaultCloseHandling)
{
    window().handleEvent([](fungl::EventWindow) {});
    const std::function<std::expected<void, fungl::Error>(fungl::EventWindow)> handler;
    window().handleEvent(handler);
    window().sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window().processEvents());
    EXPECT_FALSE(window().isOpen());
}

GPU_TEST_F(Window, ReplacingTheActiveHandlerKeepsItsCapturesAliveUntilReturn)
{
    int replacements{};
    auto token = std::make_shared<int>();
    const std::weak_ptr lifetime{token};
    window().handleEvent(
        [this, &replacements, token = std::move(token)](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::Unknown)
            {
                const std::weak_ptr active{token};
                window().handleEvent(countUnknownEvents(replacements));
                EXPECT_FALSE(active.expired());
            }
        });
    window().sendEvent(fungl::EventWindow{});
    window().sendEvent(fungl::EventWindow{});
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(lifetime.expired());
    EXPECT_EQ(replacements, 1);
}

GPU_TEST_F(Window, CanRetryAfterDeviceCreationFails)
{
    window().close();
    ASSERT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_GPU_DRIVER, "fungl-invalid-driver", SDL_HINT_OVERRIDE));
    const auto failed = fungl::Window::create();
    SDL_ResetHint(SDL_HINT_GPU_DRIVER);

    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::DeviceCreationFailed);
    EXPECT_FALSE(std::empty(failed.error().message));
    EXPECT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
    EXPECT_FALSE(window().isOpen());
    auto retry = fungl::Window::create();
    ASSERT_TRUE(retry) << retry.error().message;
    EXPECT_TRUE(SDL_WasInit(SDL_INIT_VIDEO));
    EXPECT_TRUE(retry->display());
    retry->close();
    EXPECT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
}

GPU_TEST_F(Window, RedrawsOnlyTheResizingWindowBeforePolling)
{
    int redraws{};
    int otherRedraws{};
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    second->handleEvent(
        [&otherRedraws](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++otherRedraws;
            }
        });

    window().handleEvent(
        [this, &redraws](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++redraws;
                window().clear();
                return window().display();
            }

            return {};
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED)) << SDL_GetError();
    EXPECT_EQ(redraws, 0);

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    EXPECT_EQ(redraws, 1);
    EXPECT_EQ(otherRedraws, 0);
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(redraws, 1);
}

GPU_TEST_F(Window, ReportsRedrawErrorsOnTheNextPoll)
{
    window().handleEvent(
        [](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::PresentationFailed, .message = "redraw failed"}};
            }

            return {};
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    const auto result = window().processEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::PresentationFailed);
    EXPECT_EQ(result.error().message, "redraw failed");
    EXPECT_TRUE(window().processEvents());
}

GPU_TEST_F(Window, ReportsRedrawErrorsEvenWhenTheHandlerClosesTheWindow)
{
    window().handleEvent(
        [this](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                window().close();
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::PresentationFailed, .message = "closed during redraw"}};
            }

            return {};
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    EXPECT_FALSE(window().isOpen());
    const auto result = window().processEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().message, "closed during redraw");
    EXPECT_TRUE(window().processEvents());
}

GPU_TEST_F(Window, ContainsExceptionsFromApplicationRedrawHandlers)
{
    window().handleEvent(
        [](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                throw std::runtime_error{"application callback failed"};
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    const auto result = window().processEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::EventHandlerFailed);
    EXPECT_EQ(result.error().message, "application callback failed");
    EXPECT_TRUE(window().processEvents());
}

GPU_TEST_F(Window, ReportsHandlerFailureAndPreservesLaterEvents)
{
    window().handleEvent(
        [state = std::make_unique<int>(0)](fungl::EventWindow event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::Unknown)
            {
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::EventHandlerFailed, .message = std::to_string(++*state)}};
            }

            return {};
        });

    window().sendEvent(fungl::EventWindow{});
    window().sendEvent(fungl::EventWindow{});

    for (const auto* message : {"1", "2"})
    {
        const auto result = window().processEvents();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().message, message);
    }

    EXPECT_TRUE(window().processEvents());
}

GPU_TEST_F(Window, RoutesCloseToItsOwnerAndKeepsTheOtherWindowDrawable)
{
    int closeRequests{};
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    window().handleEvent(
        [this, &closeRequests](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                ++closeRequests;
                window().close();
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(window().isOpen());
    ASSERT_TRUE(second->isOpen());
    EXPECT_EQ(closeRequests, 0);
    ASSERT_TRUE(window().processEvents());
    EXPECT_FALSE(window().isOpen());
    EXPECT_EQ(closeRequests, 1);

    second->clear();
    constexpr fungl::Triangle triangle{fungl::Vertex{.x = 10, .y = 10}, fungl::Vertex{.x = 80, .y = 10}, fungl::Vertex{.x = 10, .y = 80}};
    second->draw(triangle);
    ASSERT_TRUE(second->display());
    second->handleEvent([](const fungl::EventWindow&) {});
    second->handleEvent(nullptr);
    second->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(second->processEvents());
    EXPECT_FALSE(second->isOpen());
}
