export module fungl:enum_flags;

import std;

export namespace fungl
{
    enum class FlagMatch : std::uint8_t
    {
        All,
        Any
    };

    // Use a scoped enum whose individual flags each occupy one bit.
    template <typename T>
        requires std::is_scoped_enum_v<T>
    class EnumFlags
    {
    public:
        constexpr EnumFlags() noexcept = default;

        // A single flag can be used wherever a set of flags is expected.
        explicit(false) constexpr EnumFlags(T flag) noexcept : bits_{std::to_underlying(flag)}
        {
        }

        constexpr EnumFlags(std::initializer_list<T> flags) noexcept
        {
            for (const auto flag : flags)
            {
                set(flag);
            }
        }

        constexpr auto set(EnumFlags flags) noexcept -> void
        {
            bits_ |= flags.bits_;
        }

        constexpr auto reset(EnumFlags flags) noexcept -> void
        {
            bits_ &= ~flags.bits_;
        }

        constexpr auto reset() noexcept -> void
        {
            bits_ = 0;
        }

        [[nodiscard]] constexpr auto empty() const noexcept -> bool
        {
            return bits_ == 0;
        }

        // An empty query never matches, even when testing for all flags.
        [[nodiscard]] constexpr auto test(EnumFlags flags, FlagMatch match = FlagMatch::All) const noexcept -> bool
        {
            const auto matched = bits_ & flags.bits_;
            return matched != 0 && (match == FlagMatch::Any || matched == flags.bits_);
        }

        [[nodiscard]] constexpr auto operator==(const EnumFlags&) const noexcept -> bool = default;

    private:
        std::underlying_type_t<T> bits_{};
    };
}
