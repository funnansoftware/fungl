#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "TestFont.h"
#include "support/CopyOnlyHandler.h"
#include "support/InputWindow.h"
#include "support/RecordCount.h"

namespace
{
    constexpr int SynchronousRedraw = 1;

    class Window : public test::InputWindow
    {
    protected:
        [[nodiscard]] auto pushWindowEvent(SDL_EventType type, Sint32 data1 = 0) const -> bool
        {
            SDL_Event event{};
            event.window.type = type;
            event.window.windowID = windowId_;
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

GPU_TEST_F(Window, CreatesAnOpenWindowAndClosesIdempotently)
{
    ASSERT_TRUE(window_->isOpen());
    ASSERT_TRUE(window_->display());
    window_->close();
    window_->close();
    EXPECT_FALSE(window_->isOpen());
    const auto size = window_->size();
    ASSERT_TRUE(size);
    EXPECT_EQ(size->width, 0);
    EXPECT_EQ(size->height, 0);
    EXPECT_TRUE(window_->processEvents());
    EXPECT_TRUE(window_->display());
}

GPU_TEST_F(Window, InputOnlyHandlerPreservesDefaultCloseBehavior)
{
    int presses{};
    window_->handleEvent(
        [&presses](const fungl::EventKeyboard& event)
        {
            if (event.key == fungl::EventKeyboard::Key::Escape)
            {
                ++presses;
            }
        });
    window_->sendEvent(fungl::EventKeyboard{.type = fungl::EventKeyboard::Type::Pressed, .key = fungl::EventKeyboard::Key::Escape});
    window_->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window_->processEvents());
    EXPECT_EQ(presses, 1);
    EXPECT_FALSE(window_->isOpen());
}

GPU_TEST_F(Window, QuitDoesNotDuplicateACloseQueuedAfterInput)
{
    int requests{};
    window_->handleEvent(
        [&requests](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                ++requests;
            }
        });
    window_->sendEvent(fungl::EventMouse{});
    window_->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    ASSERT_TRUE(SDL_PushEvent(&quit)) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    EXPECT_EQ(requests, 1);
    EXPECT_TRUE(window_->isOpen());
}

GPU_TEST_F(Window, RoutesInputToTheOwningWindowWhenAnotherPollsFirst)
{
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    std::vector<fungl::Event> received;
    int misrouted{};
    constexpr SDL_MouseID device = 0x11223344;
    window_->handleEvent(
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
    motion.motion.windowID = windowId_;
    motion.motion.which = device;
    motion.motion.x = motionX;
    ASSERT_TRUE(SDL_PushEvent(&motion)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_EQ(misrouted, 0);
    EXPECT_TRUE(std::empty(received));
    auto moved = std::move(*window_);
    ASSERT_TRUE(moved.processEvents());
    ASSERT_EQ(std::size(received), 1U);
    EXPECT_FLOAT_EQ(std::get<fungl::EventMouse>(received.front()).position.x, motionX);
}

GPU_TEST_F(Window, DrawsImmediatelyIntoThePendingFrame)
{
    std::vector<std::size_t> counts;
    const test::RecordCount record{counts};
    const fungl::Rectangle rectangle{.size = {.width = 20, .height = 10}};
    window_->draw(rectangle);
    window_->draw(record);
    window_->clear();
    window_->draw(record);
    window_->draw(rectangle);
    ASSERT_TRUE(window_->display());
    window_->draw(record);
    window_->close();
    window_->draw(record);
    EXPECT_EQ(counts, (std::vector<std::size_t>{2, 0, 0}));
}

GPU_TEST_F(Window, RedrawKeepsTheNextBatchPending)
{
    constexpr fungl::Rectangle background{.size = {.width = 80, .height = 60}};
    constexpr fungl::Triangle pending{fungl::Vertex{.x = 0, .y = 0}, fungl::Vertex{.x = 40, .y = 0}, fungl::Vertex{.x = 0, .y = 40}};
    window_->draw(background);
    ASSERT_TRUE(window_->display());

    window_->clear();
    window_->draw(pending);
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());

    std::vector<std::size_t> counts;
    window_->draw(test::RecordCount{counts});
    EXPECT_EQ(counts, (std::vector<std::size_t>{1}));
    ASSERT_TRUE(window_->display());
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
        window_->draw(fungl::Sprite{.texture = *first, .size = spriteSize});
        window_->draw(fungl::Sprite{.texture = *second, .position = middle, .size = spriteSize});
        window_->draw(fungl::Sprite{.texture = *first, .position = right, .size = spriteSize});
    }

    ASSERT_TRUE(window_->display());
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    window_->clear();
    ASSERT_TRUE(window_->display());
}

GPU_TEST_F(Window, RetainsTextForPresentationAndResizeAfterLabelDestruction)
{
    {
        constexpr float pointSize = 32;
        constexpr fungl::Point left{.x = 20, .y = 50};
        constexpr fungl::Point right{.x = 80, .y = 50};
        const auto font = fungl::Font::create(test::fontData(), pointSize);
        ASSERT_TRUE(font) << font.error().message;
        auto title = fungl::Text::create(*font, "Hello fungl!");
        auto caption = fungl::Text::create(*font, "AB");
        ASSERT_TRUE(title) << title.error().message;
        ASSERT_TRUE(caption) << caption.error().message;
        window_->draw(*title);
        caption->position = left;
        window_->draw(*caption);
        caption->position = right;
        caption->color = {.r = 0, .g = 1, .b = 0};
        window_->draw(*caption);
    }

    ASSERT_TRUE(window_->display());
    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    window_->clear();
    ASSERT_TRUE(window_->display());
}

GPU_TEST_F(Window, MoveConstructionTransfersHandlerAndQueuedEvents)
{
    int delivered{};
    window_->handleEvent(countUnknownEvents(delivered));

    window_->sendEvent(fungl::EventWindow{});
    auto moved = std::move(*window_);
    EXPECT_FALSE(window_->isOpen());
    ASSERT_TRUE(window_->processEvents());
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
    window_->handleEvent(
        [this, &moved, &delivered](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::Unknown && ++delivered == 1)
            {
                moved.emplace(std::move(*window_));
            }
        });

    window_->sendEvent(fungl::EventWindow{});
    window_->sendEvent(fungl::EventWindow{});
    ASSERT_TRUE(window_->processEvents());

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
    window_->handleEvent(
        [&redraws](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++redraws;
            }
        });

    *destination = std::move(*window_);
    EXPECT_FALSE(window_->isOpen());
    window_->close();
    ASSERT_TRUE(destination->isOpen());
    int count{};
    const WindowList windows{SDL_GetWindows(&count), SDL_free};
    ASSERT_TRUE(windows) << SDL_GetError();
    ASSERT_EQ(count, 1);
    EXPECT_EQ(SDL_GetWindowID(*windows.get()), windowId_);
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
    window_->handleEvent(handler);
    window_->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window_->processEvents());
    EXPECT_TRUE(window_->isOpen());
}

GPU_TEST_F(Window, NullFunctionPointerRestoresDefaultCloseHandling)
{
    window_->handleEvent([](fungl::EventWindow) {});
    void (*const handler)(fungl::EventWindow) = nullptr;
    window_->handleEvent(handler);
    window_->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window_->processEvents());
    EXPECT_FALSE(window_->isOpen());
}

GPU_TEST_F(Window, EmptyFallibleHandlerRestoresDefaultCloseHandling)
{
    window_->handleEvent([](fungl::EventWindow) {});
    const std::function<std::expected<void, fungl::Error>(fungl::EventWindow)> handler;
    window_->handleEvent(handler);
    window_->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window_->processEvents());
    EXPECT_FALSE(window_->isOpen());
}

GPU_TEST_F(Window, ReplacingTheActiveHandlerKeepsItsCapturesAliveUntilReturn)
{
    int replacements{};
    auto token = std::make_shared<int>();
    const std::weak_ptr lifetime{token};
    window_->handleEvent(
        [this, &replacements, token = std::move(token)](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::Unknown)
            {
                const std::weak_ptr active{token};
                window_->handleEvent(countUnknownEvents(replacements));
                EXPECT_FALSE(active.expired());
            }
        });
    window_->sendEvent(fungl::EventWindow{});
    window_->sendEvent(fungl::EventWindow{});
    ASSERT_TRUE(window_->processEvents());
    EXPECT_TRUE(lifetime.expired());
    EXPECT_EQ(replacements, 1);
}

GPU_TEST_F(Window, CanRetryAfterDeviceCreationFails)
{
    window_->close();
    ASSERT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_GPU_DRIVER, "fungl-invalid-driver", SDL_HINT_OVERRIDE));
    const auto failed = fungl::Window::create();
    SDL_ResetHint(SDL_HINT_GPU_DRIVER);

    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::DeviceCreationFailed);
    EXPECT_FALSE(std::empty(failed.error().message));
    EXPECT_FALSE(SDL_WasInit(SDL_INIT_VIDEO));
    EXPECT_FALSE(window_->isOpen());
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

    window_->handleEvent(
        [this, &redraws](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++redraws;
                window_->clear();
                return window_->display();
            }

            return {};
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED)) << SDL_GetError();
    EXPECT_EQ(redraws, 0);

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    EXPECT_EQ(redraws, 1);
    EXPECT_EQ(otherRedraws, 0);
    ASSERT_TRUE(window_->processEvents());
    EXPECT_EQ(redraws, 1);
}

GPU_TEST_F(Window, ReportsRedrawErrorsOnTheNextPoll)
{
    window_->handleEvent(
        [](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::PresentationFailed, .message = "redraw failed"}};
            }

            return {};
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    const auto result = window_->processEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::PresentationFailed);
    EXPECT_EQ(result.error().message, "redraw failed");
    EXPECT_TRUE(window_->processEvents());
}

GPU_TEST_F(Window, ReportsRedrawErrorsEvenWhenTheHandlerClosesTheWindow)
{
    window_->handleEvent(
        [this](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                window_->close();
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::PresentationFailed, .message = "closed during redraw"}};
            }

            return {};
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    EXPECT_FALSE(window_->isOpen());
    const auto result = window_->processEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().message, "closed during redraw");
    EXPECT_TRUE(window_->processEvents());
}

GPU_TEST_F(Window, ContainsExceptionsFromApplicationRedrawHandlers)
{
    window_->handleEvent(
        [](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                throw std::runtime_error{"application callback failed"};
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, SynchronousRedraw)) << SDL_GetError();
    const auto result = window_->processEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::EventHandlerFailed);
    EXPECT_EQ(result.error().message, "application callback failed");
    EXPECT_TRUE(window_->processEvents());
}

GPU_TEST_F(Window, ReportsHandlerFailureAndPreservesLaterEvents)
{
    window_->handleEvent(
        [state = std::make_unique<int>(0)](fungl::EventWindow event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::Unknown)
            {
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::EventHandlerFailed, .message = std::to_string(++*state)}};
            }

            return {};
        });

    window_->sendEvent(fungl::EventWindow{});
    window_->sendEvent(fungl::EventWindow{});

    for (const auto* message : {"1", "2"})
    {
        const auto result = window_->processEvents();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().message, message);
    }

    EXPECT_TRUE(window_->processEvents());
}

GPU_TEST_F(Window, RoutesCloseToItsOwnerAndKeepsTheOtherWindowDrawable)
{
    int closeRequests{};
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    window_->handleEvent(
        [this, &closeRequests](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                ++closeRequests;
                window_->close();
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(window_->isOpen());
    ASSERT_TRUE(second->isOpen());
    EXPECT_EQ(closeRequests, 0);
    ASSERT_TRUE(window_->processEvents());
    EXPECT_FALSE(window_->isOpen());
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
