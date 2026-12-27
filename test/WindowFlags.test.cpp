#include "Test.h"

import std;
import fungl;

namespace
{
    using fungl::WindowFlags;

    constexpr auto Both = WindowFlags::Resizable | WindowFlags::Fullscreen;

    static_assert((Both & WindowFlags::Resizable) == WindowFlags::Resizable);
    static_assert((Both & WindowFlags::Fullscreen) == WindowFlags::Fullscreen);
    static_assert((WindowFlags::Resizable & WindowFlags::Fullscreen) == WindowFlags::None);
    static_assert((Both & ~WindowFlags::Resizable) == WindowFlags::Fullscreen);
    static_assert(fungl::WindowOptions{}.flags == WindowFlags::Resizable);
}

UNIT_TEST(WindowFlags, CompoundAssignmentAddsAndRemovesFlags)
{
    auto flags = WindowFlags::None;

    flags |= WindowFlags::Resizable;
    EXPECT_EQ(flags, WindowFlags::Resizable);
    flags |= WindowFlags::Fullscreen;
    EXPECT_EQ(flags, Both);
    flags &= ~WindowFlags::Resizable;
    EXPECT_EQ(flags, WindowFlags::Fullscreen);
}
