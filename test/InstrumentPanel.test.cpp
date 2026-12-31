#include "Test.h"

#include "../example/instrumentpanel/InstrumentPanel.h"

namespace
{
    using Key = fungl::EventKeyboard::Key;
    using fungl::Point;
    using fungl::Size;
    using panel::InstrumentPanel;

    constexpr Size Wide{.width = 1184, .height = 680};
    constexpr Point Radar{.x = 302, .y = 368};
    constexpr Point FlightCenter{.x = 882, .y = 368};
    constexpr Point SteerRightUp{.x = 80, .y = -48};
    constexpr float HalfSecond = 0.5F;

    struct Layout
    {
        Size size;
        Point radar;
        Point flight;
        float scale{1};
    };

    constexpr std::array Layouts{
        Layout{.size = Wide, .radar = Radar, .flight = FlightCenter, .scale = 1},
        Layout{.size = {.width = 592, .height = 340}, .radar = {.x = 151, .y = 184}, .flight = {.x = 441, .y = 184}, .scale = 0.5F},
        Layout{.size = {.width = 600, .height = 1272}, .radar = {.x = 300, .y = 368}, .flight = {.x = 300, .y = 960}, .scale = 1},
        // The fitted dashboard leaves 50 window units above and below both instruments.
        Layout{.size = {.width = 750, .height = 1690}, .radar = {.x = 375, .y = 510}, .flight = {.x = 375, .y = 1250}, .scale = 1.25F},
    };

    auto ExpectFlight(const panel::Flight& actual, const panel::Flight& expected) -> void
    {
        EXPECT_FLOAT_EQ(actual.pitch, expected.pitch);
        EXPECT_FLOAT_EQ(actual.bank, expected.bank);
        EXPECT_FLOAT_EQ(actual.heading, expected.heading);
        EXPECT_FLOAT_EQ(actual.speed, expected.speed);
        EXPECT_FLOAT_EQ(actual.altitude, expected.altitude);
    }
}

UNIT_TEST(InstrumentPanel, PauseFreezesTheFlightAndResetRestoresTheWholePanel)
{
    InstrumentPanel instruments;
    constexpr panel::Flight initial{.pitch = 4, .bank = 12, .heading = 72, .speed = 242, .altitude = 8240};
    EXPECT_TRUE(instruments.automatic());
    EXPECT_FALSE(instruments.paused());
    ExpectFlight(instruments.flight(), initial);
    instruments.advance(HalfSecond);
    const auto flying = instruments.flight();
    const auto elapsed = instruments.time();
    EXPECT_GT(elapsed, 0);
    EXPECT_NE(flying.pitch, initial.pitch);

    instruments.key(Key::Space);
    ASSERT_TRUE(instruments.paused());
    instruments.advance(1);
    ExpectFlight(instruments.flight(), flying);
    EXPECT_EQ(instruments.time(), elapsed);
    instruments.key(Key::Space);
    instruments.advance(HalfSecond);
    EXPECT_GT(instruments.time(), elapsed);

    instruments.key(Key::A);
    instruments.key(Key::Minus);
    instruments.key(Key::Space);
    instruments.key(Key::R);
    EXPECT_FALSE(instruments.paused());
    EXPECT_TRUE(instruments.automatic());
    EXPECT_EQ(instruments.range(), 40);
    EXPECT_EQ(instruments.time(), 0);
    ExpectFlight(instruments.flight(), initial);
}

UNIT_TEST(InstrumentPanel, ManualPitchAndBankHoldUntilAutomaticFlightResumes)
{
    InstrumentPanel instruments;
    instruments.key(Key::A);
    ASSERT_FALSE(instruments.automatic());
    const auto initial = instruments.flight();
    instruments.key(Key::Right);
    instruments.key(Key::Up);
    const auto manual = instruments.flight();
    EXPECT_GT(manual.bank, initial.bank);
    EXPECT_GT(manual.pitch, initial.pitch);
    instruments.advance(HalfSecond);
    EXPECT_EQ(instruments.flight().bank, manual.bank);
    EXPECT_EQ(instruments.flight().pitch, manual.pitch);
    instruments.key(Key::Left);
    instruments.key(Key::Down);
    EXPECT_FLOAT_EQ(instruments.flight().bank, initial.bank);
    EXPECT_FLOAT_EQ(instruments.flight().pitch, initial.pitch);
    instruments.key(Key::A);
    EXPECT_TRUE(instruments.automatic());
    instruments.advance(HalfSecond);
    EXPECT_NE(instruments.flight().pitch, initial.pitch);
}

UNIT_TEST(InstrumentPanel, RangeKeysStepBetweenTenAndEightyNauticalMiles)
{
    InstrumentPanel instruments;
    EXPECT_EQ(instruments.range(), 40);

    for (const auto expected : {20, 10, 10})
    {
        instruments.key(Key::Equals);
        EXPECT_EQ(instruments.range(), expected);
    }

    for (const auto expected : {20, 40, 80, 80})
    {
        instruments.key(Key::Minus);
        EXPECT_EQ(instruments.range(), expected);
    }
}

UNIT_TEST(InstrumentPanel, WheelZoomStopsAtTheRoundRadarRimAcrossLayouts)
{
    constexpr Point corner{.x = 160, .y = 160};
    constexpr Point insideRim{.x = 209};

    for (const auto& [size, radar, flight, scale] : Layouts)
    {
        SCOPED_TRACE(size.width);
        InstrumentPanel instruments;
        instruments.wheel(flight, size, 1);
        instruments.wheel(radar + corner * scale, size, 1);
        EXPECT_EQ(instruments.range(), 40);
        instruments.wheel(radar + insideRim * scale, size, 1);
        EXPECT_EQ(instruments.range(), 20);
        instruments.wheel(radar, size, -1);
        EXPECT_EQ(instruments.range(), 40);
    }
}

UNIT_TEST(InstrumentPanel, SteeringFollowsTheFlightDisplayAcrossLayouts)
{
    constexpr Point outside{.x = 290};

    for (const auto& [size, radar, flight, scale] : Layouts)
    {
        SCOPED_TRACE(size.width);
        InstrumentPanel instruments;
        instruments.press(radar, size);
        instruments.press(flight + outside * scale, size);
        EXPECT_TRUE(instruments.automatic());
        instruments.press(flight + SteerRightUp * scale, size);
        EXPECT_FALSE(instruments.automatic());
        EXPECT_GT(instruments.flight().bank, 0);
        EXPECT_GT(instruments.flight().pitch, 0);
    }
}

UNIT_TEST(InstrumentPanel, SteeringIgnoresDragsOutsideTheDisplayAndAfterRelease)
{
    InstrumentPanel instruments;
    instruments.press(FlightCenter, Wide);
    instruments.drag(FlightCenter - SteerRightUp, Wide);
    const auto leftDown = instruments.flight();
    EXPECT_LT(leftDown.bank, 0);
    EXPECT_LT(leftDown.pitch, 0);
    instruments.drag(Radar, Wide);
    ExpectFlight(instruments.flight(), leftDown);
    instruments.release();
    instruments.drag(FlightCenter + SteerRightUp, Wide);
    ExpectFlight(instruments.flight(), leftDown);
}

UNIT_TEST(InstrumentPanel, EmptySpaceClearsSelectionAndPickingFollowsTheRadarRange)
{
    InstrumentPanel instruments;
    constexpr Point flight271{.x = 16, .y = -16};
    constexpr float unitsPerMile = 5.25F;
    const auto contact = Radar + flight271 * unitsPerMile;
    EXPECT_EQ(instruments.selected(), 0UZ);
    instruments.press(Radar, Wide);
    EXPECT_FALSE(instruments.selected());
    instruments.press(contact, Wide);
    EXPECT_EQ(instruments.selected(), 0UZ);
    instruments.key(Key::Minus);
    instruments.press(contact, Wide);
    EXPECT_FALSE(instruments.selected());
    instruments.press(Radar + flight271 * (unitsPerMile / 2), Wide);
    EXPECT_EQ(instruments.selected(), 0UZ);
}

UNIT_TEST(InstrumentPanel, ToolbarAndRangeButtonsMoveWithTheCenteredDashboard)
{
    constexpr Size window{.width = 1484, .height = 680};
    constexpr Point margin{.x = 150};
    constexpr Point tenMiles{.x = 364, .y = 104};
    constexpr Point automatic{.x = 1084, .y = 104};
    constexpr Point pause{.x = 992, .y = 32};
    constexpr Point reset{.x = 1109, .y = 32};
    InstrumentPanel instruments;
    instruments.press(margin + tenMiles, window);
    EXPECT_EQ(instruments.range(), 10);
    instruments.press(margin + automatic, window);
    EXPECT_FALSE(instruments.automatic());
    instruments.press(margin + pause, window);
    EXPECT_TRUE(instruments.paused());
    instruments.press(margin + reset, window);
    EXPECT_FALSE(instruments.paused());
    EXPECT_TRUE(instruments.automatic());
    EXPECT_EQ(instruments.range(), 40);
}
