#include "Test.h"

import std;
import fungl;

namespace
{
    using fungl::Transform2D;

    static_assert(std::is_aggregate_v<Transform2D>);
    constexpr auto Placement = Transform2D::translation({.x = 10, .y = 20}) * Transform2D::scaling(2, 2);
    constexpr Transform2D World{.xx = 2, .yy = 2, .tx = 16, .ty = 28};
    static_assert(Placement * Transform2D::translation({.x = 3, .y = 4}) == World);
}

UNIT_TEST(Transform2D, ComposesBothAxesIncludingShearAndTranslation)
{
    constexpr Transform2D parent{.xx = 2, .xy = -1, .yx = 3, .yy = 4, .tx = 17, .ty = 5};
    constexpr Transform2D local{.xx = 1, .xy = 2, .yx = 3, .yy = 4, .tx = 2, .ty = 3};
    constexpr Transform2D expected{.xx = -1, .xy = 0, .yx = 15, .yy = 22, .tx = 18, .ty = 23};
    EXPECT_EQ(parent * local, expected);
    EXPECT_EQ(local * Transform2D{}, local);
    EXPECT_EQ(Transform2D{} * local, local);
}

UNIT_TEST(Transform2D, PositiveDegreesRotateClockwiseInWindowCoordinates)
{
    const auto turned = Transform2D::rotation(450) * Transform2D::translation({.x = 4, .y = 3});
    EXPECT_NEAR(turned.xx, 0, 0.00001F);
    EXPECT_NEAR(turned.yy, 0, 0.00001F);
    EXPECT_FLOAT_EQ(turned.xy, -1);
    EXPECT_FLOAT_EQ(turned.yx, 1);
    EXPECT_FLOAT_EQ(turned.tx, -3);
    EXPECT_FLOAT_EQ(turned.ty, 4);
    EXPECT_EQ(Transform2D::rotation(-360), Transform2D{});
}
