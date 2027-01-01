#include "Test.h"

#include "../example/instrumentpanel/InstrumentPanel.h"

namespace
{
    using fungl::Image;
    using fungl::Point;
    using fungl::Size;
    using Key = fungl::EventKeyboard::Key;
    using Mouse = fungl::EventMouse;

    [[nodiscard]] auto Capture(fungl::RenderTexture& target, Size size, panel::InstrumentPanel& instruments) -> std::expected<Image, fungl::Error>
    {
        return instruments.draw(target, size, 1).and_then([&target] { return target.display(); }).and_then([&target] { return target.capture(); });
    }

    auto ExpectReopened(fungl::RenderTexture& target, const panel::LayoutSettings& settings, const Image& reference) -> void
    {
        const auto saved = panel::LayoutSettings::parse(settings.serialize());
        ASSERT_TRUE(saved) << saved.error().message;
        panel::InstrumentPanel fresh{*saved};
        const auto restored = Capture(target, reference.size(), fresh);
        ASSERT_TRUE(restored) << restored.error().message;
        EXPECT_TRUE(std::ranges::equal(reference.pixels(), restored->pixels()));
    }

    auto ExpectButtonFeedback(const Image& before, const Image& after, fungl::Bounds button) -> void
    {
        constexpr int minimumChanged = 100;
        const auto width = static_cast<std::size_t>(before.size().width);
        int changed = 0;

        for (const auto& [index, a, b] : std::views::zip(std::views::iota(0UZ), before.pixels(), after.pixels()))
        {
            if (a != b)
            {
                const auto row = index / width;
                const Point point{.x = static_cast<float>(index % width), .y = static_cast<float>(row)};
                ASSERT_TRUE(button.contains(point)) << point.x << ", " << point.y;
                ++changed;
            }
        }

        EXPECT_GT(changed, minimumChanged);
    }

    auto ExpectFill(const Image& frame, int x, int y, fungl::Pixel expected) -> void
    {
        // A solid interior sample can round either way when converted to RGBA8.
        constexpr int tolerance = 1;
        const auto pixel = frame.getPixel(x, y);
        ASSERT_TRUE(pixel) << pixel.error().message;
        EXPECT_NEAR(pixel->r, expected.r, tolerance);
        EXPECT_NEAR(pixel->g, expected.g, tolerance);
        EXPECT_NEAR(pixel->b, expected.b, tolerance);
        EXPECT_EQ(pixel->a, expected.a);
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
        const auto near = Capture(*target, size, instruments);
        ASSERT_TRUE(near) << near.error().message;
        instruments.key(Key::Minus);
        const auto far = Capture(*target, size, instruments);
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

GPU_TEST(InstrumentPanelRendering, SwitchingBetweenRowAndColumnMatchesAFreshSceneAtEachSize)
{
    constexpr Size landscape{.width = 1184, .height = 680};
    constexpr Size portrait{.width = 414, .height = 896};
    constexpr Size small{.width = 592, .height = 340};
    panel::InstrumentPanel instruments;

    for (const auto size : {landscape, portrait, small})
    {
        SCOPED_TRACE(size.width);
        auto target = fungl::RenderTexture::create(size);
        ASSERT_TRUE(target) << target.error().message;
        const auto frame = Capture(*target, size, instruments);
        ASSERT_TRUE(frame) << frame.error().message;
        constexpr int bright = 128;
        constexpr int minimumInk = 1000;
        EXPECT_GT(std::ranges::count_if(frame->pixels(), [](const auto& pixel) { return pixel.g > bright; }), minimumInk);
        ExpectReopened(*target, instruments.settings(), *frame);
    }
}

GPU_TEST(InstrumentPanelRendering, ResetRestoresTheInitialFrameAfterAnimationAndControlChanges)
{
    constexpr auto size = panel::PanelLayout::Wide;
    constexpr float seconds = 2.5F;
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    panel::InstrumentPanel instruments;
    const auto initial = Capture(*target, size, instruments);
    ASSERT_TRUE(initial) << initial.error().message;

    instruments.advance(seconds);
    instruments.key(Key::Minus);
    instruments.key(Key::Left);
    instruments.key(Key::Space);
    const auto changed = Capture(*target, size, instruments);
    ASSERT_TRUE(changed) << changed.error().message;
    EXPECT_FALSE(std::ranges::equal(initial->pixels(), changed->pixels()));

    instruments.key(Key::R);
    const auto reset = Capture(*target, size, instruments);
    ASSERT_TRUE(reset) << reset.error().message;
    EXPECT_TRUE(std::ranges::equal(initial->pixels(), reset->pixels()));
}

GPU_TEST(InstrumentPanelRendering, ManualAttitudeMovesTheHorizonIndependentlyOfRadar)
{
    constexpr auto size = panel::PanelLayout::Wide;
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    panel::InstrumentPanel instruments;
    const auto before = Capture(*target, size, instruments);
    ASSERT_TRUE(before) << before.error().message;
    constexpr Point down{.x = 882, .y = 548};
    ASSERT_TRUE(instruments.input(Mouse{.type = Mouse::Type::ButtonPressed, .position = down, .button = Mouse::Button::Left}, size));
    const auto after = Capture(*target, size, instruments);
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

GPU_TEST(InstrumentPanelRendering, KeyboardFocusAndPressOnlyChangeTheTargetButton)
{
    constexpr auto size = panel::PanelLayout::Wide;
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    panel::InstrumentPanel instruments;
    const auto tile = instruments.layout(size).header().tile;
    const auto idle = Capture(*target, size, instruments);
    ASSERT_TRUE(idle) << idle.error().message;
    ASSERT_TRUE(instruments.input(fungl::EventKeyboard{.key = Key::Tab}, size));
    const auto focused = Capture(*target, size, instruments);
    ASSERT_TRUE(focused) << focused.error().message;
    ExpectButtonFeedback(*idle, *focused, tile);
    ASSERT_TRUE(instruments.input(fungl::EventKeyboard{.key = Key::Enter}, size));
    const auto pressed = Capture(*target, size, instruments);
    ASSERT_TRUE(pressed) << pressed.error().message;
    ExpectButtonFeedback(*focused, *pressed, tile);
    ASSERT_TRUE(instruments.input(fungl::EventKeyboard{.key = Key::Escape}, size));
    const auto restored = Capture(*target, size, instruments);
    ASSERT_TRUE(restored) << restored.error().message;
    EXPECT_TRUE(std::ranges::equal(idle->pixels(), restored->pixels()));
}

GPU_TEST(InstrumentPanelRendering, PauseAndFlightModeKeepTheirCustomColorsAcrossModelEdits)
{
    constexpr auto size = panel::PanelLayout::Wide;
    constexpr fungl::Pixel cyan{.r = 77, .g = 219, .b = 255};
    constexpr fungl::Pixel amber{.r = 255, .g = 195, .b = 71};
    constexpr fungl::Pixel idle{.r = 23, .g = 45, .b = 60};
    // Sample inside the left edge of each button, clear of the centered caption.
    constexpr int pauseX = 946;
    constexpr int pauseY = 32;
    constexpr int modeX = 1030;
    constexpr int modeY = 104;
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    panel::InstrumentPanel instruments;
    const auto initial = Capture(*target, size, instruments);
    ASSERT_TRUE(initial) << initial.error().message;
    ExpectFill(*initial, pauseX, pauseY, idle);
    ExpectFill(*initial, modeX, modeY, cyan);

    instruments.key(Key::A);
    instruments.key(Key::Space);
    const auto changed = Capture(*target, size, instruments);
    ASSERT_TRUE(changed) << changed.error().message;
    ExpectFill(*changed, pauseX, pauseY, amber);
    ExpectFill(*changed, modeX, modeY, amber);
}

GPU_TEST(InstrumentPanelRendering, RaisingAPortalMovesItsFrameAndClippedContentsTogether)
{
    constexpr auto size = panel::PanelLayout::Wide;
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    panel::InstrumentPanel instruments;
    const auto initial = Capture(*target, size, instruments);
    ASSERT_TRUE(initial) << initial.error().message;

    constexpr Point title{.x = 100, .y = 104};
    constexpr Point drop{.x = 440, .y = 165};
    ASSERT_TRUE(instruments.input(Mouse{.type = Mouse::Type::ButtonPressed, .position = title, .button = Mouse::Button::Left}, size));
    ASSERT_TRUE(instruments.input(Mouse{.type = Mouse::Type::ButtonReleased, .position = drop, .button = Mouse::Button::Left}, size));
    const auto foreground = Capture(*target, size, instruments);
    ASSERT_TRUE(foreground) << foreground.error().message;

    ExpectReopened(*target, instruments.settings(), *foreground);

    instruments.key(Key::P);
    const auto behind = Capture(*target, size, instruments);
    ASSERT_TRUE(behind) << behind.error().message;

    instruments.key(Key::P);
    const auto raised = Capture(*target, size, instruments);
    ASSERT_TRUE(raised) << raised.error().message;
    EXPECT_TRUE(std::ranges::equal(foreground->pixels(), raised->pixels()));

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
