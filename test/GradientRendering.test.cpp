#include "Test.h"

import std;
import fungl;
import fungl.vector;

namespace
{
    namespace fv = fungl::vector;

    struct Sample
    {
        int x{};
        int y{};
        fungl::Pixel expected;
    };

    auto CheckColor(fungl::Pixel actual, fungl::Pixel expected) -> void
    {
        EXPECT_NEAR(actual.r, expected.r, 1);
        EXPECT_NEAR(actual.g, expected.g, 1);
        EXPECT_NEAR(actual.b, expected.b, 1);
        EXPECT_NEAR(actual.a, expected.a, 1);
    }

    auto CheckPixels(fungl::RenderTexture& target, std::span<const Sample> samples) -> void
    {
        const auto image = target.display().and_then([&target] { return target.capture(); });
        ASSERT_TRUE(image) << image.error().message;

        for (const auto& [x, y, expected] : samples)
        {
            SCOPED_TRACE(std::format("pixel ({}, {})", x, y));
            const auto actual = image->getPixel(x, y);
            ASSERT_TRUE(actual) << actual.error().message;
            CheckColor(*actual, expected);
        }
    }

    [[nodiscard]] auto Box(fungl::Point a, fungl::Point b) -> fv::Path
    {
        fv::Path path;
        path.moveTo(a).lineTo({.x = b.x, .y = a.y}).lineTo(b).lineTo({.x = a.x, .y = b.y}).close();
        return path;
    }
}

GPU_TEST(GradientRendering, ClampsLinearStopsAndUsesTheLastColorAtASharedOffset)
{
    constexpr fungl::Size size{.width = 32, .height = 8};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point start{.x = 0.5F};
    constexpr fungl::Point end{.x = 32.5F};
    constexpr fv::GradientStop red{.offset = 0.125F, .color = {.r = 1}};
    constexpr fv::GradientStop green{.offset = 0.375F, .color = {.g = 1}};
    constexpr fv::GradientStop before{.offset = 0.5F, .color = green.color};
    constexpr fv::GradientStop after{.offset = 0.5F, .color = {.b = 1}};
    constexpr fv::GradientStop white{.offset = 0.75F, .color = {.r = 1, .g = 1, .b = 1}};
    const auto gradient = fv::Gradient::linear(start, end, {red, green, before, after, white});
    constexpr fungl::Point corner{.x = 32, .y = 8};
    const auto fill = fv::Fill::create(Box({}, corner), {.edges = fungl::EdgeMode::Hard, .gradient = gradient});
    ASSERT_TRUE(fill) << fill.error().message;
    target->clear({.a = 0});
    target->draw(*fill);

    // Pixel centers 4, 12, 16 and 24 land exactly on the four offsets.
    constexpr std::array samples{Sample{.x = 1, .y = 4, .expected = {.r = 255}},
                                 Sample{.x = 8, .y = 4, .expected = {.r = 128, .g = 128}},
                                 Sample{.x = 15, .y = 4, .expected = {.g = 255}},
                                 Sample{.x = 16, .y = 4, .expected = {.b = 255}},
                                 Sample{.x = 20, .y = 4, .expected = {.r = 128, .g = 128, .b = 255}},
                                 Sample{.x = 30, .y = 4, .expected = {.r = 255, .g = 255, .b = 255}}};
    CheckPixels(*target, samples);
}

GPU_TEST(GradientRendering, PreservesMixedFillAndStrokeBindingsAcrossRetainedEdits)
{
    constexpr fungl::Size size{.width = 16, .height = 16};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point corner{.x = 16, .y = 8};
    const auto box = Box({}, corner);
    constexpr fungl::Point start{.y = 2.5F};
    constexpr fungl::Point end{.x = 16, .y = start.y};
    fv::Path path;
    path.moveTo(start).lineTo(end);
    constexpr fungl::Point center{.x = 4.5F, .y = start.y};
    constexpr float radius = 8;
    const auto radial = fv::Gradient::radial(center, radius, {{.offset = 0, .color = {.b = 1}}, {.offset = 1, .color = {.g = 1}}});
    const auto background = fv::Fill::create(box, {.gradient = radial});
    const auto solid = fv::Fill::create(box, {.color = {.r = 1}});
    const auto stroke = fv::Stroke::create(path, {.gradient = radial});
    const auto line = fv::Stroke::create(path);
    ASSERT_TRUE(background);
    ASSERT_TRUE(solid);
    ASSERT_TRUE(stroke);
    ASSERT_TRUE(line);
    fungl::RenderList list;
    const auto base = list.add(*background);
    const auto stripe = list.add(*line);
    constexpr fungl::Transform2D shift{.ty = 4};
    ASSERT_TRUE(list.setTransform(list.add(*stroke), shift));
    target->clear({.a = 0});
    target->draw(list, {.edges = fungl::EdgeMode::Hard});

    // The first draw keeps its original bindings while the next draw uses
    // an opaque red background and two instances of the radial stroke.
    ASSERT_TRUE(list.update(base, *solid));
    ASSERT_TRUE(list.update(stripe, *stroke));
    target->draw(list, {.transform = {.ty = corner.y}, .edges = fungl::EdgeMode::Hard});
    constexpr std::array samples{
        Sample{.x = 4, .y = 0, .expected = {.g = 64, .b = 191}}, Sample{.x = 4, .y = 2, .expected = {.r = 255, .g = 255, .b = 255}},
        Sample{.x = 4, .y = 6, .expected = {.b = 255}},          Sample{.x = 4, .y = 8, .expected = {.r = 255}},
        Sample{.x = 4, .y = 10, .expected = {.b = 255}},         Sample{.x = 8, .y = 14, .expected = {.g = 128, .b = 128}}};
    CheckPixels(*target, samples);
}

GPU_TEST(GradientRendering, MultipliesRadialFadeByTintAndSmoothEdgeCoverage)
{
    constexpr fungl::Size size{.width = 36, .height = 16};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point corner{.x = 12, .y = 8};
    constexpr float radius = 8;
    const auto gradient =
        fv::Gradient::radial({}, radius, {{.offset = 0, .color = {.r = 1, .g = 1, .b = 1}}, {.offset = 1, .color = {.b = 1, .a = 0}}});
    constexpr fungl::Color tint{.r = 1, .a = 0.5F};
    const auto fill = fv::Fill::create(Box({.x = -4, .y = -4}, corner), {.color = tint, .edges = fungl::EdgeMode::Smooth, .gradient = gradient});
    ASSERT_TRUE(fill) << fill.error().message;
    constexpr fungl::Transform2D transform{.xx = -2, .tx = 26.5F, .ty = 6.5F};
    target->clear({.a = 0});
    target->draw(*fill, {.transform = transform});

    // Capture returns straight alpha. Red stays saturated throughout the
    // fade, even where the top edge bisects the half-radius sample.
    constexpr std::array samples{Sample{.x = 26, .y = 6, .expected = {.r = 255, .a = 128}}, Sample{.x = 18, .y = 6, .expected = {.r = 255, .a = 64}},
                                 Sample{.x = 26, .y = 10, .expected = {.r = 255, .a = 64}}, Sample{.x = 26, .y = 2, .expected = {.r = 255, .a = 32}},
                                 Sample{.x = 8, .y = 6, .expected = {.a = 0}}};
    CheckPixels(*target, samples);
}

GPU_TEST(GradientRendering, KeepsOneLocalGradientAcrossShearedPixelWidthDashesAndBezierSpans)
{
    constexpr fungl::Size size{.width = 64, .height = 24};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point end{.x = 16};
    constexpr fungl::Point offset{.y = 12};
    constexpr fungl::Point control{.x = 8, .y = 4};
    fv::Path path;
    path.moveTo({}).lineTo(end);
    path.moveTo(offset).quadraticTo(control, end + offset);
    const auto gradient = fv::Gradient::linear({}, end, {{.offset = 0, .color = {.r = 1}}, {.offset = 1, .color = {.b = 1}}});
    const auto stroke = fv::Stroke::create(path, {.thickness = 4, .units = fungl::StrokeUnits::Pixels, .dashes = {4, 4}, .gradient = gradient});
    ASSERT_TRUE(stroke) << stroke.error().message;
    constexpr fungl::Transform2D shear{.xx = 2, .xy = 2, .tx = 4.5F, .ty = 4.5F};
    fungl::RenderList list;
    ASSERT_TRUE(list.setTransform(list.add(*stroke), shear));
    target->clear({.a = 0});
    target->draw(list, {.edges = fungl::EdgeMode::Smooth});

    // Local x = (column - 4)/2 - (row - 4). The quadratic passes through
    // (8, 8) in its second dash, mapping to the center of pixel (36, 12).
    constexpr std::array samples{Sample{.x = 8, .y = 4, .expected = {.r = 223, .b = 32}},
                                 Sample{.x = 16, .y = 4, .expected = {.a = 0}},
                                 Sample{.x = 24, .y = 4, .expected = {.r = 96, .b = 159}},
                                 Sample{.x = 24, .y = 5, .expected = {.r = 112, .b = 143}},
                                 Sample{.x = 24, .y = 7, .expected = {.a = 0}},
                                 Sample{.x = 36, .y = 12, .expected = {.r = 128, .b = 128}}};
    CheckPixels(*target, samples);
}
