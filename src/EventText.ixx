export module fungl:event_text;

import std;

export namespace fungl
{
    struct EventText
    {
        // Committed UTF-8 text with the keyboard layout and any input method applied.
        std::string text;
    };
}
