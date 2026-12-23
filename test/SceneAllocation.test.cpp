#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/AllocationFailure.h"

namespace
{
    using fungl::scene::NodeId;
    using fungl::scene::Scene;

    constexpr fungl::Triangle Shape{{.x = 2, .y = 3}, {.x = 10, .y = 3}, {.x = 2, .y = 10}, fungl::Color{.r = 1}};
    constexpr fungl::Transform2D Placement{.tx = 5, .ty = 6};

    auto ExpectChildren(const Scene& scene, NodeId parent, const std::vector<NodeId>& expected) -> void
    {
        const auto children = scene.children(parent);
        ASSERT_TRUE(children);
        EXPECT_EQ(*children, expected);
    }

    auto ExpectPlacement(const Scene& scene, NodeId id, bool moved) -> void
    {
        const auto node = scene.node(id);
        ASSERT_TRUE(node);
        EXPECT_EQ(node->worldTransform, moved ? Placement : fungl::Transform2D{});
        EXPECT_EQ(node->effectivelyVisible, !moved);
    }

    auto CheckInsertionFailure(std::size_t ordinal) -> void
    {
        SCOPED_TRACE(ordinal);
        Scene scene;
        const auto root = scene.root();
        const auto add = [&] { std::ignore = scene.add(root, Shape); };
        ASSERT_TRUE(test::ThrowsBadAlloc(add, ordinal));
        EXPECT_EQ(scene.root(), root);
        EXPECT_TRUE(std::empty(scene));
        EXPECT_TRUE(std::empty(scene.renderList()));
        ExpectChildren(scene, root, {});
        const auto leaf = scene.add(root, Shape);
        ASSERT_TRUE(leaf);
        ExpectChildren(scene, root, {*leaf});
        EXPECT_EQ(std::size(scene.renderList()), 1U);
    }

    struct Branch
    {
        Scene scene;
        NodeId root{scene.root()};
        NodeId target;
        NodeId group;
        std::vector<NodeId> leaves;
    };

    auto Prepare(Branch& branch) -> void
    {
        const auto target = branch.scene.addGroup(branch.root);
        const auto group = branch.scene.addGroup(branch.root);
        ASSERT_TRUE(target && group);
        branch.target = *target;
        branch.group = *group;
        ASSERT_TRUE(branch.scene.setTransform(*target, Placement));
        ASSERT_TRUE(branch.scene.setVisible(*target, false));
        constexpr auto leafCount = 100UZ;

        for (auto i = 0UZ; i < leafCount; ++i)
        {
            const auto leaf = branch.scene.add(*group, Shape);
            ASSERT_TRUE(leaf);
            branch.leaves.push_back(*leaf);
        }
    }

    auto ExpectSubtree(const Branch& branch, bool moved) -> void
    {
        const auto& [scene, root, target, group, leaves] = branch;
        const auto node = scene.node(group);
        ASSERT_TRUE(node);
        EXPECT_EQ(node->parent, moved ? target : root);
        EXPECT_EQ(std::size(scene.renderList()), std::size(leaves));
        ExpectChildren(scene, group, leaves);
        ExpectPlacement(scene, group, moved);

        for (const auto leaf : leaves)
        {
            ExpectPlacement(scene, leaf, moved);
        }
    }

    auto CheckReparentFailure(std::size_t ordinal) -> void
    {
        SCOPED_TRACE(ordinal);
        Branch branch;
        ASSERT_NO_FATAL_FAILURE(Prepare(branch));
        const auto move = [&] { std::ignore = branch.scene.reparent(branch.group, branch.target); };
        ASSERT_TRUE(test::ThrowsBadAlloc(move, ordinal));
        ExpectChildren(branch.scene, branch.root, {branch.target, branch.group});
        ExpectChildren(branch.scene, branch.target, {});
        ExpectSubtree(branch, false);
        ASSERT_TRUE(branch.scene.reparent(branch.group, branch.target));
        ExpectChildren(branch.scene, branch.root, {branch.target});
        ExpectChildren(branch.scene, branch.target, {branch.group});
        ExpectSubtree(branch, true);
    }
}

UNIT_TEST(SceneAllocation, FailedInsertionLeavesNoOrphanEntryAndCanRetry)
{
    // MSVC's debug iterators allocate a proxy in the noexcept default constructor
    // of a container. Failing that allocation terminates instead of throwing.
    if (test::CountAllocations([] { std::ignore = std::vector<int>{}; }) != 0)
    {
        GTEST_SKIP() << "Containers allocate in noexcept constructors";
    }

    // Count the entire first insertion, including node growth after the
    // render entry has been appended. Replay each failure on a fresh tree.
    Scene baseline;
    const auto parent = baseline.root();
    const auto allocations = test::CountAllocations([&] { std::ignore = baseline.add(parent, Shape); });
    ASSERT_GT(allocations, 0U);
    ASSERT_EQ(std::size(baseline), 1U);

    for (auto ordinal = 1UZ; ordinal <= allocations; ++ordinal)
    {
        CheckInsertionFailure(ordinal);
    }
}

UNIT_TEST(SceneAllocation, FailedReparentPreservesLinksAndPlacementAndCanRetry)
{
    // Measure scratch growth once without injecting a failure. Each later
    // pass starts with the same small staging buffer and a wide subtree.
    Branch baseline;
    ASSERT_NO_FATAL_FAILURE(Prepare(baseline));
    const auto allocations = test::CountAllocations([&] { std::ignore = baseline.scene.reparent(baseline.group, baseline.target); });
    ASSERT_GT(allocations, 0U);
    ExpectSubtree(baseline, true);

    for (auto ordinal = 1UZ; ordinal <= allocations; ++ordinal)
    {
        CheckReparentFailure(ordinal);
    }
}
