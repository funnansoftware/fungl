#include "Test.h"

import std;
import fungl;

UNIT_TEST(ShortcutLabel, UsesTheLayoutAtPressTimeAndIgnoresLocksAndRepeat)
{
    using enum fungl::EventKeyboard::Modifiers;
    using Key = fungl::EventKeyboard::Key;
    fungl::EventKeyboard key{.character = U'q', .key = Key::A, .modifiers = {Shift, Control, CapsLock}};
    EXPECT_EQ(key.shortcutLabel(), "Ctrl+Shift+Q");
    key.repeat = true;
    EXPECT_EQ(key.shortcutLabel(), "Ctrl+Shift+Q");
    key.modifiers = {AltGr, NumLock};
    key.character = U'\u00E9';
    EXPECT_EQ(key.shortcutLabel(), "AltGr+\xC3\xA9");
    key.character = U'\U0001F600';
    EXPECT_EQ(key.shortcutLabel(), "AltGr+\xF0\x9F\x98\x80");
}

UNIT_TEST(ShortcutLabel, NamesPhysicalKeysWhenThereIsNoPrintableCharacter)
{
    using enum fungl::EventKeyboard::Modifiers;
    using Key = fungl::EventKeyboard::Key;
    fungl::EventKeyboard key{.key = Key::F12, .modifiers = {Alt, Shift}};
    EXPECT_EQ(key.shortcutLabel(), "Alt+Shift+F12");
    key.key = Key::LeftShift;
    EXPECT_EQ(key.shortcutLabel(), "Alt+Left Shift");
    key = {.character = U' ', .key = Key::Space};
    EXPECT_EQ(key.shortcutLabel(), "Space");
    EXPECT_EQ(fungl::EventKeyboard{}.shortcutLabel(), "Unknown");
}
