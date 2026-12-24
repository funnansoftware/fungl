#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"
#include "support/RecordCount.h"

namespace
{
    using RenderScope = test::InputWindow;
    constexpr fungl::Triangle Marker{{.x = 2, .y = 3}, {.x = 10, .y = 3}, {.x = 2, .y = 10}, fungl::Color{.r = 1}};
    constexpr fungl::RenderState Shift{.transform = {.tx = 5}};
    constexpr fungl::Viewport Pane{.position = {10, 20}, .size = {100, 80}};
    constexpr fungl::Camera Zoom{.position = fungl::Point{2, 3}, .zoom = 2};

    static_assert(!std::is_copy_constructible_v<fungl::RenderScope>);
    static_assert(!std::is_move_constructible_v<fungl::RenderScope>);
    static_assert(!std::is_copy_assignable_v<fungl::RenderScope>);
    static_assert(!std::is_move_assignable_v<fungl::RenderScope>);
    static_assert(std::is_nothrow_destructible_v<fungl::RenderScope>);
    static_assert(noexcept(std::declval<fungl::Window&>().statePop()));

    template <std::invocable<fungl::DrawList&> F>
    struct Callback
    {
        F draw;
    };

    struct Source
    {
        fungl::RenderList items;
        mutable int reads{};

        [[nodiscard]] auto renderList() const noexcept -> const fungl::RenderList&
        {
            ++reads;
            return items;
        }
    };

    auto ExpectMarkers(fungl::Window& window, std::initializer_list<fungl::Point> expected) -> void
    {
        std::vector<fungl::Point> positions;
        window.draw(Callback{[&](fungl::DrawList& list)
                             {
                                 for (const auto& triangle : list.triangles())
                                 {
                                     const auto& vertex = triangle.front();
                                     positions.push_back({vertex.x, vertex.y});
                                 }
                             }});
        EXPECT_EQ(positions, std::vector<fungl::Point>(expected));
    }

    auto ExpectFailure(fungl::Window& window, fungl::ErrorCode code) -> void
    {
        const auto failed = window.display();
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, code);
        EXPECT_FALSE(std::empty(failed.error().message));
    }
}

GPU_TEST_F(RenderScope, ExplicitManualAndScopedDrawsCaptureTheSameOverrides)
{
    fungl::RenderState view{.transform = {.tx = 4, .ty = 5}};
    view.camera = Zoom;
    view.viewport = Pane;
    window().draw(Marker, view);
    window().statePush(view);
    view = {};
    window().statePush({});
    window().statePop();
    window().draw(Marker);

    {
        // Identity camera keeps the viewport and the inherited object placement.
        const fungl::RenderScope hud{window(), {.camera = fungl::Camera{}}};
        window().draw(Marker);
    }

    window().draw(Marker);
    window().statePop();
    window().statePop();
    window().draw(Marker);

    {
        const fungl::RenderScope scoped{window(), {.transform = {.tx = 4, .ty = 5}, .viewport = Pane, .camera = Zoom}};
        window().draw(Marker);
    }

    ExpectMarkers(window(), {{68, 70}, {68, 70}, {16, 28}, {68, 70}, {2, 3}, {68, 70}});
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(RenderScope, ChildViewportResetsCameraAndObjectPlacementBeforeApplyingItsOwnFields)
{
    const fungl::RenderScope parent{window(), {.transform = {.tx = 300, .ty = 200}, .viewport = Pane, .camera = Zoom}};
    constexpr fungl::Viewport cropped{.position = {-10, -12}, .size = {81, 61}};
    constexpr fungl::RenderState child{.transform = {.tx = 10, .ty = 12}, .viewport = cropped};
    window().draw(Marker, child);

    {
        const fungl::RenderScope pane{window(), child};
        window().draw(Marker);
        // The unclipped origin is (0, 8). Zoom about the original midpoint (40.5, 30.5).
        window().draw(Marker, {.camera = fungl::Camera{.zoom = 2}});
        const auto mapping = window().viewMapping();
        ASSERT_TRUE(mapping) << mapping.error().message;
        EXPECT_EQ(mapping->size(), cropped.size);
        const auto size = window().size();
        ASSERT_TRUE(size) << size.error().message;
        EXPECT_EQ(mapping->toLocal({10, 20}, *size), fungl::Point{});
        EXPECT_FALSE(mapping->toLocal({9, 20}, *size));
        EXPECT_FALSE(mapping->toLocal({10, 19}, *size));
        EXPECT_FALSE(mapping->toLocal({81, 20}, *size));
        EXPECT_FALSE(mapping->toLocal({10, 69}, *size));
    }

    // Triangle inspection includes geometry beyond the clip.
    ExpectMarkers(window(), {{12, 23}, {12, 23}, {-16.5F, 7.5F}});
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(RenderScope, StackGrowthInsideADrawPreservesTheCaptureAndAnExceptionRestoresTheParent)
{
    window().statePush(Shift);
    const Callback composite{[&](fungl::DrawList& list)
                             {
                                 constexpr int depth = 32;

                                 for (int i = 0; i < depth; ++i)
                                 {
                                     window().statePush({.transform = {.tx = 1}});
                                 }

                                 list.draw(Marker);
                                 window().draw(Marker);

                                 for (int i = 0; i < depth; ++i)
                                 {
                                     window().statePop();
                                 }

                                 const fungl::RenderScope inset{window(), {.viewport = Pane}};
                                 window().draw(Marker);
                                 list.draw(Marker);
                                 throw std::runtime_error{"leave the inset"};
                             }};
    EXPECT_THROW(window().draw(composite), std::runtime_error);
    window().draw(Marker);
    window().statePop();
    ExpectMarkers(window(), {{7, 3}, {39, 3}, {12, 23}, {7, 3}, {7, 3}});
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(RenderScope, InvalidOverridesAreRejectedOnlyWhenUsedAndBeforeUserCode)
{
    Source source;
    std::vector<std::size_t> calls;
    const test::RecordCount record{calls};
    constexpr auto infinity = std::numeric_limits<float>::infinity();

    for (const auto& camera : {fungl::Camera{.zoom = 0}, fungl::Camera{.zoom = -1}, fungl::Camera{.rotation = infinity},
                               fungl::Camera{.position = fungl::Point{infinity, 0}}})
    {
        const fungl::RenderScope invalid{window(), {.camera = camera}};
        window().draw(Marker, {.camera = fungl::Camera{}});
        window().draw(Marker, {.viewport = Pane});
        ASSERT_TRUE(window().display());
        window().draw(record);
        window().draw(source);
        ExpectFailure(window(), fungl::ErrorCode::InvalidTransform);
    }

    constexpr fungl::RenderState invalidClip{.viewport = fungl::Viewport{.position = {0, infinity}, .size = {10, 10}}};
    window().draw(source, invalidClip);
    window().draw(record, invalidClip);
    ExpectFailure(window(), fungl::ErrorCode::InvalidClip);
    EXPECT_TRUE(std::empty(calls));
    EXPECT_EQ(source.reads, 0);

    // An empty clip is valid. Both paths still run and report captured errors.
    fungl::Text bad;
    bad.scale = 0;
    std::ignore = source.items.add(bad);
    const fungl::RenderScope empty{window(), {.viewport = fungl::Viewport{}}};
    window().draw(record);
    window().draw(source);
    ExpectFailure(window(), fungl::ErrorCode::TextRenderingFailed);
    EXPECT_EQ(calls, (std::vector<std::size_t>{0}));
    EXPECT_EQ(source.reads, 1);
}

GPU_TEST_F(RenderScope, ClearingAndDisplayingFramesPreserveTheStackAndErrorOrder)
{
    const fungl::RenderScope outer{window(), Shift};
    constexpr fungl::RenderState invalid{.camera = fungl::Camera{.zoom = 0}};
    fungl::Text bad;
    bad.scale = 0;
    fungl::RenderList items;
    std::ignore = items.add(bad);
    window().draw(items);
    window().draw(Marker, invalid);
    ExpectFailure(window(), fungl::ErrorCode::TextRenderingFailed);
    window().draw(items, invalid);
    window().draw(bad);
    ExpectFailure(window(), fungl::ErrorCode::InvalidTransform);
    window().draw(Marker, invalid);
    window().clear();
    window().draw(Marker);
    ExpectMarkers(window(), {{7, 3}});
    ASSERT_TRUE(window().display());
    window().draw(Marker);
    ExpectMarkers(window(), {{7, 3}});
}

GPU_TEST_F(RenderScope, WrapperFollowsItsOriginalSurfaceAcrossTwoWindowMoves)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other) << other.error().message;
    other->statePush({.transform = {.ty = 9}});

    {
        const fungl::RenderScope first{window(), Shift};
        std::swap(window(), *other);
        other->draw(Marker);
        window().draw(Marker);
    }

    other->draw(Marker);
    window().draw(Marker);
    window().statePop();
    ExpectMarkers(*other, {{7, 3}, {2, 3}});
    ExpectMarkers(window(), {{2, 12}, {2, 12}});
}

GPU_TEST_F(RenderScope, ClosingWithAnActiveWrapperReleasesTheSurfaceAndLeavesAReplacementAlone)
{
    auto token = std::make_shared<int>();
    const std::weak_ptr lifetime{token};
    window().handleEvent([token = std::move(token)](fungl::EventWindow) { std::ignore = token; });

    {
        const fungl::RenderScope original{window(), Shift};
        window().close();
        EXPECT_TRUE(lifetime.expired());
        window().statePush(Shift);
        window().statePop();
        const fungl::RenderScope inert{window(), Shift};
        const auto mapping = window().viewMapping();
        ASSERT_FALSE(mapping);
        EXPECT_EQ(mapping.error().code, fungl::ErrorCode::WindowOperationFailed);
        auto replacement = fungl::Window::create();
        ASSERT_TRUE(replacement) << replacement.error().message;
        window() = std::move(*replacement);
        window().statePush(Shift);
    }

    window().draw(Marker);
    window().statePop();
    ExpectMarkers(window(), {{7, 3}});
}

GPU_TEST_F(RenderScope, FixedAndResponsiveRootsUseDifferentMappingsAndSnapshotsSurvivePops)
{
    for (const auto invalid : {fungl::Size{0, 720}, fungl::Size{1280, -1}})
    {
        const auto failed = fungl::Window::create({.logicalSize = invalid});
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, fungl::ErrorCode::WindowCreationFailed);
    }

    const auto responsive = window().viewMapping();
    ASSERT_TRUE(responsive) << responsive.error().message;
    const auto size = window().size();
    ASSERT_TRUE(size) << size.error().message;
    EXPECT_EQ(responsive->size(), *size);
    constexpr fungl::Size target{1024, 768};
    constexpr fungl::Point margin{10, 10};
    EXPECT_EQ(responsive->toLocal(margin, target), margin);

    constexpr fungl::Size logical{1280, 720};
    auto game = fungl::Window::create({.logicalSize = logical});
    ASSERT_TRUE(game) << game.error().message;
    const auto root = game->viewMapping();
    ASSERT_TRUE(root) << root.error().message;
    EXPECT_EQ(root->size(), logical);
    EXPECT_FALSE(root->toLocal(margin, target));
    game->statePush({.viewport = Pane, .camera = Zoom});
    const auto saved = game->viewMapping();
    game->statePop();
    ASSERT_TRUE(saved) << saved.error().message;
    EXPECT_EQ(saved->size(), Pane.size);
    EXPECT_EQ(saved->toLocal({48, 144}, target), (fungl::Point{2, 3}));
    EXPECT_EQ(saved->toLocal({380, 60}, {1920, 720}), (fungl::Point{2, 3}));
    EXPECT_EQ(root->toLocal({380, 60}, {1920, 720}), (fungl::Point{60, 60}));
}

GPU_TEST_F(RenderScope, ResponsiveResizeRefreshesTheCameraBeforeSynchronousRedrawAndPreservesCapturedDraws)
{
    auto* const native = SDL_GetWindowFromID(windowId());
    ASSERT_NE(native, nullptr) << SDL_GetError();

    // The marker's first vertex is at the camera eye, so it follows the window midpoint.
    const fungl::RenderScope camera{window(), {.camera = Zoom}};
    const auto recorded = window().viewMapping();
    ASSERT_TRUE(recorded) << recorded.error().message;
    const auto original = recorded->size();
    window().draw(Marker);
    ASSERT_TRUE(window().display());
    window().draw(Marker);

    // Query SDL directly. Calling window().size() or viewMapping() here would
    // refresh the stack before the redraw watch has a chance to do so.
    ASSERT_TRUE(SDL_SetWindowSize(native, original.width * 3 / 4, original.height * 3 / 4)) << SDL_GetError();
    ASSERT_TRUE(SDL_SyncWindow(native)) << SDL_GetError();
    fungl::Size resized;
    ASSERT_TRUE(SDL_GetWindowSize(native, &resized.width, &resized.height)) << SDL_GetError();

    if (resized == original)
    {
        GTEST_SKIP() << "The window manager denied the resize";
    }

    // Skip display in the handler. The watch must replay the earlier frame
    // and leave both the old and the new draw pending with their own poses.
    window().handleEvent(
        [this](fungl::EventWindow event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                window().draw(Marker);
            }
        });
    constexpr int synchronousRedraw = 1;
    SDL_Event redraw{};
    redraw.window.type = SDL_EVENT_WINDOW_EXPOSED;
    redraw.window.windowID = windowId();
    redraw.window.data1 = synchronousRedraw;
    ASSERT_TRUE(SDL_PushEvent(&redraw)) << SDL_GetError();
    window().handleEvent(nullptr);

    const auto midpoint = [](fungl::Size size)
    { return fungl::Point{static_cast<float>(size.width) * 0.5F, static_cast<float>(size.height) * 0.5F}; };
    const auto before = midpoint(original);
    const auto after = midpoint(resized);
    ExpectMarkers(window(), {before, after});
    const auto active = window().viewMapping();
    ASSERT_TRUE(active) << active.error().message;
    EXPECT_EQ(active->toLocal(after, resized), Zoom.position);
    const fungl::Point replayPoint{Zoom.position->x + (after.x - before.x) / Zoom.zoom, Zoom.position->y + (after.y - before.y) / Zoom.zoom};
    EXPECT_EQ(recorded->toLocal(after, resized), replayPoint);
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(window().display());
}
