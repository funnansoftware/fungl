#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"
#include "support/TestFont.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Text>);

    class Text : public ::testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            ASSERT_TRUE(font_) << font_.error().message;
        }

        [[nodiscard]] auto font() const -> const fungl::Font&
        {
            return *font_;
        }

        [[nodiscard]] auto textWithTemporaryFont(std::string_view content) -> std::expected<fungl::Text, fungl::Error>
        {
            const auto temporary = std::move(*font_);
            return fungl::Text::create(temporary, content);
        }

        auto expectThreeLines(std::string_view content) const -> void
        {
            const auto size = font().measure(content);
            const auto text = fungl::Text::create(font(), content);
            ASSERT_TRUE(size) << size.error().message;
            ASSERT_TRUE(text) << text.error().message;
            EXPECT_EQ(size->width, 120);
            EXPECT_EQ(size->height, 96);
            EXPECT_EQ(text->size().width, size->width);
            EXPECT_EQ(text->size().height, size->height);
        }

    private:
        static constexpr float PointSize = 32;
        std::expected<fungl::Font, fungl::Error> font_{fungl::Font::create(test::FontData(), PointSize)};
    };
}

UNIT_TEST_F(Text, EmptyTextHasNoSizeOrGeometry)
{
    const auto size = font().measure("");
    const auto text = fungl::Text::create(font(), "");
    ASSERT_TRUE(size) << size.error().message;
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(size->width, 0);
    EXPECT_EQ(size->height, 0);
    EXPECT_EQ(text->size().width, 0);
    EXPECT_EQ(text->size().height, 0);
    fungl::DrawList list;
    list.draw(*text);
    EXPECT_TRUE(std::empty(list.triangles()));
}

UNIT_TEST_F(Text, MatchesMeasuredUtf8AndLineBreaks)
{
    for (const auto* content : {"fungl\n\xC3\xA9\n", "fungl\r\nA\r\n", "fungl\r\rA"})
    {
        expectThreeLines(content);
    }
}

UNIT_TEST_F(Text, UsesOnlyTheSuppliedUtf8CodeUnits)
{
    constexpr auto content = std::u8string_view{u8"\u00E9\rA!"};
    const auto view = content.substr(0, std::size(content) - 1);
    const auto expected = font().measure("\xC3\xA9\nA");
    const auto measured = font().measure(view);
    const auto text = fungl::Text::create(font(), view);
    ASSERT_TRUE(expected) << expected.error().message;
    ASSERT_TRUE(measured) << measured.error().message;
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(measured->width, expected->width);
    EXPECT_EQ(measured->height, expected->height);
    EXPECT_EQ(text->size().width, expected->width);
    EXPECT_EQ(text->size().height, expected->height);
}

UNIT_TEST_F(Text, WhitespaceHasMetricsWithoutVisibleTriangles)
{
    const auto text = fungl::Text::create(font(), " ");
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(text->size().width, 24);
    fungl::DrawList list;
    list.draw(*text);
    EXPECT_TRUE(std::empty(list.triangles()));
}

UNIT_TEST_F(Text, RejectsEmbeddedNullsWithoutTruncating)
{
    constexpr std::string_view content{"A\0B", 3};
    const auto size = font().measure(content);
    const auto text = fungl::Text::create(font(), content);
    ASSERT_FALSE(size);
    ASSERT_FALSE(text);
    EXPECT_EQ(size.error().code, fungl::ErrorCode::TextRenderingFailed);
    EXPECT_EQ(text.error().code, fungl::ErrorCode::TextRenderingFailed);

    constexpr std::u8string_view utf8{u8"A\0B", 3};
    EXPECT_FALSE(font().measure(utf8));
    EXPECT_FALSE(fungl::Text::create(font(), utf8));
}

UNIT_TEST_F(Text, CapturesPositionAndColorInDrawOrderAfterFontDestruction)
{
    auto text = textWithTemporaryFont("AB");
    ASSERT_TRUE(text) << text.error().message;
    const auto size = text->size();
    constexpr fungl::Color tint{.r = 0.5F, .g = 1, .b = 0, .a = 0.75F};
    constexpr fungl::Point firstPosition{.x = -2.5F, .y = 3};
    constexpr fungl::Point secondPosition{.x = 7, .y = 9};
    fungl::DrawList list;
    text->position = firstPosition;
    text->color = tint;
    list.draw(*text);
    list.draw(fungl::Triangle{{.x = 0, .y = 0}, {.x = 4, .y = 0}, {.x = 0, .y = 4}, {.r = 1, .g = 0, .b = 0}});
    text->position = secondPosition;
    text->color = {.r = 0, .g = 0, .b = 1};
    list.draw(*text);

    const auto triangles = list.triangles();
    ASSERT_EQ(std::size(triangles), 5U);
    const auto& firstLabel = triangles.front();
    const auto& separator = triangles.subspan<2>().front();
    const auto& secondLabel = triangles.last<2>().front();
    test::ExpectVertex(firstLabel.front(), {.x = firstPosition.x, .y = firstPosition.y, .color = tint});
    test::ExpectVertex(
        firstLabel.back(),
        {.x = firstPosition.x + static_cast<float>(size.width), .y = firstPosition.y + static_cast<float>(size.height), .color = tint});
    test::ExpectVertex(separator.front(), {.x = 0, .y = 0, .color = {.r = 1, .g = 0, .b = 0}});
    test::ExpectVertex(secondLabel.front(), {.x = secondPosition.x, .y = secondPosition.y, .color = {.r = 0, .g = 0, .b = 1}});
    list.clear();
    EXPECT_TRUE(std::empty(list.triangles()));
}
