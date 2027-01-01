#include "Test.h"

import std;
import fungl;
import fungl.scene;

namespace
{
    using fungl::Bounds;
    using fungl::Camera;
    using fungl::CircleMask;
    using fungl::ErrorCode;
    using fungl::Point;
    using fungl::ShaderBinding;
    using fungl::Transform2D;
    using fungl::ViewMapping;
    using fungl::Viewport;
    using fungl::scene::NodeId;
    using fungl::scene::RenderOrder;
    using fungl::scene::Scene;
    using fungl::scene::TransformEdit;

    static_assert(std::copyable<NodeId> && std::equality_comparable<NodeId>);
    static_assert(!std::is_copy_constructible_v<Scene> && !std::is_copy_assignable_v<Scene>);
    static_assert(std::is_nothrow_move_constructible_v<Scene> && std::is_nothrow_move_assignable_v<Scene>);
    static_assert(fungl::RenderListSource<Scene> && !fungl::Drawable<Scene>);

    constexpr fungl::Rectangle Box{.size = {.width = 20, .height = 10}};
    constexpr fungl::Size Canvas{.width = 100, .height = 80};
    constexpr Viewport Inset{.position = {.x = 31, .y = -8}, .size = {.width = 121, .height = 73}};
    constexpr Camera Follow{.position = fungl::Point{.x = 17, .y = 31}, .rotation = 45, .zoom = 2};
    constexpr Transform2D Shift{.tx = 7};
    constexpr Transform2D Stretch{.xx = 2};

    template <typename F>
    struct Capture
    {
        F draw;
    };

    template <typename T>
    auto ExpectError(const std::expected<T, fungl::Error>& result, ErrorCode code) -> void
    {
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, code);
        EXPECT_FALSE(std::empty(result.error().message));
    }

    auto ExpectPick(std::optional<fungl::scene::Pick> hit, NodeId id, std::optional<Point> local = {}) -> void
    {
        if (!hit)
        {
            FAIL() << "Expected a scene hit";
        }

        EXPECT_EQ(hit->id, id);

        if (local)
        {
            EXPECT_EQ(hit->local, *local);
        }
    }

    auto ExpectSiblingLinks(const Scene& scene, NodeId parent, std::optional<NodeId> next, std::span<const NodeId> expected) -> void
    {
        for (const auto id : expected)
        {
            ASSERT_EQ(next, id);
            const auto child = scene.node(id);
            ASSERT_TRUE(child);
            EXPECT_EQ(child->parent, parent);
            next = child->nextSibling;
        }

        EXPECT_FALSE(next);
    }

    // Check both ways to traverse the tree, including the links at either end.
    auto ExpectChildren(const Scene& scene, NodeId parent, const std::vector<NodeId>& expected) -> void
    {
        const auto children = scene.children(parent);
        ASSERT_TRUE(children);
        EXPECT_EQ(*children, expected);
        const auto info = scene.node(parent);
        ASSERT_TRUE(info);
        ExpectSiblingLinks(scene, parent, info->firstChild, expected);
    }

    auto ExpectPlacement(const Scene& scene, NodeId id, Transform2D local, Transform2D world, bool visible, bool effective) -> void
    {
        const auto node = scene.node(id);
        ASSERT_TRUE(node);
        EXPECT_EQ(node->localTransform, local);
        EXPECT_EQ(node->worldTransform, world);
        EXPECT_EQ(node->visible, visible);
        EXPECT_EQ(node->effectivelyVisible, effective);
    }

    auto ExpectLocalView(const Scene& scene, NodeId id, std::optional<Viewport> viewport, std::optional<Camera> camera,
                         const std::optional<ShaderBinding>& shader = {}) -> void
    {
        const auto node = scene.node(id);
        ASSERT_TRUE(node);
        EXPECT_EQ(node->viewport, viewport);
        EXPECT_EQ(node->camera, camera);
        EXPECT_EQ(node->shader, shader);
    }

    auto ExpectRenderOrder(const Scene& scene, NodeId id, RenderOrder expected) -> void
    {
        const auto node = scene.node(id);
        ASSERT_TRUE(node);
        EXPECT_EQ(node->renderOrder, expected);
    }

    auto ExpectBatchOnEmptyScene(Scene& scene, NodeId invalid) -> void
    {
        EXPECT_TRUE(scene.setTransforms({}));
        ExpectError(scene.setTransforms(std::array{TransformEdit{.id = invalid, .local = Shift}}), ErrorCode::InvalidNodeId);
    }

    auto ExpectReusable(Scene& scene, NodeId oldRoot) -> void
    {
        EXPECT_TRUE(std::empty(scene));
        // The moved-from scene must support inspection and new additions immediately.
        EXPECT_TRUE(std::empty(scene.renderList())); // NOLINT(clang-analyzer-cplusplus.Move)
        EXPECT_FALSE(scene.contains(oldRoot));
        ExpectBatchOnEmptyScene(scene, oldRoot);
        const auto freshRoot = scene.root();
        EXPECT_NE(freshRoot, oldRoot);
        ExpectLocalView(scene, freshRoot, {}, {});
        ExpectRenderOrder(scene, freshRoot, RenderOrder::Painter);
        ASSERT_TRUE(scene.add(freshRoot, Box));
        EXPECT_EQ(std::size(scene.renderList()), 1U);
    }
}

UNIT_TEST(Scene, KeepsTheRootAndResetsItsPropertiesOnClear)
{
    Scene scene;
    const auto root = scene.root();
    const auto* list = &scene.renderList();
    EXPECT_TRUE(std::empty(scene));
    EXPECT_TRUE(scene.contains(root));
    const auto info = scene.node(root);
    ASSERT_TRUE(info);
    EXPECT_TRUE(info->isGroup);
    EXPECT_FALSE(info->parent);
    EXPECT_FALSE(info->nextSibling);
    ExpectChildren(scene, root, {});
    ExpectPlacement(scene, root, {}, {}, true, true);

    constexpr Transform2D offset{.tx = 30};
    ASSERT_TRUE(scene.setRenderOrder(root, RenderOrder::Optimized));
    ASSERT_TRUE(scene.setShader(root, ShaderBinding{}));
    ASSERT_TRUE(scene.setViewport(root, Inset));
    ASSERT_TRUE(scene.setCamera(root, Follow));
    ASSERT_TRUE(scene.setTransform(root, offset));
    ASSERT_TRUE(scene.setVisible(root, false));
    ExpectLocalView(scene, root, Inset, Follow, ShaderBinding{});
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    const auto leaf = scene.add(*group, fungl::Rectangle{});
    ASSERT_TRUE(leaf);
    ExpectPlacement(scene, *leaf, {}, offset, true, false);
    EXPECT_EQ(std::size(scene), 2U);
    EXPECT_EQ(std::size(*list), 1U);
    scene.clear();
    EXPECT_EQ(scene.root(), root);
    EXPECT_TRUE(scene.contains(root));
    EXPECT_FALSE(scene.contains(*group));
    EXPECT_FALSE(scene.contains(*leaf));
    EXPECT_TRUE(std::empty(scene));
    EXPECT_EQ(&scene.renderList(), list);
    EXPECT_TRUE(std::empty(*list));
    ExpectChildren(scene, root, {});
    ExpectPlacement(scene, root, {}, {}, true, true);
    ExpectLocalView(scene, root, {}, {});
    ExpectRenderOrder(scene, root, RenderOrder::Painter);
    ASSERT_TRUE(scene.add(root, Box));
}

UNIT_TEST(Scene, PicksWithInversePlacementAndHalfOpenLocalEdges)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto group = scene.addGroup(scene.root());
    ASSERT_TRUE(group);
    const auto leaf = scene.add(*group, Box);
    ASSERT_TRUE(leaf);
    constexpr Transform2D offset{.tx = 10, .ty = 20};
    ASSERT_TRUE(scene.setTransform(*group, offset));
    ASSERT_TRUE(scene.setTransform(*leaf, {.xy = 1}));

    constexpr Bounds projected{.left = 10, .top = 20, .right = 40, .bottom = 30};
    constexpr Point leftEdge{.x = 15, .y = 25};
    constexpr Point localEdge{.y = 5};
    EXPECT_EQ(scene.localBounds(*leaf), Box.bounds());
    EXPECT_EQ(scene.bounds(*leaf, Canvas, view), projected);
    ExpectPick(scene.pick(leftEdge, Canvas, view), *leaf, localEdge);

    // Both points lie inside the projected box but outside the sheared rectangle.
    EXPECT_FALSE(scene.pick({.x = 14, .y = 25}, Canvas, view));
    EXPECT_FALSE(scene.pick({.x = 35, .y = 25}, Canvas, view));
    EXPECT_FALSE(scene.pick({.x = 20, .y = 30}, Canvas, view));
    EXPECT_FALSE(scene.pick(leftEdge, {}, view));
    EXPECT_EQ(scene.bounds(*leaf, {}, view), Bounds{});
}

UNIT_TEST(Scene, MapsNodeCoordinatesThroughViewportCameraAndWindowFitBeforeClipping)
{
    Scene scene;
    const auto pane = scene.addGroup(scene.root());
    ASSERT_TRUE(pane);
    const auto leaf = scene.add(*pane, Box);
    ASSERT_TRUE(leaf);
    ASSERT_TRUE(scene.setTransform(scene.root(), Transform2D::scaling(0, 0)));
    ASSERT_TRUE(scene.setViewport(*pane, Viewport{.position = {10, 4}, .size = {20, 20}}));
    ASSERT_TRUE(scene.setCamera(*pane, Camera{.position = Point{}, .zoom = 2}));
    ASSERT_TRUE(scene.setTransform(*pane, {.tx = 4, .ty = 2}));
    ASSERT_TRUE(scene.setTransform(*leaf, {.tx = -2}));

    const ViewMapping view{Canvas, Canvas};
    EXPECT_FALSE(ViewMapping{Canvas}.logicalSize());
    EXPECT_EQ(view.logicalSize(), Canvas);
    const auto groupView = scene.viewMapping(*pane, view);
    const auto leafView = scene.viewMapping(*leaf, view);
    ASSERT_TRUE(groupView);
    ASSERT_TRUE(leafView);
    constexpr fungl::Size window{.width = 200, .height = 200};
    EXPECT_EQ(groupView->logicalSize(), Canvas);
    EXPECT_EQ(groupView->windowTransform(window), (Transform2D{.xx = 4, .yy = 4, .tx = 56, .ty = 56}));
    EXPECT_EQ(leafView->windowTransform(window), (Transform2D{.xx = 4, .yy = 4, .tx = 48, .ty = 56}));
    EXPECT_EQ(leafView->toWindow(Box.bounds(), window), (Bounds{48, 56, 60, 68}));
    EXPECT_EQ(scene.bounds(*leaf, window, view), leafView->toWindow(Box.bounds(), window));
    EXPECT_EQ(leafView->toLocal({52, 60}, window), (Point{1, 1}));
    EXPECT_FALSE(leafView->toLocal({60, 60}, window));
}

UNIT_TEST(Scene, InheritedViewsFollowBoundaryChangesAndReparenting)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto left = scene.addGroup(scene.root());
    const auto right = scene.addGroup(scene.root());
    ASSERT_TRUE(left && right);
    const auto branch = scene.addGroup(*left);
    ASSERT_TRUE(branch);
    const auto inner = scene.addGroup(*branch);
    const auto sibling = scene.add(*branch, Box);
    ASSERT_TRUE(inner && sibling);
    const auto leaf = scene.add(*inner, Box);
    ASSERT_TRUE(leaf);

    ASSERT_TRUE(scene.setViewport(*left, Inset));
    ASSERT_TRUE(scene.setCamera(*inner, Follow));
    const auto inset = view.nested({.viewport = Inset});
    EXPECT_EQ(scene.viewMapping(*leaf, view), inset.nested({.camera = Follow}));
    EXPECT_EQ(scene.viewMapping(*sibling, view), inset);
    ASSERT_TRUE(scene.setCamera(*left, Follow));
    ASSERT_TRUE(scene.setViewport(*left, std::nullopt));
    EXPECT_EQ(scene.viewMapping(*sibling, view), view.nested({.camera = Follow}));

    ASSERT_TRUE(scene.setViewport(*right, Inset));
    ASSERT_TRUE(scene.reparent(*branch, *right));
    EXPECT_EQ(scene.viewMapping(*leaf, view), inset.nested({.camera = Follow}));
    EXPECT_EQ(scene.viewMapping(*sibling, view), inset);
    ASSERT_TRUE(scene.setCamera(*inner, std::nullopt));
    EXPECT_EQ(scene.viewMapping(*leaf, view), inset);
    ASSERT_TRUE(scene.setViewport(*right, std::nullopt));
    EXPECT_EQ(scene.viewMapping(*leaf, view), view);
    EXPECT_EQ(scene.viewMapping(*sibling, view), view);
}

UNIT_TEST(Scene, NodeKeysSurviveMovesButNeverAddressReplacements)
{
    Scene scene;
    const auto group = scene.addGroup(scene.root());
    ASSERT_TRUE(group);
    const std::unordered_set<NodeId> keys{scene.root(), *group};
    Scene moved{std::move(scene)};
    EXPECT_TRUE(keys.contains(moved.root()));
    ASSERT_TRUE(moved.remove(*group));
    const auto replacement = moved.addGroup(moved.root());
    ASSERT_TRUE(replacement);
    EXPECT_FALSE(keys.contains(*replacement));
}

UNIT_TEST(Scene, PicksInReversePainterOrderAfterGroupAndLeafEdits)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto root = scene.root();
    const auto layer = scene.addGroup(root);
    ASSERT_TRUE(layer);
    const auto first = scene.add(*layer, Box);
    const auto second = scene.add(*layer, Box);
    const auto overlay = scene.add(root, Box);
    ASSERT_TRUE(first && second && overlay);
    const auto expectTop = [&](NodeId expected) { ExpectPick(scene.pick({}, Canvas, view), expected); };

    expectTop(*overlay);
    ASSERT_TRUE(scene.moveBefore(*overlay, *layer));
    ASSERT_TRUE(scene.setRenderOrder(*layer, RenderOrder::Optimized));
    expectTop(*second);
    ASSERT_TRUE(scene.setVisible(*second, false));
    expectTop(*first);
    ASSERT_TRUE(scene.setVisible(*layer, false));
    expectTop(*overlay);
    EXPECT_EQ(scene.bounds(*first, Canvas, view), Bounds{});
    EXPECT_EQ(scene.localBounds(*first), Box.bounds());
    ASSERT_TRUE(scene.reparent(*overlay, *layer));
    EXPECT_FALSE(scene.pick({}, Canvas, view));
    EXPECT_EQ(scene.bounds(root, Canvas, view), Bounds{});
}

UNIT_TEST(Scene, CustomHitShapeCanPassACornerThroughToTheLeafBehind)
{
    Scene scene;
    const ViewMapping view{Canvas};
    constexpr fungl::Circle disk{.center = {.x = 5, .y = 5}, .radius = 5};
    const auto back = scene.add(scene.root(), Box);
    const auto front = scene.add(scene.root(), disk);
    ASSERT_TRUE(back && front);
    ASSERT_TRUE(scene.setTransform(*front, {.tx = 4}));
    EXPECT_EQ(scene.localBounds(*front), (Bounds{.right = 10, .bottom = 10}));
    const auto accepts = [&](NodeId id, Point local) { return id != *front || fungl::Distance(local, disk.center) <= disk.radius; };

    constexpr Point corner{.x = 5, .y = 1};
    constexpr Point nearRim{.x = 13, .y = 5};
    constexpr Point localRim{.x = 9, .y = 5};
    ExpectPick(scene.pick(corner, Canvas, view), *front);
    ExpectPick(scene.pick(corner, Canvas, view, accepts), *back);
    ExpectPick(scene.pick(nearRim, Canvas, view, accepts), *front, localRim);
}

UNIT_TEST(Scene, CustomHitTestCannotReturnARemovedNodeOrItsReplacement)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto back = scene.add(scene.root(), Box);
    const auto front = scene.add(scene.root(), Box);
    ASSERT_TRUE(back && front);
    const auto removeFront = [&](NodeId id, Point)
    {
        if (id == *front)
        {
            EXPECT_TRUE(scene.remove(id));
            EXPECT_TRUE(scene.add(scene.root(), Box));
        }

        return true;
    };

    ExpectPick(scene.pick({}, Canvas, view, removeFront), *back);
}

UNIT_TEST(Scene, NestedViewportRestartsASingularParentButKeepsItsClip)
{
    Scene scene;
    const auto root = scene.root();
    constexpr Viewport outer{.position = {.x = 10, .y = 5}, .size = {.width = 26, .height = 26}};
    constexpr Viewport inner{.position = {.x = 6, .y = 3}, .size = {.width = 40, .height = 20}};
    ASSERT_TRUE(scene.setViewport(root, outer));
    ASSERT_TRUE(scene.setTransform(root, {.xy = 1, .yx = 1}));
    const auto pane = scene.addGroup(root);
    ASSERT_TRUE(pane);
    const auto leaf = scene.add(*pane, Box);
    ASSERT_TRUE(leaf);
    const ViewMapping view{Canvas, Canvas};
    EXPECT_EQ(scene.bounds(*leaf, Canvas, view), Bounds{});
    EXPECT_FALSE(scene.pick({.x = 16, .y = 11}, Canvas, view));

    ASSERT_TRUE(scene.setCamera(root, Follow));
    ASSERT_TRUE(scene.setViewport(*pane, inner));
    EXPECT_EQ(scene.bounds(*pane, Canvas, view), (Bounds{.left = 16, .top = 8, .right = 36, .bottom = 18}));
    constexpr Camera zoom{.position = Point{.x = 15, .y = 5}, .zoom = 2};
    ASSERT_TRUE(scene.setCamera(*pane, zoom));

    // Resizing doubles the logical scale and adds a 20-unit top margin.
    constexpr fungl::Size larger{.width = 200, .height = 200};
    constexpr Bounds clipped{.left = 32, .top = 36, .right = 72, .bottom = 76};
    constexpr Point localCorner{.x = 5};
    EXPECT_EQ(scene.bounds(root, larger, view), clipped);
    EXPECT_EQ(scene.bounds(*leaf, larger, view), clipped);
    ExpectPick(scene.pick({.x = clipped.left, .y = clipped.top}, larger, view), *leaf, localCorner);
    EXPECT_FALSE(scene.pick({.x = 31, .y = 36}, larger, view));
    EXPECT_FALSE(scene.pick({.x = 72, .y = 36}, larger, view));
}

UNIT_TEST(Scene, CircleMaskKeepsPartialSymbolsAndPassesClippedHitsToTheLayerBehind)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto background = scene.add(scene.root(), fungl::Rectangle{.size = Canvas});
    const auto pane = scene.addGroup(scene.root());
    ASSERT_TRUE(background && pane);
    constexpr Viewport radar{
        .position = {.x = 10, .y = 20}, .size = {.width = 60, .height = 40}, .mask = CircleMask{.center = {.x = 25, .y = 20}, .radius = 15}};
    ASSERT_TRUE(scene.setViewport(*pane, radar));
    const auto symbol = scene.add(*pane, Box);
    const auto corner = scene.add(*pane, fungl::Rectangle{.position = {.x = 10, .y = 5}, .size = {.width = 3, .height = 3}});
    ASSERT_TRUE(symbol && corner);
    ASSERT_TRUE(scene.setTransform(*symbol, {.tx = 35, .ty = 15}));

    // The symbol extends past the rim at (50, 40). The small corner lies entirely outside the disk.
    EXPECT_EQ(scene.localBounds(*symbol), Box.bounds());
    const auto visible = scene.bounds(*symbol, Canvas, view);
    ASSERT_TRUE(visible);
    EXPECT_TRUE(visible->encloses({.left = 45, .top = 36, .right = 49, .bottom = 44}));
    EXPECT_EQ(scene.bounds(*corner, Canvas, view), Bounds{});
    EXPECT_EQ(scene.bounds(*pane, Canvas, view), *visible);
    constexpr Point inside{.x = 49, .y = 40};
    constexpr Point rim{.x = 50, .y = 40};
    constexpr Point outside{.x = 51, .y = 40};
    constexpr Point clipped{.x = 21, .y = 26};
    constexpr Point origin{.x = 45, .y = 35};
    EXPECT_TRUE(visible->contains(rim));
    ExpectPick(scene.pick(inside, Canvas, view), *symbol, inside - origin);
    ExpectPick(scene.pick(rim, Canvas, view), *symbol, rim - origin);
    ExpectPick(scene.pick(outside, Canvas, view), *background, outside);
    ExpectPick(scene.pick(clipped, Canvas, view), *background, clipped);

    ASSERT_TRUE(scene.setViewport(*pane, Viewport{.position = radar.position, .size = radar.size}));
    ExpectPick(scene.pick(outside, Canvas, view), *symbol, outside - origin);
    ExpectPick(scene.pick(clipped, Canvas, view), *corner);
}

UNIT_TEST(Scene, NonpositiveCircleRadiusClipsTheEntireGroupIncludingTheCenter)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto root = scene.root();
    ASSERT_TRUE(scene.add(root, Box));
    constexpr Point center{.x = 10, .y = 5};

    for (const auto radius : {0.0F, -1.0F})
    {
        const Viewport pane{.size = Canvas, .mask = CircleMask{.center = center, .radius = radius}};
        ASSERT_TRUE(scene.setViewport(root, pane));
        ExpectLocalView(scene, root, pane, {});
        EXPECT_FALSE(scene.pick(center, Canvas, view));
        EXPECT_EQ(scene.bounds(root, Canvas, view), Bounds{});
    }
}

UNIT_TEST(Scene, PicksThroughACameraOnlyGroupAndReturnsToTheOuterView)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto below = scene.add(scene.root(), Box);
    const auto world = scene.addGroup(scene.root());
    ASSERT_TRUE(below && world);
    const auto empty = scene.add(*world, fungl::Rectangle{});
    const auto leaf = scene.add(*world, Box);
    ASSERT_TRUE(empty && leaf);
    ASSERT_TRUE(scene.setCamera(*world, Camera{.position = Point{}, .zoom = 2}));

    // World zero lies in the middle of the canvas. The empty sibling must not stretch the group's box.
    constexpr Bounds placed{.left = 50, .top = 40, .right = 90, .bottom = 60};
    constexpr Point inside{.x = 5, .y = 5};
    constexpr Point shown{.x = 60, .y = 50};
    EXPECT_EQ(scene.bounds(*leaf, Canvas, view), placed);
    EXPECT_EQ(scene.bounds(*world, Canvas, view), placed);
    ExpectPick(scene.pick(shown, Canvas, view), *leaf, inside);
    ExpectPick(scene.pick(inside, Canvas, view), *below, inside);
}

UNIT_TEST(Scene, CustomHitTestSkipsANodeRemovedByAnEarlierCall)
{
    Scene scene;
    const auto back = scene.add(scene.root(), Box);
    const auto front = scene.add(scene.root(), Box);
    ASSERT_TRUE(back && front);
    std::vector<NodeId> asked;
    const auto removeBack = [&](NodeId id, Point)
    {
        asked.push_back(id);
        EXPECT_TRUE(scene.remove(*back));
        return false;
    };
    EXPECT_FALSE(scene.pick({}, Canvas, ViewMapping{Canvas}, removeBack));
    EXPECT_EQ(asked, std::vector{*front});
}

UNIT_TEST(Scene, NonfiniteGeometryHasNoBox)
{
    Scene scene;
    constexpr auto invalid = std::numeric_limits<float>::quiet_NaN();
    const auto leaf = scene.add(scene.root(), fungl::Triangle{{.x = 0, .y = 0}, {.x = invalid, .y = 0}, {.x = 10, .y = 10}, {}});
    ASSERT_TRUE(leaf);
    EXPECT_EQ(scene.localBounds(*leaf), Bounds{});
}

UNIT_TEST(Scene, NonfiniteTriangleLeavesTheRestPickable)
{
    // The renderer drops only the bad triangle, so the drawn part keeps its box.
    Scene scene;
    constexpr auto invalid = std::numeric_limits<float>::quiet_NaN();
    constexpr fungl::Triangle good{{.x = 0, .y = 0}, {.x = 10, .y = 0}, {.x = 0, .y = 10}, {}};
    constexpr fungl::Triangle bad{{.x = 0, .y = 0}, {.x = invalid, .y = 0}, {.x = 90, .y = 90}, {}};
    const Capture draw{[&](fungl::DrawList& list)
                       {
                           list.draw(good);
                           list.draw(bad);
                       }};
    const auto leaf = scene.add(scene.root(), draw);
    ASSERT_TRUE(leaf);
    EXPECT_EQ(scene.localBounds(*leaf), (Bounds{.left = 0, .top = 0, .right = 10, .bottom = 10}));
    ExpectPick(scene.pick({.x = 2, .y = 2}, Canvas, ViewMapping{Canvas}), *leaf);
}

UNIT_TEST(Scene, BoundsFollowCapturedGeometryWithoutDrawingAgain)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto root = scene.root();
    const auto leaf = scene.add(root, fungl::Rectangle{});
    const auto other = scene.add(root, Box);
    ASSERT_TRUE(leaf && other);
    constexpr Transform2D offset{.tx = 50, .ty = 40};
    ASSERT_TRUE(scene.setTransform(*other, offset));
    EXPECT_EQ(scene.localBounds(*leaf), Bounds{});
    EXPECT_FALSE(scene.pick({}, Canvas, view));

    int captures{};
    const Capture draw{[&](fungl::DrawList& list)
                       {
                           ++captures;
                           list.draw(Box);
                           constexpr fungl::Rectangle shifted{.position = {.x = -5, .y = 5}, .size = Box.size};
                           list.draw(shifted);
                       }};
    ASSERT_TRUE(scene.update(*leaf, draw));
    EXPECT_EQ(scene.localBounds(*leaf), (Bounds{.left = -5, .right = 20, .bottom = 15}));
    EXPECT_EQ(scene.bounds(*leaf, Canvas, view), (Bounds{.right = 20, .bottom = 15}));
    EXPECT_EQ(scene.bounds(root, Canvas, view), (Bounds{.right = 70, .bottom = 50}));
    EXPECT_TRUE(scene.pick({}, Canvas, view));
    EXPECT_FALSE(scene.pick({.x = -1, .y = 8}, Canvas, view));
    EXPECT_EQ(captures, 1);
    ASSERT_TRUE(scene.remove(*other));
    EXPECT_EQ(scene.bounds(root, Canvas, view), (Bounds{.right = 20, .bottom = 15}));
}

UNIT_TEST(Scene, ReplacesKnownBoundsOnEqualSizeCaptures)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto root = scene.root();
    const auto leaf = scene.add(root, Capture{[](fungl::DrawList& list) { list.draw(Box); }});
    ASSERT_TRUE(leaf);
    EXPECT_EQ(scene.localBounds(*leaf), Box.bounds());
    ExpectPick(scene.pick({}, Canvas, view), *leaf);

    constexpr fungl::Rectangle moved{.position = {.x = 30, .y = 20}, .size = Box.size};
    ASSERT_TRUE(scene.update(*leaf, Capture{[&](fungl::DrawList& list) { list.draw(moved); }}));
    EXPECT_EQ(scene.localBounds(*leaf), moved.bounds());
    EXPECT_FALSE(scene.pick({}, Canvas, view));
    ExpectPick(scene.pick(moved.position, Canvas, view), *leaf);
}

UNIT_TEST(Scene, DiscardsCachedBoundsOnSlotReuse)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto root = scene.root();
    const auto leaf = scene.add(root, fungl::Rectangle{});
    ASSERT_TRUE(leaf);
    EXPECT_EQ(scene.localBounds(*leaf), Bounds{});
    ASSERT_TRUE(scene.remove(*leaf));
    const auto fresh = scene.add(root, Box);
    ASSERT_TRUE(fresh);
    EXPECT_EQ(scene.localBounds(*fresh), Box.bounds());
    ExpectPick(scene.pick({}, Canvas, view), *fresh);
}

UNIT_TEST(Scene, MovesTransferAllIdsAndReplaceTheDestinationTree)
{
    Scene source;
    const auto root = source.root();
    ASSERT_TRUE(source.setRenderOrder(root, RenderOrder::Optimized));
    ASSERT_TRUE(source.setCamera(root, Follow));
    ASSERT_TRUE(source.setViewport(root, Inset));
    const auto leaf = source.add(root, Box);
    ASSERT_TRUE(leaf);
    ASSERT_TRUE(source.setShader(*leaf, ShaderBinding{}));
    auto moved = std::move(source);
    EXPECT_EQ(moved.root(), root);
    ExpectRenderOrder(moved, root, RenderOrder::Optimized);
    ExpectLocalView(moved, root, Inset, Follow);
    ExpectLocalView(moved, *leaf, {}, {}, ShaderBinding{});
    ExpectChildren(moved, root, {*leaf});
    ExpectReusable(source, root);

    const auto replacedRoot = source.root();
    const auto replacedLeaf = source.add(replacedRoot, Box);
    ASSERT_TRUE(replacedLeaf);
    source = std::move(moved);
    EXPECT_FALSE(source.contains(replacedRoot));
    EXPECT_FALSE(source.contains(*replacedLeaf));
    EXPECT_EQ(source.root(), root);
    ExpectRenderOrder(source, root, RenderOrder::Optimized);
    ExpectLocalView(source, root, Inset, Follow);
    ExpectLocalView(source, *leaf, {}, {}, ShaderBinding{});
    EXPECT_EQ(std::size(source.renderList()), 1U);
    ExpectChildren(source, root, {*leaf});
    EXPECT_TRUE(source.update(*leaf, Box));
    ExpectReusable(moved, root);
}

UNIT_TEST(Scene, MovesWholeSubtreesAcrossEmptyGroupsAndRemovesTheirDescendants)
{
    Scene scene;
    const auto root = scene.root();
    const auto ship = scene.addGroup(root);
    const auto effects = scene.addGroup(root);
    const auto label = scene.add(root, Box);
    ASSERT_TRUE(ship && effects && label);
    const auto flame = scene.add(*ship, Box);
    const auto hull = scene.add(*ship, Box);
    ASSERT_TRUE(flame && hull);
    const auto original = scene.children(root);
    ASSERT_TRUE(original);
    ExpectChildren(scene, *effects, {});
    ExpectChildren(scene, *label, {});
    const auto leaf = scene.node(*label);
    ASSERT_TRUE(leaf);
    EXPECT_FALSE(leaf->isGroup);

    ASSERT_TRUE(scene.setVisible(*flame, false));
    ASSERT_TRUE(scene.moveBefore(*effects, *ship));
    const auto spark = scene.add(*effects, Box);
    ASSERT_TRUE(spark);
    ASSERT_TRUE(scene.reparent(*flame, *effects));
    ASSERT_TRUE(scene.reparent(*spark, *effects));
    ASSERT_TRUE(scene.moveBefore(*ship, *ship));
    ASSERT_TRUE(scene.moveBefore(*ship, *label));
    ExpectChildren(scene, root, {*effects, *ship, *label});
    ExpectChildren(scene, *effects, {*spark, *flame});
    ExpectChildren(scene, *ship, {*hull});
    EXPECT_EQ(*original, (std::vector<NodeId>{*ship, *effects, *label}));
    ASSERT_TRUE(scene.moveBefore(*effects, std::nullopt));
    ExpectChildren(scene, root, {*ship, *label, *effects});
    EXPECT_EQ(std::size(scene.renderList()), 4U);

    ASSERT_TRUE(scene.remove(*effects));
    EXPECT_FALSE(scene.contains(*effects));
    EXPECT_FALSE(scene.contains(*flame));
    EXPECT_FALSE(scene.contains(*spark));
    ExpectChildren(scene, root, {*ship, *label});
    EXPECT_EQ(std::size(scene), 3U);
    EXPECT_EQ(std::size(scene.renderList()), 2U);
    ASSERT_TRUE(scene.reparent(*hull, root));
    ExpectChildren(scene, *ship, {});
    ExpectChildren(scene, root, {*ship, *label, *hull});
}

UNIT_TEST(Scene, RejectsInvalidIdsBeforeCaptureEvenAfterSlotReuse)
{
    Scene scene;
    const Scene other;
    const auto root = scene.root();
    const auto stale = scene.addGroup(root);
    ASSERT_TRUE(stale);
    ASSERT_TRUE(scene.setCamera(*stale, Follow));
    ASSERT_TRUE(scene.setViewport(*stale, Inset));
    ASSERT_TRUE(scene.setShader(*stale, ShaderBinding{}));
    ASSERT_TRUE(scene.setRenderOrder(*stale, RenderOrder::Optimized));
    ASSERT_TRUE(scene.remove(*stale));
    const auto valid = scene.add(root, Box);
    ASSERT_TRUE(valid);
    ExpectLocalView(scene, *valid, {}, {});
    ExpectRenderOrder(scene, *valid, RenderOrder::Painter);
    const Capture unexpected{[](fungl::DrawList&) { ADD_FAILURE() << "Captured a drawable with an invalid target"; }};

    for (const auto bad : {NodeId{}, *stale, other.root()})
    {
        EXPECT_FALSE(scene.contains(bad));
        ExpectError(scene.node(bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.children(bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.localBounds(bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.viewMapping(bad, ViewMapping{Canvas}), ErrorCode::InvalidNodeId);
        ExpectError(scene.bounds(bad, Canvas, ViewMapping{Canvas}), ErrorCode::InvalidNodeId);
        ExpectError(scene.addGroup(bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.add(bad, unexpected), ErrorCode::InvalidNodeId);
        ExpectError(scene.update(bad, unexpected), ErrorCode::InvalidNodeId);
        ExpectError(scene.setTransform(bad, {}), ErrorCode::InvalidNodeId);
        ExpectError(scene.setViewport(bad, Inset), ErrorCode::InvalidNodeId);
        ExpectError(scene.setCamera(bad, Follow), ErrorCode::InvalidNodeId);
        ExpectError(scene.setShader(bad, ShaderBinding{}), ErrorCode::InvalidNodeId);
        ExpectError(scene.setShader(bad, std::nullopt), ErrorCode::InvalidNodeId);
        ExpectError(scene.setBlend(bad, fungl::BlendMode::Additive), ErrorCode::InvalidNodeId);
        ExpectError(scene.setBlend(bad, std::nullopt), ErrorCode::InvalidNodeId);
        ExpectError(scene.setRenderOrder(bad, RenderOrder::Optimized), ErrorCode::InvalidNodeId);
        ExpectError(scene.setVisible(bad, false), ErrorCode::InvalidNodeId);
        ExpectError(scene.moveBefore(bad, *valid), ErrorCode::InvalidNodeId);
        ExpectError(scene.moveBefore(*valid, bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.reparent(*valid, bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.reparent(bad, root), ErrorCode::InvalidNodeId);
        ExpectError(scene.remove(bad), ErrorCode::InvalidNodeId);
    }

    ExpectChildren(scene, root, {*valid});
    EXPECT_EQ(std::size(scene.renderList()), 1U);
}

UNIT_TEST(Scene, RejectsRootEditsWrongKindsCyclesAndNonSiblingTargets)
{
    Scene scene;
    const auto root = scene.root();
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    const auto child = scene.addGroup(*group);
    const auto leaf = scene.add(*group, Box);
    ASSERT_TRUE(child && leaf);
    const Capture unexpected{[](fungl::DrawList&) { ADD_FAILURE() << "Captured a drawable for an invalid operation"; }};

    ExpectError(scene.update(root, unexpected), ErrorCode::InvalidOperation);
    ExpectError(scene.remove(root), ErrorCode::InvalidOperation);
    ExpectError(scene.moveBefore(root, std::nullopt), ErrorCode::InvalidOperation);
    ExpectError(scene.reparent(root, *group), ErrorCode::InvalidOperation);
    ExpectError(scene.update(*group, unexpected), ErrorCode::InvalidOperation);
    ExpectError(scene.localBounds(*group), ErrorCode::InvalidOperation);
    ExpectError(scene.add(*leaf, unexpected), ErrorCode::InvalidOperation);
    ExpectError(scene.addGroup(*leaf), ErrorCode::InvalidOperation);
    ExpectError(scene.setViewport(*leaf, Inset), ErrorCode::InvalidOperation);
    ExpectError(scene.setCamera(*leaf, Follow), ErrorCode::InvalidOperation);
    ExpectError(scene.setViewport(*leaf, std::nullopt), ErrorCode::InvalidOperation);
    ExpectError(scene.setCamera(*leaf, std::nullopt), ErrorCode::InvalidOperation);
    ExpectError(scene.setRenderOrder(*leaf, RenderOrder::Painter), ErrorCode::InvalidOperation);
    ExpectError(scene.setRenderOrder(*leaf, RenderOrder::Optimized), ErrorCode::InvalidOperation);
    ExpectError(scene.reparent(*child, *leaf), ErrorCode::InvalidOperation);
    ExpectError(scene.reparent(*group, *group), ErrorCode::InvalidOperation);
    ExpectError(scene.reparent(*group, *child), ErrorCode::InvalidOperation);
    ExpectError(scene.moveBefore(*group, *leaf), ErrorCode::InvalidOperation);
    ExpectChildren(scene, root, {*group});
    ExpectChildren(scene, *group, {*child, *leaf});
    EXPECT_EQ(std::size(scene.renderList()), 1U);
}

UNIT_TEST(Scene, PropagatesPlacementAndVisibilityWithoutRecapturing)
{
    Scene scene;
    const auto root = scene.root();
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    int calls{};
    const Capture draw{[&calls, shape = std::make_unique<fungl::Rectangle>(Box)](fungl::DrawList& list)
                       {
                           ++calls;
                           EXPECT_TRUE(std::empty(list.triangles()));
                           list.draw(*shape);
                       }};
    const auto leaf = scene.add(*group, draw);
    ASSERT_TRUE(leaf);
    constexpr Transform2D local{.tx = 3, .ty = 4};
    constexpr Transform2D scaled{.xx = 2, .yy = 2, .tx = 16, .ty = 28};
    constexpr Transform2D shifted{.tx = 7};
    ASSERT_TRUE(scene.setTransform(*leaf, local));
    ASSERT_TRUE(scene.setTransform(*group, {.xx = 2, .yy = 2, .tx = 10, .ty = 20}));
    ExpectPlacement(scene, *leaf, local, scaled, true, true);
    ASSERT_TRUE(scene.setVisible(*group, false));
    ASSERT_TRUE(scene.setVisible(*leaf, false));
    ASSERT_TRUE(scene.setTransform(*group, {.xx = 0, .yy = 0}));
    ASSERT_TRUE(scene.setTransform(*leaf, shifted));
    ExpectPlacement(scene, *leaf, shifted, {.xx = 0, .yy = 0}, false, false);
    ASSERT_TRUE(scene.setVisible(*group, true));
    ASSERT_TRUE(scene.setTransform(root, {.xx = -1, .yx = 2}));
    ASSERT_TRUE(scene.reparent(*leaf, root));
    const Transform2D world{.xx = -1, .yx = 2, .tx = -7, .ty = 14};
    ExpectPlacement(scene, *leaf, shifted, world, false, false);
    EXPECT_EQ(calls, 1);
    ASSERT_TRUE(scene.update(*leaf, draw));
    EXPECT_EQ(calls, 2);
    ExpectPlacement(scene, *leaf, shifted, world, false, false);
    ASSERT_TRUE(scene.setVisible(*leaf, true));
    ExpectPlacement(scene, *leaf, shifted, world, true, true);
}

UNIT_TEST(Scene, TransformBatchUsesTheLastLocalTransformRegardlessOfTreeOrder)
{
    Scene scene;
    const auto group = scene.addGroup(scene.root());
    const auto sibling = scene.add(scene.root(), Box);
    ASSERT_TRUE(group && sibling);
    const auto leaf = scene.add(*group, Box);
    ASSERT_TRUE(leaf);
    const std::array edits{TransformEdit{.id = *leaf, .local = Shift}, TransformEdit{.id = *group, .local = Shift},
                           TransformEdit{.id = *sibling, .local = Shift}, TransformEdit{.id = *group, .local = Stretch}};
    ASSERT_TRUE(scene.setTransforms(edits));
    ExpectPlacement(scene, *group, Stretch, Stretch, true, true);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift, true, true);
    ExpectPlacement(scene, *sibling, Shift, Shift, true, true);
}

UNIT_TEST(Scene, TransformBatchPreservesMaskedLocalsAndRestartsAtHiddenViewports)
{
    Scene scene;
    const auto root = scene.root();
    const auto masked = scene.add(root, Box);
    const auto pane = scene.addGroup(root);
    ASSERT_TRUE(masked && pane);
    const auto leaf = scene.add(*pane, Box);
    ASSERT_TRUE(leaf);
    ASSERT_TRUE(scene.setViewport(*pane, Inset));
    ASSERT_TRUE(scene.setVisible(root, false));
    constexpr Transform2D flat{.xx = 0};
    ASSERT_TRUE(scene.setTransform(root, flat));
    const std::array edits{TransformEdit{.id = root, .local = flat}, TransformEdit{.id = *masked, .local = Shift},
                           TransformEdit{.id = *pane, .local = Stretch}, TransformEdit{.id = *leaf, .local = Shift}};
    ASSERT_TRUE(scene.setTransforms(edits));
    ExpectPlacement(scene, *masked, Shift, flat, true, false);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift, true, false);
    ASSERT_TRUE(scene.setTransform(root, {}));
    ASSERT_TRUE(scene.setVisible(root, true));
    ExpectPlacement(scene, *masked, Shift, Shift, true, true);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift, true, true);
}

UNIT_TEST(Scene, TransformBatchRejectsInvalidInputsBeforeApplyingAnyEdit)
{
    Scene scene;
    ExpectBatchOnEmptyScene(scene, {});
    const Scene other;
    const auto removed = scene.add(scene.root(), Box);
    ASSERT_TRUE(removed && scene.remove(*removed));
    const auto leaf = scene.add(scene.root(), Box);
    ASSERT_TRUE(leaf);
    const TransformEdit move{.id = *leaf, .local = Shift};

    for (const auto id : {NodeId{}, *removed, other.root()})
    {
        const std::array edits{move, TransformEdit{.id = id, .local = Stretch}};
        ExpectError(scene.setTransforms(edits), ErrorCode::InvalidNodeId);
        ExpectPlacement(scene, *leaf, {}, {}, true, true);
    }

    constexpr Transform2D invalid{.tx = std::numeric_limits<float>::quiet_NaN()};
    const std::array overwritten{TransformEdit{.id = *leaf, .local = invalid}, move};
    ExpectError(scene.setTransforms(overwritten), ErrorCode::InvalidTransform);
    ExpectPlacement(scene, *leaf, {}, {}, true, true);
}

UNIT_TEST(Scene, TransformBatchValidatesTheFinalPoseAndRollsBackDisjointBranchesOnOverflow)
{
    Scene scene;
    const auto first = scene.add(scene.root(), Box);
    const auto group = scene.addGroup(scene.root());
    ASSERT_TRUE(first && group);
    const auto leaf = scene.add(*group, Box);
    ASSERT_TRUE(leaf);
    constexpr Transform2D huge{.xx = std::numeric_limits<float>::max()};
    ASSERT_TRUE(scene.setTransform(*leaf, huge));
    const std::array edits{TransformEdit{.id = *first, .local = Shift}, TransformEdit{.id = *group, .local = Stretch},
                           TransformEdit{.id = *leaf, .local = Shift}};
    ExpectError(scene.setTransforms(std::span{edits}.first(2)), ErrorCode::InvalidTransform);
    ExpectPlacement(scene, *first, {}, {}, true, true);
    ExpectPlacement(scene, *group, {}, {}, true, true);
    ExpectPlacement(scene, *leaf, huge, huge, true, true);

    // The parent edit alone overflows, but the leaf edit makes the final pose finite.
    ASSERT_TRUE(scene.setTransforms(edits));
    ExpectPlacement(scene, *first, Shift, Shift, true, true);
    ExpectPlacement(scene, *group, Stretch, Stretch, true, true);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift, true, true);
}

UNIT_TEST(Scene, RenderOrderIsLocalAndPreservesCapturesAndPainterOrder)
{
    Scene scene;
    const auto root = scene.root();
    ExpectRenderOrder(scene, root, RenderOrder::Painter);
    ASSERT_TRUE(scene.setRenderOrder(root, RenderOrder::Optimized));
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    ExpectRenderOrder(scene, *group, RenderOrder::Painter);
    int captures{};
    const Capture shape{[&](fungl::DrawList& list)
                        {
                            ++captures;
                            list.draw(Box);
                        }};
    const auto first = scene.add(*group, shape);
    const auto second = scene.add(*group, shape);
    const auto other = scene.addGroup(root);
    ASSERT_TRUE(first && second && other);
    ASSERT_TRUE(scene.setCamera(*group, Follow));
    ASSERT_TRUE(scene.setRenderOrder(*group, RenderOrder::Optimized));
    ASSERT_TRUE(scene.setRenderOrder(*group, RenderOrder::Optimized));
    ASSERT_TRUE(scene.setRenderOrder(root, RenderOrder::Painter));
    // Exercise the validation path for a value outside the named enumerators.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    ExpectError(scene.setRenderOrder(*group, static_cast<RenderOrder>(2)), ErrorCode::InvalidOperation);
    ExpectRenderOrder(scene, *group, RenderOrder::Optimized);
    ExpectRenderOrder(scene, *first, RenderOrder::Painter);
    ExpectLocalView(scene, *group, {}, Follow);
    ExpectChildren(scene, root, {*group, *other});
    ExpectChildren(scene, *group, {*first, *second});

    ASSERT_TRUE(scene.moveBefore(*second, *first));
    ASSERT_TRUE(scene.reparent(*group, *other));
    ExpectRenderOrder(scene, *group, RenderOrder::Optimized);
    ExpectRenderOrder(scene, *other, RenderOrder::Painter);
    ASSERT_TRUE(scene.setRenderOrder(*group, RenderOrder::Painter));
    ExpectChildren(scene, *group, {*second, *first});
    ExpectRenderOrder(scene, *group, RenderOrder::Painter);
    EXPECT_EQ(captures, 2);
}

UNIT_TEST(Scene, ShaderResetsAreLocalToGroupsAndLeavesAndSurviveReparenting)
{
    Scene scene;
    const auto root = scene.root();
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    const auto leaf = scene.add(*group, Box);
    ASSERT_TRUE(leaf);
    ASSERT_TRUE(scene.setCamera(*group, Follow));
    ASSERT_TRUE(scene.setShader(*group, ShaderBinding{}));
    ExpectLocalView(scene, *group, {}, Follow, ShaderBinding{});
    ExpectLocalView(scene, *leaf, {}, {});
    const auto inherited = scene.node(*leaf);
    ASSERT_TRUE(inherited);

    ASSERT_TRUE(scene.setShader(*leaf, ShaderBinding{}));
    ASSERT_TRUE(scene.setShader(*group, std::nullopt));
    ExpectLocalView(scene, *group, {}, Follow);
    EXPECT_FALSE(inherited->shader);
    ASSERT_TRUE(scene.reparent(*leaf, root));
    ExpectLocalView(scene, *leaf, {}, {}, ShaderBinding{});
    ASSERT_TRUE(scene.setShader(*leaf, std::nullopt));
    ExpectLocalView(scene, *leaf, {}, {});
    ExpectChildren(scene, root, {*group, *leaf});
}

UNIT_TEST(Scene, ViewportsRestartPlacementWhileCameraAndVisibilityEditsPreserveIt)
{
    Scene scene;
    const auto root = scene.root();
    const auto pane = scene.addGroup(root);
    const auto destination = scene.addGroup(root);
    ASSERT_TRUE(pane && destination);
    int captures{};
    const auto leaf = scene.add(*pane, Capture{[&](fungl::DrawList& list)
                                               {
                                                   ++captures;
                                                   list.draw(Box);
                                               }});
    ASSERT_TRUE(leaf);
    constexpr Transform2D outer{.xx = 2, .yy = 3};
    constexpr Transform2D group{.tx = 5, .ty = 6};
    constexpr Transform2D local{.tx = -2, .ty = 1};
    ASSERT_TRUE(scene.setTransform(root, outer));
    ASSERT_TRUE(scene.setTransform(*pane, group));
    ASSERT_TRUE(scene.setTransform(*leaf, local));
    ASSERT_TRUE(scene.setCamera(root, Follow));
    ASSERT_TRUE(scene.setCamera(*pane, Camera{}));
    ExpectLocalView(scene, *pane, {}, Camera{});
    ExpectPlacement(scene, *leaf, local, outer * group * local, true, true);

    ASSERT_TRUE(scene.setViewport(*pane, Inset));
    ASSERT_TRUE(scene.setVisible(root, false));
    ExpectLocalView(scene, *pane, Inset, Camera{});
    ExpectLocalView(scene, *leaf, {}, {});
    ExpectPlacement(scene, *pane, group, group, true, false);
    ExpectPlacement(scene, *leaf, local, group * local, true, false);

    constexpr Transform2D offset{.tx = 30};
    ASSERT_TRUE(scene.setTransform(*destination, offset));
    ASSERT_TRUE(scene.reparent(*pane, *destination));
    ASSERT_TRUE(scene.setVisible(root, true));
    ASSERT_TRUE(scene.setCamera(*pane, std::nullopt));
    ExpectLocalView(scene, *pane, Inset, {});
    ExpectPlacement(scene, *leaf, local, group * local, true, true);
    ASSERT_TRUE(scene.setViewport(*pane, std::nullopt));
    ExpectLocalView(scene, *pane, {}, {});
    ExpectPlacement(scene, *leaf, local, outer * offset * group * local, true, true);
    EXPECT_EQ(captures, 1);
}

UNIT_TEST(Scene, RejectsUnknownBlendModesAndKeepsThePreviousOverride)
{
    Scene scene;
    const auto root = scene.root();
    const auto leaf = scene.add(root, Box);
    ASSERT_TRUE(leaf);
    ASSERT_TRUE(scene.setBlend(*leaf, fungl::BlendMode::Additive));
    constexpr auto unknown = std::bit_cast<fungl::BlendMode>(std::uint8_t{7});

    for (const auto id : {root, *leaf})
    {
        const auto before = scene.node(id);
        ASSERT_TRUE(before);
        ExpectError(scene.setBlend(id, unknown), ErrorCode::InvalidBlendMode);
        const auto after = scene.node(id);
        ASSERT_TRUE(after);
        EXPECT_EQ(after->blend, before->blend);
    }
}

UNIT_TEST(Scene, InvalidViewEditsPreserveThePreviousOverridesAndEmptyPanesAreValid)
{
    Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setViewport(root, Inset));
    ASSERT_TRUE(scene.setCamera(root, Follow));
    constexpr auto infinity = std::numeric_limits<float>::infinity();
    constexpr auto nan = std::numeric_limits<float>::quiet_NaN();

    for (const auto& pose : {Camera{.zoom = 0}, Camera{.zoom = -1}, Camera{.zoom = nan}, Camera{.zoom = infinity}, Camera{.rotation = -infinity},
                             Camera{.position = fungl::Point{.x = nan, .y = 0}}, Camera{.position = fungl::Point{.x = 0, .y = infinity}}})
    {
        ExpectError(scene.setCamera(root, pose), ErrorCode::InvalidTransform);
        ExpectLocalView(scene, root, Inset, Follow);
    }

    for (const auto& pane :
         {Viewport{.position = {.x = nan, .y = 0}}, Viewport{.position = {.x = 0, .y = infinity}, .size = {.width = 10, .height = 10}}})
    {
        ExpectError(scene.setViewport(root, pane), ErrorCode::InvalidClip);
        ExpectLocalView(scene, root, Inset, Follow);
    }

    for (const auto mask : {CircleMask{.center = {.x = nan}, .radius = 10}, CircleMask{.center = {.y = infinity}, .radius = 10},
                            CircleMask{.radius = nan}, CircleMask{.radius = -infinity}})
    {
        ExpectError(scene.setViewport(root, Viewport{.size = Canvas, .mask = mask}), ErrorCode::InvalidClip);
        ExpectLocalView(scene, root, Inset, Follow);
    }

    for (const auto& pane : {Viewport{}, Viewport{.position = {.x = -1.5F, .y = 2.5F}, .size = {.width = 10, .height = -5}}})
    {
        ASSERT_TRUE(scene.setViewport(root, pane));
        ExpectLocalView(scene, root, pane, Follow);
    }
}

UNIT_TEST(Scene, AViewportChangeThatOverflowsAHiddenDescendantRollsBackTheWholeBranch)
{
    Scene scene;
    const auto root = scene.root();
    const auto pane = scene.addGroup(root);
    ASSERT_TRUE(pane);
    const auto first = scene.add(*pane, Box);
    const auto last = scene.add(*pane, Box);
    ASSERT_TRUE(first && last);
    constexpr Transform2D twice{.xx = 2};
    constexpr Transform2D huge{.tx = std::numeric_limits<float>::max()};
    ASSERT_TRUE(scene.setCamera(*pane, Follow));
    ASSERT_TRUE(scene.setViewport(*pane, Inset));
    ASSERT_TRUE(scene.setVisible(*last, false));
    ASSERT_TRUE(scene.setTransform(*last, huge));
    ASSERT_TRUE(scene.setTransform(root, twice));
    ExpectError(scene.setViewport(*pane, std::nullopt), ErrorCode::InvalidTransform);
    ExpectLocalView(scene, *pane, Inset, Follow);
    ExpectPlacement(scene, *pane, {}, {}, true, true);
    ExpectPlacement(scene, *first, {}, {}, true, true);
    ExpectPlacement(scene, *last, huge, huge, false, false);

    // The parent now masks the scale. Entering a viewport would expose it again.
    constexpr Transform2D flattened{.xx = 0};
    ASSERT_TRUE(scene.setTransform(root, flattened));
    ASSERT_TRUE(scene.setViewport(*pane, std::nullopt));
    ASSERT_TRUE(scene.setTransform(*pane, twice));
    ExpectError(scene.setViewport(*pane, Inset), ErrorCode::InvalidTransform);
    ExpectLocalView(scene, *pane, {}, Follow);
    ExpectPlacement(scene, *pane, twice, flattened, true, true);
    ExpectPlacement(scene, *first, {}, flattened, true, true);
    ExpectPlacement(scene, *last, huge, flattened, false, false);
    ASSERT_TRUE(scene.setTransform(*last, {}));
    ASSERT_TRUE(scene.setViewport(*pane, Inset));
    ExpectPlacement(scene, *last, {}, twice, false, false);
}

UNIT_TEST(Scene, RejectsNonfiniteInputAndOverflowInHiddenDescendantsAtomically)
{
    Scene scene;
    const auto root = scene.root();
    const auto branch = scene.addGroup(root);
    const auto scaled = scene.addGroup(root);
    ASSERT_TRUE(branch && scaled);
    const auto first = scene.add(*branch, Box);
    const auto inner = scene.addGroup(*branch);
    ASSERT_TRUE(first && inner);
    const auto last = scene.add(*inner, Box);
    ASSERT_TRUE(last);
    const Transform2D huge{.tx = std::numeric_limits<float>::max()};
    const Transform2D twice{.xx = 2};
    ASSERT_TRUE(scene.setTransform(*last, huge));
    ASSERT_TRUE(scene.setVisible(*inner, false));
    ASSERT_TRUE(scene.setTransform(*scaled, twice));
    ASSERT_TRUE(scene.setVisible(*scaled, false));

    for (const auto field : {&Transform2D::xx, &Transform2D::xy, &Transform2D::yx, &Transform2D::yy, &Transform2D::tx, &Transform2D::ty})
    {
        Transform2D invalid;
        invalid.*field = std::numeric_limits<float>::quiet_NaN();
        ExpectError(scene.setTransform(*first, invalid), ErrorCode::InvalidTransform);
    }

    ExpectError(scene.setTransform(*branch, twice), ErrorCode::InvalidTransform);
    ExpectError(scene.reparent(*branch, *scaled), ErrorCode::InvalidTransform);
    ExpectChildren(scene, root, {*branch, *scaled});
    ExpectChildren(scene, *scaled, {});
    ExpectChildren(scene, *branch, {*first, *inner});
    ExpectPlacement(scene, *branch, {}, {}, true, true);
    ExpectPlacement(scene, *first, {}, {}, true, true);
    ExpectPlacement(scene, *inner, {}, {}, false, false);
    ExpectPlacement(scene, *last, huge, huge, true, false);
    ASSERT_TRUE(scene.setTransform(*last, {}));
    ASSERT_TRUE(scene.reparent(*branch, *scaled));
    ExpectPlacement(scene, *first, {}, twice, true, false);
}

UNIT_TEST(Scene, PropagatesAndRemovesDeepTreesAcrossStorageGrowth)
{
    Scene scene;
    const auto top = scene.addGroup(scene.root());
    ASSERT_TRUE(top);
    auto parent = *top;
    constexpr auto depth = 8192;

    for (int i = 0; i < depth; ++i)
    {
        const auto child = scene.addGroup(parent);
        ASSERT_TRUE(child);
        parent = *child;
    }

    const auto leaf = scene.add(parent, Box);
    ASSERT_TRUE(leaf);
    const ViewMapping view{Canvas};
    EXPECT_EQ(scene.bounds(*top, Canvas, view), Box.bounds());
    ExpectPick(scene.pick({}, Canvas, view), *leaf);
    ASSERT_TRUE(scene.setTransform(*leaf, {.tx = 3, .ty = 4}));
    ASSERT_TRUE(scene.setTransform(*top, Transform2D::rotation(90)));
    const auto rotated = scene.node(*leaf);
    ASSERT_TRUE(rotated);
    EXPECT_NEAR(rotated->worldTransform.tx, -4.0F, 0.00001F);
    EXPECT_NEAR(rotated->worldTransform.ty, 3.0F, 0.00001F);
    ExpectError(scene.reparent(*top, parent), ErrorCode::InvalidOperation);
    ASSERT_TRUE(scene.remove(*top));
    EXPECT_FALSE(scene.contains(parent));
    EXPECT_FALSE(scene.contains(*leaf));
    EXPECT_TRUE(std::empty(scene));
    EXPECT_TRUE(std::empty(scene.renderList()));
}

UNIT_TEST(Scene, CaptureUsesTheSurvivingNodesCurrentPlacementAfterGrowth)
{
    Scene scene;
    const auto root = scene.root();
    const auto parent = scene.addGroup(root);
    ASSERT_TRUE(parent);
    constexpr auto count = 64;
    constexpr Transform2D parentPosition{.tx = 15};
    constexpr Transform2D leafPosition{.ty = 12};
    const Capture grow{[&](fungl::DrawList& list)
                       {
                           for (int i = 0; i < count; ++i)
                           {
                               ASSERT_TRUE(scene.add(root, Box));
                           }

                           ASSERT_TRUE(scene.setTransform(*parent, parentPosition));
                           ASSERT_TRUE(scene.setVisible(*parent, false));
                           list.draw(Box);
                       }};
    const auto leaf = scene.add(*parent, grow);
    ASSERT_TRUE(leaf);
    ExpectPlacement(scene, *leaf, {}, parentPosition, true, false);

    const Capture move{[&](fungl::DrawList& list)
                       {
                           ASSERT_TRUE(scene.reparent(*leaf, root));
                           ASSERT_TRUE(scene.setTransform(*leaf, leafPosition));
                           list.draw(Box);
                       }};
    ASSERT_TRUE(scene.update(*leaf, move));
    ExpectChildren(scene, *parent, {});
    ExpectPlacement(scene, *leaf, leafPosition, leafPosition, true, true);
    EXPECT_EQ(std::size(scene.renderList()), count + 1U);
}

UNIT_TEST(Scene, DiscardsCapturesWhenCallbacksRemoveAndReplaceTheTarget)
{
    Scene scene;
    const auto root = scene.root();
    const auto parent = scene.addGroup(root);
    ASSERT_TRUE(parent);
    const Capture removeParent{[&](fungl::DrawList& list)
                               {
                                   ASSERT_TRUE(scene.remove(*parent));
                                   ASSERT_TRUE(scene.addGroup(root));
                                   list.draw(Box);
                               }};
    ExpectError(scene.add(*parent, removeParent), ErrorCode::InvalidNodeId);
    EXPECT_EQ(std::size(scene), 1U);
    EXPECT_TRUE(std::empty(scene.renderList()));

    const auto original = scene.add(root, Box);
    ASSERT_TRUE(original);
    NodeId replacement;
    const Capture replace{[&](fungl::DrawList& list)
                          {
                              ASSERT_TRUE(scene.remove(*original));
                              const auto added = scene.add(root, Box);
                              ASSERT_TRUE(added);
                              replacement = *added;
                              list.draw(Box);
                          }};
    ExpectError(scene.update(*original, replace), ErrorCode::InvalidNodeId);
    EXPECT_TRUE(scene.contains(replacement));
    EXPECT_FALSE(scene.contains(*original));
    EXPECT_EQ(std::size(scene.renderList()), 1U);
}

UNIT_TEST(Scene, OnlyTheRootSurvivesClearDuringCapture)
{
    Scene scene;
    const auto root = scene.root();
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    const Capture reset{[&](fungl::DrawList& list)
                        {
                            scene.clear();
                            list.draw(Box);
                        }};
    ExpectError(scene.add(*group, reset), ErrorCode::InvalidNodeId);
    EXPECT_TRUE(std::empty(scene.renderList()));
    ASSERT_TRUE(scene.setVisible(root, false));
    const auto leaf = scene.add(root, reset);
    ASSERT_TRUE(leaf);
    ExpectPlacement(scene, *leaf, {}, {}, true, true);
    ExpectChildren(scene, root, {*leaf});
    ExpectError(scene.update(*leaf, reset), ErrorCode::InvalidNodeId);
    EXPECT_TRUE(std::empty(scene));
    EXPECT_TRUE(std::empty(scene.renderList()));
}

UNIT_TEST(Scene, NeverRedirectsAnAdditionWhenTheCallbackMovesTheTreeAway)
{
    Scene scene;
    Scene destination;
    const auto root = scene.root();
    const auto original = scene.add(root, Box);
    ASSERT_TRUE(original);
    const Capture move{[&](fungl::DrawList& list)
                       {
                           destination = std::move(scene);
                           list.draw(Box);
                       }};
    ExpectError(scene.add(root, move), ErrorCode::InvalidNodeId);
    ExpectChildren(destination, root, {*original});
    EXPECT_EQ(std::size(destination.renderList()), 1U);
    ExpectReusable(scene, root);
}

UNIT_TEST(Scene, DiscardsPartialCapturesButPreservesIndependentEditsOnThrow)
{
    Scene scene;
    const auto root = scene.root();
    const auto leaf = scene.add(root, Box);
    ASSERT_TRUE(leaf);
    bool interrupted = true;
    const Capture capture{[&](fungl::DrawList& list)
                          {
                              EXPECT_TRUE(std::empty(list.triangles()));
                              list.draw(Box);
                              EXPECT_TRUE(scene.addGroup(root));

                              if (interrupted)
                              {
                                  throw std::runtime_error{"interrupted capture"};
                              }
                          }};
    EXPECT_THROW(std::ignore = scene.add(root, capture), std::runtime_error);
    EXPECT_THROW(std::ignore = scene.update(*leaf, capture), std::runtime_error);
    EXPECT_EQ(std::size(scene), 3U);
    EXPECT_EQ(std::size(scene.renderList()), 1U);
    interrupted = false;
    EXPECT_TRUE(scene.update(*leaf, capture));
    EXPECT_EQ(std::size(scene), 4U);
}

UNIT_TEST(Scene, KeepsFailedTextOnAddAndReturnsTheOriginalErrorOnUpdate)
{
    Scene scene;
    fungl::Text text;
    text.text.assign("A\0B", 3);
    const auto status = text.prepare();
    ASSERT_FALSE(status);
    const auto leaf = scene.add(scene.root(), text);
    ASSERT_TRUE(leaf);
    ASSERT_TRUE(scene.update(*leaf, Box));
    const auto rejected = scene.update(*leaf, text);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, ErrorCode::TextRenderingFailed);
    EXPECT_EQ(rejected.error().message, status.error().message);
    text.text = "valid";
    EXPECT_TRUE(scene.update(*leaf, text));
    EXPECT_EQ(std::size(scene.renderList()), 1U);
}

#ifndef __EMSCRIPTEN__
GPU_TEST(Scene, ReportsTheFirstVisibleTextFailureInRetainedPainterOrder)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    Scene scene;
    const auto root = scene.root();
    const auto group = scene.addGroup(root);
    const auto empty = scene.addGroup(root);
    ASSERT_TRUE(group && empty);

    // Two distinct errors let display() expose the order of the retained leaves.
    fungl::Text badScale;
    badScale.text = "A";
    badScale.scale = 0;
    fungl::Text badString;
    badString.text.assign("A\0B", 3);
    const auto scale = badScale.prepare();
    const auto string = badString.prepare();
    ASSERT_FALSE(scale);
    ASSERT_FALSE(string);
    ASSERT_NE(scale.error().message, string.error().message);
    const auto label = scene.add(root, badScale);
    const auto first = scene.add(*group, badString);
    ASSERT_TRUE(label && first);
    ASSERT_TRUE(scene.add(*group, badScale));
    const auto expectFirst = [&](const fungl::Error& error)
    {
        window->draw(scene);
        const auto result = window->display();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, error.code);
        EXPECT_EQ(result.error().message, error.message);
    };
    expectFirst(string.error());
    ASSERT_TRUE(scene.moveBefore(*group, std::nullopt));
    expectFirst(scale.error());
    ASSERT_TRUE(scene.setVisible(*group, false));
    ASSERT_TRUE(scene.moveBefore(*group, *empty));
    expectFirst(scale.error());
    ASSERT_TRUE(scene.setVisible(*group, true));
    expectFirst(string.error());
    ASSERT_TRUE(scene.reparent(*first, *empty));
    expectFirst(scale.error());

    // Only the queued revision contains errors. The next frame must recover.
    constexpr fungl::RenderState view{.transform = {.tx = 7}};
    window->draw(scene, view);
    ASSERT_TRUE(scene.remove(*group));
    ASSERT_TRUE(scene.remove(*empty));
    ASSERT_TRUE(scene.update(*label, Box));
    ExpectError(scene.update(*label, badString), ErrorCode::TextRenderingFailed);
    ExpectError(window->display(), ErrorCode::TextRenderingFailed);
    window->draw(scene);
    ASSERT_TRUE(window->display());
}

GPU_TEST(Scene, RetainsViewsAndRevisionsAcrossWindowsAfterSceneDestruction)
{
    auto first = fungl::Window::create();
    auto second = fungl::Window::create();
    ASSERT_TRUE(first) << first.error().message;
    ASSERT_TRUE(second) << second.error().message;

    {
        Scene scene;
        const auto image = fungl::Image::create({.width = 1, .height = 1}, fungl::Pixel{.r = 255});
        ASSERT_TRUE(image);
        const auto texture = fungl::Texture::create(*image);
        ASSERT_TRUE(texture);
        const auto leaf = scene.add(scene.root(), fungl::Sprite{.texture = *texture, .size = Box.size});
        ASSERT_TRUE(leaf);
        constexpr fungl::RenderState spriteView{.transform = {.tx = 28}};
        constexpr fungl::RenderState labelView{.transform = {.ty = 20}};
        first->draw(scene);
        first->draw(scene, spriteView);
        first->draw(Box);
        fungl::Text label;
        label.text = "retained";
        ASSERT_TRUE(scene.update(*leaf, label));
        first->draw(scene, labelView);
        second->draw(scene);
        ASSERT_TRUE(scene.remove(*leaf));
    }

    ASSERT_TRUE(second->display());
    ASSERT_TRUE(first->display());
}
#endif

namespace
{
    constexpr auto Repeats = 40;
    constexpr auto LayerSize = 75;
    constexpr Point Probe{.x = 4, .y = 3};
    constexpr fungl::Rectangle Distant{.position = {.x = 72, .y = 64}, .size = Box.size};

    auto AddLayer(Scene& scene, NodeId group, const fungl::Rectangle& box) -> void
    {
        for (int i = 0; i < LayerSize; ++i)
        {
            ASSERT_TRUE(scene.add(group, box));
        }
    }

    auto RepeatedPick(const Scene& scene, Point point, const ViewMapping& view, fungl::Size size = Canvas) -> std::optional<fungl::scene::Pick>
    {
        const auto accept = [](NodeId, Point) { return true; };
        std::optional<fungl::scene::Pick> hit;

        for (int i = 0; i < Repeats; ++i)
        {
            hit = scene.pick(point, size, view, accept);
        }

        return hit;
    }

    auto AllHits(const Scene& scene, Point point, const ViewMapping& view) -> std::vector<std::pair<NodeId, Point>>
    {
        std::vector<std::pair<NodeId, Point>> hits;
        std::ignore = scene.pick(point, Canvas, view,
                                 [&](NodeId id, Point local)
                                 {
                                     hits.emplace_back(id, local);
                                     return false;
                                 });
        return hits;
    }
}

UNIT_TEST(Scene, RepeatedFilteredPicksPreserveEveryCandidateAcrossViewRuns)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto root = scene.root();
    AddLayer(scene, root, Box);
    const auto pane = scene.addGroup(root);
    ASSERT_TRUE(pane);
    const Viewport viewport{.position = {.x = 1, .y = 1}, .size = Canvas, .mask = CircleMask{.center = {.x = 10, .y = 10}, .radius = 8}};
    ASSERT_TRUE(scene.setViewport(*pane, viewport));
    AddLayer(scene, *pane, Box);
    const auto tilted = scene.add(*pane, Box);
    ASSERT_TRUE(tilted);
    ASSERT_TRUE(scene.setTransform(*tilted, Transform2D::rotation(28)));
    AddLayer(scene, root, Box);

    constexpr Point middle{.x = 8, .y = 7};
    constexpr float edge = Box.bounds().right;
    const Point inside{.x = std::nextafter(edge, 0.0F), .y = Probe.y};
    const Point outside{.x = edge, .y = Probe.y};
    const std::array probes{middle, Probe, inside, outside, Point{}};
    std::vector<std::vector<std::pair<NodeId, Point>>> expected;
    expected.reserve(std::size(probes));

    for (const auto point : probes)
    {
        expected.push_back(AllHits(scene, point, view));
    }

    std::ignore = RepeatedPick(scene, middle, view);

    for (const auto& [point, hits] : std::views::zip(probes, expected))
    {
        EXPECT_EQ(AllHits(scene, point, view), hits);
    }
}

UNIT_TEST(Scene, RepeatedFilteredPicksTrackRepaintsMovementAndChangingViews)
{
    Scene scene;
    const auto root = scene.root();
    const ViewMapping view{Canvas};
    AddLayer(scene, root, Distant);
    const auto target = scene.add(root, Box);
    ASSERT_TRUE(target);
    ExpectPick(RepeatedPick(scene, Probe, view), *target, Probe);
    auto tint = Box;
    tint.color.r = 0;
    ASSERT_TRUE(scene.update(*target, tint));
    ExpectPick(RepeatedPick(scene, Probe, view), *target, Probe);
    ASSERT_TRUE(scene.update(*target, Distant));
    EXPECT_FALSE(RepeatedPick(scene, Probe, view));
    ExpectPick(RepeatedPick(scene, Distant.position, view), *target, Distant.position);
    ASSERT_TRUE(scene.setTransform(*target, Transform2D::translation(Probe - Distant.position)));
    ExpectPick(RepeatedPick(scene, Probe, view), *target, Distant.position);

    constexpr fungl::Size large{.width = 200, .height = 160};
    const ViewMapping fitted{large, Canvas};
    constexpr Point doubled{.x = Probe.x * 2, .y = Probe.y * 2};
    ExpectPick(RepeatedPick(scene, doubled, fitted, large), *target, Distant.position);
    EXPECT_FALSE(RepeatedPick(scene, Probe, fitted, large));
}

UNIT_TEST(Scene, FilteredPicksSurviveReplacementAndReentrantQueriesAfterWarmup)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto root = scene.root();
    AddLayer(scene, root, Distant);
    const auto back = scene.add(root, Box);
    const auto middle = scene.add(root, Box);
    const auto front = scene.add(root, Box);
    ASSERT_TRUE(back && middle && front);
    ExpectPick(RepeatedPick(scene, Probe, view), *front, Probe);
    std::vector<NodeId> visited;
    const auto predicate = [&](NodeId id, Point)
    {
        visited.push_back(id);

        if (id == *front)
        {
            EXPECT_TRUE(scene.remove(*front));
            EXPECT_TRUE(scene.remove(*middle));
            const auto replacement = scene.add(root, Box);
            EXPECT_TRUE(replacement);

            if (replacement)
            {
                ExpectPick(RepeatedPick(scene, Probe, view), *replacement, Probe);
            }
        }

        return true;
    };
    ExpectPick(scene.pick(Probe, Canvas, view, predicate), *back, Probe);
    EXPECT_EQ(visited, (std::vector{*front, *back}));
}

UNIT_TEST(Scene, FilteredPicksMatchExactTestsAtTranslatedAndSingularEdges)
{
    Scene scene;
    const ViewMapping view{Canvas};
    const auto root = scene.root();
    AddLayer(scene, root, Distant);
    const auto leaf = scene.add(root, Box);
    ASSERT_TRUE(leaf);
    const Transform2D tiny{.xx = 1e-24F, .yy = 1e-24F, .tx = Probe.x, .ty = Probe.y};
    const Transform2D huge{.xx = 1e24F, .yy = 1e24F, .tx = -1e24F, .ty = -1e24F};
    const Transform2D flipped{.xx = -1, .xy = .25F, .yx = .5F, .yy = 1, .tx = 16};

    for (const auto transform : {tiny, huge, flipped, Transform2D::scaling(0, 1)})
    {
        ASSERT_TRUE(scene.setTransform(*leaf, transform));
        const auto expected = AllHits(scene, Probe, view);
        std::ignore = RepeatedPick(scene, Probe, view);
        EXPECT_EQ(AllHits(scene, Probe, view), expected);
    }
}
