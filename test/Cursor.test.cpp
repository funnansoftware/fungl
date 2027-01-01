#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    using Cursor = test::InputWindow;
    using fungl::CursorShape;
}

GPU_TEST_F(Cursor, SharesTheInstalledCursorAndPreservesItAcrossErrorsAndOwnerChanges)
{
    auto other = fungl::Window::create({.flags = fungl::WindowFlags::Hidden});
    ASSERT_TRUE(other) << other.error().message;
    const bool visible = SDL_CursorVisible();
    ASSERT_TRUE(window().setCursor(CursorShape::Text));
    auto* const text = SDL_GetCursor();
    ASSERT_NE(text, nullptr);
    const auto unknown = std::bit_cast<CursorShape>(std::numeric_limits<std::uint8_t>::max());
    EXPECT_FALSE(window().setCursor(unknown));
    EXPECT_EQ(SDL_GetCursor(), text);

    {
        constexpr fungl::Size size{.width = 16, .height = 16};
        const auto image = fungl::Image::create(size, fungl::Pixel{.g = 255});
        ASSERT_TRUE(image);
        EXPECT_FALSE(window().setCursor(*image, {-1, 0}));
        EXPECT_FALSE(window().setCursor(*image, {0, 16}));
        EXPECT_FALSE(window().setCursor(*image, {1.5F, 0}));
        EXPECT_FALSE(window().setCursor(*image, {std::numeric_limits<float>::quiet_NaN(), 0}));
        EXPECT_EQ(SDL_GetCursor(), text);
        ASSERT_TRUE(window().setCursor(*image, {2, 8}));
    }

    auto* const custom = SDL_GetCursor();
    ASSERT_NE(custom, nullptr);
    window().close();
    EXPECT_TRUE(window().setCursor(CursorShape::Default));
    EXPECT_EQ(SDL_GetCursor(), custom);
    ASSERT_TRUE(other->setCursor(CursorShape::Pointer));
    ASSERT_TRUE(other->setCursor(CursorShape::Default));
    EXPECT_EQ(SDL_CursorVisible(), visible);
}

GPU_TEST_F(Cursor, RejectsCaptureInRelativeModeOrForAnotherWindow)
{
    auto hidden = fungl::Window::create({.flags = fungl::WindowFlags::Hidden});
    ASSERT_TRUE(hidden) << hidden.error().message;
    EXPECT_FALSE(hidden->setMouseCaptured(true));
    EXPECT_FALSE(hidden->isMouseCaptured());
    EXPECT_TRUE(hidden->setMouseCaptured(false));

    ASSERT_TRUE(window().setRelativeMouse(true));
    EXPECT_FALSE(window().setMouseCaptured(true));
    EXPECT_FALSE(window().isMouseCaptured());
    ASSERT_TRUE(window().setRelativeMouse(false));
    window().close();
    EXPECT_TRUE(window().setMouseCaptured(true));
    EXPECT_FALSE(window().isMouseCaptured());
}

GPU_TEST_F(Cursor, NativeCaptureRequiresTheWindowWithBothMouseAndKeyboardFocus)
{
    ASSERT_TRUE(window().processEvents());
    auto* const native = SDL_GetWindowFromID(windowId());
    ASSERT_NE(native, nullptr);
    const bool focused = SDL_GetMouseFocus() == native && SDL_GetKeyboardFocus() == native;
    const auto result = window().setMouseCaptured(true);

    if (!focused)
    {
        // Test runners do not necessarily have the pointer inside this window.
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidOperation);
        EXPECT_FALSE(window().isMouseCaptured());
        return;
    }

    if (!result)
    {
        // A backend without capture support must report that, even when focused.
        EXPECT_EQ(result.error().code, fungl::ErrorCode::WindowOperationFailed);
        EXPECT_FALSE(window().isMouseCaptured());
        return;
    }

    EXPECT_TRUE(window().isMouseCaptured());
    ASSERT_TRUE(window().setMouseCaptured(false));
    EXPECT_FALSE(window().isMouseCaptured());
}
