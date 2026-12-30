#include "Test.h"

import std;
import fungl;
import fungl.vector;

#include "support/AllocationFailure.h"

UNIT_TEST(StrokeAllocation, CopiesAndCapturesPreparedGeometryWithoutAllocating)
{
    fungl::vector::Path path;
    constexpr fungl::Point tip{.y = -16};
    constexpr fungl::Point wing{.x = 11, .y = 10};
    path.moveTo(tip).lineTo(wing).lineTo({.x = -wing.x, .y = wing.y}).close();
    const auto symbol = fungl::vector::Stroke::create(path);
    ASSERT_TRUE(symbol) << symbol.error().message;

    // Reserve an entry with a different shape so the first stroke capture
    // cannot reuse a draw list already sized for the path.
    fungl::RenderList list;
    const auto id = list.add(fungl::Rectangle{.size = {.width = 1, .height = 1}});
    bool updated{};
    const auto capture = [&]
    {
        auto selected = *symbol;
        selected.color = {.r = 1};
        updated = list.update(id, selected).has_value();
    };
    EXPECT_EQ(test::CountAllocations(capture), 0U);
    EXPECT_TRUE(updated);
}
