#include "Test.h"

#include "../example/instrumentpanel/InstrumentPanel.h"

namespace
{
    using Key = fungl::EventKeyboard::Key;
    using Mouse = fungl::EventMouse;
    using fungl::Point;
    using fungl::Size;
    using panel::InstrumentPanel;
    using panel::Portal;

    constexpr Size Wide{.width = 1184, .height = 680};
    constexpr Size Tall{.width = 600, .height = 1272};
    constexpr Point Radar{.x = 302, .y = 368};
    constexpr Point RadarTitle{.x = 100, .y = 104};
    constexpr Point RadarGrip{.x = 570, .y = 644};
    constexpr Point Floating{.x = 440, .y = 165};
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
        Layout{.size = Tall, .radar = {.x = 300, .y = 368}, .flight = {.x = 300, .y = 960}, .scale = 1},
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

    auto ExpectSuccess(const std::expected<void, fungl::Error>& result) -> void
    {
        EXPECT_TRUE(result) << result.error().message;
    }

    auto Press(InstrumentPanel& instruments, Point point, Size size) -> void
    {
        ExpectSuccess(instruments.input(Mouse{.type = Mouse::Type::ButtonPressed, .position = point, .button = Mouse::Button::Left}, size));
    }

    auto Move(InstrumentPanel& instruments, Point point, Size size) -> void
    {
        ExpectSuccess(instruments.input(Mouse{.type = Mouse::Type::Moved, .position = point}, size));
    }

    auto Release(InstrumentPanel& instruments, Point point, Size size) -> void
    {
        ExpectSuccess(instruments.input(Mouse{.type = Mouse::Type::ButtonReleased, .position = point, .button = Mouse::Button::Left}, size));
    }

    auto Click(InstrumentPanel& instruments, Point point, Size size) -> void
    {
        Press(instruments, point, size);
        Release(instruments, point, size);
    }

    auto Scroll(InstrumentPanel& instruments, Point point, Size size, float delta) -> void
    {
        ExpectSuccess(instruments.input(Mouse{.type = Mouse::Type::WheelScrolled, .position = point, .delta = {.y = delta}}, size));
    }

    auto Drag(InstrumentPanel& instruments, Point from, Size size, Point to) -> void
    {
        Press(instruments, from, size);
        Move(instruments, to, size);
        Release(instruments, to, size);
    }

    auto ExpectCanceledDrag(Point start) -> void
    {
        SCOPED_TRACE(start.x);
        InstrumentPanel instruments;
        const auto saved = instruments.settings();
        const auto initial = instruments.layout(Wide).bounds(Portal::Radar);
        Press(instruments, start, Wide);
        Move(instruments, Floating, Wide);
        ASSERT_NE(instruments.layout(Wide).bounds(Portal::Radar), initial);
        EXPECT_EQ(instruments.settings(), saved);
        instruments.key(Key::Escape);
        Move(instruments, FlightCenter, Wide);
        Release(instruments, FlightCenter, Wide);
        EXPECT_EQ(instruments.settings(), saved);
        EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial);
        EXPECT_TRUE(instruments.automatic());
    }

    // Map a point in the original 560 x 576 frame using only its visible edges.
    [[nodiscard]] auto InFrame(fungl::Bounds frame, Point offset) -> Point
    {
        constexpr float width = 560;
        constexpr float height = 576;
        return {.x = frame.left + ((frame.right - frame.left) * offset.x / width), .y = frame.top + ((frame.bottom - frame.top) * offset.y / height)};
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
        Scroll(instruments, flight, size, 1);
        Scroll(instruments, radar + corner * scale, size, 1);
        EXPECT_EQ(instruments.range(), 40);
        Scroll(instruments, radar + insideRim * scale, size, 1);
        EXPECT_EQ(instruments.range(), 20);
        Scroll(instruments, radar, size, -1);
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
        Click(instruments, radar, size);
        Click(instruments, flight + outside * scale, size);
        EXPECT_TRUE(instruments.automatic());
        Press(instruments, flight + SteerRightUp * scale, size);
        EXPECT_FALSE(instruments.automatic());
        EXPECT_GT(instruments.flight().bank, 0);
        EXPECT_GT(instruments.flight().pitch, 0);
    }
}

UNIT_TEST(InstrumentPanel, SteeringIgnoresDragsOutsideTheDisplayAndAfterRelease)
{
    InstrumentPanel instruments;
    Press(instruments, FlightCenter, Wide);
    Move(instruments, FlightCenter - SteerRightUp, Wide);
    const auto leftDown = instruments.flight();
    EXPECT_LT(leftDown.bank, 0);
    EXPECT_LT(leftDown.pitch, 0);
    Move(instruments, Radar, Wide);
    ExpectFlight(instruments.flight(), leftDown);
    Release(instruments, Radar, Wide);
    Move(instruments, FlightCenter + SteerRightUp, Wide);
    ExpectFlight(instruments.flight(), leftDown);
}

UNIT_TEST(InstrumentPanel, EmptySpaceClearsSelectionAndPickingFollowsTheRadarRange)
{
    InstrumentPanel instruments;
    constexpr Point flight271{.x = 16, .y = -16};
    constexpr float unitsPerMile = 5.25F;
    const auto contact = Radar + flight271 * unitsPerMile;
    EXPECT_EQ(instruments.selected(), 0UZ);
    Click(instruments, Radar, Wide);
    EXPECT_FALSE(instruments.selected());
    Click(instruments, contact, Wide);
    EXPECT_EQ(instruments.selected(), 0UZ);
    instruments.key(Key::Minus);
    Click(instruments, contact, Wide);
    EXPECT_FALSE(instruments.selected());
    Press(instruments, Radar + flight271 * (unitsPerMile / 2), Wide);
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
    Click(instruments, margin + tenMiles, window);
    EXPECT_EQ(instruments.range(), 10);
    Click(instruments, margin + automatic, window);
    EXPECT_FALSE(instruments.automatic());
    Click(instruments, margin + pause, window);
    EXPECT_TRUE(instruments.paused());
    Click(instruments, margin + reset, window);
    EXPECT_FALSE(instruments.paused());
    EXPECT_TRUE(instruments.automatic());
    EXPECT_EQ(instruments.range(), 40);
}

UNIT_TEST(InstrumentPanel, FloatingRadarPicksTracksAfterTheWindowIsScaledAndCentered)
{
    constexpr Size larger{.width = 1876, .height = 1020};
    constexpr Point center{.x = 280, .y = 288};
    constexpr Point flight271{.x = 84, .y = -84};
    InstrumentPanel instruments;
    const auto initial = instruments.layout(Wide);
    Drag(instruments, RadarTitle, Wide, Floating);
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Flight), initial.bounds(Portal::Flight));
    Scroll(instruments, Radar, Wide, 1);
    EXPECT_EQ(instruments.range(), 40);

    const auto layout = instruments.layout(larger);
    const auto frame = layout.bounds(Portal::Radar);
    ASSERT_GT(frame.left, initial.bounds(Portal::Radar).left);
    Click(instruments, layout.dashboard.transform.apply(InFrame(frame, center)), larger);
    EXPECT_FALSE(instruments.selected());
    Press(instruments, layout.dashboard.transform.apply(InFrame(frame, center + flight271)), larger);
    EXPECT_EQ(instruments.selected(), 0UZ);
    EXPECT_TRUE(instruments.automatic());
}

UNIT_TEST(InstrumentPanel, ResizingKeepsTheOppositeCornerAndMovesTheRangeButtons)
{
    constexpr Point smaller{.x = 430, .y = 500};
    constexpr Point tenMiles{.x = 342, .y = 24};
    InstrumentPanel instruments;
    const auto before = instruments.layout(Wide).bounds(Portal::Radar);
    Drag(instruments, RadarGrip, Wide, smaller);
    const auto frame = instruments.layout(Wide).bounds(Portal::Radar);
    EXPECT_FLOAT_EQ(frame.left, before.left);
    EXPECT_FLOAT_EQ(frame.top, before.top);
    ASSERT_LT(frame.right, before.right);
    ASSERT_LT(frame.bottom, before.bottom);
    EXPECT_FLOAT_EQ((frame.right - frame.left) / (before.right - before.left), (frame.bottom - frame.top) / (before.bottom - before.top));
    Click(instruments, InFrame(frame, tenMiles), Wide);
    EXPECT_EQ(instruments.range(), 10);
}

UNIT_TEST(InstrumentPanel, ResizeStopsAtAMinimumBeforeTheFrameInverts)
{
    constexpr Point outside{.x = -200, .y = -200};
    InstrumentPanel instruments;
    const auto initial = instruments.layout(Wide).bounds(Portal::Radar);
    Press(instruments, RadarGrip, Wide);
    Move(instruments, {}, Wide);
    const auto minimum = instruments.layout(Wide).bounds(Portal::Radar);
    ASSERT_FALSE(minimum.empty());
    EXPECT_LT(minimum.right, initial.right);
    Move(instruments, outside, Wide);
    Release(instruments, outside, Wide);
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), minimum);
}

UNIT_TEST(InstrumentPanel, DockingInAnOccupiedSlotPreviewsBothPositionsAndSwapsTheirInput)
{
    constexpr Point right{.x = 1179, .y = 140};
    InstrumentPanel instruments;
    const auto initial = instruments.layout(Wide);
    Press(instruments, RadarTitle, Wide);
    Move(instruments, right, Wide);
    const auto preview = instruments.layout(Wide);
    EXPECT_EQ(preview.bounds(Portal::Radar), initial.bounds(Portal::Flight));
    EXPECT_EQ(preview.bounds(Portal::Flight), initial.bounds(Portal::Radar));
    Release(instruments, right, Wide);
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), preview.bounds(Portal::Radar));
    Click(instruments, Radar + SteerRightUp, Wide);
    EXPECT_FALSE(instruments.automatic());
    EXPECT_GT(instruments.flight().bank, 0);
    Scroll(instruments, FlightCenter, Wide, 1);
    EXPECT_EQ(instruments.range(), 20);
}

UNIT_TEST(InstrumentPanel, DockingAtTheBottomBecomesTheRightSlotInLandscape)
{
    constexpr Point bottom{.x = 100, .y = 1260};
    InstrumentPanel instruments;
    const auto initial = instruments.layout(Tall);
    Drag(instruments, RadarTitle, Tall, bottom);
    EXPECT_EQ(instruments.layout(Tall).bounds(Portal::Radar), initial.bounds(Portal::Flight));
    EXPECT_EQ(instruments.layout(Tall).bounds(Portal::Flight), initial.bounds(Portal::Radar));
    InstrumentPanel restored{instruments.settings()};
    Scroll(restored, FlightCenter, Wide, 1);
    EXPECT_EQ(restored.range(), 20);
}

UNIT_TEST(InstrumentPanel, FrontPortalBlocksClicksAndWheelEventsUntilTheOtherPortalIsRaised)
{
    constexpr Point outsideCircle{.x = 510, .y = 144};
    constexpr Point insideCircle{.x = 430, .y = 288};
    InstrumentPanel instruments;
    Drag(instruments, RadarTitle, Wide, Floating);
    const auto layout = instruments.layout(Wide);
    const auto frame = layout.bounds(Portal::Radar);
    const auto corner = InFrame(frame, outsideCircle);
    const auto trackArea = InFrame(frame, insideCircle);
    ASSERT_TRUE(layout.bounds(Portal::Flight).contains(corner));
    ASSERT_TRUE(layout.bounds(Portal::Flight).contains(trackArea));
    Click(instruments, corner, Wide);
    EXPECT_EQ(instruments.front(), Portal::Radar);
    EXPECT_TRUE(instruments.automatic());
    Scroll(instruments, trackArea, Wide, 1);
    ASSERT_EQ(instruments.range(), 20);
    instruments.key(Key::P);
    EXPECT_EQ(instruments.front(), Portal::Flight);
    EXPECT_EQ(InstrumentPanel{instruments.settings()}.front(), Portal::Flight);
    Scroll(instruments, trackArea, Wide, 1);
    EXPECT_EQ(instruments.range(), 20);
    Press(instruments, corner, Wide);
    EXPECT_FALSE(instruments.automatic());
}

UNIT_TEST(InstrumentPanel, OverlappingButtonsFollowTheSceneOrderBeforeTheNextDraw)
{
    // Float the radar so its scaled 80 NM button covers the flight display's Auto button.
    constexpr Point drop{.x = 772, .y = 104};
    constexpr Point eightyMiles{.x = 489, .y = 24};
    InstrumentPanel instruments;
    Drag(instruments, RadarTitle, Wide, drop);
    const auto button = InFrame(instruments.layout(Wide).bounds(Portal::Radar), eightyMiles);
    Click(instruments, button, Wide);
    EXPECT_EQ(instruments.range(), 80);
    EXPECT_TRUE(instruments.automatic());

    instruments.key(Key::P);
    Click(instruments, button, Wide);
    EXPECT_EQ(instruments.range(), 80);
    EXPECT_FALSE(instruments.automatic());
    EXPECT_EQ(instruments.front(), Portal::Flight);
}

UNIT_TEST(InstrumentPanel, EscapeRestoresThePlacementBeforeAnUnfinishedDrag)
{
    ExpectCanceledDrag(RadarTitle);
    ExpectCanceledDrag(RadarGrip);
}

UNIT_TEST(InstrumentPanel, SavedLayoutRestoresResizedPortalsAndTheirOrderWithAFreshSimulation)
{
    constexpr Point grip{.x = 548, .y = 564};
    constexpr Point smaller{.x = 730, .y = 520};
    constexpr Point overlap{.x = 690, .y = 368};
    InstrumentPanel instruments;
    instruments.advance(HalfSecond);
    instruments.key(Key::A);
    instruments.key(Key::Minus);
    instruments.key(Key::Space);
    Drag(instruments, RadarTitle, Wide, Floating);
    const auto moved = instruments.layout(Wide).bounds(Portal::Radar);
    Drag(instruments, InFrame(moved, grip), Wide, smaller);
    const auto resized = instruments.layout(Wide).bounds(Portal::Radar);
    ASSERT_LT(resized.right, moved.right);
    ASSERT_TRUE(resized.contains(overlap));
    ASSERT_TRUE(instruments.layout(Wide).bounds(Portal::Flight).contains(overlap));

    InstrumentPanel restored{instruments.settings()};
    const auto portrait = restored.layout(Tall);
    EXPECT_TRUE(portrait.workspace.encloses(portrait.bounds(Portal::Radar)));
    EXPECT_EQ(portrait.bounds(Portal::Radar), instruments.layout(Tall).bounds(Portal::Radar));
    EXPECT_EQ(restored.layout(Wide).bounds(Portal::Radar), resized);
    EXPECT_TRUE(restored.automatic());
    EXPECT_FALSE(restored.paused());
    EXPECT_EQ(restored.time(), 0);
    EXPECT_EQ(restored.range(), InstrumentPanel{}.range());

    Scroll(restored, overlap, Wide, 1);
    EXPECT_EQ(restored.range(), 20);
    EXPECT_EQ(restored.front(), Portal::Radar);

    restored.key(Key::R);
    EXPECT_EQ(restored.settings(), panel::LayoutSettings{});
}

UNIT_TEST(InstrumentPanel, HomeRestoresTheLayoutWithoutRestartingTheSimulation)
{
    InstrumentPanel instruments;
    instruments.advance(HalfSecond);
    instruments.key(Key::Space);
    instruments.key(Key::Minus);
    instruments.key(Key::Up);
    const auto flight = instruments.flight();
    const auto initial = instruments.layout(Wide);
    Drag(instruments, RadarTitle, Wide, Floating);
    ASSERT_NE(instruments.layout(Wide).bounds(Portal::Radar), initial.bounds(Portal::Radar));
    instruments.key(Key::Home);
    EXPECT_EQ(instruments.settings().placements, panel::Tiled);
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial.bounds(Portal::Radar));
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Flight), initial.bounds(Portal::Flight));
    EXPECT_TRUE(instruments.paused());
    EXPECT_FALSE(instruments.automatic());
    EXPECT_EQ(instruments.time(), HalfSecond);
    EXPECT_EQ(instruments.range(), 80);
    ExpectFlight(instruments.flight(), flight);
}

UNIT_TEST(InstrumentPanel, FloatingPortalFollowsDockOrderWhenRotated)
{
    constexpr Point closeToLeft{.x = 170, .y = 164};
    InstrumentPanel instruments;
    Drag(instruments, RadarTitle, Wide, closeToLeft);
    const auto before = instruments.layout(Wide).bounds(Portal::Radar);
    const auto portrait = instruments.layout(Tall);
    const auto radar = portrait.bounds(Portal::Radar);
    EXPECT_TRUE(portrait.workspace.encloses(radar));
    EXPECT_LT(radar.bottom, portrait.bounds(Portal::Flight).top);
    EXPECT_FLOAT_EQ(radar.right - radar.left, before.right - before.left);
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), before);
}

UNIT_TEST(InstrumentPanel, TileButtonRestoresBothSlotsWithoutResuming)
{
    constexpr Point toLeft{.x = 6, .y = 160};
    constexpr Point tile{.x = 883, .y = 32};
    constexpr Point title{.x = 734, .y = 105};
    InstrumentPanel instruments;
    instruments.key(Key::Space);
    const auto initial = instruments.layout(Wide);
    Drag(instruments, title, Wide, toLeft);
    ASSERT_EQ(instruments.layout(Wide).bounds(Portal::Flight), initial.bounds(Portal::Radar));
    Click(instruments, tile, Wide);
    EXPECT_EQ(instruments.settings().placements, panel::Tiled);
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Flight), initial.bounds(Portal::Flight));
    EXPECT_TRUE(instruments.paused());
}
