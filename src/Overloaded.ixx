export module fungl:overloaded;

export namespace fungl
{
    template <typename... Ts>
    // NOLINTNEXTLINE(misc-multiple-inheritance)
    struct Overloaded : Ts...
    {
        // NOLINTNEXTLINE(misc-multiple-inheritance)
        using Ts::operator()...;
    };
}