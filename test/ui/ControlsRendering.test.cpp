#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.ui;

#include "support/Effect.h"
#include "support/TestFont.h"
#include "support/WindowTestAccess.h"

namespace
{
    namespace ui = fungl::ui;
    using fungl::EventMouse;
    using fungl::Pixel;
    constexpr fungl::Size Canvas{.width = 100, .height = 60};
    const ui::View View{.size = Canvas, .mapping = fungl::ViewMapping{Canvas}};
    constexpr fungl::Bounds Button{.left = 10, .top = 10, .right = 70, .bottom = 30};
    constexpr Pixel White{.r = 255, .g = 255, .b = 255};
    constexpr Pixel Green{.g = 255};

    [[nodiscard]] auto Capture(fungl::RenderTexture& target, ui::Controls& controls, const fungl::scene::Scene& scene, const ui::View& view = View)
        -> std::expected<fungl::Image, fungl::Error>
    {
        auto report = controls.sync(view);

        if (!report)
        {
            return std::unexpected{std::move(report.error())};
        }

        if (!std::empty(report->failures))
        {
            return std::unexpected{std::move(report->failures.front().error)};
        }

        target.clear();
        target.draw(scene);
        return target.display().and_then([&] { return target.capture(); });
    }
}

#ifndef __EMSCRIPTEN__
// Texture upload counts use the private native test bridge.
GPU_TEST(ControlsRendering, SharesIdenticalScaledCaptionsAcrossColorsAndResize)
{
    constexpr float base = 32;
    constexpr float small = 16;
    constexpr float large = 24;
    const auto font = fungl::Font::create(test::FontData(), base);
    ASSERT_TRUE(font);
    auto target = fungl::RenderTexture::create(Canvas);
    ASSERT_TRUE(target);
    fungl::scene::Scene scene;
    ui::Controls controls{scene, *font};
    const auto root = controls.root();
    const auto setup = fungl::update(controls,
                                     [&](ui::Update& widgets)
                                     {
                                         widgets.setLayout(root, ui::Grid{.columns = 2});
                                         widgets.setStyle(root, {.fontSize = small});
                                         std::ignore = widgets.add(root, ui::Label{.text = "AB"});
                                         const auto green = widgets.add(root, ui::Label{.text = "AB"});
                                         widgets.setPalette(green, {.foreground = fungl::Color{.g = 1}});
                                         std::ignore = widgets.add(root, ui::Label{.text = "BA"});
                                     });
    ASSERT_TRUE(setup);
    const auto before = Capture(*target, controls, scene);
    ASSERT_TRUE(before);
    EXPECT_EQ(test::LastRenderStats(*target).textTextures, 2UZ);
    EXPECT_GT(std::ranges::count(before->pixels(), Green), 0);

    auto view = View;
    view.pixelDensity = std::nextafter(view.pixelDensity, std::numeric_limits<float>::infinity());
    const auto adjacent = Capture(*target, controls, scene, view);
    ASSERT_TRUE(adjacent);
    EXPECT_TRUE(std::ranges::equal(before->pixels(), adjacent->pixels()));
    EXPECT_EQ(test::LastRenderStats(*target).textTextures, 0UZ);

    ASSERT_TRUE(controls.setStyle(root, {.fontSize = large}));
    const auto resized = Capture(*target, controls, scene);
    ASSERT_TRUE(resized);
    EXPECT_FALSE(std::ranges::equal(before->pixels(), resized->pixels()));
    ASSERT_TRUE(controls.setStyle(root, {.fontSize = small}));
    const auto restored = Capture(*target, controls, scene);
    ASSERT_TRUE(restored);
    EXPECT_TRUE(std::ranges::equal(before->pixels(), restored->pixels()));
    EXPECT_EQ(test::LastRenderStats(*target).textTextures, 0UZ);
}
#endif

GPU_TEST(ControlsRendering, DrawsFocusOutsideTheButtonWithoutChangingItsHitArea)
{
    auto target = fungl::RenderTexture::create(Canvas);
    ASSERT_TRUE(target) << target.error().message;
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto button = controls.add(scene.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(button);
    ASSERT_TRUE(controls.arrange(*button, Button));
    const auto idle = Capture(*target, controls, scene);
    ASSERT_TRUE(idle) << idle.error().message;
    ASSERT_EQ(controls.focus(*button, View), true);
    const auto focused = Capture(*target, controls, scene);
    ASSERT_TRUE(focused) << focused.error().message;
    EXPECT_EQ(idle->getPixel(8, 16), Pixel{});
    EXPECT_EQ(focused->getPixel(8, 16), White);
    EXPECT_EQ(focused->getPixel(6, 16), Pixel{});

    const EventMouse press{.type = EventMouse::Type::ButtonPressed, .position = {.x = 8, .y = 16}, .button = EventMouse::Button::Left};
    const auto reply = controls.route(press, View);
    ASSERT_TRUE(reply);
    EXPECT_FALSE(reply->handled);
    EXPECT_FALSE(reply->controlHit);
    const auto cleared = Capture(*target, controls, scene);
    ASSERT_TRUE(cleared);
    EXPECT_TRUE(std::ranges::equal(idle->pixels(), cleared->pixels()));
}

GPU_TEST(ControlsRendering, KeepsInvisibleHitGeometryOutOfTheInheritedTextOnlyShader)
{
    auto target = fungl::RenderTexture::create(Canvas);
    ASSERT_TRUE(target) << target.error().message;
    const auto shader = test::CreateTextEffect(*target);
    ASSERT_TRUE(shader) << shader.error().message;
    constexpr std::array tint{0.0F, 1.0F, 0.0F, 1.0F};
    const auto binding = shader->bind(std::as_bytes(std::span{tint}));
    ASSERT_TRUE(binding);
    ASSERT_FALSE(binding->supports(fungl::ShaderInput::Fill));

    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    ASSERT_TRUE(scene.setShader(scene.root(), *binding));
    constexpr fungl::Bounds caption{.left = 4, .top = 1, .right = 50, .bottom = 15};
    const auto button = fungl::update(controls,
                                      [&](auto& widgets)
                                      {
                                          const auto id = widgets.add(scene.root(), ui::Button{.text = "Save"});
                                          widgets.arrange(id, Button);
                                          widgets.setPalette(id, {.foreground = fungl::Color{.r = 1, .g = 1, .b = 1}});
                                          widgets.setPainter(id, [caption](fungl::DrawList& list, const ui::PaintContext& context)
                                                             { context.drawCaption(list, caption, ui::Align::Start); });
                                          return id;
                                      });
    ASSERT_TRUE(button);
    const auto image = Capture(*target, controls, scene);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_GT(std::ranges::count(image->pixels(), Green), 0);

    fungl::Text label;
    label.text = "Save";
    label.scale = 2;
    label.position = {.x = Button.left + caption.left, .y = Button.top + caption.top};
    target->clear();
    target->draw(label, {.shader = *binding});
    ASSERT_TRUE(target->display());
    const auto reference = target->capture();
    ASSERT_TRUE(reference);
    EXPECT_TRUE(std::ranges::equal(image->pixels(), reference->pixels()));

    constexpr fungl::Point corner{.x = Button.right - 2, .y = Button.bottom - 2};
    EventMouse mouse{.type = EventMouse::Type::ButtonPressed, .position = corner, .button = EventMouse::Button::Left};
    ASSERT_TRUE(controls.route(mouse, View));
    mouse.type = EventMouse::Type::ButtonReleased;
    const auto reply = controls.route(mouse, View);
    ASSERT_TRUE(reply);
    EXPECT_TRUE(reply->activated(*button));
}

GPU_TEST(ControlsRendering, MarksBorderlessSwatchesAndPreservesTheirInkWhenDisabled)
{
    auto target = fungl::RenderTexture::create(Canvas);
    ASSERT_TRUE(target) << target.error().message;
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    ui::ChoiceGroup choices{.name = "Ink", .items = {{.name = "Green", .swatch = fungl::Color{.g = 1}}}};
    const auto swatch = controls.add(controls.root(), std::move(choices));
    ASSERT_TRUE(swatch);
    ASSERT_TRUE(controls.arrange(*swatch, {10, 10, 30, 30}));
    ASSERT_TRUE(controls.setStyle(*swatch, {.borderWidth = 0.0F}));
    const auto selected = Capture(*target, controls, scene);
    ASSERT_TRUE(selected) << selected.error().message;
    EXPECT_EQ(selected->getPixel(20, 20), Green);
    EXPECT_EQ(selected->getPixel(11, 20), Pixel{});

    ASSERT_TRUE(controls.setSelected(*swatch, std::nullopt));
    const auto cleared = Capture(*target, controls, scene);
    ASSERT_TRUE(cleared);
    EXPECT_EQ(cleared->getPixel(11, 20), Green);

    ASSERT_TRUE(controls.setEnabled(*swatch, false));
    const auto disabled = Capture(*target, controls, scene);
    ASSERT_TRUE(disabled);
    EXPECT_EQ(disabled->getPixel(20, 20), Green);
    EXPECT_NE(disabled->getPixel(10, 20), Green);
}
