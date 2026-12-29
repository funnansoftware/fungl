#include <SDL3/SDL.h>

#include "Test.h"

#include "../example/pushtotalk/PushToTalk.h"

namespace
{
    using Key = fungl::EventKeyboard::Key;
    using WindowEvent = fungl::EventWindow::Type;

    constexpr fungl::EventKeyboard Press{.key = Key::Space};
    constexpr fungl::EventKeyboard Repeat{.key = Key::Space, .repeat = true};
    constexpr fungl::EventKeyboard Release{.type = fungl::EventKeyboard::Type::Released, .key = Key::Space};

    class PushToTalkInput : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            ASSERT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
            ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
        }

        auto TearDown() -> void override
        {
            SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
            EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
        }
    };
}

UNIT_TEST_F(PushToTalkInput, OnlyAFreshSpacePressStartsCapture)
{
    PushToTalk talk;
    talk.handleEvent(Repeat);
    talk.handleEvent(Release);
    talk.handleEvent(fungl::EventKeyboard{.key = Key::A});
    EXPECT_FALSE(talk.recording());
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);

    talk.handleEvent(Press);
    ASSERT_TRUE(talk.recording());
    talk.handleEvent(Repeat);
    EXPECT_TRUE(talk.recording());
    talk.handleEvent(Release);
    EXPECT_FALSE(talk.recording());
    EXPECT_FLOAT_EQ(talk.level(), 0);
    EXPECT_FLOAT_EQ(talk.seconds(), 0);
}

UNIT_TEST_F(PushToTalkInput, FocusLossAndCloseDiscardTheMessage)
{
    PushToTalk talk;
    talk.handleEvent(Press);
    ASSERT_TRUE(talk.recording());
    talk.update();
    talk.handleEvent(fungl::EventWindow{.type = WindowEvent::LostFocus});
    EXPECT_FALSE(talk.recording());
    talk.handleEvent(Press);
    EXPECT_FALSE(talk.recording());
    talk.handleEvent(fungl::EventWindow{.type = WindowEvent::Focused});
    talk.handleEvent(Repeat);
    EXPECT_FALSE(talk.recording());
    talk.handleEvent(Release);
    EXPECT_FALSE(talk.playing());
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);

    talk.handleEvent(Press);
    ASSERT_TRUE(talk.recording());
    talk.handleEvent(fungl::EventWindow{.type = WindowEvent::Closed});
    EXPECT_FALSE(talk.recording());
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
}

UNIT_TEST_F(PushToTalkInput, TestToneCanPlayDuringCaptureAndEscapeCancels)
{
    PushToTalk talk;
    talk.handleEvent(Press);
    ASSERT_TRUE(talk.recording());
    talk.handleEvent(fungl::EventKeyboard{.key = Key::T});
    EXPECT_TRUE(talk.recording());
    talk.handleEvent(fungl::EventKeyboard{.key = Key::Escape});
    EXPECT_FALSE(talk.recording());

    // Only the speaker keeps audio open now, even if the tone already finished.
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), SDL_INIT_AUDIO);
    talk.handleEvent(Release);
    EXPECT_FALSE(talk.playing());
    EXPECT_FLOAT_EQ(talk.seconds(), 0);
}
