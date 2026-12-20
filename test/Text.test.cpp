#include "Test.h"

import std;
import fungl;

#include "TestFont.h"
#include "support/ExpectVertex.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Text>);

    class Text : public ::testing::Test
    {
    protected:
        std::optional<fungl::Font> font_;
        fungl::DrawList list_;

    private:
        auto SetUp() -> void override
        {
            auto font = fungl::Font::create(test::fontData(), 32);
            ASSERT_TRUE(font) << font.error().message;
            font_.emplace(std::move(*font));
        }
    };
}

UNIT_TEST_F(Text, EmptyTextHasNoSizeOrGeometry)
{
    const auto size = font_->measure("");
    const auto text = fungl::Text::create(*font_, "");
    ASSERT_TRUE(size) << size.error().message;
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(size->width, 0);
    EXPECT_EQ(size->height, 0);
    EXPECT_EQ(text->getSize().width, 0);
    EXPECT_EQ(text->getSize().height, 0);
    list_.draw(*text);
    EXPECT_TRUE(std::empty(list_.triangles()));
}

UNIT_TEST_F(Text, MatchesMeasuredUtf8AndLineBreaks)
{
    for (const auto* content : {"fungl\n\xC3\xA9\n", "fungl\r\nA\r\n", "fungl\r\rA"})
    {
        const auto size = font_->measure(content);
        const auto text = fungl::Text::create(*font_, content);
        ASSERT_TRUE(size) << size.error().message;
        ASSERT_TRUE(text) << text.error().message;
        EXPECT_EQ(size->width, 120);
        EXPECT_EQ(size->height, 96);
        EXPECT_EQ(text->getSize().width, size->width);
        EXPECT_EQ(text->getSize().height, size->height);
    }
}

UNIT_TEST_F(Text, WhitespaceHasMetricsWithoutVisibleTriangles)
{
    const auto text = fungl::Text::create(*font_, " ");
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(text->getSize().width, 24);
    list_.draw(*text);
    EXPECT_TRUE(std::empty(list_.triangles()));
}

UNIT_TEST_F(Text, RejectsEmbeddedNullsWithoutTruncating)
{
    constexpr std::string_view content{"A\0B", 3};
    const auto size = font_->measure(content);
    const auto text = fungl::Text::create(*font_, content);
    ASSERT_FALSE(size);
    ASSERT_FALSE(text);
    EXPECT_EQ(size.error().code, fungl::ErrorCode::TextRenderingFailed);
    EXPECT_EQ(text.error().code, fungl::ErrorCode::TextRenderingFailed);
}

UNIT_TEST_F(Text, CapturesPositionAndColorInDrawOrderAfterFontDestruction)
{
    auto text = fungl::Text::create(*font_, "AB");
    ASSERT_TRUE(text) << text.error().message;
    font_.reset();
    const auto size = text->getSize();
    constexpr fungl::Color tint{0.5f, 1, 0, 0.75f};
    text->position = {-2.5f, 3};
    text->color = tint;
    list_.draw(*text);
    list_.draw(fungl::Triangle{{0, 0}, {4, 0}, {0, 4}, {1, 0, 0}});
    text->position = {7, 9};
    text->color = {0, 0, 1};
    list_.draw(*text);

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 5u);
    test::expectVertex(triangles[0][0], {-2.5f, 3, tint});
    test::expectVertex(triangles[0][2], {-2.5f + static_cast<float>(size.width), 3 + static_cast<float>(size.height), tint});
    test::expectVertex(triangles[2][0], {0, 0, {1, 0, 0}});
    test::expectVertex(triangles[3][0], {7, 9, {0, 0, 1}});
    list_.clear();
    EXPECT_TRUE(std::empty(list_.triangles()));
}
