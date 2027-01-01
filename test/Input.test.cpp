#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "../example/texteditor/Document.h"
#include "../example/texteditor/Input.h"
#include "../example/texteditor/View.h"
#include "support/InputWindow.h"
#include "support/TestFont.h"

namespace
{
    class EditorInput : public test::InputWindow
    {
    protected:
        auto checkResize(View& view, const Document& document) -> void
        {
            // Start with a stale layout without asking the window manager for a particular size.
            const auto size = window().size();
            ASSERT_TRUE(size) << size.error().message;
            view.resize(*size, document);
            const auto rows = view.page();
            constexpr int extraHeight = 240;
            view.resize({.width = size->width, .height = size->height + extraHeight}, document);
            ASSERT_GT(view.page(), rows);

            constexpr int synchronousRedraw = 1;
            SDL_Event event{};
            event.window.type = SDL_EVENT_WINDOW_EXPOSED;
            event.window.windowID = windowId();
            event.window.data1 = synchronousRedraw;
            ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
            EXPECT_EQ(view.page(), rows);
        }
    };
}

GPU_TEST_F(EditorInput, UpdatesVisibleRowsBeforePollingWithoutConsumingQueuedText)
{
    const Document document{"first\nlast"};
    View view{"sample"};
    Input input;
    const auto started = input.start(window(), [&] { return view.redraw(window(), document); });
    ASSERT_TRUE(started) << started.error().message;
    window().sendEvent(fungl::EventText{.text = "queued"});
    ASSERT_TRUE(window().processEvents());

    checkResize(view, document);

    const auto actions = input.take(window());
    const auto queued = [](const Input::Action& action)
    {
        const auto* text = std::get_if<std::string>(&action);
        return text != nullptr && *text == "queued";
    };
    EXPECT_EQ(std::ranges::count_if(actions, queued), 1);
    ASSERT_TRUE(window().processEvents());
}

GPU_TEST_F(EditorInput, WaitingWithAnOffscreenCaretDispatchesQueuedEditsRedrawAndClose)
{
    using Type = fungl::EventWindow::Type;
    constexpr auto lines = 100UZ;
    Document document{std::string(lines, '\n')};
    View view{"sample"};
    Input input;
    ASSERT_TRUE(input.start(window(), [&] { return view.redraw(window(), document); }));
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(view.resize(window(), document));
    std::ignore = Input::apply(document, view, input.take(window()), {});
    view.scroll(document, 1);
    ASSERT_TRUE(view.redraw(window(), document));
    const auto timeout = view.waitTimeout(std::chrono::steady_clock::now());
    ASSERT_FALSE(timeout);

    window().sendEvent(fungl::EventWindow{.type = Type::Focused});
    window().sendEvent(fungl::EventText{.text = "ab"});
    window().sendEvent(fungl::EventWindow{.type = Type::RedrawRequested});
    window().sendEvent(fungl::EventText{.text = "c"});
    ASSERT_EQ(window().waitEvents(timeout), true);
    EXPECT_EQ(Input::apply(document, view, input.take(window()), {}), "Type");
    EXPECT_EQ(document.line({}, std::string_view::npos), "abc");
    ASSERT_TRUE(view.redraw(window(), document));
    EXPECT_TRUE(view.waitTimeout(std::chrono::steady_clock::now()));

    window().sendEvent(fungl::EventWindow{.type = Type::Closed});
    ASSERT_TRUE(window().waitEvents(timeout));
    EXPECT_FALSE(window().isOpen());
}

GPU_TEST_F(EditorInput, CompositionLeavesTheDocumentUntouchedUntilTheCommit)
{
    using Key = fungl::EventKeyboard::Key;
    constexpr fungl::Point firstCell{.x = 112, .y = 72};
    Document document{"!"};
    View view{"sample"};
    Input input;
    ASSERT_TRUE(view.resize(window(), document));
    ASSERT_TRUE(input.start(window(), [&] { return view.redraw(window(), document); }));

    window().sendEvent(fungl::EventText{.text = "x"});
    window().sendEvent(fungl::EventTextEditing{.text = "a", .start = 1});
    window().sendEvent(fungl::EventKeyboard{.key = Key::Backspace});
    window().sendEvent(fungl::EventTextEditing{.text = "\xE3\x81\x82", .start = 0, .length = 1});
    window().sendEvent(fungl::EventKeyboard{.key = Key::Right});
    window().sendEvent(
        fungl::EventMouse{.type = fungl::EventMouse::Type::ButtonPressed, .position = firstCell, .button = fungl::EventMouse::Button::Left});
    ASSERT_TRUE(window().processEvents());
    std::ignore = Input::apply(document, view, input.take(window()), {});
    EXPECT_TRUE(view.composing());
    EXPECT_EQ(document.line({}, std::string_view::npos), "x!");
    EXPECT_EQ(document.caret().column, 1U);

    // Enter belongs to the IME. Only its commit inserts text, then normal editing resumes.
    window().sendEvent(fungl::EventKeyboard{.key = Key::Enter});
    window().sendEvent(fungl::EventText{.text = "\xE6\x84\x9B"});
    window().sendEvent(fungl::EventKeyboard{.key = Key::Delete});
    ASSERT_TRUE(window().processEvents());
    std::ignore = Input::apply(document, view, input.take(window()), {});
    EXPECT_FALSE(view.composing());
    EXPECT_EQ(document.lineCount(), 1U);
    EXPECT_EQ(document.line({}, std::string_view::npos), "x\xE6\x84\x9B");
    EXPECT_EQ(document.caret().column, 2U);
}

GPU_TEST_F(EditorInput, EmptyUpdateAndFocusLossDiscardOnlyProvisionalText)
{
    Document document{"original"};
    View view{"sample"};
    Input input;
    ASSERT_TRUE(view.resize(window(), document));
    ASSERT_TRUE(input.start(window(), [&] { return view.redraw(window(), document); }));

    window().sendEvent(fungl::EventTextEditing{.text = "discard"});
    window().sendEvent(fungl::EventTextEditing{});
    window().sendEvent(fungl::EventKeyboard{.key = fungl::EventKeyboard::Key::Right});
    window().sendEvent(fungl::EventTextEditing{.text = "cancel"});
    window().sendEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::LostFocus});
    ASSERT_TRUE(window().processEvents());
    std::ignore = Input::apply(document, view, input.take(window()), {});
    EXPECT_FALSE(view.composing());
    EXPECT_EQ(document.line({}, std::string_view::npos), "original");
    EXPECT_EQ(document.caret().column, 1U);

    window().sendEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::Focused});
    window().sendEvent(fungl::EventText{.text = "X"});
    ASSERT_TRUE(window().processEvents());
    std::ignore = Input::apply(document, view, input.take(window()), {});
    EXPECT_EQ(document.line({}, std::string_view::npos), "oXriginal");
}

GPU_TEST_F(EditorInput, CandidatePlacementFollowsTheVisibleCompositionAndFocus)
{
    using Type = fungl::EventWindow::Type;
    constexpr int origin = 112;
    constexpr int first = 68;
    constexpr int cell = 12;
    constexpr int track = 24;
    constexpr int pitch = 22;
    constexpr int row = 4;
    constexpr int rowsPerStep = 3;
    constexpr auto lines = 100UZ;
    Document document{std::string(lines, '\n')};
    document.moveTo({.row = row});
    View view{"sample"};
    Input input;
    ASSERT_TRUE(view.resize(window(), document));
    ASSERT_TRUE(input.start(window(), [&] { return view.redraw(window(), document); }));
    const auto size = window().size();
    ASSERT_TRUE(size);
    const int width = ((size->width - origin - track) / cell) * cell;
    const auto check = [&](SDL_Rect expected)
    {
        ASSERT_TRUE(window().processEvents());
        std::ignore = Input::apply(document, view, input.take(window()), {});
        ASSERT_TRUE(view.redraw(window(), document));
        expectTextInputArea(expected);
    };

    // One committed cell and one multibyte character before the IME cursor.
    window().sendEvent(fungl::EventWindow{.type = Type::Focused});
    window().sendEvent(fungl::EventText{.text = "x"});
    window().sendEvent(fungl::EventTextEditing{.text = "\xC3\xA9!", .start = 1, .length = 1});
    const SDL_Rect initial{.x = origin + (2 * cell), .y = first + (row * pitch), .w = width - (2 * cell), .h = pitch};
    check(initial);

    // A scale change invalidates placement even if the window dimensions stay the same.
    ASSERT_TRUE(window().setTextInputArea(std::nullopt));
    window().sendEvent(fungl::EventWindow{.type = Type::ScaleChanged});
    check(initial);

    const SDL_Rect scrolled{.x = initial.x, .y = initial.y - (rowsPerStep * pitch), .w = initial.w, .h = pitch};
    constexpr fungl::EventMouse down{.type = fungl::EventMouse::Type::WheelScrolled, .delta = {.y = -1}};
    window().sendEvent(down);
    check(scrolled);
    window().sendEvent(down);
    check({});
    window().sendEvent(fungl::EventMouse{.type = fungl::EventMouse::Type::WheelScrolled, .delta = {.y = 1}});
    check(scrolled);
    window().sendEvent(fungl::EventWindow{.type = Type::LostFocus});
    check({});
    window().sendEvent(fungl::EventWindow{.type = Type::Focused});
    check({.x = origin + cell, .y = scrolled.y, .w = width - cell, .h = pitch});
}

namespace
{
    constexpr int First = 112;
    constexpr int Cell = 12;
    constexpr int AboveText = 70;
    constexpr int Underline = 89;
    constexpr int Last = First + (3 * Cell);
    constexpr int Middle = First + Cell + (Cell / 2);

    auto ExpectMatchingText(const fungl::Image& composing, const fungl::Image& committed, const auto& pixel) -> void
    {
        constexpr int inset = 72;
        constexpr int bottom = 86;
        constexpr int caret = First + (2 * Cell);

        // Compare the glyph and displaced suffix, skipping the blinking caret.
        const auto matches = [&](int row)
        {
            const auto same = [&](int column) { return pixel(composing, column, row) == pixel(committed, column, row); };
            return std::ranges::all_of(std::views::iota(First, caret - 2), same) && std::ranges::all_of(std::views::iota(caret, Last), same);
        };
        EXPECT_TRUE(std::ranges::all_of(std::views::iota(inset, bottom), matches));
        const auto background = pixel(composing, Middle, AboveText);
        const auto hasInk = [&](int row)
        {
            return std::ranges::any_of(std::views::iota(First + Cell, caret - 2),
                                       [&](int column) { return pixel(composing, column, row) != background; });
        };
        EXPECT_TRUE(std::ranges::any_of(std::views::iota(inset, bottom), hasInk));
    }

    auto ExpectPreview(const fungl::Image& composing, const fungl::Image& selected, const fungl::Image& committed, fungl::Size window) -> void
    {
        ASSERT_TRUE(window.width >= Last && window.height > Underline);
        const auto pixel = [&](const fungl::Image& image, int x, int y)
        { return image.getPixel(x * image.size().width / window.width, y * image.size().height / window.height).value(); };

        ExpectMatchingText(composing, committed, pixel);
        EXPECT_NE(pixel(composing, Middle, Underline), pixel(committed, Middle, Underline));
        EXPECT_NE(pixel(selected, Middle, AboveText), pixel(composing, Middle, AboveText));
        EXPECT_EQ(pixel(selected, Middle + Cell, AboveText), pixel(composing, Middle + Cell, AboveText));
        EXPECT_EQ(pixel(composing, Middle + Cell, Underline), pixel(committed, Middle + Cell, Underline));
    }

    auto CheckPreview(const std::filesystem::path& font, const fungl::EventTextEditing& selection, std::string_view reference) -> void
    {
        auto window = fungl::Window::create({.enableScreenshots = true});
        ASSERT_TRUE(window);
        const auto size = window->size();
        ASSERT_TRUE(size);
        View view{"sample"};
        ASSERT_TRUE(view.loadFont(font));
        Document document{"AZ"};
        document.right();
        const auto frame = [&] { return view.redraw(*window, document).and_then([&] { return window->capture(); }); };
        view.compose(document, selection);
        const auto selected = frame();
        view.compose(document, {.text = selection.text});
        const auto composing = frame();
        EXPECT_EQ(document.line({}, std::string_view::npos), "AZ");
        view.compose(document, {});
        document.insert(reference);
        view.reveal(document);
        const auto committed = frame();
        ASSERT_TRUE(selected && composing && committed);
        ExpectPreview(*composing, *selected, *committed, *size);
    }
}

GPU_TEST(EditorComposition, DisplaysThePreviewInlineBeforeInsertingItOnce)
{
    constexpr auto text = "\xC3\xA9";
    CheckPreview(test::FontPath(), {.text = text, .start = 0, .length = 1}, text);
}

GPU_TEST(EditorComposition, SelectingOnlyTheJoinerHighlightsOneBitmapCellForTheWholeEmoji)
{
    constexpr auto emoji = "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB";
    CheckPreview({}, {.text = emoji, .start = 1, .length = 1}, "?");
}

GPU_TEST(EditorComposition, SelectingTheCombiningAccentHighlightsOneCellWithALoadedFont)
{
    constexpr auto accent = "e\xCC\x81";
    CheckPreview(test::FontPath(), {.text = accent, .start = 1, .length = 1}, accent);
}
