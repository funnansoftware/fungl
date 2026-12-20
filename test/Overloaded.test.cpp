#include "Test.h"

import std;
import fungl;

namespace
{
    class Overloaded : public ::testing::Test
    {
    protected:
        static constexpr auto IsClose = fungl::Overloaded{
            [](std::monostate) { return false; },
            [](fungl::EventWindow event) { return event.type == fungl::EventWindow::Type::Closed; },
        };

        std::variant<std::monostate, fungl::EventWindow> event_;
    };
}

UNIT_TEST_F(Overloaded, DispatchesToTheActiveVariantType)
{
    EXPECT_FALSE(std::visit(IsClose, event_));
    event_ = fungl::EventWindow{fungl::EventWindow::Type::Closed};
    EXPECT_TRUE(std::visit(IsClose, event_));
}
