#include "Test.h"

#include "benchmark/SceneWorkload.h"
#include "support/WindowTestAccess.h"

namespace
{
    using Motion = SceneWorkload::Motion;

    [[nodiscard]] auto Frame(SceneWorkload& world, fungl::RenderTexture& target, Motion motion, std::size_t frame)
        -> std::expected<fungl::Image, fungl::Error>
    {
        if (auto edit = world.edit(motion, frame); !edit)
        {
            return std::unexpected{std::move(edit.error())};
        }

        world.draw(target, 2);
        return target.display().and_then([&] { return target.capture(); });
    }
}

GPU_TEST(SceneWorkload, SparseEditsUploadOneTilePerCopyAndReachOnlyTheVisiblePanes)
{
    auto world = SceneWorkload::create();
    auto target = fungl::RenderTexture::create(SceneWorkload::Extent);
    ASSERT_TRUE(world && target);
    const auto initial = Frame(*world, *target, Motion::Still, 0);
    ASSERT_TRUE(initial);
    const auto full = test::LastRenderStats(*target);
    constexpr auto tileBytes = 128UZ * sizeof(fungl::Triangle::Vertices);
    constexpr auto tiles = 256UZ;
    ASSERT_GT(full.uploads, 0UZ);
    EXPECT_EQ(full.uploadBytes, full.uploads * tiles * tileBytes);

    for (const auto motion : {Motion::Center, Motion::Corner})
    {
        const auto moved = Frame(*world, *target, motion, 0);
        ASSERT_TRUE(moved);
        const auto patch = test::LastRenderStats(*target);
        ASSERT_GT(patch.uploads, 0UZ);
        EXPECT_EQ(patch.uploadBytes, patch.uploads * tileBytes);

        // A corner edit is outside the zoomed pane. A center edit is visible in both.
        bool left{};
        bool right{};

        for (const auto i : std::views::iota(0UZ, std::size(initial->pixels())))
        {
            if (initial->pixels()[i] != moved->pixels()[i])
            {
                const auto x = i % SceneWorkload::Extent.width;
                (x < SceneWorkload::Pane ? left : right) = true;
            }
        }

        EXPECT_TRUE(left);
        EXPECT_EQ(right, motion == Motion::Center);
        const auto restored = Frame(*world, *target, motion, 1);
        ASSERT_TRUE(restored);
        EXPECT_TRUE(std::ranges::equal(initial->pixels(), restored->pixels()));
    }
}

GPU_TEST(SceneWorkload, GroupNestedAndBatchedEditsProduceTheSameMotion)
{
    auto world = SceneWorkload::create();
    auto target = fungl::RenderTexture::create(SceneWorkload::Extent);
    ASSERT_TRUE(world && target);
    const auto initial = Frame(*world, *target, Motion::Still, 0);
    const auto groups = Frame(*world, *target, Motion::Groups, 0);
    ASSERT_TRUE(initial && groups);
    EXPECT_FALSE(std::ranges::equal(initial->pixels(), groups->pixels()));
    const auto reset = Frame(*world, *target, Motion::Groups, 1);
    ASSERT_TRUE(reset);
    EXPECT_TRUE(std::ranges::equal(initial->pixels(), reset->pixels()));

    for (const auto motion : {Motion::Nested, Motion::Batched})
    {
        SCOPED_TRACE(motion == Motion::Nested ? "nested" : "batched");
        const auto moved = Frame(*world, *target, motion, 0);
        ASSERT_TRUE(moved);
        EXPECT_TRUE(std::ranges::equal(groups->pixels(), moved->pixels()));

        const auto repeated = Frame(*world, *target, motion, 0);
        ASSERT_TRUE(repeated);
        EXPECT_TRUE(std::ranges::equal(groups->pixels(), repeated->pixels()));

        const auto restored = Frame(*world, *target, motion, 1);
        ASSERT_TRUE(restored);
        EXPECT_TRUE(std::ranges::equal(initial->pixels(), restored->pixels()));
    }
}

GPU_TEST(SceneWorkload, OpposingLocalEditsPreserveTheImageUntilTheParentMovesAgain)
{
    using fungl::scene::TransformEdit;
    constexpr fungl::Size extent{.width = 32, .height = 16};
    constexpr fungl::Rectangle box{.position = {.x = 12}, .size = {.width = 8, .height = 8}};
    fungl::scene::Scene scene;
    const auto root = scene.root();
    const auto leaf = scene.add(root, box);
    auto target = fungl::RenderTexture::create(extent);
    ASSERT_TRUE(leaf && target);
    const auto draw = [&]
    {
        target->clear();
        target->draw(scene);
        return target->display().and_then([&] { return target->capture(); });
    };

    const auto initial = draw();
    ASSERT_TRUE(initial);
    const std::array edits{TransformEdit{.id = root, .local = {.tx = 8}}, TransformEdit{.id = *leaf, .local = {.tx = -8}}};
    ASSERT_TRUE(scene.setTransforms(edits));
    const auto balanced = draw();
    ASSERT_TRUE(balanced);
    EXPECT_TRUE(std::ranges::equal(initial->pixels(), balanced->pixels()));

    // Removing only the parent's shift must reveal the leaf's new local placement.
    ASSERT_TRUE(scene.setTransform(root, {}));
    const auto moved = draw();
    ASSERT_TRUE(moved);
    EXPECT_FALSE(std::ranges::equal(initial->pixels(), moved->pixels()));
}
