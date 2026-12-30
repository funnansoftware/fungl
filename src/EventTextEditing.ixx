export module fungl:event_text_editing;

import std;

export namespace fungl
{
    struct EventTextEditing
    {
        // Replaces the provisional UTF-8 text. Empty text clears it. Only EventText commits text.
        std::string text;
        // Zero-based cursor or selection start in Unicode code points, if known.
        std::optional<std::size_t> start = std::nullopt;
        // Selected code points, zero when no selection is reported.
        std::size_t length{};
    };
}
