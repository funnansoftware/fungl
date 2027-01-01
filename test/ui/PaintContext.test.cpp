#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.ui;

#include "support/ExpectVertex.h"
#include "support/TestFont.h"

namespace
{
    namespace ui = fungl::ui;
    using State = ui::ControlState;
    constexpr fungl::Size Canvas{.width = 160, .height = 80};
    const ui::View View{.size = Canvas, .mapping = fungl::ViewMapping{Canvas}};
    constexpr float SmallFont = 12;
    constexpr float NormalFont = 16;
    constexpr float LargeFont = 24;

    auto ExpectOrigin(const fungl::DrawList& list, float left, float top) -> void
    {
        ASSERT_TRUE(list.status());
        const auto triangles = list.triangles();
        ASSERT_EQ(std::size(triangles), 2U);
        const auto& origin = triangles.front().front();
        EXPECT_EQ(origin.x, left);
        EXPECT_EQ(origin.y, top);
    }

    // Compare with the same caption drawn without a size limit.
    auto ExpectWholeCaption(fungl::DrawList& list, const ui::PaintContext& context) -> void
    {
        fungl::DrawList expected;
        auto blank = context;
        blank.text = {};
        blank.drawDefault(expected);
        fungl::Text caption;
        caption.text = context.text;
        expected.draw(caption);
        context.drawDefault(list);
        EXPECT_EQ(std::size(list.triangles()), std::size(expected.triangles())) << context.text;
    }

    auto ExpectWholeCaptions(float font, ui::Align align, const ui::View& view) -> void
    {
        fungl::scene::Scene scene;
        ui::Controls controls{scene};
        constexpr std::array captions{"Save", "Reset", "Clear"};
        int painted{};
        const auto build = [&](ui::Update& widgets)
        {
            constexpr float gap = 8;
            const auto root = controls.root();
            widgets.setLayout(root, ui::Row{.spacing = gap, .main = align, .cross = align});
            widgets.setStyle(root, {.fontSize = font});

            for (const auto* caption : captions)
            {
                const auto button = widgets.add(root, ui::Button{.text = caption});
                widgets.setPainter(button,
                                   [&](fungl::DrawList& list, const ui::PaintContext& context)
                                   {
                                       ExpectWholeCaption(list, context);
                                       ++painted;
                                   });
            }
        };
        ASSERT_TRUE(fungl::update(controls, build));
        ASSERT_TRUE(controls.sync(view));
        EXPECT_EQ(painted, std::ssize(captions));
    }
}

UNIT_TEST(PaintContext, HonorsCustomCaptionAlignmentAndInsetsOnlyTheDefaultDrawing)
{
    ui::PaintContext label{};
    label.kind = ui::PaintKind::Label;
    label.text = "A";
    constexpr float inset = 20;
    label.style.padding = inset;
    label.style.fontSize = SmallFont;
    constexpr fungl::Bounds box{.left = 10, .top = 4, .right = 30, .bottom = 20};
    constexpr std::array alignments{ui::Align::Start, ui::Align::Center, ui::Align::End};
    // Bitmap A is 5 by 7 at size 8, so it occupies 7.5 by 10.5 here.
    constexpr std::array positions{10.0F, 16.25F, 22.5F};
    constexpr float top = 6.75F;

    for (auto&& [alignment, left] : std::views::zip(alignments, positions))
    {
        fungl::DrawList list;
        label.drawCaption(list, box, alignment);
        ExpectOrigin(list, left, top);
    }

    constexpr fungl::Size padded{.width = 48, .height = 50};
    label.size = padded;
    fungl::DrawList shortBox;
    label.drawDefault(shortBox);
    EXPECT_TRUE(std::empty(shortBox.triangles()));
}

UNIT_TEST(PaintContext, ShortensUtf8AtWholeCharactersAndOmitsAnUnfittableCaption)
{
    ui::PaintContext context{};
    context.text =
        "A\xC3\xA9"
        "BCDEFG";
    constexpr fungl::Bounds fit{.right = 58, .bottom = 14};
    constexpr fungl::Bounds narrow{.right = 33, .bottom = 16};
    constexpr fungl::Bounds shortBox{.right = 60, .bottom = 13};
    fungl::DrawList shortened;
    context.drawCaption(shortened, fit, ui::Align::Center);
    ASSERT_TRUE(shortened.status());
    context.text = "A\xC3\xA9...";
    fungl::DrawList reference;
    context.drawCaption(reference, fit, ui::Align::Center);
    ASSERT_EQ(std::size(shortened.triangles()), 10U);
    ASSERT_EQ(std::size(shortened.triangles()), std::size(reference.triangles()));

    for (auto&& [actual, expected] : std::views::zip(shortened.triangles(), reference.triangles()))
    {
        for (auto&& [a, b] : std::views::zip(actual, expected))
        {
            test::ExpectVertex(a, b);
            EXPECT_EQ(a.texCoord, b.texCoord);
        }
    }

    fungl::DrawList tiny;
    context.drawCaption(tiny, narrow, ui::Align::Start);
    context.drawCaption(tiny, shortBox, ui::Align::Start);
    EXPECT_TRUE(std::empty(tiny.triangles()));
}

UNIT_TEST(PaintContext, KeepsTheCaptionStillAsTheBorderChanges)
{
    ui::PaintContext button{};
    button.kind = ui::PaintKind::Toggle;
    button.text = "Save";
    constexpr fungl::Size preferred{.width = 52, .height = 20};
    button.size = preferred;

    for (const auto state : {State::None, State::Hovered, State::Pressed, State::Checked, State::Disabled})
    {
        button.state = state;
        fungl::DrawList list;
        button.drawDefault(list);
        ASSERT_TRUE(list.status());
        constexpr auto glyphTriangles = 8UZ;
        ASSERT_GT(std::size(list.triangles()), glyphTriangles);
        const auto text = list.triangles().last(glyphTriangles);
        test::ExpectVertex(text.front().front(), {.x = 3, .y = 3, .color = button.captionColor()});
    }
}

UNIT_TEST(PaintContext, SelectsCaptionInkForTheCurrentStateAndSwatch)
{
    ui::PaintContext button{};
    button.state = {State::Checked, State::Pressed};
    EXPECT_EQ(button.captionColor(), button.palette.accentForeground);
    button.swatch = fungl::Color{};
    EXPECT_EQ(button.captionColor(), (fungl::Color{1, 1, 1}));
    button.swatch = fungl::Color{.r = 1, .g = 1, .b = 1};
    EXPECT_EQ(button.captionColor(), fungl::Color{});
    button.state.set(State::Disabled);
    EXPECT_EQ(button.captionColor(), button.palette.disabled);
}

UNIT_TEST(PaintContext, FitsFractionalPreferredMetricsBeforeRoundingTheCanvas)
{
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto button = controls.add(controls.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(button);
    ASSERT_TRUE(controls.setStyle(*button, {.fontSize = SmallFont}));
    // 23 x 7 bitmap units at 1.5x with 3 units reserved on each edge.
    ASSERT_TRUE(controls.arrange(*button, {0, 0, 40.5F, 16.5F}));
    int paints{};
    ASSERT_TRUE(controls.setPainter(*button,
                                    [&](fungl::DrawList& list, const ui::PaintContext& context)
                                    {
                                        ++paints;
                                        EXPECT_EQ(context.size, (fungl::Size{41, 17}));
                                        context.drawDefault(list);
                                        constexpr auto glyphTriangles = 8UZ;
                                        ASSERT_GT(std::size(list.triangles()), glyphTriangles);
                                        const auto& first = list.triangles().last(glyphTriangles).front().front();
                                        EXPECT_FLOAT_EQ(first.x * (40.5F / 41), 3);
                                        EXPECT_FLOAT_EQ(first.y * (16.5F / 17), 3);
                                    }));
    const auto report = controls.sync(View);
    ASSERT_TRUE(report);
    EXPECT_TRUE(std::empty(report->failures));
    EXPECT_EQ(paints, 1);
}

UNIT_TEST(PaintContext, KeepsWholeCaptionsInContentSizedButtonsDespiteRounding)
{
    // At size 13 the preferred extent is inexact. At size 16 and a display scale
    // of 1.5 the centered row puts the buttons at inexact positions.
    constexpr float oddFont = 13;
    constexpr float zoomed = 1.5F;
    constexpr int narrowest = 330;
    constexpr int widest = 350;

    for (const int width : std::views::iota(narrowest, widest))
    {
        SCOPED_TRACE(width);
        const fungl::Size window{.width = width, .height = width * 3 / 4};
        const fungl::ViewMapping mapping{window};
        ExpectWholeCaptions(oddFont, ui::Align::Start, {.size = window, .mapping = mapping});
        ExpectWholeCaptions(NormalFont, ui::Align::Center, {.size = window, .mapping = mapping, .scale = zoomed});
    }
}

UNIT_TEST(PaintContext, RetainsTheOriginalTypefaceAndOnlyPreparesTheFittedCaption)
{
    fungl::scene::Scene scene;
    auto font = fungl::Font::create(test::FontData(), LargeFont);
    ASSERT_TRUE(font);
    std::optional<fungl::Font> face{std::move(*font)};
    ui::Controls controls{scene, *face};
    face.reset();

    const auto label = controls.add(controls.root(), ui::Label{.text = std::string(8192, 'A')});
    ASSERT_TRUE(label);
    ASSERT_TRUE(controls.arrange(*label, {0, 0, 120, 64}));
    const auto style = controls.style(*label);
    ASSERT_TRUE(style);
    EXPECT_EQ(style->fontSize, LargeFont);
    int paints{};
    ASSERT_TRUE(controls.setPainter(*label,
                                    [&](fungl::DrawList& list, const ui::PaintContext& context)
                                    {
                                        context.drawDefault(list);
                                        EXPECT_FALSE(std::empty(list.triangles()));
                                        ++paints;
                                    }));
    auto view = View;

    constexpr float densityStep = 0.25F;

    for (const float size : {SmallFont, NormalFont, LargeFont})
    {
        ASSERT_TRUE(controls.setStyle(*label, {.fontSize = size}));
        view.pixelDensity += densityStep;
        const auto report = controls.sync(view);
        ASSERT_TRUE(report);
        EXPECT_TRUE(std::empty(report->failures));
    }

    EXPECT_EQ(paints, 3);
}
