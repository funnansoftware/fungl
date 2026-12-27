#include "Test.h"

import std;
import fungl;

namespace
{
    using fungl::WindowFlags;

    static_assert(!std::invocable<std::bit_or<>, WindowFlags, WindowFlags>);
    static_assert(fungl::WindowOptions{}.flags == WindowFlags::Resizable);
}

UNIT_TEST(WindowFlags, ExplicitFlagsReplaceTheDefault)
{
    const fungl::WindowOptions fixed{.flags = WindowFlags::None};
    EXPECT_TRUE(std::empty(fixed.flags));

    const fungl::WindowOptions fullscreen{.flags = WindowFlags::Fullscreen};
    EXPECT_TRUE(fullscreen.flags.test(WindowFlags::Fullscreen));
    EXPECT_FALSE(fullscreen.flags.test(WindowFlags::Resizable));

    const fungl::WindowOptions both{.flags = {WindowFlags::Resizable, WindowFlags::Fullscreen}};
    EXPECT_TRUE(both.flags.test({WindowFlags::Resizable, WindowFlags::Fullscreen}));
}
