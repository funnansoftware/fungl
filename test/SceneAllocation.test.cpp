#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/AllocationFailure.h"
#include "support/Effect.h"
#include "support/WindowTestAccess.h"

namespace
{
    using fungl::scene::NodeId;
    using fungl::scene::Scene;
    using fungl::scene::TransformEdit;

    constexpr fungl::Triangle Shape{{.x = 2, .y = 3}, {.x = 10, .y = 3}, {.x = 2, .y = 10}, fungl::Color{.r = 1}};
    constexpr fungl::Transform2D Placement{.tx = 5, .ty = 6};
    constexpr fungl::Viewport Pane{.position = {.x = 10, .y = 20}, .size = {.width = 80, .height = 60}};

    [[nodiscard]] auto FillBinding(const fungl::Window& window) -> std::expected<fungl::ShaderBinding, fungl::Error>
    {
        auto shader = test::CreateEffect(window, true);

        if (!shader)
        {
            return std::unexpected{std::move(shader.error())};
        }

        constexpr std::array red{1.0F, 0.0F, 0.0F, 1.0F};
        return shader->bind(std::as_bytes(std::span{red}));
    }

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

    auto ExpectWorldTransform(const Scene& scene, NodeId id, const fungl::Transform2D& world) -> void
    {
        const auto node = scene.node(id);
        ASSERT_TRUE(node);
        EXPECT_EQ(node->worldTransform, world);
    }

    auto ExpectIdentity(const Scene& scene, NodeId id) -> void
    {
        const auto node = scene.node(id);
        ASSERT_TRUE(node);
        EXPECT_EQ(node->localTransform, fungl::Transform2D{});
        EXPECT_EQ(node->worldTransform, fungl::Transform2D{});
    }

    auto CheckBatchFailure(std::size_t ordinal) -> void
    {
        SCOPED_TRACE(ordinal);
        Scene scene;
        const auto root = scene.root();
        const auto leaf = scene.add(root, Shape);
        ASSERT_TRUE(leaf);
        const std::array edits{TransformEdit{.id = root, .local = Placement}, TransformEdit{.id = *leaf, .local = Placement}};
        ASSERT_TRUE(test::ThrowsBadAlloc([&] { std::ignore = scene.setTransforms(edits); }, ordinal));

        ExpectIdentity(scene, root);
        ExpectIdentity(scene, *leaf);
        ASSERT_TRUE(scene.setTransforms(edits));
        ExpectWorldTransform(scene, root, Placement);
        ExpectWorldTransform(scene, *leaf, Placement * Placement);
    }

    auto ExpectViewport(const Branch& branch, bool applied) -> void
    {
        const auto& [scene, root, target, group, leaves] = branch;
        const auto node = scene.node(group);
        ASSERT_TRUE(node);
        EXPECT_EQ(node->viewport, applied ? std::optional{Pane} : std::nullopt);
        const auto world = applied ? fungl::Transform2D{} : Placement;
        EXPECT_EQ(node->worldTransform, world);
        ExpectChildren(scene, root, {target, group});
        ExpectChildren(scene, group, leaves);
        EXPECT_EQ(std::size(scene.renderList()), std::size(leaves));

        for (const auto leaf : leaves)
        {
            ExpectWorldTransform(scene, leaf, world);
        }
    }

    // Set the root transform before adding descendants so the staging buffer still needs to grow.
    auto PrepareViewport(Branch& branch) -> void
    {
        ASSERT_TRUE(branch.scene.setTransform(branch.root, Placement));
        Prepare(branch);
    }

    auto CheckViewportFailure(std::size_t ordinal) -> void
    {
        SCOPED_TRACE(ordinal);
        Branch branch;
        ASSERT_NO_FATAL_FAILURE(PrepareViewport(branch));
        const auto apply = [&] { std::ignore = branch.scene.setViewport(branch.group, Pane); };
        ASSERT_TRUE(test::ThrowsBadAlloc(apply, ordinal));
        ExpectViewport(branch, false);
        ASSERT_TRUE(branch.scene.setViewport(branch.group, Pane));
        ExpectViewport(branch, true);
    }
}

UNIT_TEST(SceneAllocation, FailedInsertionLeavesNoOrphanEntryAndCanRetry)
{
    if (test::NewContainersAllocate())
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

UNIT_TEST(SceneAllocation, TransformBatchCanRetryAfterFailureAndReuseScratchStorage)
{
    Scene scene;
    const auto root = scene.root();
    const auto leaf = scene.add(root, Shape);
    ASSERT_TRUE(leaf);
    std::array edits{TransformEdit{.id = root, .local = Placement}, TransformEdit{.id = *leaf, .local = Placement}};
    const auto apply = [&] { std::ignore = scene.setTransforms(edits); };
    const auto allocations = test::CountAllocations(apply);
    ASSERT_GT(allocations, 0UZ);
    ExpectWorldTransform(scene, *leaf, Placement * Placement);

    // A second batch covering the same nodes reuses the staging storage.
    edits.front().local = {};
    edits.back().local = {};
    EXPECT_EQ(test::CountAllocations(apply), 0UZ);
    ExpectWorldTransform(scene, *leaf, {});

    for (auto ordinal = 1UZ; ordinal <= allocations; ++ordinal)
    {
        CheckBatchFailure(ordinal);
    }
}

UNIT_TEST(SceneAllocation, FailedViewportEditPreservesInheritedPlacementAndCanRetry)
{
    Branch baseline;
    ASSERT_NO_FATAL_FAILURE(PrepareViewport(baseline));
    const auto allocations = test::CountAllocations([&] { std::ignore = baseline.scene.setViewport(baseline.group, Pane); });
    ASSERT_GT(allocations, 0U);
    ExpectViewport(baseline, true);

    for (auto ordinal = 1UZ; ordinal <= allocations; ++ordinal)
    {
        CheckViewportFailure(ordinal);
    }
}

GPU_TEST(SceneAllocation, CameraSubmissionsRecoverFromFailureAndReuseStorage)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.add(root, Shape));
    const auto submit = [&] { window->draw(scene); };
    submit();
    window->clear();
    ASSERT_TRUE(scene.setCamera(root, fungl::Camera{}));
    ASSERT_TRUE(test::ThrowsBadAlloc(submit));

    const auto move = [&](float zoom)
    {
        std::ignore = scene.setCamera(root, fungl::Camera{.zoom = zoom});
        submit();
        window->clear();
    };
    move(2);
    move(3);

    // A frame swap constructs containers.
    if (!test::NewContainersAllocate())
    {
        EXPECT_EQ(test::CountAllocations([&] { move(4); }), 0UZ);
    }

    // Three live revisions force a fresh allocation. Detaching the last
    // override from inside its handler must leave the pending draws intact.
    submit();
    ASSERT_TRUE(scene.setCamera(root, fungl::Camera{.zoom = 5}));
    submit();
    ASSERT_TRUE(scene.setCamera(root, fungl::Camera{.zoom = 6}));
    bool detached{};
    EXPECT_FALSE(test::ThrowsBadAlloc(submit, 1, [&] { detached = scene.setCamera(root, std::nullopt).has_value(); }));
    EXPECT_TRUE(detached);
    submit();
    ASSERT_TRUE(window->display());
}

GPU_TEST(SceneAllocation, CameraEditsDuringFirstSubmissionInvalidateTheCachedView)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.add(root, Shape));
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group && scene.add(*group, Shape));
    const auto submit = [&] { window->draw(scene); };
    submit();
    window->clear();

    // Changing the root from identity to the child's camera should merge
    // both ranges on the next draw, even when the description is growing.
    constexpr fungl::Camera zoom{.zoom = 2};
    const auto reset = [&]
    {
        window->clear();
        ASSERT_TRUE(scene.setCamera(root, std::nullopt));
        ASSERT_TRUE(scene.setCamera(*group, std::nullopt));
        ASSERT_TRUE(scene.setCamera(root, fungl::Camera{}));
        ASSERT_TRUE(scene.setCamera(*group, zoom));
    };
    ASSERT_NO_FATAL_FAILURE(reset());
    const auto allocations = test::CountAllocations(submit);
    ASSERT_GT(allocations, 0UZ);
    ASSERT_EQ(test::LastSubmission(*window).ranges, 2UZ);

    for (auto ordinal = 1UZ; ordinal <= allocations; ++ordinal)
    {
        SCOPED_TRACE(ordinal);
        ASSERT_NO_FATAL_FAILURE(reset());
        bool changed{};
        ASSERT_FALSE(test::ThrowsBadAlloc(submit, ordinal, [&] { changed = scene.setCamera(root, zoom).has_value(); }));
        ASSERT_TRUE(changed);
        window->clear();
        submit();
        EXPECT_EQ(test::LastSubmission(*window).ranges, 1UZ);
    }
}

GPU_TEST(SceneAllocation, FirstCameraAddedDuringShaderSubmissionAppliesToTheNextDraw)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto binding = FillBinding(*window);
    ASSERT_TRUE(binding) << binding.error().message;
    Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.add(root, Shape));
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group && scene.add(*group, Shape));

    // Warm the geometry and layer so the first allocation creates the view cache.
    window->draw(scene);
    window->clear();
    const auto submit = [&] { window->draw(scene, {.shader = *binding}); };
    bool changed{};
    ASSERT_FALSE(test::ThrowsBadAlloc(submit, 1, [&] { changed = scene.setCamera(*group, fungl::Camera{.zoom = 2}).has_value(); }));
    ASSERT_TRUE(changed);
    const auto original = test::LastSubmission(*window);
    EXPECT_EQ(original.ranges, 1UZ);

    submit();
    const auto updated = test::LastSubmission(*window);
    EXPECT_EQ(updated.geometry, original.geometry);
    EXPECT_EQ(updated.ranges, 2UZ);
    EXPECT_TRUE(window->display());
}

GPU_TEST(SceneAllocation, ClearingAPlainListDuringViewCacheCreationKeepsTheSubmission)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto binding = FillBinding(*window);
    ASSERT_TRUE(binding) << binding.error().message;
    fungl::RenderList list;
    std::ignore = list.add(Shape);
    window->draw(list);
    window->clear();
    const auto submit = [&] { window->draw(list, {.shader = *binding}); };
    ASSERT_FALSE(test::ThrowsBadAlloc(submit, 1, [&] { list.clear(); }));
    ASSERT_TRUE(std::empty(list));
    EXPECT_EQ(test::LastSubmission(*window).ranges, 1UZ);
    EXPECT_TRUE(window->display());
}
