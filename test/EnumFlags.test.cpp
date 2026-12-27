#include "Test.h"

import std;
import fungl;

namespace
{
    enum class Feature : std::uint16_t
    {
        Low = 0b0000000000000001,
        Middle = 0b0000000100000000,
        High = 0b1000000000000000
    };

    using Flags = fungl::EnumFlags<Feature>;
    using enum Feature;
    using fungl::FlagMatch;

    static_assert(sizeof(Flags) == sizeof(Feature));
    static_assert(!std::constructible_from<Flags, int>);
    static_assert(!std::constructible_from<Flags, fungl::WindowFlags>);
    static_assert(!std::invocable<decltype(&Flags::set), Flags&, fungl::WindowFlags>);
    static_assert(Flags{Low, High}.test(High));
    static_assert(Flags{Low, High}.test({Middle, High}, FlagMatch::Any));
}

UNIT_TEST(EnumFlags, SetsAndResetsOnlyTheRequestedFlags)
{
    Flags flags;
    EXPECT_TRUE(std::empty(flags));

    flags.set(Low);
    flags.set({Middle, High});
    flags.set(High);
    EXPECT_TRUE(flags.test({Low, Middle, High}));

    flags.reset(Low);
    EXPECT_EQ(flags, (Flags{Middle, High}));
    flags.reset({Low, Middle});
    EXPECT_EQ(flags, High);
}

UNIT_TEST(EnumFlags, ResetWithoutArgumentsClearsAllFlags)
{
    Flags flags{Low, High};
    flags.reset({});
    EXPECT_EQ(flags, (Flags{Low, High}));

    flags.reset();
    EXPECT_TRUE(std::empty(flags));
}

UNIT_TEST(EnumFlags, DistinguishesAllFromAny)
{
    constexpr Flags flags{Low, High};
    EXPECT_TRUE(flags.test({Low, High}));
    EXPECT_FALSE(flags.test({Low, Middle}));
    EXPECT_FALSE(flags.test({Low, Middle}, FlagMatch::All));
    EXPECT_TRUE(flags.test({Low, Middle}, FlagMatch::Any));
    EXPECT_FALSE(flags.test(Middle, FlagMatch::Any));
    EXPECT_FALSE(flags.test({}));
    EXPECT_FALSE(flags.test({}, FlagMatch::Any));
}
