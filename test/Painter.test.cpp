#include "Test.h"

#include "../example/pixelpainter/Artwork.h"
#include "../example/pixelpainter/Layout.h"
#include "../example/pixelpainter/Painter.h"

namespace
{
    constexpr fungl::Size WindowSize{.width = 960, .height = 640};
    constexpr fungl::Size Canvas{.width = CanvasSide, .height = CanvasSide};
    constexpr fungl::Pixel Transparent{.a = 0};
}

UNIT_TEST(Painter, CombinesInterpolatedStrokesUntilTheNextUpload)
{
    auto image = fungl::Image::create(Canvas, Transparent);
    ASSERT_TRUE(image) << image.error().message;
    Painter painter{std::move(*image)};
    const Layout layout{WindowSize};
    constexpr int last = CanvasSide - 1;
    constexpr int first = last - 4;
    painter.press(layout, layout.tile(last, first).position);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = last, .y = first, .width = 1, .height = 1}));
    painter.move(layout, layout.tile(first, first).position);
    painter.endStroke();
    EXPECT_EQ(painter.image.getPixel(first + 1, first), Palette[Painter::RedSwatch]);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = first, .y = first, .width = 5, .height = 1}));

    painter.press(layout, layout.tile(first, last).position);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = first, .y = first, .width = 5, .height = 5}));
    EXPECT_EQ(std::size(painter.history), 2U);
}

UNIT_TEST(Painter, UnchangedCellsNeedNeitherAnUploadNorAnUndoStep)
{
    auto image = fungl::Image::create(Canvas, Transparent);
    ASSERT_TRUE(image) << image.error().message;
    Painter painter{std::move(*image)};
    const Layout layout{WindowSize};
    painter.press(layout, layout.canvas.position, true);
    painter.press(layout, layout.clear.position);
    EXPECT_FALSE(painter.dirty);
    EXPECT_TRUE(std::empty(painter.history));

    painter.press(layout, layout.canvas.position);
    painter.dirty.reset();
    painter.press(layout, layout.canvas.position);
    EXPECT_FALSE(painter.dirty);
    EXPECT_EQ(std::size(painter.history), 1U);
    painter.move(layout, layout.tile(1, 0).position);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = 1, .width = 1, .height = 1}));
}

UNIT_TEST(Painter, ClearAndUndoOnlyMarkCellsThatChange)
{
    auto image = fungl::Image::create(Canvas, Transparent);
    ASSERT_TRUE(image) << image.error().message;
    Painter painter{std::move(*image)};
    const Layout layout{WindowSize};
    constexpr fungl::TextureRect cell{.x = 4, .y = 9, .width = 1, .height = 1};
    painter.press(layout, layout.tile(cell.x, cell.y).position);
    painter.dirty.reset();

    painter.press(layout, layout.clear.position);
    EXPECT_EQ(painter.dirty, cell);
    EXPECT_EQ(painter.image.getPixel(cell.x, cell.y), Transparent);
    painter.dirty.reset();
    painter.undo();
    EXPECT_EQ(painter.dirty, cell);
    EXPECT_EQ(painter.image.getPixel(cell.x, cell.y), Palette[Painter::RedSwatch]);
    painter.dirty.reset();
    painter.undo();
    EXPECT_EQ(painter.dirty, cell);
    EXPECT_EQ(painter.image.getPixel(cell.x, cell.y), Transparent);
}

UNIT_TEST(Painter, TilingOnlyChangesThePreviewSource)
{
    auto image = fungl::Image::create(Canvas, Transparent);
    ASSERT_TRUE(image) << image.error().message;
    Painter painter{std::move(*image)};
    const Layout layout{WindowSize};
    constexpr fungl::TextureRect single{.width = CanvasSide, .height = CanvasSide};
    constexpr fungl::TextureRect tiled{.width = 3 * CanvasSide, .height = 3 * CanvasSide};
    EXPECT_EQ(painter.previewSource(), single);
    painter.press(layout, layout.preview.position, true);
    EXPECT_EQ(painter.previewSource(), single);

    painter.press(layout, layout.preview.position);
    EXPECT_EQ(painter.previewSource(), tiled);
    EXPECT_FALSE(painter.dirty);
    EXPECT_TRUE(std::empty(painter.history));

    constexpr int last = CanvasSide - 1;
    painter.press(layout, layout.tile(last, last).position);
    painter.endStroke();
    painter.press(layout, layout.previewToggle.position);
    EXPECT_EQ(painter.previewSource(), single);
    EXPECT_EQ(painter.image.size(), Canvas);
    EXPECT_EQ(painter.image.getPixel(last, last), Palette[Painter::RedSwatch]);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = last, .y = last, .width = 1, .height = 1}));
    EXPECT_EQ(std::size(painter.history), 1U);
}

#ifndef __EMSCRIPTEN__
GPU_TEST(Painter, CapturesTheCurrentPreviewIncludingPendingEdits)
{
    auto image = fungl::Image::create(Canvas, Transparent);
    ASSERT_TRUE(image) << image.error().message;
    Painter painter{std::move(*image)};
    const Layout layout{WindowSize};
    constexpr fungl::Size size{.width = 192, .height = 192};
    const auto red = Palette[Painter::RedSwatch];
    painter.press(layout, layout.canvas.position);
    painter.endStroke();
    const auto single = painter.capturePreview();
    ASSERT_TRUE(single) << single.error().message;
    ASSERT_EQ(single->size(), size);
    constexpr int scale = size.width / CanvasSide;
    EXPECT_EQ(single->getPixel(scale - 1, scale - 1), red);
    EXPECT_EQ(single->getPixel(scale, scale), Transparent);

    // Export a new corner before the next window draw uploads that edit.
    constexpr int last = CanvasSide - 1;
    painter.togglePreview();
    painter.press(layout, layout.tile(last, last).position);
    painter.endStroke();
    ASSERT_TRUE(painter.dirty);
    const auto tiled = painter.capturePreview();
    ASSERT_TRUE(tiled) << tiled.error().message;
    ASSERT_EQ(tiled->size(), size);
    constexpr int tile = size.width / 3;

    for (int y = 0; y < size.height; y += tile)
    {
        for (int x = 0; x < size.width; x += tile)
        {
            EXPECT_EQ(tiled->getPixel(x, y), red);
            EXPECT_EQ(tiled->getPixel(x + (tile / 2), y + (tile / 2)), Transparent);
            EXPECT_EQ(tiled->getPixel(x + tile - 1, y + tile - 1), red);
        }
    }

    EXPECT_EQ(painter.image.size(), Canvas);
    EXPECT_EQ(std::size(painter.history), 2U);
    EXPECT_FALSE(painter.dirty);
    EXPECT_TRUE(painter.tiledPreview);
}
#endif
