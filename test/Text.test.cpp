#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"
#include "support/TestFont.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Text>);
    static_assert(std::same_as<decltype(fungl::Text::text), std::string>);
    constexpr fungl::Size TestCharacter{.width = 24, .height = 32};
    constexpr fungl::Size BitmapCharacter{.width = 5, .height = 7};

    auto ExpectSize(const fungl::Text& label, fungl::Size expected) -> void
    {
        const auto size = label.size();
        ASSERT_TRUE(size) << size.error().message;
        EXPECT_EQ(size->width, expected.width);
        EXPECT_EQ(size->height, expected.height);
    }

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
            ExpectSize(*text, *size);
        }

    private:
        static constexpr float PointSize = 32;
        std::expected<fungl::Font, fungl::Error> font_{fungl::Font::create(test::FontData(), PointSize)};
    };
}

UNIT_TEST(DefaultText, MeasuresTheCurrentStringAndScaleBeforeDrawing)
{
    constexpr fungl::Size hello{.width = 29, .height = 7};
    constexpr fungl::Size doubled{.width = 58, .height = 14};
    constexpr fungl::Size threeLines{.width = 70, .height = 46};
    constexpr fungl::Size twoLines{.width = 70, .height = 30};
    fungl::Text value;
    ExpectSize(value, {});
    value.text = "hello";
    ExpectSize(value, hello);
    value.scale = 2;
    ExpectSize(value, doubled);
    value.text += "\nworld!\r\n";
    ExpectSize(value, threeLines);
    value.text.erase(0, value.text.find('\n') + 1);
    ExpectSize(value, twoLines);
    value.text.clear();
    ExpectSize(value, {});
    fungl::DrawList list;
    list.draw(value);
    EXPECT_TRUE(list.status());
    EXPECT_TRUE(std::empty(list.triangles()));
}

UNIT_TEST(DefaultText, DrawsPrintableAsciiAndOneReplacementPerUnsupportedCodePoint)
{
    fungl::Text value;
    fungl::DrawList list;

    for (char letter = '!'; letter <= '~'; ++letter)
    {
        list.clear();
        value.text = letter;
        list.draw(value);
        ASSERT_TRUE(list.status());
        EXPECT_FALSE(std::empty(list.triangles())) << letter;
    }

    value.text = "\xC3\xA9\xF0\x9F\x98\x80";
    constexpr fungl::Size replacements{.width = 11, .height = 7};
    ExpectSize(value, replacements);
    list.clear();
    list.draw(value);
    ASSERT_TRUE(list.status());
    EXPECT_FALSE(std::empty(list.triangles()));
}

UNIT_TEST(DefaultText, DrawCapturesIndependentGeometryAcrossEdits)
{
    fungl::Text value;
    value.text = "A";
    fungl::DrawList list;
    list.draw(value);
    value.text.front() = 'B';
    value.scale = 2;
    list.draw(value);
    value.text.clear();
    list.draw(value);
    ASSERT_TRUE(list.status());

    const auto triangles = list.triangles();
    ASSERT_EQ(std::size(triangles), 4U);
    const auto& first = triangles.front();
    const auto& second = triangles.last<2>().front();
    EXPECT_FLOAT_EQ(first.back().x, 5);
    EXPECT_FLOAT_EQ(first.back().y, 7);
    EXPECT_FLOAT_EQ(second.back().x, 10);
    EXPECT_FLOAT_EQ(second.back().y, 14);
    const auto a = first.front().texCoord;
    const auto b = second.front().texCoord;
    EXPECT_NE(a, b);
}

UNIT_TEST(DefaultText, RejectsInvalidScalesAndRecoversWithTheSameString)
{
    fungl::Text value;
    value.text = "A";
    ASSERT_TRUE(value.prepare());

    for (const int scale : {0, -1, std::numeric_limits<int>::max()})
    {
        value.scale = scale;
        const auto size = value.size();
        ASSERT_FALSE(size);
        EXPECT_EQ(size.error().code, fungl::ErrorCode::TextRenderingFailed);
    }

    value.scale = 1;
    ExpectSize(value, BitmapCharacter);
}

UNIT_TEST(DefaultText, RasterScaleKeepsTheBitmapAtlasAndGeometry)
{
    fungl::Text label;
    label.text = "7";
    fungl::DrawList list;
    list.draw(label);
    label.rasterScale = 2;
    list.draw(label);
    ASSERT_TRUE(list.status());
    const auto triangles = list.triangles();
    ASSERT_EQ(std::size(triangles), 4U);

    for (const auto& [a, b] : std::views::zip(triangles.front(), triangles.last<2>().front()))
    {
        test::ExpectVertex(a, b);
        EXPECT_EQ(a.texCoord, b.texCoord);
    }
}

UNIT_TEST_F(Text, EmptyTextHasNoSizeOrGeometry)
{
    const auto size = font().measure("");
    const auto text = fungl::Text::create(font(), "");
    ASSERT_TRUE(size) << size.error().message;
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(size->width, 0);
    EXPECT_EQ(size->height, 0);
    ExpectSize(*text, {});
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

UNIT_TEST_F(Text, RasterScaleChangesOnlyTheSourceTexelsAcrossEditsAndCopies)
{
    constexpr float fractional = 1.25F;
    fungl::Text label{font()};
    label.text = "AB\nA";
    label.scale = 2;
    ASSERT_TRUE(label.prepare());
    const auto original = label;
    const auto check = [](const fungl::Text& value, float density)
    {
        fungl::DrawList list;
        list.draw(value);
        ASSERT_TRUE(list.status());
        const auto triangles = list.triangles();
        ASSERT_EQ(std::size(triangles), 4U);
        const auto& first = triangles.front();
        const auto& second = triangles.last<2>().front();
        constexpr fungl::Vertex firstCorner{.x = 96, .y = 64};
        constexpr fungl::Vertex secondCorner{.x = 48, .y = 128};
        test::ExpectVertex(first.back(), firstCorner);
        test::ExpectVertex(second.back(), secondCorner);
        EXPECT_FLOAT_EQ(first.back().texCoord.x, 48 * density);
        EXPECT_FLOAT_EQ(second.back().texCoord.y - second.front().texCoord.y, 32 * density);
    };

    label.rasterScale = fractional;
    check(label, label.rasterScale);
    label.text = "BA\nA";
    check(label, label.rasterScale);
    label.rasterScale = 2;
    check(label, label.rasterScale);
    check(original, 1);
    label.rasterScale = 1;
    check(label, 1);
}

UNIT_TEST_F(Text, RejectsInvalidRasterScalesAndOversizedMasksAndCanRetry)
{
    fungl::Text label{font()};
    label.text = "A";
    ASSERT_TRUE(label.prepare());
    using Limits = std::numeric_limits<float>;

    for (const auto scale : {0.0F, -1.0F, Limits::quiet_NaN(), Limits::infinity(), Limits::max()})
    {
        label.rasterScale = scale;
        fungl::DrawList list;
        list.draw(label);
        const auto status = list.status();
        ASSERT_FALSE(status);
        EXPECT_EQ(status.error().code, fungl::ErrorCode::TextRenderingFailed);
        EXPECT_TRUE(std::empty(list.triangles()));
    }

    // The logical row fits on every backend. Its 4x mask exceeds even the native limit.
    constexpr auto characters = 200UZ;
    label.text.assign(characters, 'A');
    label.rasterScale = 4;
    const auto oversized = label.prepare();
    ASSERT_FALSE(oversized);
    EXPECT_EQ(oversized.error().code, fungl::ErrorCode::TextRenderingFailed);
    label.rasterScale = 1;
    EXPECT_TRUE(label.prepare());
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
    EXPECT_EQ(text->text, "\xC3\xA9\rA");
    ExpectSize(*text, *expected);
}

UNIT_TEST_F(Text, WhitespaceHasMetricsWithoutVisibleTriangles)
{
    const auto text = fungl::Text::create(font(), " ");
    ASSERT_TRUE(text) << text.error().message;
    ExpectSize(*text, TestCharacter);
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

UNIT_TEST_F(Text, ReusesLoadedFontForEditsAndIndependentCopiesAfterFontDestruction)
{
    constexpr fungl::Size pair{.width = 48, .height = 32};
    constexpr fungl::Size scaledWord{.width = 240, .height = 64};
    auto value = textWithTemporaryFont("A");
    ASSERT_TRUE(value) << value.error().message;
    auto copy = *value;
    value->text += "B";
    ASSERT_TRUE(value->prepare());
    ExpectSize(*value, pair);
    ExpectSize(copy, TestCharacter);
    copy.text = "fungl";
    copy.scale = 2;
    ExpectSize(copy, scaledWord);
    ExpectSize(*value, pair);
}

UNIT_TEST_F(Text, DoesNotSubstituteTheBitmapFontForAMovedFromFont)
{
    auto original = textWithTemporaryFont("A");
    ASSERT_TRUE(original);
    fungl::Text invalid{font()};
    invalid.text = "A";
    const auto prepared = invalid.prepare();
    ASSERT_FALSE(prepared);
    EXPECT_EQ(prepared.error().code, fungl::ErrorCode::TextRenderingFailed);
    EXPECT_FALSE(fungl::Text::create(font(), "A"));
    ExpectSize(*original, TestCharacter);
}

UNIT_TEST_F(Text, RemeasuresDirectEditsWithTheOriginalFont)
{
    fungl::Text value{font()};

    for (const auto* content : {"AB\nA", "A\nAB", "A\r\n\r\nB", "AB\r", "", "A\n\xC3\xA9"})
    {
        value.text = content;
        const auto measured = font().measure(content);
        ASSERT_TRUE(measured) << measured.error().message;
        ExpectSize(value, *measured);
    }
}

UNIT_TEST_F(Text, PreservesTrailingSpacesAndEmptyLinesDuringEdits)
{
    fungl::Text value{font()};
    value.text = "A  \nB  ";
    const auto measured = font().measure(value.text);
    ASSERT_TRUE(measured) << measured.error().message;
    EXPECT_EQ(measured->width, 72);
    EXPECT_EQ(measured->height, 64);
    ExpectSize(value, *measured);

    value.text.insert(value.text.find('\n'), "\n");
    constexpr fungl::Size expanded{.width = 72, .height = 96};
    ExpectSize(value, expanded);
    fungl::DrawList list;
    list.draw(value);
    ASSERT_TRUE(list.status());
    const auto triangles = list.triangles();
    ASSERT_FALSE(std::empty(triangles));
    EXPECT_FLOAT_EQ(triangles.back().back().y, 96);
}

UNIT_TEST_F(Text, ReportsInPlaceCorruptionWithoutDrawingThePreviousMask)
{
    fungl::Text value{font()};
    value.text = "AB";
    ASSERT_TRUE(value.prepare());
    value.text.front() = '\0';
    const auto prepared = value.prepare();
    const auto size = value.size();
    ASSERT_FALSE(prepared);
    ASSERT_FALSE(size);
    EXPECT_EQ(prepared.error().code, fungl::ErrorCode::TextRenderingFailed);
    EXPECT_EQ(size.error().code, prepared.error().code);
    fungl::DrawList list;
    list.draw(value);
    const auto status = list.status();
    ASSERT_FALSE(status);
    EXPECT_EQ(status.error().code, prepared.error().code);
    EXPECT_EQ(status.error().message, prepared.error().message);
    EXPECT_TRUE(std::empty(list.triangles()));
    value.text.front() = 'A';
    list.clear();
    list.draw(value);
    ASSERT_TRUE(list.status());
    EXPECT_EQ(std::size(list.triangles()), 2U);
}

UNIT_TEST_F(Text, CapturesPositionAndColorInDrawOrderAfterFontDestruction)
{
    auto text = textWithTemporaryFont("AB");
    ASSERT_TRUE(text) << text.error().message;
    const auto size = text->size();
    ASSERT_TRUE(size) << size.error().message;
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
        {.x = firstPosition.x + static_cast<float>(size->width), .y = firstPosition.y + static_cast<float>(size->height), .color = tint});
    test::ExpectVertex(separator.front(), {.x = 0, .y = 0, .color = {.r = 1, .g = 0, .b = 0}});
    test::ExpectVertex(secondLabel.front(), {.x = secondPosition.x, .y = secondPosition.y, .color = {.r = 0, .g = 0, .b = 1}});
    list.clear();
    EXPECT_TRUE(std::empty(list.triangles()));
}
