#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/AllocationFailure.h"
#include "support/SceneBatch.h"
#include "support/WindowTestAccess.h"

namespace
{
    using fungl::ErrorCode;
    using fungl::Transform2D;
    using fungl::scene::NodeId;
    using fungl::scene::Scene;
    using test::TransformEdit;

    constexpr fungl::Rectangle Box{.size = {.width = 10, .height = 10}};
    constexpr Transform2D Shift{.tx = 7};
    constexpr Transform2D Stretch{.xx = 2};

    auto ExpectPlacement(const Scene& scene, NodeId id, Transform2D local, Transform2D world, bool effective = true) -> void
    {
        const auto node = scene.node(id);
        ASSERT_TRUE(node) << node.error().message;
        EXPECT_EQ(node->localTransform, local);
        EXPECT_EQ(node->worldTransform, world);
        EXPECT_EQ(node->effectivelyVisible, effective);
    }

    auto ExpectError(const std::expected<void, fungl::Error>& result, ErrorCode code) -> void
    {
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, code);
        EXPECT_FALSE(std::empty(result.error().message));
    }

    auto CheckAllocationFailure(std::size_t ordinal) -> void
    {
        SCOPED_TRACE(ordinal);
        Scene scene;
        const auto root = scene.root();
        const auto leaf = scene.add(root, Box);
        ASSERT_TRUE(leaf);
        const std::array edits{TransformEdit{.id = root, .local = Stretch}, TransformEdit{.id = *leaf, .local = Shift}};
        ASSERT_TRUE(test::ThrowsBadAlloc([&] { std::ignore = test::SetTransforms(scene, edits); }, ordinal));
        ExpectPlacement(scene, root, {}, {});
        ExpectPlacement(scene, *leaf, {}, {});
        ASSERT_TRUE(test::SetTransforms(scene, edits));
        ExpectPlacement(scene, root, Stretch, Stretch);
        ExpectPlacement(scene, *leaf, Shift, Stretch * Shift);
    }
}

UNIT_TEST(SceneBatch, UsesTheLastLocalTransformRegardlessOfTreeOrder)
{
    Scene scene;
    ASSERT_TRUE(test::SetTransforms(scene, {}));
    const auto group = scene.addGroup(scene.root());
    const auto sibling = scene.add(scene.root(), Box);
    ASSERT_TRUE(group && sibling);
    const auto leaf = scene.add(*group, Box);
    ASSERT_TRUE(leaf);
    const std::array edits{TransformEdit{.id = *leaf, .local = Shift}, TransformEdit{.id = *group, .local = Shift},
                           TransformEdit{.id = *sibling, .local = Shift}, TransformEdit{.id = *group, .local = Stretch}};
    ASSERT_TRUE(test::SetTransforms(scene, edits));
    ExpectPlacement(scene, *group, Stretch, Stretch);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift);
    ExpectPlacement(scene, *sibling, Shift, Shift);
}

UNIT_TEST(SceneBatch, PreservesMaskedLocalsAndRestartsTransformsAtHiddenViewports)
{
    Scene scene;
    const auto root = scene.root();
    const auto masked = scene.add(root, Box);
    const auto pane = scene.addGroup(root);
    ASSERT_TRUE(masked && pane);
    const auto leaf = scene.add(*pane, Box);
    ASSERT_TRUE(leaf);
    constexpr fungl::Viewport viewport{.size = Box.size};
    ASSERT_TRUE(scene.setViewport(*pane, viewport));
    ASSERT_TRUE(scene.setVisible(root, false));
    constexpr Transform2D flat{.xx = 0};
    ASSERT_TRUE(scene.setTransform(root, flat));
    const std::array edits{TransformEdit{.id = root, .local = flat}, TransformEdit{.id = *masked, .local = Shift},
                           TransformEdit{.id = *pane, .local = Stretch}, TransformEdit{.id = *leaf, .local = Shift}};
    ASSERT_TRUE(test::SetTransforms(scene, edits));
    ExpectPlacement(scene, *masked, Shift, flat, false);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift, false);
    ASSERT_TRUE(scene.setTransform(root, {}));
    ASSERT_TRUE(scene.setVisible(root, true));
    ExpectPlacement(scene, *masked, Shift, Shift);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift);
}

UNIT_TEST(SceneBatch, RejectsInvalidInputsBeforeApplyingAnyEdit)
{
    Scene scene;
    Scene other;
    const auto removed = scene.add(scene.root(), Box);
    ASSERT_TRUE(removed && scene.remove(*removed));
    const auto leaf = scene.add(scene.root(), Box);
    ASSERT_TRUE(leaf);
    const TransformEdit move{.id = *leaf, .local = Shift};

    for (const auto id : {NodeId{}, *removed, other.root()})
    {
        const std::array edits{move, TransformEdit{.id = id, .local = Stretch}};
        ExpectError(test::SetTransforms(scene, edits), ErrorCode::InvalidNodeId);
        ExpectPlacement(scene, *leaf, {}, {});
    }

    constexpr Transform2D invalid{.tx = std::numeric_limits<float>::quiet_NaN()};
    const std::array overwritten{TransformEdit{.id = *leaf, .local = invalid}, move};
    ExpectError(test::SetTransforms(scene, overwritten), ErrorCode::InvalidTransform);
    ExpectPlacement(scene, *leaf, {}, {});
}

UNIT_TEST(SceneBatch, ValidatesOnlyTheFinalWorldTransformsAndRollsBackDisjointBranchesOnOverflow)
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
    ExpectError(test::SetTransforms(scene, std::span{edits}.first(2)), ErrorCode::InvalidTransform);
    ExpectPlacement(scene, *first, {}, {});
    ExpectPlacement(scene, *group, {}, {});
    ExpectPlacement(scene, *leaf, huge, huge);

    // The parent edit alone overflows, but the leaf edit makes the final pose finite.
    ASSERT_TRUE(test::SetTransforms(scene, edits));
    ExpectPlacement(scene, *first, Shift, Shift);
    ExpectPlacement(scene, *group, Stretch, Stretch);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift);
}

UNIT_TEST(SceneBatch, ScratchGrowthCanFailAndRetryWithoutLeavingPartialEdits)
{
    Scene scene;
    const auto root = scene.root();
    const auto leaf = scene.add(root, Box);
    ASSERT_TRUE(leaf);
    std::array edits{TransformEdit{.id = root, .local = Stretch}, TransformEdit{.id = *leaf, .local = Shift}};
    const auto apply = [&] { std::ignore = test::SetTransforms(scene, edits); };
    const auto allocations = test::CountAllocations(apply);
    ASSERT_GT(allocations, 0UZ);
    ExpectPlacement(scene, *leaf, Shift, Stretch * Shift);

    // A second batch covering the same nodes reuses the staging storage.
    edits.front().local = {};
    edits.back().local = {};
    EXPECT_EQ(test::CountAllocations(apply), 0UZ);
    ExpectPlacement(scene, *leaf, {}, {});

    for (auto ordinal = 1UZ; ordinal <= allocations; ++ordinal)
    {
        CheckAllocationFailure(ordinal);
    }
}

GPU_TEST(SceneBatch, OpposingLocalEditsLeaveRetainedVerticesUntouched)
{
    Scene scene;
    const auto root = scene.root();
    const auto leaf = scene.add(root, Box);
    auto target = fungl::RenderTexture::create(Box.size);
    ASSERT_TRUE(leaf && target);
    target->clear();
    target->draw(scene);
    ASSERT_TRUE(target->display());
    ASSERT_GT(test::LastRenderStats(*target).uploadBytes, 0UZ);

    // The parent moves, but the leaf cancels that movement in the final pose.
    constexpr Transform2D back{.tx = -Shift.tx};
    const std::array edits{TransformEdit{.id = root, .local = Shift}, TransformEdit{.id = *leaf, .local = back}};
    ASSERT_TRUE(test::SetTransforms(scene, edits));
    ExpectPlacement(scene, *leaf, back, {});
    target->clear();
    target->draw(scene);
    ASSERT_TRUE(target->display());
    const auto stats = test::LastRenderStats(*target);
    EXPECT_EQ(stats.draws, 1UZ);
    EXPECT_EQ(stats.uploads, 0UZ);
}
