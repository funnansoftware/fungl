#include "Test.h"

#include "../example/instrumentpanel/LayoutSettings.h"

namespace
{
    using panel::Dock;
    using panel::LayoutSettings;
    using panel::Placement;
    using panel::Portal;
}

UNIT_TEST(LayoutSettings, ReadsVersionOneAndRoundTripsWithoutRounding)
{
    constexpr std::string_view text = "instrumentpanel 1\nradar second\nflight first\nfront radar\n";
    const auto swapped = LayoutSettings::parse(text);
    ASSERT_TRUE(swapped) << swapped.error().message;
    EXPECT_EQ(swapped->placements.front().dock, Dock::Second);
    EXPECT_EQ(swapped->placements.back().dock, Dock::First);
    EXPECT_EQ(swapped->front, Portal::Radar);
    EXPECT_EQ(swapped->serialize(), text);

    constexpr Placement corner{.fraction = {.x = 0, .y = 1}, .scale = Placement::MinimumScale};
    constexpr Placement middle{.fraction = {.x = 0.56789123F, .y = 0.000001F}, .scale = 0.89456123F};
    constexpr LayoutSettings floating{.placements = {corner, middle}};
    const auto restored = LayoutSettings::parse(floating.serialize());
    ASSERT_TRUE(restored) << restored.error().message;
    EXPECT_EQ(*restored, floating);
}

UNIT_TEST(LayoutSettings, RejectsIncompleteUnsupportedAndConflictingLayouts)
{
    for (const auto* text : {"", "instrumentpanel 1 radar first flight second front", "instrumentpanel 2 radar first flight second front radar",
                             "instrumentpanel 1 radar first flight first front radar", "instrumentpanel 1 radar first radar second front radar",
                             "instrumentpanel 1 radar first flight unknown front radar", "instrumentpanel 1 radar first flight second front unknown",
                             "instrumentpanel 1 radar first flight second front flight extra"})
    {
        SCOPED_TRACE(text);
        const auto result = LayoutSettings::parse(text);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidOperation);
    }
}

UNIT_TEST(LayoutSettings, RejectsInvalidFractionsAndSizesBeforeConstructingAFrame)
{
    for (const auto* values : {"-0.1 0 1", "1.01 0 1", "0 nan 1", "0 inf 1", "0 2 1", "0 0 0.59", "0 0 1.1", "0 0 1e999", "0 0 1x", "0 0"})
    {
        SCOPED_TRACE(values);
        EXPECT_FALSE(LayoutSettings::parse(std::format("instrumentpanel 1 radar first flight free {} front flight", values)));
    }
}
