#include "Test.h"

import std;

#include "../example/texteditor/Document.h"

UNIT_TEST(Document, TypesAndReplacesOneCharacterWithoutChangingTheLineWidth)
{
    Document document;
    document.left();
    document.backspace();
    document.erase();
    ASSERT_EQ(document.lineCount(), 1U);
    EXPECT_EQ(document.caret().row, 0U);
    EXPECT_EQ(document.caret().column, 0U);

    document.insert("cat");
    document.left();
    document.backspace();
    document.insert("o");
    EXPECT_EQ(document.line({.row = 0, .column = 0}, 4), "cot");
    EXPECT_EQ(document.caret().column, 2U);
}

UNIT_TEST(Document, NormalizesMultilinePasteAndPreservesTheSuffixAtTheCaret)
{
    Document document{"ab\ncd"};
    document.moveTo({.row = 0, .column = 1});
    constexpr std::string_view paste{"X\r\n\tY\r\0Z\n", 9};
    document.insert(paste);

    ASSERT_EQ(document.lineCount(), 5U);
    EXPECT_EQ(document.line({.row = 0, .column = 0}, 3), "aX");
    EXPECT_EQ(document.line({.row = 1, .column = 0}, 6), "    Y");
    EXPECT_EQ(document.line({.row = 2, .column = 0}, 2), "Z");
    EXPECT_EQ(document.line({.row = 3, .column = 0}, 2), "b");
    EXPECT_EQ(document.line({.row = 4, .column = 0}, 3), "cd");
    EXPECT_EQ(document.caret().row, 3U);
    EXPECT_EQ(document.caret().column, 0U);
}

UNIT_TEST(Document, ClipsNavigatesAndDeletesWholeUtf8CodePoints)
{
    Document document{"a\xC3\xA9\xF0\x9F\x98\x80!"};
    EXPECT_EQ(document.line({.row = 0, .column = 1}, 1), "\xC3\xA9");
    EXPECT_EQ(document.line({.row = 0, .column = 2}, 1), "\xF0\x9F\x98\x80");
    EXPECT_EQ(document.line({.row = 0, .column = 3}, 4), "!");
    EXPECT_TRUE(std::empty(document.line({.row = 0, .column = 1}, 0)));
    EXPECT_TRUE(std::empty(document.line({.row = 0, .column = 5}, 1)));

    document.moveTo({.row = 0, .column = 1});
    document.right();
    EXPECT_EQ(document.caret().column, 2U);
    document.erase();
    EXPECT_EQ(document.line({.row = 0, .column = 0}, 4), "a\xC3\xA9!");
    document.backspace();
    EXPECT_EQ(document.line({.row = 0, .column = 0}, 4), "a!");
    EXPECT_EQ(document.caret().column, 1U);
}

UNIT_TEST(Document, CrossesAndJoinsLinesInEitherDirection)
{
    Document document{"one\r\n\rtwo\n"};
    ASSERT_EQ(document.lineCount(), 4U);
    EXPECT_TRUE(std::empty(document.line({.row = 3, .column = 0}, 1)));
    document.moveTo({.row = 1, .column = 0});
    document.left();
    EXPECT_EQ(document.caret().row, 0U);
    EXPECT_EQ(document.caret().column, 3U);
    document.right();
    EXPECT_EQ(document.caret().row, 1U);
    EXPECT_EQ(document.caret().column, 0U);
    document.backspace();
    document.erase();
    ASSERT_EQ(document.lineCount(), 2U);
    EXPECT_EQ(document.line({.row = 0, .column = 0}, 7), "onetwo");
    EXPECT_EQ(document.caret().row, 0U);
    EXPECT_EQ(document.caret().column, 3U);
}

UNIT_TEST(Document, PreservesDistantRowsAfterLargePaste)
{
    constexpr std::size_t rows = 100'000;
    std::string paste;

    for (std::size_t row = 0; row < rows; ++row)
    {
        paste += "line\n";
    }

    Document document{"head\ntail"};
    document.moveTo({.row = 1, .column = 0});
    document.insert(paste);
    ASSERT_EQ(document.lineCount(), rows + 2);
    EXPECT_EQ(document.caret().row, rows + 1);
    EXPECT_EQ(document.caret().column, 0U);
    EXPECT_EQ(document.line({.row = 0, .column = 0}, 4), "head");
    EXPECT_EQ(document.line({.row = rows / 2, .column = 1}, 2), "in");
    EXPECT_EQ(document.line({.row = rows, .column = 0}, 4), "line");
}

UNIT_TEST(Document, ClampsNavigationAtTheEndOfTheFile)
{
    Document document{"head\ntail"};
    document.moveTo({.row = document.lineCount(), .column = std::string_view::npos});
    document.right();
    document.erase();
    EXPECT_EQ(document.caret().row, 1U);
    EXPECT_EQ(document.caret().column, 4U);
    EXPECT_EQ(document.line({.row = 1, .column = 0}, 4), "tail");
}
