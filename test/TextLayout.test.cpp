#include "Test.h"

import std;
import fungl;

#include "support/TestFont.h"

namespace
{
    constexpr int ThreeCells = 17;
    constexpr float PointSize = 32;
    constexpr int FontAdvance = 24;
}

UNIT_TEST(TextLayout, EmptyTextHasAnInsertionPointWithoutTakingSpace)
{
    fungl::Text label;
    label.position = {.x = 2, .y = 4};
    const auto layout = label.layout();
    ASSERT_TRUE(layout) << layout.error().message;
    EXPECT_EQ(layout->size(), fungl::Size{});
    EXPECT_EQ(std::size(layout->lines()), 1U);
    EXPECT_EQ(layout->caretPosition({}), label.position);
    EXPECT_EQ(layout->hitTest({}), fungl::TextPosition{});
    EXPECT_TRUE(std::empty(layout->selectionRects(0, std::string_view::npos)));
}

UNIT_TEST(TextLayout, RasterScalePreservesWrappingBaselinesAndEditingCoordinates)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    fungl::Text label{*font};
    label.text = "AB A\r\n\nVA";
    label.layoutOptions = {.width = 3 * FontAdvance, .alignment = fungl::TextAlignment::Right};
    constexpr fungl::Point origin{.x = 2.5F, .y = 1};
    label.position = origin;
    const auto original = label.layout();
    ASSERT_TRUE(original) << original.error().message;

    for (const float scale : {1.3F, 2.0F, 1.0F})
    {
        label.rasterScale = scale;
        const auto layout = label.layout();
        ASSERT_TRUE(layout) << layout.error().message;
        EXPECT_EQ(layout->size(), original->size());
        EXPECT_EQ(layout->lineAdvance(), original->lineAdvance());
        EXPECT_TRUE(std::ranges::equal(layout->lines(), original->lines()));
        EXPECT_EQ(layout->selectionRects(1, 8), original->selectionRects(1, 8));

        for (const auto i : std::views::iota(0UZ, std::size(label.text)))
        {
            const auto position = original->positionAt(i);
            const auto point = original->caretPosition(position);
            EXPECT_EQ(layout->caretPosition(position), point);
            EXPECT_EQ(layout->hitTest(point), original->hitTest(point));
        }
    }
}

UNIT_TEST(TextLayout, CountsCodePointsAndPreservesSpacesAndEmptyLines)
{
    fungl::Text label;
    label.text = "A\xC3\xA9 \r\n\rB\n";
    const auto layout = label.layout();
    ASSERT_TRUE(layout) << layout.error().message;
    constexpr std::array starts{0UZ, 5UZ, 6UZ, 8UZ};
    constexpr std::array lengths{3UZ, 0UZ, 1UZ, 0UZ};
    const auto lines = layout->lines();
    EXPECT_TRUE(std::ranges::equal(lines, starts, {}, &fungl::TextLine::start));
    EXPECT_TRUE(std::ranges::equal(lines, lengths, {}, &fungl::TextLine::length));
    EXPECT_EQ(layout->positionAt(4), (fungl::TextPosition{.line = 0, .column = 3}));
    EXPECT_EQ(layout->positionAt(starts[1]), (fungl::TextPosition{.line = 1, .column = 0}));
    EXPECT_EQ(layout->positionAt(std::string_view::npos), (fungl::TextPosition{.line = 3, .column = 0}));
}

UNIT_TEST(TextLayout, WordWrapKeepsTheSeparatorAndSplitsAnOversizedWord)
{
    fungl::Text label;
    label.text = "A BCDE";
    label.layoutOptions.width = ThreeCells;
    const auto words = label.layout();
    ASSERT_TRUE(words) << words.error().message;
    label.layoutOptions.wrap = fungl::TextWrap::Character;
    const auto characters = label.layout();
    ASSERT_TRUE(characters) << characters.error().message;
    label.layoutOptions.wrap = fungl::TextWrap::None;
    const auto single = label.layout();
    ASSERT_TRUE(single) << single.error().message;

    constexpr std::array wordLengths{2UZ, 3UZ, 1UZ};
    constexpr std::array characterLengths{3UZ, 3UZ};
    EXPECT_TRUE(std::ranges::equal(words->lines(), wordLengths, {}, &fungl::TextLine::length));
    EXPECT_TRUE(std::ranges::equal(characters->lines(), characterLengths, {}, &fungl::TextLine::length));
    EXPECT_EQ(std::size(single->lines()), 1U);
}

UNIT_TEST(TextLayout, EitherSideOfASoftBreakMapsToTheSameOffset)
{
    fungl::Text label;
    label.text = "\xC3\xA9\xF0\x9F\x98\x80";
    label.layoutOptions.width = 1;
    const auto layout = label.layout();
    ASSERT_TRUE(layout) << layout.error().message;
    ASSERT_EQ(std::size(layout->lines()), 2U);
    constexpr fungl::TextPosition before{.line = 0, .column = 1};
    constexpr fungl::TextPosition after{.line = 1, .column = 0};
    EXPECT_EQ(layout->offsetAt(before), 1U);
    EXPECT_EQ(layout->positionAt(1), after);
    EXPECT_EQ(layout->hitTest(layout->caretPosition(before)), before);
    EXPECT_EQ(layout->hitTest(layout->caretPosition(after)), after);
}

UNIT_TEST(TextLayout, AFullWordAtTheMarginDoesNotCreateAnExtraEmptyRow)
{
    fungl::Text label;
    label.text = "ABC DEF";
    label.layoutOptions.width = ThreeCells;
    const auto layout = label.layout();
    ASSERT_TRUE(layout) << layout.error().message;
    constexpr std::array lengths{3UZ, 3UZ, 1UZ};
    EXPECT_TRUE(std::ranges::equal(layout->lines(), lengths, {}, &fungl::TextLine::length));
}

UNIT_TEST(TextLayout, CentersEachLineBeforeScalingAndTranslating)
{
    fungl::Text label;
    label.text = "AA\nB";
    label.scale = 2;
    constexpr fungl::Point origin{.x = 10, .y = 20};
    constexpr fungl::Size block{.width = 36, .height = 30};
    constexpr int advance = 16;
    constexpr std::array positions{fungl::Point{.x = 16, .y = 20}, fungl::Point{.x = 22, .y = 36}};
    label.position = origin;
    label.layoutOptions = {.width = block.width / label.scale, .alignment = fungl::TextAlignment::Center};
    const auto layout = label.layout();
    ASSERT_TRUE(layout) << layout.error().message;
    const auto lines = layout->lines();
    ASSERT_EQ(std::size(lines), 2U);
    EXPECT_EQ(layout->size(), block);
    EXPECT_TRUE(std::ranges::equal(lines, positions, {}, &fungl::TextLine::position));
    EXPECT_EQ(layout->lineAdvance(), advance);
    EXPECT_FLOAT_EQ(lines.back().baseline - lines.front().baseline, advance);
}

UNIT_TEST(TextLayout, HitTestingChoosesTheNearestScaledCaretAndClampsOutsideTheBlock)
{
    fungl::Text label;
    label.text = "AB\nC";
    label.position = {.x = 4, .y = 2};
    label.scale = 2;
    label.layoutOptions = {.width = ThreeCells, .alignment = fungl::TextAlignment::Right};
    const auto layout = label.layout();
    ASSERT_TRUE(layout) << layout.error().message;

    // The first two caret stops are at x = 16 and x = 28.
    constexpr fungl::Point middle{.x = 22, .y = 2};
    constexpr fungl::Point far{.x = 100, .y = 100};
    EXPECT_EQ(layout->hitTest({.x = middle.x - 1, .y = middle.y}), fungl::TextPosition{});
    EXPECT_EQ(layout->hitTest(middle), (fungl::TextPosition{.line = 0, .column = 1}));
    EXPECT_EQ(layout->hitTest(far), (fungl::TextPosition{.line = 1, .column = 1}));
    EXPECT_EQ(layout->offsetAt({.line = std::string_view::npos, .column = std::string_view::npos}), 4U);
}

UNIT_TEST(TextLayout, SelectionSpansWrappedAndHardLinesWithoutSelectingBreaks)
{
    fungl::Text label;
    label.text = "A B\xC3\xA9\r\nC!";
    label.position = {.x = 1, .y = 2};
    label.scale = 2;
    label.layoutOptions = {.width = ThreeCells, .alignment = fungl::TextAlignment::Right};
    const auto layout = label.layout();
    ASSERT_TRUE(layout) << layout.error().message;

    // Select the trailing space, the next visual line and the first letter after CRLF.
    constexpr std::size_t last = 7;
    constexpr std::size_t afterBreak = 6;
    constexpr fungl::Viewport space{.position = {.x = 25, .y = 2}, .size = {.width = 12, .height = 14}};
    constexpr fungl::Viewport word{.position = {.x = 13, .y = 18}, .size = {.width = 24, .height = 14}};
    constexpr fungl::Viewport letter{.position = {.x = 13, .y = 34}, .size = {.width = 12, .height = 14}};
    const std::vector expected{space, word, letter};
    EXPECT_EQ(layout->selectionRects(1, last), expected);
    EXPECT_EQ(layout->selectionRects(last, 1), expected);
    EXPECT_TRUE(std::empty(layout->selectionRects(4, afterBreak)));
    EXPECT_TRUE(std::empty(layout->selectionRects(1, 1)));
}

UNIT_TEST(TextLayout, FontMeasurementAndLabelUseTheSameUtf8Breaks)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    fungl::Text label{*font};
    label.text = "\xC3\xA9T!";
    label.layoutOptions = {.width = 2 * FontAdvance, .wrap = fungl::TextWrap::Character};
    const auto layout = label.layout();
    const auto measured = font->measure(label.text, label.layoutOptions);
    const auto direct = font->layout(u8"\u00E9T!", label.layoutOptions);
    ASSERT_TRUE(layout && measured && direct);
    EXPECT_EQ(*measured, layout->size());
    EXPECT_EQ(direct->size(), layout->size());
    constexpr std::array starts{0UZ, 2UZ};
    EXPECT_TRUE(std::ranges::equal(layout->lines(), starts, {}, &fungl::TextLine::start));
    EXPECT_TRUE(std::ranges::equal(direct->lines(), starts, {}, &fungl::TextLine::start));
}

UNIT_TEST(TextLayout, ALoadedFontSnapshotRetainsCaretStopsAfterEdits)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    fungl::Text label{*font};
    label.text = "B\xC3\xA9";
    const auto original = label.layout();
    ASSERT_TRUE(original) << original.error().message;
    label.text = "A";
    label.scale = 2;
    const auto edited = label.layout();
    ASSERT_TRUE(edited) << edited.error().message;
    constexpr fungl::TextPosition middle{.line = 0, .column = 1};
    constexpr fungl::Point boundary{.x = FontAdvance, .y = 0};
    EXPECT_EQ(edited->caretPosition(middle), boundary * 2);
    EXPECT_EQ(original->caretPosition(middle), boundary);
    EXPECT_EQ(original->hitTest(boundary * 2), (fungl::TextPosition{.line = 0, .column = 2}));
}

UNIT_TEST(TextLayout, ALeadingByteOrderMarkKeepsTheRemainingCaretStops)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    const auto layout = font->layout(u8"\uFEFFAB");
    ASSERT_TRUE(layout) << layout.error().message;
    constexpr fungl::TextPosition middle{.column = 2};
    const auto caret = layout->caretPosition(middle);
    EXPECT_EQ(layout->hitTest(caret), middle);
    EXPECT_GT(caret.x, layout->caretPosition({.column = 1}).x);
    EXPECT_LT(caret.x, layout->caretPosition({.column = 3}).x);
}

UNIT_TEST(TextLayout, ALongFontLineWrapsAtACompleteUtf8Character)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    constexpr int columns = 128;
    const auto text = std::string(columns - 1, 'A') + "\xC3\xA9" "B";
    const auto layout = font->layout(text, {.width = columns * FontAdvance});
    ASSERT_TRUE(layout) << layout.error().message;
    const auto lines = layout->lines();
    ASSERT_EQ(std::size(lines), 2U);
    EXPECT_EQ(lines.front().length, static_cast<std::size_t>(columns));
    EXPECT_EQ(lines.back().start, static_cast<std::size_t>(columns));
    EXPECT_EQ(lines.back().length, 1U);
}

UNIT_TEST(TextLayout, EachTrailingSpaceHasItsOwnCaretStop)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    const auto layout = font->layout("A  \r\n  ");
    ASSERT_TRUE(layout) << layout.error().message;
    constexpr fungl::TextPosition trailing{.line = 0, .column = 2};
    constexpr fungl::TextPosition blank{.line = 1, .column = 1};
    EXPECT_FLOAT_EQ(layout->caretPosition(trailing).x, 2 * FontAdvance);
    EXPECT_FLOAT_EQ(layout->caretPosition(blank).x, FontAdvance);
    EXPECT_EQ(layout->hitTest(layout->caretPosition(blank)), blank);
    EXPECT_EQ(layout->hitTest(layout->caretPosition(trailing)), trailing);
}

UNIT_TEST(TextLayout, RejectsInvalidWidthsEvenAfterPreparationAndRecovers)
{
    fungl::Text label;
    label.text = "A";
    ASSERT_TRUE(label.prepare());
    label.layoutOptions.width = -1;
    const auto invalid = label.layout();
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, fungl::ErrorCode::TextRenderingFailed);
    EXPECT_FALSE(label.size());
    label.layoutOptions.width = ThreeCells;
    EXPECT_TRUE(label.layout());
}

UNIT_TEST(TextLayout, RejectsScaledBoxOverflowAndUnknownOptions)
{
    fungl::Text label;
    label.text = "A";
    label.scale = 2;
    label.layoutOptions.width = std::numeric_limits<int>::max();
    EXPECT_FALSE(label.layout());
    constexpr auto unknown = std::numeric_limits<std::uint8_t>::max();
    label.layoutOptions = {.wrap = std::bit_cast<fungl::TextWrap>(unknown)};
    EXPECT_FALSE(label.prepare());
    label.layoutOptions = {.alignment = std::bit_cast<fungl::TextAlignment>(unknown)};
    EXPECT_FALSE(label.size());
}
