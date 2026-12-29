#include "Test.h"

import std;
import fungl;

namespace
{
    using fungl::Bounds;

    constexpr Bounds Tile{.left = -4.5F, .top = -3, .right = 3.5F, .bottom = 5};

    static_assert(std::is_aggregate_v<Bounds>);
    static_assert(Bounds{}.empty());
    static_assert(Tile.contains({.x = Tile.left, .y = Tile.top}));
    static_assert(Tile.intersection(Tile) == Tile);

    auto ExpectNoIntersection(Bounds a, Bounds b) -> void
    {
        EXPECT_FALSE(a.intersects(b));
        EXPECT_FALSE(b.intersects(a));
        EXPECT_EQ(a.intersection(b), Bounds{});
        EXPECT_EQ(b.intersection(a), Bounds{});
    }
}

UNIT_TEST(Bounds, IncludesLeftAndTopButExcludesRightAndBottom)
{
    EXPECT_TRUE(Tile.contains({Tile.left, 0}));
    EXPECT_TRUE(Tile.contains({0, Tile.top}));
    EXPECT_TRUE(Tile.contains({3.25F, 4.75F}));
    EXPECT_FALSE(Tile.contains({-5, 0}));
    EXPECT_FALSE(Tile.contains({0, -4}));
    EXPECT_FALSE(Tile.contains({Tile.right, 0}));
    EXPECT_FALSE(Tile.contains({0, Tile.bottom}));
}

UNIT_TEST(Bounds, RequiresPositiveAreaForIntersection)
{
    constexpr Bounds right{.left = Tile.right, .top = Tile.top, .right = 10, .bottom = Tile.bottom};
    constexpr Bounds below{.left = Tile.left, .top = Tile.bottom, .right = Tile.right, .bottom = 10};
    constexpr Bounds corner{.left = Tile.right, .top = Tile.bottom, .right = 10, .bottom = 10};
    constexpr Bounds distant{.left = -20, .top = -10, .right = -10, .bottom = -5};

    for (const auto other : {right, below, corner, distant})
    {
        ExpectNoIntersection(Tile, other);
    }
}

UNIT_TEST(Bounds, ClipsPartialOverlapAndEnclosesSharedEdges)
{
    constexpr Bounds other{.left = 0.5F, .top = -6, .right = 8, .bottom = 2};
    constexpr Bounds overlap{.left = 0.5F, .top = Tile.top, .right = Tile.right, .bottom = 2};
    EXPECT_TRUE(Tile.intersects(other));
    EXPECT_EQ(Tile.intersection(other), overlap);
    EXPECT_EQ(other.intersection(Tile), overlap);
    EXPECT_FALSE(Tile.encloses(other));
    EXPECT_TRUE(Tile.encloses(overlap));
    EXPECT_TRUE(overlap.encloses(overlap));
    EXPECT_EQ(Tile.intersection(overlap), overlap);
}

UNIT_TEST(Bounds, EmptyReversedAndNonfiniteEdgesNeverHit)
{
    constexpr auto infinity = std::numeric_limits<float>::infinity();
    constexpr auto invalid = std::numeric_limits<float>::quiet_NaN();
    constexpr std::array empty{
        Bounds{},
        Bounds{.left = 1, .top = 1, .right = 1, .bottom = 2},
        Bounds{.left = 1, .top = 2, .right = 2, .bottom = 2},
        Bounds{.left = 2, .top = 1, .right = 1, .bottom = 2},
        Bounds{.left = 1, .top = 2, .right = 2, .bottom = 1},
        Bounds{.left = -infinity, .top = 0, .right = 2, .bottom = 2},
        Bounds{.left = 0, .top = 0, .right = 2, .bottom = infinity},
        Bounds{.left = 0, .top = invalid, .right = 2, .bottom = 2},
    };

    for (const auto area : empty)
    {
        EXPECT_TRUE(area.empty());
        EXPECT_FALSE(area.contains({1, 1}));
        EXPECT_FALSE(Tile.encloses(area));
        ExpectNoIntersection(Tile, area);
    }
}

UNIT_TEST(Bounds, AcceptsNegativeCoordinatesAndRejectsNonfinitePoints)
{
    constexpr Bounds box{.left = -20, .top = -10, .right = -10, .bottom = -5};
    EXPECT_TRUE(box.contains({-15, -7}));
    EXPECT_FALSE(box.contains({std::numeric_limits<float>::quiet_NaN(), -7}));
    EXPECT_FALSE(box.contains({-15, -std::numeric_limits<float>::infinity()}));
}
