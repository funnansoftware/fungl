#include "Test.h"

import std;
import fungl;

#include "../example/texteditor/Document.h"
#include "../example/texteditor/View.h"

namespace
{
    // At 1280x720 the track holds 27 rows. The minimum thumb is one row high.
    constexpr fungl::Size WindowSize{.width = 1280, .height = 720};
    constexpr fungl::Size FourColumns{.width = 184, .height = 240};
    constexpr fungl::Point FirstCell{.x = 112, .y = 72};
    constexpr float Cell = 12;
    constexpr fungl::Point Grip{.x = 1268, .y = 85};
    constexpr std::size_t Lines = 1027;
    constexpr float HalfTravel = 286;
    // The first two cells contain e plus a combining acute accent and a woman technologist emoji.
    constexpr auto SampleLine = "e\xCC\x81\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB!xy";
    constexpr float SampleWidth = 5;

    [[nodiscard]] auto CaretAt(float column) -> fungl::Viewport
    {
        constexpr float first = 68;
        constexpr int pitch = 22;
        return {.position = {.x = FirstCell.x + (column * Cell), .y = first}, .size = {.width = 1, .height = pitch}};
    }
}

UNIT_TEST(View, BlinkDeadlineFollowsTheDrawnFrameEvenWhenPresentationCrossesIt)
{
    using namespace std::chrono_literals;
    constexpr std::chrono::steady_clock::time_point start{};
    const Document document{"sample"};
    View view{"sample"};
    view.resize(WindowSize, document);

    EXPECT_EQ(view.caretForFrame(document, start), CaretAt(0));
    EXPECT_EQ(view.waitTimeout(start), 550ms);
    EXPECT_EQ(view.caretForFrame(document, start + 400ms), CaretAt(0));
    EXPECT_EQ(view.waitTimeout(start + 549ms + 1us), 1ms);
    EXPECT_EQ(view.waitTimeout(start + 550ms), 0ms);
    EXPECT_EQ(view.waitTimeout(start + 570ms), 0ms);

    EXPECT_FALSE(view.caretForFrame(document, start + 570ms));
    EXPECT_EQ(view.waitTimeout(start + 570ms), 530ms);
    EXPECT_EQ(view.caretForFrame(document, start + 2200ms), CaretAt(0));
    EXPECT_EQ(view.waitTimeout(start + 2200ms), 550ms);
}

UNIT_TEST(View, OnlyAFocusedVisibleCaretOutsideCompositionNeedsATimer)
{
    using namespace std::chrono_literals;
    constexpr std::chrono::steady_clock::time_point start{};
    const Document document{std::string(Lines, '\n')};
    View view{"sample"};
    view.resize(WindowSize, document);
    EXPECT_TRUE(view.caretForFrame(document, start));
    view.scroll(document, 1);
    EXPECT_FALSE(view.caretForFrame(document, start + 100ms));
    EXPECT_FALSE(view.waitTimeout(start + 100ms));

    view.reveal(document);
    EXPECT_TRUE(view.caretForFrame(document, start + 600ms));
    view.compose(document, {.text = "ab"});
    EXPECT_EQ(view.caretForFrame(document, start + 1200ms), CaretAt(2));
    EXPECT_FALSE(view.waitTimeout(start + 1200ms));
    view.compose(document, {});
    EXPECT_TRUE(view.caretForFrame(document, start + 1300ms));
    EXPECT_EQ(view.waitTimeout(start + 1300ms), 550ms);

    view.focus(false);
    EXPECT_FALSE(view.caretForFrame(document, start + 1400ms));
    EXPECT_FALSE(view.waitTimeout(start + 1400ms));
    view.focus(true);
    EXPECT_TRUE(view.caretForFrame(document, start + 1900ms));
    EXPECT_EQ(view.waitTimeout(start + 1900ms), 550ms);
}

UNIT_TEST(View, DragKeepsTheGrabPointAndLeavesTheCaretAlone)
{
    Document document{std::string(Lines - 1, '\n')};
    View view{"sample"};
    view.resize(WindowSize, document);
    view.press(document, Grip);
    ASSERT_TRUE(view.drag(document, Grip.y + HalfTravel));
    EXPECT_EQ(document.caret().row, 0U);
    view.release();
    EXPECT_FALSE(view.drag(document, Grip.y));

    // Clicking the first visible row reveals which page the drag selected.
    view.press(document, FirstCell);
    EXPECT_EQ(document.caret().row, (Lines - view.page()) / 2);
    EXPECT_FALSE(view.drag(document, Grip.y));
}

UNIT_TEST(View, GrabbingTheThumbDoesNotRoundTheCurrentLineToAPixel)
{
    Document document{std::string(Lines - 1, '\n')};
    View view{"sample"};
    view.resize(WindowSize, document);
    view.scroll(document, 1);
    view.press(document, Grip);
    ASSERT_TRUE(view.drag(document, Grip.y));
    view.release();
    view.press(document, FirstCell);
    EXPECT_EQ(document.caret().row, 1U);
}

UNIT_TEST(View, DragClampsToTheFirstAndLastPages)
{
    Document document{std::string(Lines - 1, '\n')};
    View view{"sample"};
    view.resize(WindowSize, document);
    view.press(document, Grip);
    ASSERT_TRUE(view.drag(document, static_cast<float>(WindowSize.height)));
    view.release();
    view.press(document, FirstCell);
    EXPECT_EQ(document.caret().row, Lines - view.page());

    view.press(document, {.x = Grip.x, .y = Grip.y + (2 * HalfTravel)});
    ASSERT_TRUE(view.drag(document, 0));
    view.release();
    view.press(document, FirstCell);
    EXPECT_EQ(document.caret().row, 0U);
}

UNIT_TEST(View, TrackClickStillJumpsAndShortDocumentsCannotDrag)
{
    Document document{std::string(Lines - 1, '\n')};
    View view{"sample"};
    view.resize(WindowSize, document);
    constexpr float middle = 365;
    view.press(document, {.x = Grip.x, .y = middle});
    view.release();
    view.press(document, FirstCell);
    EXPECT_EQ(document.caret().row, (Lines - view.page()) / 2);

    Document shortDocument{"one line"};
    view.press(shortDocument, Grip);
    EXPECT_FALSE(view.drag(shortDocument, middle));
}

UNIT_TEST(View, ResizingEndsTheDragAndASingleVisibleRowStillScrolls)
{
    Document document{"first\nlast"};
    View view{"sample"};
    constexpr fungl::Size compact{.width = 1280, .height = 150};
    view.resize(compact, document);
    ASSERT_EQ(view.page(), 1U);
    view.press(document, {.x = Grip.x, .y = FirstCell.y});
    ASSERT_TRUE(view.drag(document, Grip.y));
    view.press(document, FirstCell);
    EXPECT_EQ(document.caret().row, 1U);

    view.press(document, Grip);
    view.resize({.width = compact.width / 2, .height = compact.height}, document);
    EXPECT_FALSE(view.drag(document, FirstCell.y));
}

UNIT_TEST(View, ClicksFollowGraphemeColumnsThroughHorizontalScrollingAndResize)
{
    Document document{SampleLine};
    document.moveTo({.column = std::string_view::npos});
    View view{"sample"};
    view.resize(FourColumns, document);
    view.press(document, FirstCell);
    EXPECT_EQ(document.caret().column, 2U);
    EXPECT_EQ(document.line(document.caret(), 1), "!");

    view.resize(WindowSize, document);
    view.press(document, {.x = FirstCell.x + Cell, .y = FirstCell.y});
    EXPECT_EQ(document.caret().column, 1U);
    document.erase();
    EXPECT_EQ(document.line({}, std::string_view::npos), "e\xCC\x81!xy");
}

UNIT_TEST(View, CompositionSnapsCodePointOffsetsToGraphemeBoundaries)
{
    const Document document;
    View view{"sample"};
    view.resize(WindowSize, document);

    // A collapsed cursor inside the emoji moves past it. A selection starts before it.
    view.compose(document, {.text = SampleLine, .start = 3});
    EXPECT_EQ(view.caretArea(document), CaretAt(2));
    view.compose(document, {.text = SampleLine, .start = 3, .length = 1});
    EXPECT_EQ(view.caretArea(document), CaretAt(1));
    view.compose(document, {.text = SampleLine, .start = 2});
    EXPECT_EQ(view.caretArea(document), CaretAt(1));
}

UNIT_TEST(View, CaretFollowsCompositionThroughHorizontalScrollingAndResize)
{
    Document document{"a!"};
    document.right();
    View view{"sample"};
    view.resize(FourColumns, document);

    // A missing cursor follows the last grapheme. A clipped preview can start before the viewport.
    view.compose(document, {.text = SampleLine});
    EXPECT_EQ(view.caretArea(document), CaretAt(3));
    view.resize(WindowSize, document);
    EXPECT_EQ(view.caretArea(document), CaretAt(1 + SampleWidth));
    view.compose(document, {.text = "a\xC3\xA9", .start = 1, .length = std::string_view::npos});
    EXPECT_EQ(view.caretArea(document), CaretAt(2));
    view.compose(document, {.text = "a\xC3\xA9", .start = std::string_view::npos});
    EXPECT_EQ(view.caretArea(document), CaretAt(3));
    view.compose(document, {});
    EXPECT_EQ(view.caretArea(document), CaretAt(1));
    EXPECT_EQ(document.line({}, std::string_view::npos), "a!");
}

UNIT_TEST(View, UnfocusedEditorIgnoresLateCompositionAndOffscreenCancellationKeepsTheScrollPosition)
{
    const Document document{std::string(Lines, '\n')};
    View view{"sample"};
    view.resize(WindowSize, document);
    view.compose(document, {.text = "pending"});
    view.scroll(document, 1);
    EXPECT_FALSE(view.caretArea(document));
    view.compose(document, {});
    EXPECT_FALSE(view.caretArea(document));
    view.scroll(document, -1);
    EXPECT_TRUE(view.caretArea(document));
    view.focus(false);
    view.compose(document, {.text = "late"});
    EXPECT_FALSE(view.composing());
    EXPECT_FALSE(view.caretArea(document));
}

UNIT_TEST(View, DragSelectsWholeGraphemesAndReleasingStopsSelection)
{
    Document document{std::format("{}\nlast", SampleLine)};
    View view{"sample"};
    view.resize(WindowSize, document);
    view.press(document, {.x = FirstCell.x + Cell, .y = FirstCell.y});
    ASSERT_TRUE(view.select(document, {.x = FirstCell.x + (2 * Cell), .y = FirstCell.y}));
    EXPECT_EQ(document.selectedText(), document.line({.column = 1}, 1));
    constexpr float pitch = 22;
    ASSERT_TRUE(view.select(document, {.x = FirstCell.x + Cell, .y = FirstCell.y + pitch}));
    EXPECT_EQ(document.selectedText(), std::format("{}\nl", document.line({.column = 1}, std::string_view::npos)));
    view.release();
    EXPECT_FALSE(view.select(document, FirstCell));
    document.insert("!");
    EXPECT_EQ(document.text(), "e\xCC\x81!ast");
    document.undo();
    EXPECT_TRUE(document.selected());
}
