#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "../example/texteditor/Document.h"
#include "../example/texteditor/Input.h"
#include "../example/texteditor/View.h"
#include "support/InputWindow.h"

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
