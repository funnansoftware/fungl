#include "Test.h"

#include "../example/instrumentpanel/Dashboard.h"

namespace
{
    using fungl::Image;
    using fungl::Point;
    using fungl::Size;
    using Key = fungl::EventKeyboard::Key;

    [[nodiscard]] auto Capture(fungl::RenderTexture& target, Size size, const panel::InstrumentPanel& instruments, panel::Radar& radar)
        -> std::expected<Image, fungl::Error>
    {
        panel::DrawDashboard(target, size, 1, instruments, radar);
        return target.display().and_then([&target] { return target.capture(); });
    }

    // Only the selected symbol and its call sign are amber inside the scope.
    // Compare their solid pixels without including the underlying grid or sweep.
    [[nodiscard]] auto Selection(const Image& image, Point center, float scale) -> std::vector<Point>
    {
        constexpr float half = 90;
        constexpr int blue = 100;
        const auto radius = static_cast<std::size_t>(half * scale);
        const auto top = static_cast<std::size_t>(center.y) - radius;
        const auto left = static_cast<std::size_t>(center.x) - radius;
        const auto width = static_cast<std::size_t>(image.size().width);
        std::vector<Point> ink;

        for (const auto row : std::views::iota(0UZ, 2 * radius))
        {
            const auto line = image.pixels().subspan(((top + row) * width) + left, 2 * radius);

            for (const auto& [column, pixel] : std::views::zip(std::views::iota(0UZ), line))
            {
                if (pixel.r == std::numeric_limits<std::uint8_t>::max() && pixel.b < blue)
                {
                    ink.push_back({.x = static_cast<float>(column), .y = static_cast<float>(row)});
                }
            }
        }

        return ink;
    }

    auto ExpectZoom(Size size) -> void
    {
        // FL271 is 16 NM east and 16 NM north. Doubling the range halves
        // its offset from the center with no subpixel shift at these sizes.
        constexpr Point offset{.x = 84, .y = -84};
        constexpr auto minimumInk = 200UZ;
        SCOPED_TRACE(size.width);
        auto target = fungl::RenderTexture::create(size);
        ASSERT_TRUE(target) << target.error().message;
        const panel::PanelLayout layout{size};
        const auto center = layout.frame(panel::Portal::Radar).transform.apply(panel::PanelLayout::Center);
        panel::InstrumentPanel instruments;
        panel::Radar radar;
        const auto near = Capture(*target, size, instruments, radar);
        ASSERT_TRUE(near) << near.error().message;
        instruments.key(Key::Minus);
        const auto far = Capture(*target, size, instruments, radar);
        ASSERT_TRUE(far) << far.error().message;
        const auto reference = Selection(*near, center + offset * layout.zoom, layout.zoom);
        ASSERT_GT(std::size(reference), minimumInk);
        EXPECT_EQ(reference, Selection(*far, center + offset * (layout.zoom / 2), layout.zoom));
    }
}

GPU_TEST(InstrumentPanelRendering, ZoomMovesTheContactWithoutScalingItsMarkerOrLabel)
{
    constexpr std::array sizes{Size{.width = 1184, .height = 680}, Size{.width = 1776, .height = 1020}, Size{.width = 1200, .height = 2544}};

    for (const auto size : sizes)
    {
        ExpectZoom(size);
    }
}

GPU_TEST(InstrumentPanelRendering, ManualAttitudeMovesTheHorizonIndependentlyOfRadar)
{
    constexpr auto size = panel::PanelLayout::Wide;
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    panel::InstrumentPanel instruments;
    panel::Radar radar;
    const auto before = Capture(*target, size, instruments, radar);
    ASSERT_TRUE(before) << before.error().message;
    constexpr Point down{.x = 882, .y = 548};
    instruments.press(down, size);
    const auto after = Capture(*target, size, instruments, radar);
    ASSERT_TRUE(after) << after.error().message;
    constexpr int x = 862;
    constexpr int y = 300;
    const auto sky = before->getPixel(x, y);
    const auto ground = after->getPixel(x, y);
    ASSERT_TRUE(sky && ground);
    EXPECT_GT(sky->b, sky->r);
    EXPECT_GT(ground->r, ground->b);

    for (const int row : std::views::iota(0, size.height))
    {
        const auto start = static_cast<std::size_t>(row) * size.width;
        EXPECT_TRUE(std::ranges::equal(before->pixels().subspan(start, size.width / 2), after->pixels().subspan(start, size.width / 2)));
    }
}

GPU_TEST(InstrumentPanelRendering, FocusRaisesTheWholePortalIncludingItsFrameAndClippedContents)
{
    constexpr auto size = panel::PanelLayout::Wide;
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    panel::InstrumentPanel instruments;
    panel::Radar radar;
    const auto initial = Capture(*target, size, instruments, radar);
    ASSERT_TRUE(initial) << initial.error().message;

    constexpr Point title{.x = 100, .y = 104};
    constexpr Point drop{.x = 440, .y = 165};
    instruments.press(title, size);
    instruments.drag(drop, size);
    instruments.release();
    const auto foreground = Capture(*target, size, instruments, radar);
    ASSERT_TRUE(foreground) << foreground.error().message;

    const auto saved = panel::LayoutSettings::parse(instruments.settings().serialize());
    ASSERT_TRUE(saved) << saved.error().message;
    panel::Radar freshRadar;
    const auto restored = Capture(*target, size, panel::InstrumentPanel{*saved}, freshRadar);
    ASSERT_TRUE(restored) << restored.error().message;
    EXPECT_TRUE(std::ranges::equal(foreground->pixels(), restored->pixels()));

    instruments.key(Key::Tab);
    const auto behind = Capture(*target, size, instruments, radar);
    ASSERT_TRUE(behind) << behind.error().message;

    // The floating radar overlaps the left part of the flight display. Raising
    // the display must restore every pixel, even under the radar's title and rim.
    constexpr int left = 610;
    constexpr int top = 151;
    constexpr int bottom = 600;
    constexpr int width = 210;
    constexpr int minimumChanged = 80000;
    int changed = 0;

    for (const int y : std::views::iota(top, bottom))
    {
        const auto start = (static_cast<std::size_t>(y) * size.width) + left;
        const auto original = initial->pixels().subspan(start, width);
        const auto covered = foreground->pixels().subspan(start, width);
        EXPECT_TRUE(std::ranges::equal(original, behind->pixels().subspan(start, width))) << y;

        for (const auto& [before, after] : std::views::zip(original, covered))
        {
            changed += before != after ? 1 : 0;
        }
    }

    EXPECT_GT(changed, minimumChanged);
}
