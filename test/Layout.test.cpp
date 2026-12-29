#include "Test.h"

#include "../example/pixelpainter/Artwork.h"
#include "../example/pixelpainter/Layout.h"

namespace
{
    constexpr fungl::Size WindowSize{.width = 960, .height = 640};
    constexpr fungl::Size TinyWindow{.width = 45, .height = 22};
}

UNIT_TEST(Layout, SharedEdgesBelongToTheTileStartingThere)
{
    const Layout layout{WindowSize};
    const auto first = layout.tile(0, 0).bounds();
    EXPECT_FALSE(first.intersects(layout.tile(1, 0).bounds()));
    EXPECT_FALSE(first.intersects(layout.tile(0, 1).bounds()));

    EXPECT_EQ(layout.cell({.x = first.right - 0.5F, .y = first.bottom - 0.5F}), 0);
    EXPECT_EQ(layout.cell({.x = first.right, .y = first.top}), 1);
    EXPECT_EQ(layout.cell({.x = first.left, .y = first.bottom}), CanvasSide);
    EXPECT_EQ(layout.cell({.x = first.right, .y = first.bottom}), CanvasSide + 1);
}

UNIT_TEST(Layout, RejectsPointsOutsideTheCanvasBeforeConvertingToCells)
{
    const Layout layout{WindowSize};
    const auto canvas = layout.canvas.bounds();
    EXPECT_EQ(layout.cell(layout.canvas.position), 0);
    EXPECT_FALSE(layout.cell({.x = canvas.left - 0.5F, .y = canvas.top}));
    EXPECT_FALSE(layout.cell({.x = canvas.left, .y = canvas.top - 0.5F}));
    EXPECT_FALSE(layout.cell({.x = canvas.right, .y = canvas.top}));
    EXPECT_FALSE(layout.cell({.x = canvas.left, .y = canvas.bottom}));
}

UNIT_TEST(Layout, LastPointInsideTheCanvasAlwaysSelectsTheLastPixel)
{
    // At this scale the canvas height rounds up when converted to float.
    constexpr int largeScale = 16'777'231;
    constexpr fungl::Size largeWindow{.width = 115 * largeScale, .height = 80 * largeScale};

    for (const auto size : {WindowSize, TinyWindow, largeWindow})
    {
        const Layout layout{size};
        const auto canvas = layout.canvas.bounds();
        const fungl::Point inside{.x = std::nextafter(canvas.right, canvas.left), .y = std::nextafter(canvas.bottom, canvas.top)};
        EXPECT_EQ(layout.cell(inside), (CanvasSide * CanvasSide) - 1);
    }
}

UNIT_TEST(Layout, KeepsFractionalHitsInTheirTileWhenTheCanvasStartsOffscreen)
{
    // The canvas starts at (-32, -16) with four window units per tile.
    const Layout layout{TinyWindow};

    // Four tiles meet at the window origin. A point just above and left belongs to the previous tile.
    constexpr float beforeZero = -std::numeric_limits<float>::min();
    EXPECT_EQ(layout.cell({.x = beforeZero, .y = beforeZero}), (3 * CanvasSide) + 7);
    EXPECT_EQ(layout.cell({}), (4 * CanvasSide) + 8);
}
