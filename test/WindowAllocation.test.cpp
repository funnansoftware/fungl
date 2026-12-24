#include "Test.h"

import std;
import fungl;

#include "support/AllocationFailure.h"
#include "support/WindowTestAccess.h"

namespace
{
    constexpr fungl::Triangle Shape{{.x = 2, .y = 3}, {.x = 10, .y = 3}, {.x = 2, .y = 10}, fungl::Color{.r = 1}};
    constexpr fungl::RenderState Pose{.transform = {.xx = 2, .ty = 5}};
    constexpr fungl::RenderState Invalid{.transform = {.tx = std::numeric_limits<float>::infinity()}};

    enum class Site : std::uint8_t
    {
        Snapshot,
        Layer,
        Immediate
    };

    auto Prepare(Site site, fungl::Window& window, fungl::Window& spare, const fungl::RenderList& items) -> void
    {
        // Warm only the other allocation site. A fresh immediate list also
        // needs to grow on its first triangle.
        if (site == Site::Snapshot)
        {
            window.draw(fungl::RenderList{});
            window.clear();
        }
        else if (site == Site::Layer)
        {
            spare.draw(items);
            spare.clear();
        }
    }

    auto Submit(fungl::Window& window, const auto& object, bool explicitState) -> void
    {
        if (explicitState)
        {
            window.draw(object, Pose);
        }
        else
        {
            window.draw(object);
        }
    }

    auto CheckReplacement(fungl::Window& window, fungl::Window* replacement) -> void
    {
        ASSERT_EQ(window.isOpen(), replacement != nullptr);

        if (replacement != nullptr)
        {
            const auto list = test::ObservePending(window).lock();
            ASSERT_TRUE(list);
            EXPECT_TRUE(list->status());
            EXPECT_EQ(std::size(list->triangles()), 1U);
            *replacement = std::move(window);
        }
    }

    auto Interrupt(fungl::Window& window, fungl::Window* replacement, bool fail, const std::function<void()>& operation) -> void
    {
        const auto pending = test::ObservePending(window);
        ASSERT_EQ(pending.use_count(), 1);
        bool handled{};
        const auto handler = [&]
        {
            // If the lifetime guard regresses, report failure without
            // deleting storage that the interrupted operation still uses.
            if (pending.use_count() < 2)
            {
                return;
            }

            handled = true;

            if (replacement != nullptr)
            {
                window = std::move(*replacement);
            }
            else
            {
                window.close();
            }

            if (fail)
            {
                throw std::bad_alloc{};
            }
        };

        const bool threw = test::ThrowsBadAlloc(operation, 1, handler);
        ASSERT_TRUE(handled) << "Window did not retain the surface during allocation";
        EXPECT_EQ(threw, fail);
        EXPECT_TRUE(pending.expired());
        CheckReplacement(window, replacement);
    }

    auto CheckDrawLifetime(Site site, fungl::Window& spare, bool explicitState, bool replace, bool fail) -> void
    {
        auto window = fungl::Window::create();
        ASSERT_TRUE(window) << window.error().message;
        fungl::RenderList items;
        std::ignore = items.add(Shape);
        Prepare(site, *window, spare, items);
        spare.draw(Shape);
        const auto draw = [&]
        {
            if (site == Site::Immediate)
            {
                Submit(*window, Shape, explicitState);
            }
            else
            {
                Submit(*window, items, explicitState);
            }
        };
        Interrupt(*window, replace ? &spare : nullptr, fail, draw);
        spare.clear();
    }

    auto CheckLifetime(Site site) -> void
    {
        auto spare = fungl::Window::create();
        ASSERT_TRUE(spare) << spare.error().message;

        for (const bool explicitState : {false, true})
        {
            SCOPED_TRACE(explicitState ? "explicit affine" : "omitted state");

            for (const bool replace : {false, true})
            {
                SCOPED_TRACE(replace ? "replace" : "close");

                for (const bool fail : {false, true})
                {
                    SCOPED_TRACE(fail ? "throw" : "retry");
                    CheckDrawLifetime(site, *spare, explicitState, replace, fail);
                }
            }
        }
    }

    auto CheckDisplayLifetime(fungl::Window& spare, const auto& object, bool replace) -> void
    {
        SCOPED_TRACE(replace ? "replace" : "close");
        auto window = fungl::Window::create();
        ASSERT_TRUE(window) << window.error().message;
        window->draw(object, Invalid);
        spare.draw(Shape);

        // Interrupt the copy of the deferred diagnostic. The replacement's
        // marker must survive cleanup of the failed frame.
        std::expected<void, fungl::Error> result;
        Interrupt(*window, replace ? &spare : nullptr, false, [&] { result = window->display(); });
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidTransform);
        spare.clear();
    }

    // Stop at the first vector growth after the largest test shape. This
    // avoids assuming a growth rate or exposing DrawList's capacity.
    [[nodiscard]] auto FindCapacity(fungl::Window& window) -> std::size_t
    {
        const auto fill = [&]
        {
            constexpr auto growthLimit = 32768UZ;

            for (auto i = 0UZ; i < growthLimit; ++i)
            {
                window.draw(Shape);
            }
        };

        EXPECT_TRUE(test::ThrowsBadAlloc(fill));
        return std::size(test::ObservePending(window).lock()->triangles());
    }

    auto ExpectEmission(const fungl::DrawList& list, std::size_t capacity, std::span<const fungl::Triangle::Vertices> expected, bool explicitState)
        -> void
    {
        const auto triangles = list.triangles();
        ASSERT_EQ(std::size(triangles), capacity);
        const auto appended = triangles.last(std::size(expected));

        for (auto&& [actual, local] : std::views::zip(appended, expected))
        {
            for (auto&& [vertex, original] : std::views::zip(actual, local))
            {
                EXPECT_FLOAT_EQ(vertex.x, explicitState ? original.x * Pose.transform.xx : original.x);
                EXPECT_FLOAT_EQ(vertex.y, explicitState ? original.y + Pose.transform.ty : original.y);
            }
        }
    }

    auto CheckCapacity(fungl::Window& window, std::size_t capacity, const auto& object, bool explicitState) -> void
    {
        SCOPED_TRACE(explicitState ? "explicit affine" : "omitted state");
        fungl::DrawList reference;
        reference.draw(object);
        const auto expected = reference.triangles();
        ASSERT_FALSE(std::empty(expected));
        ASSERT_LE(std::size(expected), capacity);
        const auto pending = test::ObservePending(window);
        const auto draw = [&] { Submit(window, object, explicitState); };

        // Fill the prefix with a matching view so the explicit path can
        // extend the GPU transform when the shape fits.
        const auto prepare = [&](std::size_t spare)
        {
            window.clear();

            for (auto i = spare; i < capacity; ++i)
            {
                Submit(window, Shape, explicitState);
            }
        };
        prepare(std::size(expected));
        EXPECT_EQ(test::CountAllocations(draw), 0U);
        ExpectEmission(*pending.lock(), capacity, expected, explicitState);

        // A stale shape bound would grow the vector with only the window
        // owning the list. Observe the guard before throwing on that growth.
        prepare(std::size(expected) - 1);
        bool owned{};
        const auto fail = [&]
        {
            owned = pending.use_count() > 1;
            throw std::bad_alloc{};
        };
        ASSERT_TRUE(test::ThrowsBadAlloc(draw, 1, fail));
        EXPECT_TRUE(owned);
        ExpectEmission(*pending.lock(), capacity, expected.first(std::size(expected) - 1), explicitState);
    }
}

GPU_TEST(WindowAllocation, RetainsSurfaceWhileBuildingSnapshot)
{
    CheckLifetime(Site::Snapshot);
}

GPU_TEST(WindowAllocation, RetainsSurfaceWhileGrowingLayers)
{
    CheckLifetime(Site::Layer);
}

GPU_TEST(WindowAllocation, RetainsSurfaceWhileGrowingImmediateGeometry)
{
    CheckLifetime(Site::Immediate);
}

GPU_TEST(WindowAllocation, RetainsSurfaceWhileReportingInvalidTransforms)
{
    auto spare = fungl::Window::create();
    ASSERT_TRUE(spare) << spare.error().message;

    for (const bool replace : {false, true})
    {
        CheckDisplayLifetime(*spare, Shape, replace);
        CheckDisplayLifetime(*spare, fungl::RenderList{}, replace);
    }
}

GPU_TEST(WindowAllocation, BorrowsOnlyWhenBuiltInShapesFitAtTheCapacityBoundary)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    constexpr fungl::Outline border{.thickness = 1};
    // Reach the segment cap and leave all four straight edges intact.
    constexpr fungl::Rectangle rounded{.size = {.width = 200000, .height = 200000}, .outline = border, .radius = 65536};
    window->draw(rounded);
    const auto capacity = FindCapacity(*window);
    const auto check = [&](const char* name, const auto& object)
    {
        SCOPED_TRACE(name);
        CheckCapacity(*window, capacity, object, false);
        CheckCapacity(*window, capacity, object, true);
    };
    constexpr fungl::Size size{.width = 32, .height = 24};
    constexpr float radius = 16;
    constexpr float minorRadius = 12;
    auto outlined = Shape;
    outlined.outline = border;
    check("triangle", Shape);
    check("outlined triangle", outlined);
    check("line", fungl::Line{.end = {.x = 4, .y = 2}});
    check("rectangle", fungl::Rectangle{.size = size});
    check("outlined rectangle", fungl::Rectangle{.size = size, .outline = border});
    check("rounded rectangle", fungl::Rectangle{.size = size, .radius = 4});
    check("outlined rounded rectangle", rounded);
    check("circle", fungl::Circle{.radius = radius});
    check("outlined circle", fungl::Circle{.radius = radius, .outline = border});
    check("ellipse", fungl::Ellipse{.radiusX = radius, .radiusY = minorRadius});
    check("outlined ellipse", fungl::Ellipse{.radiusX = radius, .radiusY = minorRadius, .outline = border});
}

GPU_TEST(WindowAllocation, FailedRetainedSubmissionCanRetryWithoutClearing)
{
    auto spare = fungl::Window::create();
    ASSERT_TRUE(spare) << spare.error().message;

    for (const auto site : {Site::Snapshot, Site::Layer})
    {
        SCOPED_TRACE(site == Site::Snapshot ? "snapshot" : "layer");

        for (const bool explicitState : {false, true})
        {
            SCOPED_TRACE(explicitState ? "explicit affine" : "omitted state");
            auto window = fungl::Window::create();
            ASSERT_TRUE(window) << window.error().message;
            fungl::RenderList items;
            std::ignore = items.add(Shape);
            Prepare(site, *window, *spare, items);
            window->draw(Shape, Pose);
            const auto draw = [&] { Submit(*window, items, explicitState); };
            ASSERT_TRUE(test::ThrowsBadAlloc(draw));
            const auto pending = test::ObservePending(*window).lock();
            ASSERT_TRUE(pending);
            ASSERT_TRUE(pending->status());
            ASSERT_EQ(std::size(pending->triangles()), 1U);
            EXPECT_EQ(pending->triangles().front().front().x, 4);
            draw();
            EXPECT_TRUE(std::empty(pending->triangles()));
            EXPECT_TRUE(window->display());
        }
    }
}

GPU_TEST(WindowAllocation, ImmediateGrowthFailureKeepsTheFirstTriangleAndRestoresTheTransform)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto pending = test::ObservePending(*window).lock();
    ASSERT_TRUE(pending);
    window->draw(Shape);
    window->draw(Shape);

    const auto capacity = FindCapacity(*window);
    ASSERT_GE(capacity, 2U);
    window->clear();

    for (auto i = 1UZ; i < capacity; ++i)
    {
        window->draw(Shape);
    }

    constexpr fungl::Rectangle box{.position = {.x = 7, .y = 2}, .size = {.width = 9, .height = 5}};
    ASSERT_TRUE(test::ThrowsBadAlloc([&] { window->draw(box, Pose); }));
    const auto triangles = pending->triangles();
    ASSERT_EQ(std::size(triangles), capacity);
    EXPECT_EQ(triangles.front().front().x, 2);
    EXPECT_EQ(triangles.back().front().x, 14);
    EXPECT_EQ(triangles.back().front().y, 7);
    window->draw(Shape);
    ASSERT_EQ(std::size(pending->triangles()), capacity + 1);
    EXPECT_EQ(pending->triangles().back().front().x, 2);
    EXPECT_EQ(pending->triangles().back().front().y, 3);
}

namespace
{
    auto ExpectOriginalSegment(fungl::Window& window, bool priorError) -> void
    {
        const auto pending = test::ObservePending(window).lock();
        ASSERT_TRUE(pending);
        const auto triangles = pending->triangles();
        ASSERT_EQ(std::size(triangles), 1U);
        EXPECT_EQ(triangles.front().front().x, Shape.vertices.front().x);
        const auto status = pending->status();
        ASSERT_EQ(status.has_value(), !priorError);

        if (priorError)
        {
            EXPECT_EQ(status.error().code, fungl::ErrorCode::TextRenderingFailed);
        }
    }

    auto CheckFailedLayerGrowth(bool priorError) -> void
    {
        SCOPED_TRACE(priorError ? "prior text error" : "clean segment");
        auto window = fungl::Window::create();
        ASSERT_TRUE(window) << window.error().message;
        fungl::RenderList items;
        std::ignore = items.add(Shape);
        fungl::Text bad;
        bad.scale = 0;

        const auto prepare = [&]
        {
            window->draw(Shape);

            if (priorError)
            {
                window->draw(bad);
            }
        };

        // Immediate rejection records the same diagnostic without appending
        // a layer. Measure its cost instead of assuming a string allocation.
        prepare();
        const auto diagnostics = test::CountAllocations([&] { window->draw(Shape, Invalid); });
        window->clear();
        prepare();
        const auto reject = [&] { window->draw(items, Invalid); };
        ASSERT_TRUE(test::ThrowsBadAlloc(reject, diagnostics + 1));
        ExpectOriginalSegment(*window, priorError);

        reject();
        const auto result = window->display();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, priorError ? fungl::ErrorCode::TextRenderingFailed : fungl::ErrorCode::InvalidTransform);
    }
}

GPU_TEST(WindowAllocation, FailedLayerGrowthRestoresThePreviousErrorAndGeometry)
{
    CheckFailedLayerGrowth(false);
    CheckFailedLayerGrowth(true);
}

GPU_TEST(WindowAllocation, ClippedSpriteRollsBackBothTrianglesOnRunOrVertexGrowthFailure)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto image = fungl::Image::create({.width = 1, .height = 1}, fungl::Pixel{.r = 255});
    ASSERT_TRUE(image) << image.error().message;
    const auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    const fungl::Sprite sprite{.texture = *texture, .position = {.x = 3, .y = 4}, .size = {.width = 8, .height = 6}};
    constexpr fungl::Viewport pane{.position = {.x = 10, .y = 20}, .size = {.width = 80, .height = 60}};
    const auto draw = [&] { window->draw(sprite, {.viewport = pane}); };
    const auto pending = test::ObservePending(*window).lock();
    ASSERT_TRUE(pending);

    // Warm the texture run and three triangles. Only the first clip run needs to grow.
    window->draw(sprite);
    window->draw(Shape);
    window->clear();
    window->draw(Shape);
    ASSERT_TRUE(test::ThrowsBadAlloc(draw));
    ExpectOriginalSegment(*window, false);
    draw();
    ASSERT_EQ(std::size(pending->triangles()), 3U);

    // Leave one triangle free and a matching texture run to extend. Failure on
    // the second triangle must preserve the preceding sprite and its binding.
    const auto capacity = FindCapacity(*window);
    ASSERT_GE(capacity, 3U);
    window->clear();

    for (auto i = 3UZ; i < capacity; ++i)
    {
        window->draw(Shape);
    }

    window->draw(sprite);
    ASSERT_TRUE(test::ThrowsBadAlloc(draw));
    ASSERT_EQ(std::size(pending->triangles()), capacity - 1);
    EXPECT_EQ(pending->triangles().back().front().x, 3);
    draw();
    window->draw(Shape);
    const auto triangles = pending->triangles();
    ASSERT_EQ(std::size(triangles), capacity + 2);
    EXPECT_EQ(triangles[capacity - 1].front().x, 13);
    EXPECT_EQ(triangles[capacity].front().y, 24);
    EXPECT_EQ(triangles.back().front().x, Shape.vertices.front().x);
    EXPECT_TRUE(window->display());
}

namespace
{
    // Stop at a nonempty capacity boundary without assuming a particular growth factor.
    [[nodiscard]] auto FillStateStack(fungl::Window& window) -> std::size_t
    {
        constexpr fungl::RenderState step{.transform = {.tx = 1}};
        window.statePush(step);
        std::size_t depth{1};
        const auto fill = [&]
        {
            constexpr auto limit = 1024UZ;

            while (depth < limit)
            {
                window.statePush(step);
                ++depth;
            }
        };
        EXPECT_TRUE(test::ThrowsBadAlloc(fill));
        return depth;
    }
}

GPU_TEST(WindowAllocation, NestedScopeCanGrowTheStackDuringAnInterruptedPush)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    auto other = fungl::Window::create();
    ASSERT_TRUE(other) << other.error().message;
    auto depth = FillStateStack(*window);
    const auto parent = Shape.vertices.front().x + static_cast<float>(depth);
    constexpr float outerShift = 10;
    constexpr float innerShift = 20;
    fungl::RenderState state{.transform = {.tx = outerShift}};
    const auto handler = [&]
    {
        const fungl::RenderScope nested{*window, {.transform = {.tx = innerShift}}};
        window->draw(Shape);
        state = {};
        std::swap(*window, *other);
    };
    const auto push = [&]
    {
        const fungl::RenderScope outer{*window, state};
        other->draw(Shape);
    };
    ASSERT_FALSE(test::ThrowsBadAlloc(push, 1, handler));
    other->draw(Shape);

    while (depth > 0)
    {
        other->statePop();
        --depth;
    }

    other->draw(Shape);
    const auto pending = test::ObservePending(*other).lock();
    ASSERT_TRUE(pending);
    const auto triangles = pending->triangles();
    ASSERT_EQ(std::size(triangles), 4U);
    EXPECT_EQ(triangles[0].front().x, parent + innerShift);
    EXPECT_EQ(triangles[1].front().x, parent + outerShift);
    EXPECT_EQ(triangles[2].front().x, parent);
    EXPECT_EQ(triangles[3].front().x, Shape.vertices.front().x);
}

GPU_TEST(WindowAllocation, FailedStateStackGrowthPreservesTheParentAndAllowsReuse)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    auto depth = FillStateStack(*window);
    const auto drawPane = [&]
    {
        const fungl::RenderScope pane{*window, {.viewport = fungl::Viewport{.position = {.x = 10, .y = 20}, .size = {.width = 80, .height = 60}}}};
        window->draw(Shape);
        window->draw(Shape);
    };
    ASSERT_TRUE(test::ThrowsBadAlloc(drawPane));

    // Neither failed push should change the current transform or owe a pop.
    const auto pending = test::ObservePending(*window).lock();
    ASSERT_TRUE(pending);
    window->draw(Shape);
    ASSERT_EQ(std::size(pending->triangles()), 1U);
    EXPECT_EQ(pending->triangles().front().front().x, Shape.vertices.front().x + static_cast<float>(depth));
    window->clear();
    drawPane();
    window->clear();
    EXPECT_EQ(test::CountAllocations(drawPane), 0U);
    ASSERT_EQ(std::size(pending->triangles()), 2U);
    EXPECT_EQ(pending->triangles().front().front().x, 12);

    while (depth > 0)
    {
        window->statePop();
        --depth;
    }

    window->draw(Shape);
    EXPECT_EQ(pending->triangles().back().front().x, Shape.vertices.front().x);
}
