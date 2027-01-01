#include "Test.h"

#include "../example/instrumentpanel/InstrumentPanel.h"

namespace
{
    using fungl::Point;
    using fungl::Size;
    using panel::Dock;
    using panel::InstrumentPanel;
    using panel::PanelLayout;

    auto Click(InstrumentPanel& instruments, Size size, Point point) -> void
    {
        using Mouse = fungl::EventMouse;

        for (const auto type : {Mouse::Type::ButtonPressed, Mouse::Type::ButtonReleased})
        {
            const auto result = instruments.input(Mouse{.type = type, .position = point, .button = Mouse::Button::Left}, size);
            ASSERT_TRUE(result) << result.error().message;
        }
    }

    auto ExpectFrame(fungl::Bounds slot) -> void
    {
        EXPECT_FLOAT_EQ(slot.right - slot.left, PanelLayout::FrameSize.x);
        EXPECT_FLOAT_EQ(slot.bottom - slot.top, PanelLayout::FrameSize.y);
    }

    auto ExpectToolbar(Size size) -> void
    {
        constexpr float tileGap = 10;
        constexpr float resetGap = 8;
        constexpr float inset = 21;
        const PanelLayout layout{size};
        const auto& header = layout.header();
        EXPECT_FLOAT_EQ(header.pause.left - header.tile.right, tileGap);
        EXPECT_FLOAT_EQ(header.reset.left - header.pause.right, resetGap);
        EXPECT_FLOAT_EQ(static_cast<float>(size.width) - header.reset.right, inset);

        for (const auto button : {header.tile, header.reset})
        {
            EXPECT_EQ(button.top, header.pause.top);
            EXPECT_EQ(button.bottom, header.pause.bottom);
        }
    }
}

UNIT_TEST(PanelLayout, TiledPortalsKeepTheirSizeAndGuttersInBothOrientations)
{
    constexpr float rowGap = 20;
    constexpr float columnGap = 16;
    const PanelLayout row{PanelLayout::Wide};
    const PanelLayout column{PanelLayout::Tall};
    const auto left = row.slot(Dock::First);
    const auto right = row.slot(Dock::Second);
    const auto top = column.slot(Dock::First);
    const auto bottom = column.slot(Dock::Second);

    for (const auto slot : {left, right, top, bottom})
    {
        ExpectFrame(slot);
    }

    EXPECT_EQ((Point{.x = right.left - left.right, .y = right.top - left.top}), (Point{.x = rowGap}));
    EXPECT_EQ(left.left, static_cast<float>(row.design.width) - right.right);
    EXPECT_EQ((Point{.x = bottom.left - top.left, .y = bottom.top - top.bottom}), (Point{.y = columnGap}));
    EXPECT_EQ(top.left, static_cast<float>(column.design.width) - top.right);
    EXPECT_EQ(left.top, top.top);
}

UNIT_TEST(PanelLayout, HeaderButtonsStayAlignedAtTheRightEdgeInBothDesigns)
{
    ExpectToolbar(PanelLayout::Wide);
    ExpectToolbar(PanelLayout::Tall);
}

UNIT_TEST(PanelLayout, ResizeMovesButtonHitsAndKeepsTheGapsClearBeforeRedraw)
{
    constexpr Size landscape{.width = 296, .height = 170};
    constexpr Size portrait{.width = 300, .height = 636};
    // The same window point falls on Pause at quarter scale and Reset at half scale.
    constexpr Point shared{.x = 248, .y = 10};
    constexpr Point beforePause{.x = 174, .y = 16};
    constexpr Point tenMiles{.x = 181, .y = 52};
    constexpr Point afterTenMiles{.x = 193, .y = 52};
    InstrumentPanel instruments;
    Click(instruments, landscape, shared);
    ASSERT_TRUE(instruments.paused());

    Click(instruments, portrait, beforePause);
    EXPECT_TRUE(instruments.paused());
    Click(instruments, portrait, afterTenMiles);
    EXPECT_EQ(instruments.range(), 40);
    Click(instruments, portrait, tenMiles);
    ASSERT_EQ(instruments.range(), 10);

    Click(instruments, portrait, shared);
    EXPECT_FALSE(instruments.paused());
    EXPECT_EQ(instruments.range(), 40);
}
