#include "Test.h"

#include "../example/texteditor/EditorFile.h"
#include "../example/texteditor/EditorSession.h"
#include "../example/texteditor/View.h"
#include "support/TestFont.h"

namespace
{
    class EditorFileTest : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            const auto directory = std::filesystem::temp_directory_path() / ("fungl-document-" + std::to_string(std::random_device{}()));
            ASSERT_TRUE(std::filesystem::create_directory(directory));
            path_ = directory / u8"F\u00FCngl.txt";
        }

        auto TearDown() -> void override
        {
            if (!std::empty(path_))
            {
                std::error_code error;
                std::ignore = std::filesystem::remove_all(path_.parent_path(), error);
                EXPECT_FALSE(error) << error.message();
            }
        }

        [[nodiscard]] auto path() const -> const std::filesystem::path&
        {
            return path_;
        }

    private:
        std::filesystem::path path_;
    };
}

UNIT_TEST_F(EditorFileTest, PreservesOriginalBytesAndMarksOnlySuccessfulWritesAsSaved)
{
    Document document{
        "\xEF\xBB\xBF"
        "a\tb\r\nc\n"};
    document.insert("e\xCC\x81");
    ASSERT_TRUE(document.dirty());
    ASSERT_TRUE(EditorFile::save(path(), document));
    EXPECT_FALSE(document.dirty());
    const auto first = EditorFile::open(path());
    ASSERT_TRUE(first);
    EXPECT_EQ(first->text(),
              "\xEF\xBB\xBF"
              "e\xCC\x81"
              "a\tb\r\nc\n");

    document.backspace();
    EXPECT_TRUE(document.dirty());
    ASSERT_FALSE(EditorFile::save(path().parent_path(), document));
    EXPECT_TRUE(document.dirty());
    ASSERT_TRUE(EditorFile::save(path(), document));
    EXPECT_FALSE(document.dirty());
    const auto second = EditorFile::open(path());
    ASSERT_TRUE(second);
    EXPECT_EQ(second->text(),
              "\xEF\xBB\xBF"
              "a\tb\r\nc\n");
    EXPECT_EQ(std::ranges::distance(std::filesystem::directory_iterator(path().parent_path())), 1);
}

UNIT_TEST_F(EditorFileTest, DistinguishesAnEmptyFileFromMissingAndUnreadableFiles)
{
    EXPECT_FALSE(EditorFile::open(path()));
    EXPECT_FALSE(EditorFile::open(path().parent_path()));
    Document document;
    ASSERT_TRUE(EditorFile::save(path(), document));
    const auto input = EditorFile::open(path());
    ASSERT_TRUE(input);
    EXPECT_TRUE(std::empty(input->text()));
}

GPU_TEST_F(EditorFileTest, LongProportionalRowsAndControlBytesRemainEditableAndSaveIntact)
{
    using std::literals::operator""sv;
    auto window = fungl::Window::create();
    ASSERT_TRUE(window);
    constexpr auto original = "A\0B\t\xC3\xA9"sv;
    Document document{original};
    View view{"sample"};
    ASSERT_TRUE(view.redraw(*window, document));
    ASSERT_TRUE(view.loadFont(test::FontPath()));
    constexpr auto length = 2048UZ;
    const std::string paste(length, 'A');
    document.insert(paste);
    ASSERT_TRUE(view.redraw(*window, document));
    EXPECT_TRUE(view.caretArea(document));
    document.moveTo({});
    view.reveal(document);
    ASSERT_TRUE(view.redraw(*window, document));
    EXPECT_TRUE(view.caretArea(document));
    ASSERT_TRUE(EditorFile::save(path(), document));
    const auto reopened = EditorFile::open(path());
    ASSERT_TRUE(reopened);
    EXPECT_EQ(reopened->text(), paste + std::string{original});
}

GPU_TEST_F(EditorFileTest, SavingAndClosingRespectQueuedEditsAndTheUndoSavePoint)
{
    using enum fungl::EventKeyboard::Modifiers;
    constexpr fungl::EventWindow close{.type = fungl::EventWindow::Type::Closed};
    constexpr fungl::EventKeyboard save{.character = U's', .modifiers = Control};
    constexpr fungl::EventKeyboard undo{.character = U'z', .modifiers = Control};
    auto window = fungl::Window::create();
    ASSERT_TRUE(window);
    int prompts{};
    EditorSession session{path(), [&]
                          {
                              ++prompts;
                              return false;
                          }};
    Document document;
    View view{session.name()};
    ASSERT_TRUE(view.resize(*window, document));
    const std::array<Input::Action, 4> actions{std::string{"saved"}, save, std::string{"pending"}, close};
    std::ignore = session.update(*window, document, view, actions, {});
    EXPECT_TRUE(window->isOpen());
    EXPECT_EQ(prompts, 1);
    EXPECT_EQ(document.text(), "savedpending");
    EXPECT_TRUE(document.dirty());
    const auto disk = EditorFile::open(path());
    ASSERT_TRUE(disk);
    EXPECT_EQ(disk->text(), "saved");

    const std::array<Input::Action, 2> finish{undo, close};
    std::ignore = session.update(*window, document, view, finish, {});
    EXPECT_EQ(prompts, 1);
    EXPECT_FALSE(window->isOpen());
    EXPECT_FALSE(document.dirty());
}

GPU_TEST_F(EditorFileTest, BackgroundingFinishesAPendingSaveAndRedrawsOnlyAfterResume)
{
    using Type = fungl::EventWindow::Type;
    auto window = fungl::Window::create();
    ASSERT_TRUE(window);
    EditorSession session{{}};
    Document document;
    View view{session.name()};
    Input input;
    bool redrawn{};
    const auto redraw = [&]
    {
        redrawn = true;
        return view.redraw(*window, document);
    };
    ASSERT_TRUE(input.start(*window, redraw));
    ASSERT_TRUE(view.resize(*window, document));
    const auto update = [&]
    {
        ASSERT_TRUE(window->processEvents());
        std::ignore = session.update(*window, document, view, input.take(), {});
    };
    update();
    redrawn = false;
    auto finish = session.beginDialog(FileDialog::Mode::Save);
    window->sendEvent(fungl::EventText{.text = "queued"});
    window->sendEvent(fungl::EventWindow{.type = Type::Backgrounding});
    window->sendEvent(fungl::EventWindow{.type = Type::RedrawRequested});
    update();
    ASSERT_TRUE(input.suspended());
    ASSERT_TRUE(session.pending());
    EXPECT_TRUE(document.dirty());

    finish(path());
    window->sendEvent(fungl::EventWindow{.type = Type::Backgrounded});
    window->sendEvent(fungl::EventWindow{.type = Type::Resuming});
    window->sendEvent(fungl::EventWindow{.type = Type::RedrawRequested});
    update();
    EXPECT_FALSE(redrawn);
    EXPECT_FALSE(session.pending());
    EXPECT_FALSE(document.dirty());
    const auto disk = EditorFile::open(path());
    ASSERT_TRUE(disk);
    EXPECT_EQ(disk->text(), "queued");

    window->sendEvent(fungl::EventWindow{.type = Type::Resumed});
    window->sendEvent(fungl::EventWindow{.type = Type::RedrawRequested});
    update();
    EXPECT_FALSE(input.suspended());
    EXPECT_TRUE(redrawn);
}
