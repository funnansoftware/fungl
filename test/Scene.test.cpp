#include "Test.h"

import std;
import fungl;
import fungl.scene;

namespace
{
    using fungl::ErrorCode;
    using fungl::Transform2D;
    using fungl::scene::NodeId;
    using fungl::scene::Scene;

    static_assert(std::copyable<NodeId> && std::equality_comparable<NodeId>);
    static_assert(!std::is_copy_constructible_v<Scene> && !std::is_copy_assignable_v<Scene>);
    static_assert(std::is_nothrow_move_constructible_v<Scene> && std::is_nothrow_move_assignable_v<Scene>);
    static_assert(fungl::RenderListSource<Scene> && !fungl::Drawable<Scene>);

    constexpr fungl::Rectangle Box{.size = {.width = 20, .height = 10}};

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

    auto ExpectReusable(Scene& scene, NodeId oldRoot) -> void
    {
        EXPECT_TRUE(std::empty(scene));
        // The moved-from scene must support inspection and new additions immediately.
        EXPECT_TRUE(std::empty(scene.renderList())); // NOLINT(clang-analyzer-cplusplus.Move)
        EXPECT_FALSE(scene.contains(oldRoot));
        const auto freshRoot = scene.root();
        EXPECT_NE(freshRoot, oldRoot);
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
    ASSERT_TRUE(scene.setTransform(root, offset));
    ASSERT_TRUE(scene.setVisible(root, false));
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
    ASSERT_TRUE(scene.add(root, Box));
}

UNIT_TEST(Scene, MovesTransferAllIdsAndReplaceTheDestinationTree)
{
    Scene source;
    const auto root = source.root();
    const auto leaf = source.add(root, Box);
    ASSERT_TRUE(leaf);
    auto moved = std::move(source);
    EXPECT_EQ(moved.root(), root);
    ExpectChildren(moved, root, {*leaf});
    ExpectReusable(source, root);

    const auto replacedRoot = source.root();
    const auto replacedLeaf = source.add(replacedRoot, Box);
    ASSERT_TRUE(replacedLeaf);
    source = std::move(moved);
    EXPECT_FALSE(source.contains(replacedRoot));
    EXPECT_FALSE(source.contains(*replacedLeaf));
    EXPECT_EQ(source.root(), root);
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
    ASSERT_TRUE(scene.remove(*stale));
    const auto valid = scene.add(root, Box);
    ASSERT_TRUE(valid);
    const Capture unexpected{[](fungl::DrawList&) { ADD_FAILURE() << "Captured a drawable with an invalid target"; }};

    for (const auto bad : {NodeId{}, *stale, other.root()})
    {
        EXPECT_FALSE(scene.contains(bad));
        ExpectError(scene.node(bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.children(bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.addGroup(bad), ErrorCode::InvalidNodeId);
        ExpectError(scene.add(bad, unexpected), ErrorCode::InvalidNodeId);
        ExpectError(scene.update(bad, unexpected), ErrorCode::InvalidNodeId);
        ExpectError(scene.setTransform(bad, {}), ErrorCode::InvalidNodeId);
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
    ExpectError(scene.add(*leaf, unexpected), ErrorCode::InvalidOperation);
    ExpectError(scene.addGroup(*leaf), ErrorCode::InvalidOperation);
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
