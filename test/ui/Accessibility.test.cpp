#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.ui;

namespace
{
    namespace ui = fungl::ui;
    using fungl::Point;
    using fungl::Rectangle;
    using fungl::Transform2D;
    using fungl::scene::NodeId;
    using fungl::scene::Pick;
    constexpr fungl::Size Size{.width = 480, .height = 180};
    constexpr Rectangle Box{.size = {.width = 40, .height = 40}};
    constexpr Point Center{.x = Box.bounds().right / 2, .y = Box.bounds().bottom / 2};
    constexpr float Step = 60;

    auto QueryPoints() -> std::vector<Point>
    {
        constexpr auto edge = Box.bounds().right;
        constexpr auto side = 12;
        constexpr auto spacing = 8;
        std::vector<Point> points{{.x = std::nextafter(edge, 0.0F), .y = Center.y},
                                  {.x = edge, .y = Center.y},
                                  {.x = std::nextafter(edge, edge + 1), .y = Center.y},
                                  {.x = edge, .y = Center.y}};

        for (int row = 0; row < side; ++row)
        {
            for (int column = 0; column < side; ++column)
            {
                points.push_back({.x = static_cast<float>(column * spacing), .y = static_cast<float>(row * spacing)});
            }
        }

        return points;
    }

    struct Accessibility : testing::Test
    {
        fungl::scene::Scene scene;
        ui::Controls controls{scene};
        const ui::View view{.size = Size, .mapping = fungl::ViewMapping{Size}};

        auto button(float x) -> ui::ControlId
        {
            const auto id = controls.add(controls.root(), ui::Button{.name = "Command"});

            if (!id)
            {
                ADD_FAILURE() << id.error().message;
                return {};
            }

            EXPECT_TRUE(controls.arrange(*id, {.left = x, .top = 0, .right = x + Box.bounds().right, .bottom = Box.bounds().bottom}));
            return *id;
        }

        auto expectFallback(std::size_t count) -> void
        {
            ASSERT_TRUE(controls.layout(view));
            const std::vector<Point> positions(count, Center);
            EXPECT_FALSE(fungl::detail::SceneQueries::candidates(scene, positions, Size, view.mapping));
        }

        auto compareCandidates(std::span<const Point> positions) const -> void
        {
            const auto grouped = fungl::detail::SceneQueries::candidates(scene, positions, Size, view.mapping);

            if (!grouped)
            {
                FAIL() << "Expected ordinary query sizes to use the shared traversal";
            }

            ASSERT_EQ(std::size(*grouped), std::size(positions));

            for (const auto& [point, hits] : std::views::zip(positions, *grouped))
            {
                std::vector<Pick> expected;
                std::ignore = scene.pick(point, Size, view.mapping,
                                         [&](NodeId id, Point local)
                                         {
                                             expected.push_back({.id = id, .local = local});
                                             return false;
                                         });
                const auto same = [](const Pick& a, const Pick& b) { return a.id == b.id && a.local == b.local; };
                EXPECT_TRUE(std::ranges::equal(hits, expected, same)) << "Point " << point.x << ", " << point.y;
            }
        }
    };
}

UNIT_TEST_F(Accessibility, MatchesIndividualPicksThroughMasksAndExtremeTransforms)
{
    const auto root = scene.root();
    ASSERT_TRUE(scene.add(root, Box));
    const auto pane = scene.addGroup(root);
    ASSERT_TRUE(pane);
    const fungl::Viewport inset{
        .position = {.x = 8, .y = 4}, .size = {.width = 100, .height = 100}, .mask = fungl::CircleMask{.center = {.x = 40, .y = 40}, .radius = 32}};
    ASSERT_TRUE(scene.setViewport(*pane, inset));
    const auto leaf = scene.add(*pane, Box);
    ASSERT_TRUE(leaf);

    const auto rotated = Transform2D::translation({.x = 40, .y = 10}) * Transform2D::rotation(37);
    const auto reflected = Transform2D{.xx = -2, .xy = .25F, .yx = -.5F, .yy = 2, .tx = 60, .ty = 10};
    const auto tiny = Transform2D{.xx = 1e-25F, .yy = 1e-25F, .tx = 32, .ty = 16};
    const auto large = Transform2D{.xx = 1e25F, .yy = 1e25F, .tx = -1e25F, .ty = -1e25F};
    const auto points = QueryPoints();

    for (auto transform : {Transform2D{}, rotated, reflected, tiny, large, Transform2D::scaling(0, 1)})
    {
        ASSERT_TRUE(scene.setTransform(*leaf, transform));
        compareCandidates(points);
    }
}

UNIT_TEST_F(Accessibility, EditsDuringAPredicateAffectTheNextCenterOnly)
{
    const auto first = button(0);
    std::ignore = button(Step);
    const auto third = button(2 * Step);
    const auto frame = scene.add(scene.root(), Box);
    const auto front = scene.add(scene.root(), Box);
    ASSERT_TRUE(frame && front);
    std::vector<NodeId> calls;
    const auto predicate = [&](NodeId id, Point local)
    {
        calls.push_back(id);
        EXPECT_EQ(local, Center);

        if (id == *front)
        {
            EXPECT_TRUE(scene.remove(id));
            EXPECT_TRUE(scene.setTransform(*frame, Transform2D::translation({.x = Step})));
            return true;
        }

        return std::size(calls) == 3;
    };
    ASSERT_TRUE(controls.setHitTest(predicate));
    const auto nodes = controls.accessibility(view);
    ASSERT_TRUE(nodes);
    EXPECT_EQ(calls, (std::vector{*front, *frame, *frame}));
    ASSERT_EQ(std::size(*nodes), 2UZ);
    EXPECT_EQ(nodes->front().target.id, first);
    EXPECT_EQ(nodes->back().target.id, third);
}

UNIT_TEST_F(Accessibility, AbortsAtAThrowingPredicateAndCanRetry)
{
    std::ignore = button(0);
    std::ignore = button(Step);
    std::ignore = button(2 * Step);
    ASSERT_TRUE(scene.add(scene.root(), Rectangle{.size = Size}));
    int calls{};
    const auto predicate = [&](NodeId, Point)
    {
        if (++calls == 2)
        {
            throw std::runtime_error{"interrupted"};
        }
        return false;
    };
    ASSERT_TRUE(controls.setHitTest(predicate));
    EXPECT_FALSE(controls.accessibility(view));
    EXPECT_EQ(calls, 2);
    const auto nodes = controls.accessibility(view);
    ASSERT_TRUE(nodes);
    EXPECT_EQ(std::size(*nodes), 3UZ);
    EXPECT_EQ(calls, 5);
}

UNIT_TEST_F(Accessibility, DenseOverlapFallsBackWithoutDuplicatingPredicates)
{
    constexpr auto count = 260UZ;
    ui::ControlId top;

    for (std::size_t i = 0; i < count; ++i)
    {
        top = button(0);
    }

    ASSERT_TRUE(scene.add(scene.root(), Box));
    expectFallback(count);
    std::size_t calls{};
    ASSERT_TRUE(controls.setHitTest(
        [&](NodeId, Point)
        {
            ++calls;
            return false;
        }));
    const auto nodes = controls.accessibility(view);
    ASSERT_TRUE(nodes);
    EXPECT_EQ(calls, count);
    ASSERT_EQ(std::size(*nodes), 1UZ);
    EXPECT_EQ(nodes->front().target.id, top);
}
