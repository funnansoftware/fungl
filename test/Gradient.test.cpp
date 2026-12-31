#include "Test.h"

import std;
import fungl;
import fungl.vector;

namespace
{
    namespace fv = fungl::vector;

    constexpr fungl::Point End{.x = 8};
    constexpr fv::GradientStop Red{.offset = 0, .color = {.r = 1}};
    constexpr fv::GradientStop Blue{.offset = 1, .color = {.b = 1}};

    auto ExpectInvalid(const fv::Gradient& gradient) -> void
    {
        fv::Path path;
        path.moveTo({}).lineTo(End).lineTo({.y = End.x}).close();
        const auto fill = fv::Fill::create(path, {.gradient = gradient});
        ASSERT_FALSE(fill);
        EXPECT_EQ(fill.error().code, fungl::ErrorCode::InvalidFill);
        EXPECT_FALSE(std::empty(fill.error().message));

        const auto stroke = fv::Stroke::create(path, {.gradient = gradient});
        ASSERT_FALSE(stroke);
        EXPECT_EQ(stroke.error().code, fungl::ErrorCode::InvalidStroke);
        EXPECT_FALSE(std::empty(stroke.error().message));
    }
}

UNIT_TEST(Gradient, DefaultsToSolidFillsAndStrokes)
{
    constexpr fv::FillStyle fill;
    constexpr fv::StrokeStyle stroke;
    EXPECT_FALSE(fill.gradient);
    EXPECT_FALSE(stroke.gradient);
}

UNIT_TEST(Gradient, OwnsArrayStopsAndAcceptsSharpTransitionsInsideTheRange)
{
    constexpr float midpoint = 0.5F;
    std::array stops{fv::GradientStop{.offset = midpoint, .color = Red.color}, fv::GradientStop{.offset = midpoint, .color = Blue.color}};
    const auto linear = fv::Gradient::linear({}, End, stops);
    const auto radial = fv::Gradient::radial({}, End.x, stops);
    stops.front().offset = -1;

    fv::Path path;
    path.moveTo({}).lineTo(End).lineTo({.y = End.x}).close();
    EXPECT_TRUE(fv::Fill::create(path, {.gradient = linear}));
    EXPECT_TRUE(fv::Stroke::create(path, {.gradient = radial}));
}

UNIT_TEST(Gradient, RequiresAtLeastTwoOrderedFiniteStopsInTheUnitInterval)
{
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr float infinity = std::numeric_limits<float>::infinity();
    ExpectInvalid(fv::Gradient::linear({}, End, {}));
    ExpectInvalid(fv::Gradient::linear({}, End, {Red}));
    ExpectInvalid(fv::Gradient::linear({}, End, {Blue, Red}));
    ExpectInvalid(fv::Gradient::linear({}, End, {{.offset = -1, .color = Red.color}, Blue}));
    ExpectInvalid(fv::Gradient::linear({}, End, {Red, {.offset = 2, .color = Blue.color}}));
    ExpectInvalid(fv::Gradient::radial({}, End.x, {Red, {.offset = nan, .color = Blue.color}}));
    ExpectInvalid(fv::Gradient::radial({}, End.x, {Red, {.offset = 1, .color = {.g = infinity}}}));
    ExpectInvalid(fv::Gradient::linear({}, End, {{.offset = 0, .color = {.a = nan}}, Blue}));
}

UNIT_TEST(Gradient, RejectsDegenerateAxesInvalidCentersAndNonpositiveOrNonfiniteRadii)
{
    constexpr float infinity = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    ExpectInvalid(fv::Gradient::linear(End, End, {Red, Blue}));
    ExpectInvalid(fv::Gradient::linear({.x = infinity}, End, {Red, Blue}));
    ExpectInvalid(fv::Gradient::linear({}, {.y = nan}, {Red, Blue}));
    ExpectInvalid(fv::Gradient::radial({.y = nan}, End.x, {Red, Blue}));

    for (const float radius : {-1.0F, 0.0F, infinity, nan})
    {
        SCOPED_TRACE(radius);
        ExpectInvalid(fv::Gradient::radial({}, radius, {Red, Blue}));
    }
}
