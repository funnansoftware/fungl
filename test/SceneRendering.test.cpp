#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/WindowTestAccess.h"

namespace
{
    auto ReportDifference(std::string_view name, const fungl::Image& actual, const fungl::Image& expected) -> void
    {
        auto diff = fungl::Image::create(actual.size());
        ASSERT_TRUE(diff) << diff.error().message;
        std::size_t changed{};

        for (auto&& [pixel, baseline, out] : std::views::zip(actual.pixels(), expected.pixels(), diff->pixels()))
        {
            if (pixel != baseline)
            {
                constexpr fungl::Pixel magenta{.r = 255, .b = 255};
                out = magenta;
                ++changed;
            }
        }

        double sum{};
        double squares{};
        double maximum{};

        for (const auto& [pixel, baseline] : std::views::zip(std::as_bytes(actual.pixels()), std::as_bytes(expected.pixels())))
        {
            const auto delta = std::abs(static_cast<double>(std::to_integer<int>(pixel) - std::to_integer<int>(baseline)));
            sum += delta;
            squares += delta * delta;
            maximum = std::max(maximum, delta);
        }

        const auto channels = static_cast<double>(expected.pixels().size_bytes());
        const auto save = [name](const fungl::Image& image, std::string_view suffix)
        {
            const std::filesystem::path file{std::format("scene-{}-{}.png", name, suffix)};
            const auto saved = image.savePng(file);
            EXPECT_TRUE(saved) << saved.error().message;
        };
        save(actual, "actual");
        save(expected, "flat");
        save(*diff, "diff");
        FAIL() << changed << " pixels differ, mean absolute channel delta " << sum / channels << ", RMS " << std::sqrt(squares / channels)
               << ", maximum " << maximum << ". See scene-" << name << "-*.png in " << std::filesystem::current_path();
    }

    // The flat reference uses hand-placed entries on the same GPU. Integer
    // coordinates and exact binary coefficients allow byte-for-byte comparison.
    auto CompareFrames(std::string_view name, const fungl::Window& scene, const fungl::Window& flat) -> void
    {
        SCOPED_TRACE(name);
        const auto actual = test::CaptureFrame(scene);
        ASSERT_TRUE(actual) << actual.error().message;
        const auto expected = test::CaptureFrame(flat);
        ASSERT_TRUE(expected) << expected.error().message;
        ASSERT_EQ(actual->size(), expected->size());
        const auto reference = expected->pixels();
        ASSERT_FALSE(std::empty(reference));
        constexpr auto minimumInk = 100;
        ASSERT_GT(std::ranges::count_if(reference, [clear = reference.front()](const auto& pixel) { return pixel != clear; }), minimumInk);

        if (!std::ranges::equal(actual->pixels(), reference))
        {
            ReportDifference(name, *actual, *expected);
        }
    }
}

GPU_TEST(Scene, MatchesFlatPixelsAcrossOrderingEditsViewsAndRevisions)
{
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    ASSERT_TRUE(reference) << reference.error().message;
    constexpr std::array pixels{fungl::Pixel{.r = 255}, fungl::Pixel{.g = 255}, fungl::Pixel{.b = 255}, fungl::Pixel{.r = 255, .g = 255}};
    const auto image = fungl::Image::create({.width = 2, .height = 2}, pixels);
    ASSERT_TRUE(image) << image.error().message;
    const auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    constexpr fungl::Size flameSize{.width = 24, .height = 24};
    const fungl::Sprite flame{.texture = *texture, .size = flameSize};
    constexpr fungl::Rectangle hull{.size = {.width = 20, .height = 24}, .color = {.b = 1, .a = 0.5F}};
    constexpr fungl::Rectangle spark{.size = {.width = 22, .height = 20}, .color = {.r = 1, .a = 0.5F}};
    fungl::Text label;
    label.text = "A";
    label.scale = 2;

    fungl::scene::Scene scene;
    const auto root = scene.root();
    const auto ship = scene.addGroup(root);
    const auto effects = scene.addGroup(root);
    ASSERT_TRUE(ship && effects);
    const auto fire = scene.add(*ship, flame);
    const auto body = scene.add(*ship, hull);
    const auto title = scene.add(root, label);
    ASSERT_TRUE(fire && body && title);
    ASSERT_TRUE(scene.setTransform(root, {.tx = 4, .ty = 6}));
    ASSERT_TRUE(scene.setTransform(*ship, {.xx = 2, .tx = 8, .ty = 4}));
    ASSERT_TRUE(scene.setTransform(*effects, {.tx = 12, .ty = 4}));
    ASSERT_TRUE(scene.setTransform(*fire, {.tx = 2}));
    ASSERT_TRUE(scene.setTransform(*body, {.tx = 6, .ty = 4}));
    ASSERT_TRUE(scene.setTransform(*title, {.tx = 28, .ty = 12}));

    fungl::RenderList flat;
    const auto place = [&](const auto& object, fungl::Transform2D world) { EXPECT_TRUE(flat.setTransform(flat.add(object), world)); };
    const auto compare = [&](std::string_view name)
    {
        reference->draw(flat);
        flat.clear();
        const auto presented = window->display();
        ASSERT_TRUE(presented) << presented.error().message;
        const auto control = reference->display();
        ASSERT_TRUE(control) << control.error().message;
        CompareFrames(name, *window, *reference);
    };

    // Insert into an empty group before the existing label, then move that
    // group across two overlapping leaves. Their alpha makes the order visible.
    const auto light = scene.add(*effects, spark);
    ASSERT_TRUE(light);
    ASSERT_TRUE(scene.setTransform(*light, {.tx = 14, .ty = 6}));
    constexpr fungl::Transform2D flameWorld{.xx = 2, .tx = 16, .ty = 10};
    constexpr fungl::Transform2D hullWorld{.xx = 2, .tx = 24, .ty = 14};
    constexpr fungl::Transform2D sparkWorld{.tx = 30, .ty = 16};
    constexpr fungl::Transform2D labelWorld{.tx = 32, .ty = 18};
    window->draw(scene);
    place(flame, flameWorld);
    place(hull, hullWorld);
    place(spark, sparkWorld);
    place(label, labelWorld);
    ASSERT_NO_FATAL_FAILURE(compare("insert"));

    fungl::Text invalid;
    invalid.scale = 0;
    const auto broken = scene.add(root, invalid);
    ASSERT_TRUE(broken);
    ASSERT_TRUE(scene.setVisible(*broken, false));
    ASSERT_TRUE(scene.moveBefore(*effects, *ship));
    window->draw(scene);
    place(spark, sparkWorld);
    place(flame, flameWorld);
    place(hull, hullWorld);
    place(label, labelWorld);
    ASSERT_NO_FATAL_FAILURE(compare("move"));

    // Revealing the broken text rejects this frame and leaves the previous
    // ordering and transforms available for redraw.
    ASSERT_TRUE(scene.setVisible(*broken, true));
    window->draw(scene);
    const auto rejected = window->display();
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::TextRenderingFailed);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("redraw", *window, *reference));
    ASSERT_TRUE(scene.remove(*broken));

    // Reparenting preserves the flame's local translation but removes the
    // ship's scale. Draw this revision twice with an immediate overlay between.
    ASSERT_TRUE(scene.reparent(*fire, *effects));
    constexpr fungl::RenderState shift{.transform = {.tx = 8, .ty = 16}};
    constexpr fungl::RenderState turn{.transform = {.xx = 0, .xy = -1, .yx = 1, .yy = 0, .tx = 144}};
    constexpr fungl::Rectangle bar{.position = {.x = 24, .y = 36}, .size = {.width = 128, .height = 4}, .color = {.g = 1, .a = 0.5F}};
    window->draw(scene, shift);
    window->draw(bar);
    window->draw(scene, turn);
    constexpr fungl::Transform2D shiftedSpark{.tx = 38, .ty = 32};
    constexpr fungl::Transform2D shiftedFlame{.tx = 26, .ty = 26};
    constexpr fungl::Transform2D shiftedHull{.xx = 2, .tx = 32, .ty = 30};
    constexpr fungl::Transform2D shiftedLabel{.tx = 40, .ty = 34};
    place(spark, shiftedSpark);
    place(flame, shiftedFlame);
    place(hull, shiftedHull);
    place(label, shiftedLabel);
    place(bar, {});
    constexpr fungl::Transform2D turnedSpark{.xx = 0, .xy = -1, .yx = 1, .yy = 0, .tx = 128, .ty = 30};
    constexpr fungl::Transform2D turnedFlame{.xx = 0, .xy = -1, .yx = 1, .yy = 0, .tx = 134, .ty = 18};
    constexpr fungl::Transform2D turnedHull{.xx = 0, .xy = -1, .yx = 2, .yy = 0, .tx = 130, .ty = 24};
    constexpr fungl::Transform2D turnedLabel{.xx = 0, .xy = -1, .yx = 1, .yy = 0, .tx = 126, .ty = 32};
    place(spark, turnedSpark);
    place(flame, turnedFlame);
    place(hull, turnedHull);
    place(label, turnedLabel);

    // The reflected third draw uses a new revision. Clear before display so
    // all three views must come from the queued snapshots.
    ASSERT_TRUE(scene.remove(*effects));
    constexpr fungl::RenderState mirror{.transform = {.xx = -1, .tx = 252}};
    window->draw(scene, mirror);
    scene.clear();
    constexpr fungl::Transform2D mirroredHull{.xx = -2, .tx = 228, .ty = 14};
    constexpr fungl::Transform2D mirroredLabel{.xx = -1, .tx = 220, .ty = 18};
    place(hull, mirroredHull);
    place(label, mirroredLabel);
    ASSERT_NO_FATAL_FAILURE(compare("views"));
}
