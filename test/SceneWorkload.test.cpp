#include "Test.h"

#include "benchmark/SceneWorkload.h"
#include "support/WindowTestAccess.h"

namespace
{
    using Motion = SceneWorkload::Motion;
    using Sweep = SceneWorkload::Sweep;
    constexpr fungl::Size Strip{.width = 8, .height = 1};

    auto ExpectStrip(fungl::RenderTexture& target, const std::array<fungl::Pixel, Strip.width>& expected) -> void
    {
        ASSERT_TRUE(target.display());
        const auto image = target.capture();
        ASSERT_TRUE(image) << image.error().message;
        ASSERT_EQ(image->size(), Strip);

        for (auto&& [x, pixel] : std::views::zip(std::views::iota(0UZ), expected))
        {
            EXPECT_EQ(image->pixels()[x], pixel) << "x = " << x;
        }
    }

    [[nodiscard]] auto Frame(SceneWorkload& world, fungl::RenderTexture& target, auto motion, std::size_t frame)
        -> std::expected<fungl::Image, fungl::Error>
    {
        if (auto edit = world.edit(motion, frame); !edit)
        {
            return std::unexpected{std::move(edit.error())};
        }

        world.draw(target, 2);
        return target.display().and_then([&] { return target.capture(); });
    }

    auto ExpectMovedTiles(const fungl::Image& initial, const fungl::Image& moved, std::span<const std::size_t> expected) -> void
    {
        ASSERT_EQ(initial.size(), SceneWorkload::Extent);
        ASSERT_EQ(moved.size(), SceneWorkload::Extent);
        // Sample the center of each tile in the left pane. Moving one cell swaps its color.
        constexpr auto columns = 16UZ;
        constexpr auto width = SceneWorkload::Pane / columns;

        for (const auto tile : std::views::iota(0UZ, columns * columns))
        {
            const auto x = ((tile % columns) * width) + (width / 2);
            const auto y = ((tile / columns) * width) + (width / 2);
            const auto index = (y * SceneWorkload::Extent.width) + x;
            EXPECT_EQ(initial.pixels()[index] != moved.pixels()[index], std::ranges::contains(expected, tile)) << tile;
        }
    }

    auto ExpectSweep(SceneWorkload& world, fungl::RenderTexture& target, const fungl::Image& initial, const fungl::Image& reference, Sweep sweep)
        -> void
    {
        SCOPED_TRACE(std::format("{} tiles, {} levels, batched={}", sweep.tiles, sweep.levels, sweep.batched));
        const auto moved = Frame(world, target, sweep, 0);
        ASSERT_TRUE(moved);
        EXPECT_TRUE(std::ranges::equal(reference.pixels(), moved->pixels()));
        const auto restored = Frame(world, target, sweep, 1);
        ASSERT_TRUE(restored);
        EXPECT_TRUE(std::ranges::equal(initial.pixels(), restored->pixels()));
    }

    auto ExpectPaneColors(const fungl::Image& home, const fungl::Image& moved, const fungl::Image& reference) -> void
    {
        ASSERT_NE(reference.pixels().front(), reference.pixels().back());
        constexpr auto center = SceneWorkload::Pane / 2;

        for (const auto x : {center, SceneWorkload::Pane + center})
        {
            EXPECT_EQ(home.getPixel(x, center), reference.pixels().front()) << x;
            EXPECT_EQ(moved.getPixel(x, center), reference.pixels().back()) << x;
        }
    }

    auto ExpectPainterOrder(const fungl::Image& home, const fungl::Image& moved) -> void
    {
        // Use immediate draws on the same backend for exact alpha rounding.
        // The red tile moves right, exposing green under a fixed blue overlay.
        constexpr fungl::Size pair{.width = 2, .height = 1};
        constexpr fungl::Color overlay{.b = 1, .a = 0.5F};
        auto flat = fungl::RenderTexture::create(pair);
        ASSERT_TRUE(flat);
        flat->clear({.g = 1});
        flat->draw(fungl::Rectangle{.size = {.width = 1, .height = 1}, .color = {.r = 1}});
        flat->draw(fungl::Rectangle{.size = pair, .color = overlay});
        ASSERT_TRUE(flat->display());
        const auto reference = flat->capture();
        ASSERT_TRUE(reference);
        ExpectPaneColors(home, moved, *reference);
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

GPU_TEST(SceneWorkload, SweepMovesOnlySelectedTilesAndRestoresBothPanes)
{
    auto world = SceneWorkload::create();
    auto target = fungl::RenderTexture::create(SceneWorkload::Extent);
    ASSERT_TRUE(world && target);
    const auto initial = Frame(*world, *target, Motion::Still, 0);
    ASSERT_TRUE(initial);
    constexpr std::array selected{136UZ, 37UZ, 194UZ};

    for (const auto count : {1UZ, std::size(selected)})
    {
        const Sweep outer{.tiles = count, .levels = 1, .batched = false};
        const auto reference = Frame(*world, *target, outer, 0);
        ASSERT_TRUE(reference);
        ExpectMovedTiles(*initial, *reference, std::span{selected}.first(count));
        ASSERT_TRUE(world->edit(outer, 1));
        ExpectSweep(*world, *target, *initial, *reference, {.tiles = count, .levels = 1, .batched = true});

        for (const auto levels : {2UZ, 4UZ})
        {
            ExpectSweep(*world, *target, *initial, *reference, {.tiles = count, .levels = levels, .batched = false});
            ExpectSweep(*world, *target, *initial, *reference, {.tiles = count, .levels = levels, .batched = true});
        }
    }
}

GPU_TEST(SceneWorkload, OffscreenEditsPreservePainterOrderWhenBothViewsReturn)
{
    auto target = fungl::RenderTexture::create(SceneWorkload::Extent);
    auto control = SceneWorkload::create(SceneWorkload::Grid::Control);
    ASSERT_TRUE(target && control);
    const auto home = Frame(*control, *target, Motion::Still, 0);
    const auto pan = Frame(*control, *target, Motion::Pan, 0);
    ASSERT_TRUE(control->edit(Motion::Pan, 1));
    const auto moved = Frame(*control, *target, Motion::Center, 0);
    ASSERT_TRUE(control->edit(Motion::Center, 1));
    const auto away = Frame(*control, *target, Motion::Return, 0);
    ASSERT_TRUE(home && pan && moved && away);
    EXPECT_FALSE(std::ranges::equal(home->pixels(), pan->pixels()));
    EXPECT_FALSE(std::ranges::equal(home->pixels(), away->pixels()));
    ASSERT_NO_FATAL_FAILURE(ExpectPainterOrder(*home, *moved));

    auto large = SceneWorkload::create(SceneWorkload::Grid::Large);
    ASSERT_TRUE(large);
    const auto check = [&](Motion motion, std::size_t frame, const fungl::Image& expected)
    {
        SCOPED_TRACE(std::format("motion {}, frame {}", std::to_underlying(motion), frame));
        const auto actual = Frame(*large, *target, motion, frame);
        ASSERT_TRUE(actual) << actual.error().message;
        ASSERT_EQ(actual->size(), expected.size());
        EXPECT_TRUE(std::ranges::equal(actual->pixels(), expected.pixels()));
    };

    check(Motion::Still, 0, *home);
    check(Motion::Pan, 0, *pan);
    check(Motion::Pan, 1, *home);
    check(Motion::Center, 0, *moved);
    check(Motion::Center, 1, *home);
    check(Motion::Hidden, 0, *home);
    const auto revealed = Frame(*large, *target, Motion::Return, 0);
    ASSERT_TRUE(revealed);
    EXPECT_FALSE(std::ranges::equal(away->pixels(), revealed->pixels()));
    check(Motion::Still, 0, *home);
    check(Motion::Hidden, 1, *home);

    // Editing the home tile while away must have exactly the same result
    // on the first frame back as editing it in full view.
    check(Motion::Return, 0, *away);
    check(Motion::Return, 1, *away);
    check(Motion::Return, 2, *moved);
    check(Motion::Return, 3, *home);
}

GPU_TEST(SceneWorkload, HiddenPagesMoveIntoEitherViewportWithoutMovingTheCameras)
{
    constexpr fungl::Pixel red{.r = 255};
    constexpr fungl::Pixel green{.g = 255};
    constexpr fungl::Pixel black{};
    constexpr fungl::Size cell{.width = 1, .height = 1};
    fungl::scene::Scene scene;

    // Only the last green cell of two full pages can reach the strip.
    // Its red neighbor starts a partial page.
    constexpr int rows = 128;

    for (int y = 1 - rows; y <= 0; ++y)
    {
        ASSERT_TRUE(scene.add(scene.root(), fungl::Rectangle{.position = {.y = static_cast<float>(y)}, .size = cell, .color = {.g = 1}}));
    }

    ASSERT_TRUE(scene.add(scene.root(), fungl::Rectangle{.position = {.x = 1}, .size = cell, .color = {.r = 1}}));
    auto target = fungl::RenderTexture::create(Strip);
    ASSERT_TRUE(target);

    // The left pane sees [0, 4) and the right pane sees [8, 10) at 2x.
    constexpr fungl::Viewport left{.size = {.width = 4, .height = 1}};
    constexpr fungl::Viewport right{.position = {.x = 4}, .size = left.size};
    constexpr fungl::Camera zoom{.position = fungl::Point{.x = 9, .y = 0.5F}, .zoom = 2};
    const auto check = [&](float x, const std::array<fungl::Pixel, Strip.width>& expected)
    {
        SCOPED_TRACE(x);
        ASSERT_TRUE(scene.setTransform(scene.root(), {.tx = x}));
        target->clear();
        target->draw(scene, {.viewport = left, .camera = fungl::Camera{}});
        target->draw(scene, {.viewport = right, .camera = zoom});
        ExpectStrip(*target, expected);
    };

    constexpr float hidden = 32;
    constexpr float entering = 7.5F;
    constexpr float leaving = 9.5F;
    check(hidden, {black, black, black, black, black, black, black, black});
    check(2, {black, black, green, red, black, black, black, black});
    check(entering, {black, black, black, black, green, red, red, black});
    check(leaving, {black, black, black, black, black, black, black, green});
    check(-1, {red, black, black, black, black, black, black, black});
}

GPU_TEST(SceneWorkload, RepeatedViewsKeepTheirOwnRevisionAndPainterOrderAsLayersChange)
{
    constexpr fungl::Pixel red{.r = 255};
    constexpr fungl::Pixel green{.g = 255};
    constexpr fungl::Pixel blue{.b = 255};
    constexpr fungl::Pixel black{};
    constexpr fungl::Size pair{.width = 2, .height = 1};
    constexpr fungl::Transform2D rightView{.tx = 5};
    fungl::scene::Scene scene;
    fungl::scene::Scene other;
    ASSERT_TRUE(scene.add(scene.root(), fungl::Rectangle{.size = pair, .color = {.r = 1}}));
    ASSERT_TRUE(other.add(other.root(), fungl::Rectangle{.size = pair, .color = {.g = 1}}));
    auto target = fungl::RenderTexture::create(Strip);
    ASSERT_TRUE(target);

    // The second red view covers part of a different scene. Moving the root
    // affects only the final view, even though all three have the same layout.
    target->clear();
    target->draw(scene);
    target->draw(fungl::Rectangle{.position = {.x = 1}, .size = {.width = 3, .height = 1}, .color = {.b = 1}});
    target->draw(other, {.transform = {.tx = 2}});
    target->draw(scene, {.transform = {.tx = 3}});
    ASSERT_TRUE(scene.setTransform(scene.root(), {.tx = 1}));
    target->draw(scene, {.transform = rightView});
    ASSERT_NO_FATAL_FAILURE(ExpectStrip(*target, {red, blue, green, red, red, black, red, red}));

    // Keep only the latest revision, then draw it twice after changing layer order.
    target->clear();
    target->draw(scene);
    ASSERT_NO_FATAL_FAILURE(ExpectStrip(*target, {black, red, red, black, black, black, black, black}));
    target->clear();
    target->draw(other);
    target->draw(scene, {.transform = {.tx = 1}});
    target->draw(scene, {.transform = rightView});
    ASSERT_NO_FATAL_FAILURE(ExpectStrip(*target, {green, green, red, red, black, black, red, red}));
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
