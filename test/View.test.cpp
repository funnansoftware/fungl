#include "Test.h"

import std;
import fungl;

#include "../example/texteditor/Document.h"
#include "../example/texteditor/View.h"

namespace
{
    // At 1280x720 the track holds 27 rows. The minimum thumb is one row high.
    constexpr fungl::Size WindowSize{.width = 1280, .height = 720};
    constexpr fungl::Point FirstCell{.x = 112, .y = 72};
    constexpr fungl::Point Grip{.x = 1268, .y = 85};
    constexpr std::size_t Lines = 1027;
    constexpr float HalfTravel = 286;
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

UNIT_TEST(View, CaretFollowsCompositionThroughHorizontalScrollingAndResize)
{
    constexpr fungl::Size narrow{.width = 184, .height = 240}; // Four columns.
    constexpr float origin = 112;
    constexpr float cell = 12;
    constexpr float first = 68;
    constexpr int pitch = 22;
    Document document{"a!"};
    document.right();
    View view{"sample"};
    view.resize(narrow, document);
    const auto at = [](float x) { return fungl::Viewport{.position = {.x = x, .y = first}, .size = {.width = 1, .height = pitch}}; };

    // A missing cursor follows the last code point. A clipped preview can start before the viewport.
    view.compose(document, {.text = "abc\xE3\x81\x82"});
    EXPECT_EQ(view.caretArea(document), at(origin + (3 * cell)));
    view.resize(WindowSize, document);
    EXPECT_EQ(view.caretArea(document), at(origin + (5 * cell)));
    view.compose(document, {.text = "a\xC3\xA9", .start = 1, .length = std::string_view::npos});
    EXPECT_EQ(view.caretArea(document), at(origin + (2 * cell)));
    view.compose(document, {.text = "a\xC3\xA9", .start = std::string_view::npos});
    EXPECT_EQ(view.caretArea(document), at(origin + (3 * cell)));
    view.compose(document, {});
    EXPECT_EQ(view.caretArea(document), at(origin + cell));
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
