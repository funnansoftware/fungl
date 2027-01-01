#include "Test.h"

#include "../example/pixelpainter/Artwork.h"
#include "../example/pixelpainter/Painter.h"
#include "../example/pixelpainter/Toolbar.h"

namespace
{
    constexpr fungl::Size WindowSize{.width = 960, .height = 640};
    constexpr fungl::Size TinyWindow{.width = 45, .height = 22};

    [[nodiscard]] auto ReadLayout(fungl::Size size) -> std::expected<Layout, fungl::Error>
    {
        auto image = MakeRocket();

        if (!image)
        {
            return std::unexpected{std::move(image.error())};
        }

        fungl::scene::Scene scene;
        fungl::ui::Controls controls{scene};
        const Painter painter{std::move(*image)};
        auto toolbar = Toolbar::create(controls, painter);

        if (!toolbar)
        {
            return std::unexpected{std::move(toolbar.error())};
        }

        if (auto result = toolbar->arrange(controls, painter, {.size = size, .mapping = fungl::ViewMapping{size}}); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        return toolbar->layout;
    }
}

UNIT_TEST(Layout, SharedEdgesBelongToTheTileStartingThere)
{
    const auto layout = ReadLayout(WindowSize);
    ASSERT_TRUE(layout) << layout.error().message;
    const auto first = layout->tile(0, 0).bounds();
    EXPECT_FALSE(first.intersects(layout->tile(1, 0).bounds()));
    EXPECT_FALSE(first.intersects(layout->tile(0, 1).bounds()));

    EXPECT_EQ(layout->cell({.x = first.right - 0.5F, .y = first.bottom - 0.5F}), 0);
    EXPECT_EQ(layout->cell({.x = first.right, .y = first.top}), 1);
    EXPECT_EQ(layout->cell({.x = first.left, .y = first.bottom}), CanvasSide);
    EXPECT_EQ(layout->cell({.x = first.right, .y = first.bottom}), CanvasSide + 1);
}

UNIT_TEST(Layout, RejectsPointsOutsideTheCanvasBeforeConvertingToCells)
{
    const auto layout = ReadLayout(WindowSize);
    ASSERT_TRUE(layout) << layout.error().message;
    const auto canvas = layout->canvas.bounds();
    EXPECT_EQ(layout->cell(layout->canvas.position), 0);
    EXPECT_FALSE(layout->cell({.x = canvas.left - 0.5F, .y = canvas.top}));
    EXPECT_FALSE(layout->cell({.x = canvas.left, .y = canvas.top - 0.5F}));
    EXPECT_FALSE(layout->cell({.x = canvas.right, .y = canvas.top}));
    EXPECT_FALSE(layout->cell({.x = canvas.left, .y = canvas.bottom}));
}

UNIT_TEST(Layout, LastPointInsideTheCanvasAlwaysSelectsTheLastPixel)
{
    // At this scale the canvas height rounds up when converted to float.
    constexpr int largeScale = 16'777'231;
    constexpr fungl::Size largeWindow{.width = 115 * largeScale, .height = 80 * largeScale};

    for (const auto size : {WindowSize, TinyWindow, largeWindow})
    {
        const auto layout = ReadLayout(size);
        ASSERT_TRUE(layout) << layout.error().message;
        const auto canvas = layout->canvas.bounds();
        const fungl::Point inside{.x = std::nextafter(canvas.right, canvas.left), .y = std::nextafter(canvas.bottom, canvas.top)};
        EXPECT_EQ(layout->cell(inside), (CanvasSide * CanvasSide) - 1);
    }
}

UNIT_TEST(Layout, KeepsFractionalHitsInTheirTileWhenTheCanvasStartsOffscreen)
{
    // At (-32, -16) with four window units per tile, four tiles meet at the window origin.
    const auto layout = ReadLayout(TinyWindow);
    ASSERT_TRUE(layout) << layout.error().message;
    constexpr float beforeZero = -std::numeric_limits<float>::min();
    EXPECT_EQ(layout->cell({.x = beforeZero, .y = 0}), (4 * CanvasSide) + 7);
    EXPECT_EQ(layout->cell({.x = 0, .y = beforeZero}), (3 * CanvasSide) + 8);
    EXPECT_EQ(layout->cell({.x = beforeZero, .y = beforeZero}), (3 * CanvasSide) + 7);
    EXPECT_EQ(layout->cell({}), (4 * CanvasSide) + 8);
}

UNIT_TEST(Layout, NestedToolbarKeepsArtworkAndHitBoxesAlignedWhileResizing)
{
    auto image = MakeRocket();
    ASSERT_TRUE(image) << image.error().message;
    const Painter painter{std::move(*image)};
    fungl::scene::Scene scene;
    fungl::ui::Controls controls{scene};
    auto toolbar = Toolbar::create(controls, painter);
    ASSERT_TRUE(toolbar) << toolbar.error().message;

    struct Fit
    {
        fungl::Size size;
        int unit{};
        int left{};
        int top{};
    };

    constexpr std::array fits{Fit{.size = WindowSize, .unit = 8, .left = 44, .top = 24},
                              Fit{.size = {.width = 390, .height = 844}, .unit = 3, .left = 31, .top = 311},
                              Fit{.size = {.width = 260, .height = 180}, .unit = 2, .left = 21, .top = 16},
                              Fit{.size = TinyWindow, .unit = 1, .left = -32, .top = -26},
                              Fit{.size = {.width = 970, .height = 648}, .unit = 8, .left = 49, .top = 28},
                              Fit{.size = WindowSize, .unit = 8, .left = 44, .top = 24}};

    for (const auto& [size, unit, left, top] : fits)
    {
        SCOPED_TRACE(size.width);
        const auto result = toolbar->arrange(controls, painter, {.size = size, .mapping = fungl::ViewMapping{size}});
        ASSERT_TRUE(result) << result.error().message;
        const auto box = [=](int x, int y, int width, int height)
        {
            return fungl::Bounds{.left = static_cast<float>(left + (x * unit)),
                                 .top = static_cast<float>(top + (y * unit)),
                                 .right = static_cast<float>(left + ((x + width) * unit)),
                                 .bottom = static_cast<float>(top + ((y + height) * unit))};
        };
        const auto& layout = toolbar->layout;
        EXPECT_EQ(layout.unit, unit);
        EXPECT_EQ(layout.canvas.bounds(), box(0, 10, 64, 64));
        EXPECT_EQ(layout.preview.bounds(), box(68, 14, 41, 24));
        EXPECT_EQ(controls.bounds(toolbar->open), box(36, 0, 11, 6));
        EXPECT_EQ(controls.bounds(toolbar->saveAs), box(49, 0, 11, 6));
        EXPECT_EQ(controls.bounds(toolbar->undo), box(62, 0, 11, 6));
        EXPECT_EQ(controls.bounds(toolbar->clear), box(75, 0, 11, 6));
        EXPECT_EQ(controls.bounds(toolbar->save), box(88, 0, 21, 6));
        const int command = unit < 3 ? 7 : 14;
        const int height = unit == 2 ? 4 : 3;
        EXPECT_EQ(controls.bounds(toolbar->tile), box(106 - (2 * command), 10, command + 2, height));
        EXPECT_EQ(controls.bounds(toolbar->savePreview), box(109 - command, 10, command, height));
        EXPECT_EQ(controls.bounds({toolbar->tools, 0}), box(68, 68, 20, 6));
        EXPECT_EQ(controls.bounds({toolbar->tools, 1}), box(89, 68, 20, 6));

        for (const auto i : std::views::iota(0UZ, std::size(Palette)))
        {
            const auto column = static_cast<int>(i % 6);
            const auto row = static_cast<int>(i / 6);
            EXPECT_EQ(controls.bounds({toolbar->ink, i}), box(68 + (7 * column), 45 + (7 * row), 6, 6)) << i;
        }
    }
}
