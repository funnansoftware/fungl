export module fungl:event_drop;

import std;
export import :point;

export namespace fungl
{
    // One drag can supply several files and text fragments, in delivery order.
    struct EventDrop
    {
        enum class Type : std::uint8_t
        {
            Began,
            Moved,
            File,
            Text,
            Completed,
            // The drag ended without delivering a file or text.
            Cancelled
        };

        Type type{Type::Began};
        Point position{};
        std::filesystem::path path;
        std::string text;
    };
}
