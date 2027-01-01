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

UNIT_TEST(Document, ClipsNavigatesAndDeletesWholeGraphemeClusters)
{
    constexpr std::string_view accent{"e\xCC\x81"};
    // Woman, medium skin tone, zero-width joiner and laptop.
    constexpr std::string_view technologist{"\xF0\x9F\x91\xA9\xF0\x9F\x8F\xBD\xE2\x80\x8D\xF0\x9F\x92\xBB"};
    const auto text = std::format("a{}{}!", accent, technologist);
    Document document{text};
    EXPECT_EQ(Document::width(text), 4U);
    EXPECT_EQ(Document::prefix(text, 2), "ae\xCC\x81");
    EXPECT_EQ(document.line({.row = 0, .column = 2}, 1), technologist);

    document.moveTo({.row = 0, .column = 1});
    document.right();
    document.right();
    EXPECT_EQ(document.caret().column, 3U);
    document.left();
    document.erase();
    EXPECT_EQ(document.line({}, 4), "ae\xCC\x81!");
    document.backspace();
    EXPECT_EQ(document.line({}, 4), "a!");
}

UNIT_TEST(Document, InsertingACombiningMarkExtendsThePreviousCharacter)
{
    Document document{"e!"};
    document.right();
    document.insert("\xCC\x81");
    EXPECT_EQ(document.caret().column, 1U);
    EXPECT_EQ(document.line({}, 1), "e\xCC\x81");
    document.backspace();
    EXPECT_EQ(document.line({}, 2), "!");
    EXPECT_EQ(document.caret().column, 0U);
}

UNIT_TEST(Document, SlicesInactiveLinesAtTheSameBoundariesAsTheCaret)
{
    // The Devanagari consonant conjunct ksha follows a decomposed accented e.
    constexpr std::string_view conjunct{"\xE0\xA4\x95\xE0\xA5\x8D\xE0\xA4\xB7"};
    Document document{std::format("abc\ne\xCC\x81{}!", conjunct)};
    constexpr Document::Position second{.row = 1, .column = 1};
    EXPECT_EQ(document.line({.row = 1}, 1), "e\xCC\x81");
    EXPECT_EQ(document.line(second, 1), conjunct);
    document.moveTo(second);
    EXPECT_EQ(document.line(document.caret(), 1), conjunct);
    document.right();
    document.backspace();
    EXPECT_EQ(document.line({.row = 1}, 2), "e\xCC\x81!");
}

UNIT_TEST(Document, MalformedBytesRemainEditableBesideACluster)
{
    Document document{
        "\xFF"
        "e\xCC\x81\xC3"};
    document.erase();
    document.right();
    document.erase();
    EXPECT_EQ(document.line({}, std::string_view::npos), "e\xCC\x81");
    EXPECT_EQ(document.caret().column, 1U);
}

UNIT_TEST(Document, DeletingASeparatorRegroupsRegionalIndicatorsInPairs)
{
    // Removing the dash from U-SCA pairs the indicators into the US and Canadian flags.
    Document document{"\xF0\x9F\x87\xBA-\xF0\x9F\x87\xB8\xF0\x9F\x87\xA8\xF0\x9F\x87\xA6"};
    constexpr std::string_view unitedStates{"\xF0\x9F\x87\xBA\xF0\x9F\x87\xB8"};
    constexpr std::string_view canada{"\xF0\x9F\x87\xA8\xF0\x9F\x87\xA6"};
    document.right();
    document.erase();
    EXPECT_EQ(document.caret().column, 1U);
    EXPECT_EQ(document.line({}, 1), unitedStates);
    EXPECT_EQ(document.line({.row = 0, .column = 1}, 1), canada);
    document.erase();
    EXPECT_EQ(document.line({}, 2), unitedStates);
}

UNIT_TEST(Document, JoiningLinesKeepsTheCaretAfterTheNewCluster)
{
    Document document{"e\n\xCC\x81!"};
    document.moveTo({.row = 1, .column = 0});
    document.backspace();
    ASSERT_EQ(document.lineCount(), 1U);
    EXPECT_EQ(document.caret().column, 1U);
    document.insert("x");
    EXPECT_EQ(document.line({}, 4), "e\xCC\x81x!");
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

UNIT_TEST(Document, ReplacingAReversedSelectionRestoresBothEndpointsAndOriginalBytesOnUndo)
{
    constexpr auto input =
        "\xEF\xBB\xBF"
        "Ae\xCC\x81\r\n\tX\nY\r";
    Document document{input};
    EXPECT_EQ(document.text(), input);
    EXPECT_FALSE(document.dirty());
    document.moveTo({.row = 1, .column = 1});
    document.moveTo({.column = 1}, true);
    EXPECT_EQ(document.selectedText(), "e\xCC\x81\r\n\t");
    document.insert("B\nC");
    EXPECT_EQ(document.text(),
              "\xEF\xBB\xBF"
              "AB\r\nCX\nY\r");
    EXPECT_TRUE(document.dirty());
    EXPECT_FALSE(document.selected());
    document.undo();
    EXPECT_EQ(document.text(), input);
    EXPECT_EQ(document.caret(), (Document::Position{.column = 1}));
    EXPECT_EQ(document.selectedText(), "e\xCC\x81\r\n\t");
    EXPECT_FALSE(document.dirty());
    document.redo();
    EXPECT_EQ(document.caret(), (Document::Position{.row = 1, .column = 1}));
    EXPECT_FALSE(document.selected());
    EXPECT_TRUE(document.dirty());
}

UNIT_TEST(Document, UndoSplitsJoinedClustersAndANewEditDiscardsTheSavedRedoBranch)
{
    Document document{"e\n\xCC\x81!"};
    document.moveTo({.row = 1});
    document.backspace();
    document.markSaved();
    document.undo();
    EXPECT_EQ(document.text(), "e\n\xCC\x81!");
    EXPECT_TRUE(document.dirty());
    document.redo();
    EXPECT_EQ(document.text(), "e\xCC\x81!");
    EXPECT_FALSE(document.dirty());
    document.undo();
    document.insert("y");
    EXPECT_TRUE(document.dirty());
    document.redo();
    EXPECT_EQ(document.text(), "e\ny\xCC\x81!");
    EXPECT_TRUE(document.dirty());
}

UNIT_TEST(Document, SelectingAllAndDeletingIsOneReversibleEdit)
{
    Document document{"a\r\nb\nc"};
    document.selectAll();
    EXPECT_EQ(document.selectedText(), document.text());
    document.erase();
    EXPECT_EQ(document.text(), "");
    EXPECT_EQ(document.lineCount(), 1U);
    document.backspace();
    document.undo();
    EXPECT_EQ(document.text(), "a\r\nb\nc");
    EXPECT_EQ(document.selectedText(), document.text());
    document.left();
    EXPECT_EQ(document.caret(), Document::Position{});
    document.right(true);
    EXPECT_EQ(document.selectedText(), "a");
    document.backspace();
    EXPECT_EQ(document.text(), "\r\nb\nc");
}

UNIT_TEST(Document, AdjacentMixedEndingsPreserveBlankRowsWhenCopiedOrReopened)
{
    constexpr std::string_view original = "a\rb\nc";
    Document document{original};
    document.moveTo({.row = 1, .column = 1});
    document.backspace();
    EXPECT_EQ(document.text(), "a\r\r\nc");
    document.selectAll();
    EXPECT_EQ(document.selectedText(), document.text());
    const Document reopened{document.text()};
    EXPECT_EQ(reopened.lineCount(), 3U);
    EXPECT_TRUE(std::empty(reopened.line({.row = 1}, 1)));
    document.undo();
    EXPECT_EQ(document.text(), original);
    document.insert("\n");
    EXPECT_EQ(document.text(), "a\rb\r\r\nc");
    EXPECT_EQ(Document{document.text()}.lineCount(), document.lineCount());
}
