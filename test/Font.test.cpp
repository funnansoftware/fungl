#include "Test.h"

import std;
import fungl;

#include "support/TestFont.h"

namespace
{
    static_assert(!std::is_copy_constructible_v<fungl::Font>);
    static_assert(std::is_nothrow_move_constructible_v<fungl::Font>);
    static_assert(std::is_nothrow_move_assignable_v<fungl::Font>);

    class Font : public ::testing::Test
    {
    protected:
        static constexpr float PointSize = 32;

        static auto expectMask(const fungl::Text& label, fungl::Size layout, float pointSize) -> void
        {
            const auto reference = fungl::Font::create(test::FontData(), pointSize);
            ASSERT_TRUE(reference);
            const auto pixels = reference->measure(label.text);
            ASSERT_TRUE(pixels);
            fungl::DrawList list;
            list.draw(label);
            ASSERT_TRUE(list.status());
            ASSERT_EQ(std::size(list.triangles()), 2U);
            const auto& corner = list.triangles().front().back();
            const auto extent = [](fungl::Size size)
            { return fungl::Point{.x = static_cast<float>(size.width), .y = static_cast<float>(size.height)}; };
            EXPECT_EQ(corner.texCoord, extent(*pixels));
            EXPECT_EQ((fungl::Point{.x = corner.x, .y = corner.y}), extent(layout));
        }
    };
}

UNIT_TEST_F(Font, RejectsInvalidDataAndSizes)
{
    const auto invalid = fungl::Font::create(test::FontData().first(4), PointSize);
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, fungl::ErrorCode::FontLoadFailed);
    EXPECT_FALSE(std::empty(invalid.error().message));

    for (const float pointSize : {0.0F, -1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        const auto failed = fungl::Font::create(test::FontData(), pointSize);
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, fungl::ErrorCode::FontLoadFailed);
    }
}

UNIT_TEST_F(Font, OwnsTheFontBytesAcrossMoves)
{
    const auto data = test::FontData();
    std::vector<std::byte> bytes(std::begin(data), std::end(data));
    auto created = fungl::Font::create(bytes, PointSize);
    ASSERT_TRUE(created) << created.error().message;
    auto font = std::move(*created);
    EXPECT_EQ(font.size(), PointSize);
    EXPECT_EQ(created->size(), 0);
    std::ranges::fill(bytes, std::byte{});

    const auto label = fungl::Text::create(font, "fungl");
    ASSERT_TRUE(label) << label.error().message;
    const auto size = label->size();
    ASSERT_TRUE(size) << size.error().message;
    EXPECT_GT(size->width, 0);
    const auto movedFrom = created->measure("A");
    ASSERT_FALSE(movedFrom);
    EXPECT_EQ(movedFrom.error().code, fungl::ErrorCode::TextRenderingFailed);
}

UNIT_TEST_F(Font, KeepsTheActiveFaceUsableAcrossFailureAndMoveAssignment)
{
    auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    const auto failed = fungl::Font::create(test::FontData().first(4), PointSize);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::FontLoadFailed);
    const auto before = font->measure("A");
    ASSERT_TRUE(before) << before.error().message;

    auto replacement = fungl::Font::create(test::FontData(), PointSize * 2);
    ASSERT_TRUE(replacement) << replacement.error().message;
    *font = std::move(*replacement);
    EXPECT_EQ(font->size(), PointSize * 2);
    const auto after = font->measure("A");
    ASSERT_TRUE(after) << after.error().message;
    EXPECT_GT(after->width, before->width);
    EXPECT_FALSE(replacement->measure("A"));
}

UNIT_TEST_F(Font, MeasuresUtf8UsingTheWidestLine)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    const auto single = font->measure("A");
    const auto multiple = font->measure(u8"A\nB\u00E9");
    ASSERT_TRUE(single) << single.error().message;
    ASSERT_TRUE(multiple) << multiple.error().message;

    // In this fixed-width font, the two-byte accented character takes one advance.
    EXPECT_GT(single->width, 0);
    EXPECT_GT(single->height, 0);
    EXPECT_EQ(multiple->width, 2 * single->width);
    EXPECT_EQ(multiple->height, 2 * single->height);
}

UNIT_TEST_F(Font, PreservesLayoutAndExactMaskSizesAcrossScaledFaceEvictions)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    fungl::Text label{*font};
    label.text = "AB";
    const auto layout = font->measure(label.text);
    ASSERT_TRUE(layout);

    // Revisit both scaled faces, request a third size and return to the layout face.
    constexpr std::array sizes{18.0F, 24.0F, 18.0F, 36.5F, 24.0F, 18.0F, PointSize, 24.0F};

    // Distinct fixed-width captions force rasterization even if the previous
    // drawing at this size is still cached.
    constexpr std::array words{"AB", "BA", "HT", "TH", "VT", "TB", "AH", "HA"};

    for (const auto& [size, word] : std::views::zip(sizes, words))
    {
        label.text = word;
        label.rasterScale = size / PointSize;
        expectMask(label, *layout, size);
    }

    EXPECT_EQ(font->size(), PointSize);
}

#ifndef __EMSCRIPTEN__
UNIT_TEST_F(Font, RejectsEmptyPathsAndEmbeddedNulls)
{
    auto path = test::FontPath();
    path += std::filesystem::path::value_type{};
    path += "extra";

    for (const auto& invalid : {std::filesystem::path{}, path})
    {
        const auto font = fungl::Font::create(invalid, PointSize);
        ASSERT_FALSE(font);
        EXPECT_EQ(font.error().code, fungl::ErrorCode::FontLoadFailed);
    }
}

UNIT_TEST_F(Font, FileAndMemorySourcesHaveTheSameMetrics)
{
    const auto file = fungl::Font::create(test::FontPath(), PointSize);
    const auto memory = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(file) << file.error().message;
    ASSERT_TRUE(memory) << memory.error().message;
    const auto fromFile = file->measure("fungl");
    const auto fromMemory = memory->measure("fungl");
    ASSERT_TRUE(fromFile) << fromFile.error().message;
    ASSERT_TRUE(fromMemory) << fromMemory.error().message;
    EXPECT_EQ(fromFile->width, fromMemory->width);
    EXPECT_EQ(fromFile->height, fromMemory->height);
}
#endif
