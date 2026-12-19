export module fungl:overloaded;

import std;

export namespace fungl
{
    template <typename... Ts>
        requires((std::is_class_v<Ts> && !std::is_final_v<Ts>) && ...)
    // NOLINTNEXTLINE(misc-multiple-inheritance)
    struct Overloaded : Ts...
    {
        // NOLINTNEXTLINE(misc-multiple-inheritance)
        using Ts::operator()...;
    };
}
