#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.ui;

namespace
{
    using fungl::Error;
    using fungl::ErrorCode;
    using fungl::EventMouse;
    using fungl::scene::NodeId;
    using fungl::scene::Scene;
    namespace ui = fungl::ui;

    template <typename Callback, typename... Owners>
    concept CanUpdate = requires(Owners&... owners, Callback callback) { fungl::update(owners..., callback); };

    using Nodes = fungl::scene::Update;
    using Widgets = ui::Update;
    static_assert(!std::copy_constructible<Nodes> && !std::move_constructible<Nodes>);
    static_assert(!std::copy_constructible<Widgets> && !std::move_constructible<Widgets>);
    static_assert(!CanUpdate<int& (*)(Nodes&), Scene>);
    static_assert(!CanUpdate<std::expected<void, int> (*)(Widgets&), ui::Controls>);
    static_assert(!CanUpdate<std::unexpected<Error> (*)(Nodes&, Widgets&), Scene, ui::Controls>);
    static_assert(!CanUpdate<void (*)(Nodes&), const Scene>);

    constexpr fungl::Rectangle Box{.size = {.width = 10, .height = 8}};
    constexpr fungl::Size Canvas{.width = 100, .height = 100};
    const ui::View View{.size = Canvas, .mapping = fungl::ViewMapping{Canvas}};

    constexpr fungl::Bounds PanelBox{.right = 80, .bottom = 90};
    constexpr fungl::Bounds ButtonBox{.left = 8, .top = 8, .right = 48, .bottom = 32};
    constexpr fungl::Point InsideButton{.x = 10, .y = 10};

    struct Drawing
    {
        NodeId group;
        NodeId box;
    };

    template <typename F>
    struct Capture
    {
        F draw;
    };

    template <typename T>
    auto ExpectError(const std::expected<T, Error>& result, ErrorCode code = ErrorCode::InvalidOperation) -> void
    {
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, code);
        EXPECT_FALSE(std::empty(result.error().message));
    }

    auto ExpectException(auto call, std::string_view message) -> void
    {
        try
        {
            std::ignore = call();
            FAIL() << "Expected the update to propagate an exception";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_EQ(error.what(), message);
        }
    }
}

UNIT_TEST(Update, ReturnsOwnedValuesAndAppliesEditsImmediately)
{
    Scene scene;

    constexpr fungl::Transform2D translation{.tx = 8};
    constexpr fungl::Rectangle resized{.size = {.width = 20, .height = 10}};
    const auto ids = fungl::update(scene,
                                   [&](auto& nodes)
                                   {
                                       const auto group = nodes.addGroup(scene.root());
                                       EXPECT_TRUE(scene.contains(group));
                                       return Drawing{group, nodes.add(group, Box)};
                                   });
    static_assert(std::same_as<decltype(ids), const std::expected<Drawing, Error>>);
    ASSERT_TRUE(ids);
    const auto result = fungl::update(scene,
                                      [&](Nodes& nodes)
                                      {
                                          nodes.setTransform(ids->group, translation);
                                          nodes.update(ids->box, resized);
                                          nodes.setCamera(ids->group, fungl::Camera{});
                                          nodes.setViewport(ids->group, fungl::Viewport{.size = Canvas});
                                          nodes.setRenderOrder(ids->group, fungl::scene::RenderOrder::Optimized);
                                          nodes.setShader(ids->box, fungl::ShaderBinding{});
                                          nodes.setBlend(ids->box, fungl::BlendMode::Alpha);
                                          EXPECT_FALSE(nodes.failed());
                                      });
    static_assert(std::same_as<decltype(result), const std::expected<void, Error>>);
    ASSERT_TRUE(result);
    EXPECT_EQ(scene.bounds(ids->box, Canvas, View.mapping), (fungl::Bounds{8, 0, 28, 10}));
}

UNIT_TEST(Update, AcceptsMoveOnlyResults)
{
    Scene scene;
    const auto owned = fungl::update(scene, [](auto&) { return std::make_unique<int>(3); });
    ASSERT_TRUE(owned);
    ASSERT_TRUE(*owned);
    EXPECT_EQ(**owned, 3);
}

UNIT_TEST(Update, ReportsTheFirstFailureWithItsCallSiteAndSkipsLaterCaptures)
{
    Scene scene;
    const auto group = scene.addGroup(scene.root());
    ASSERT_TRUE(group);
    const auto direct = scene.remove(scene.root());
    ASSERT_FALSE(direct);
    int captures{};
    const auto count = Capture{[&](fungl::DrawList&) { ++captures; }};
    std::uint_least32_t line{};
    const auto failure = fungl::update(scene,
                                       [&](auto& nodes) -> std::expected<int, Error>
                                       {
                                           nodes.setVisible(*group, false);
                                           line = std::source_location::current().line() + 1;
                                           nodes.remove(scene.root());
                                           EXPECT_TRUE(nodes.failed());
                                           EXPECT_EQ(nodes.addGroup(scene.root()), NodeId{});
                                           EXPECT_EQ(nodes.add(*group, count), NodeId{});
                                           nodes.update(*group, count);
                                           nodes.setVisible(*group, true);
                                           EXPECT_TRUE(scene.add(*group, Box));
                                           EXPECT_TRUE(fungl::update(scene, [&](auto& nested) { nested.setTransform(*group, {.tx = 3}); }));
                                           return std::unexpected{Error{.code = ErrorCode::InvalidNodeId, .message = "Later callback error"}};
                                       });
    static_assert(std::same_as<decltype(failure), const std::expected<int, Error>>);
    ASSERT_FALSE(failure);
    EXPECT_EQ(failure.error().code, direct.error().code);
    EXPECT_TRUE(failure.error().message.contains(direct.error().message));
    EXPECT_TRUE(failure.error().message.contains(std::format("{}:{}", std::source_location::current().file_name(), line)));
    EXPECT_EQ(captures, 0);
    EXPECT_EQ(scene.size(), 2U);
    const auto info = scene.node(*group);
    ASSERT_TRUE(info);
    EXPECT_FALSE(info->visible);
    EXPECT_EQ(info->localTransform.tx, 3);
}

UNIT_TEST(Update, PreservesAtomicBatchesAndPropagatesCheckedResults)
{
    Scene scene;
    const auto id = fungl::update(scene, [&](Nodes&) { return scene.addGroup(scene.root()); });
    static_assert(std::same_as<decltype(id), const std::expected<NodeId, Error>>);
    ASSERT_TRUE(id);
    const auto result = fungl::update(scene,
                                      [&](auto& nodes)
                                      {
                                          nodes.setTransform(*id, {.tx = 2});
                                          return fungl::update(scene,
                                                               [&](auto& nested)
                                                               {
                                                                   using fungl::scene::TransformEdit;
                                                                   nested.setTransforms(std::array{TransformEdit{.id = *id, .local = {.tx = 3}},
                                                                                                   TransformEdit{.id = {}, .local = {}}});
                                                               });
                                      });
    static_assert(std::same_as<decltype(result), const std::expected<void, Error>>);
    ExpectError(result, ErrorCode::InvalidNodeId);
    const auto info = scene.node(*id);
    ASSERT_TRUE(info);
    EXPECT_EQ(info->localTransform.tx, 2);
}

UNIT_TEST(Update, RevalidatesSceneTargetsAfterCaptureAndPreservesTheFirstNestedError)
{
    Scene scene;
    const auto parent = scene.addGroup(scene.root());
    ASSERT_TRUE(parent);
    const auto result = fungl::update(scene,
                                      [&](Nodes& nodes)
                                      {
                                          const auto id = nodes.add(*parent, Capture{[&](fungl::DrawList& list)
                                                                                     {
                                                                                         list.draw(Box);
                                                                                         nodes.remove(*parent);
                                                                                         nodes.remove(scene.root());
                                                                                     }});
                                          EXPECT_TRUE(nodes.failed());
                                          EXPECT_EQ(id, NodeId{});
                                      });
    // The failed root removal precedes the invalid parent detected after capture.
    ExpectError(result);
    EXPECT_TRUE(scene.empty());
}

UNIT_TEST(Update, SharesAResultAcrossBothTreesAndKeepsApplicationOwnership)
{
    Scene scene;
    ui::Controls controls{scene};
    const auto host = scene.addGroup(scene.root());
    ASSERT_TRUE(host);
    const auto branch = fungl::update(scene, controls,
                                      [&](auto& nodes, auto& widgets)
                                      {
                                          const auto panel = widgets.add(*host, ui::Panel{});
                                          widgets.arrange(panel, PanelBox);
                                          const auto artwork = nodes.add(widgets.contentNode(panel), Box);
                                          const auto button = widgets.add(panel, ui::Button{.text = "Reset"});
                                          widgets.arrange(button, ButtonBox);
                                          nodes.setTransform(*host, {.tx = 2});
                                          return std::tuple{panel, artwork, button};
                                      });
    ASSERT_TRUE(branch);
    const auto [panel, artwork, button] = *branch;
    EXPECT_TRUE(scene.contains(artwork));
    EXPECT_TRUE(controls.contains(button));
    int captures{};
    const auto failed = fungl::update(scene, controls,
                                      [&](Nodes& nodes, Widgets& widgets)
                                      {
                                          widgets.setEnabled(button, false);
                                          EXPECT_EQ(widgets.add(panel, ui::Button{}), ui::ControlId{});
                                          EXPECT_TRUE(nodes.failed());
                                          EXPECT_TRUE(widgets.failed());
                                          EXPECT_EQ(nodes.add(*host, Capture{[&](fungl::DrawList&) { ++captures; }}), NodeId{});
                                          EXPECT_EQ(widgets.contentNode(panel), NodeId{});
                                          widgets.setEnabled(button, true);
                                          return button;
                                      });
    ExpectError(failed);
    EXPECT_EQ(captures, 0);
    const auto info = controls.info(button);
    ASSERT_TRUE(info);
    EXPECT_TRUE(info->flags.test(ui::ControlFlags::Disabled));
    ASSERT_TRUE(fungl::update(controls, [&](auto& widgets) { widgets.remove(panel); }));
    EXPECT_FALSE(scene.contains(artwork));
    EXPECT_FALSE(controls.contains(button));
    EXPECT_TRUE(scene.contains(*host));
}

UNIT_TEST(Update, AcceptsIndependentOwnersAndRejectsOnlyTheForeignAttachment)
{
    Scene scene;
    Scene other;
    ui::Controls controls{other};
    const auto widget = fungl::update(scene, controls,
                                      [&](auto& nodes, auto& widgets)
                                      {
                                          nodes.setTransform(scene.root(), {.tx = 3});
                                          return widgets.add(controls.root(), ui::Toggle{.text = "Pause"});
                                      });
    ASSERT_TRUE(widget);
    const auto badHost = fungl::update(scene, controls,
                                       [&](auto& nodes, auto& widgets)
                                       {
                                           widgets.attach(*widget, scene.root());
                                           EXPECT_TRUE(nodes.failed());
                                           nodes.setTransform(scene.root(), {});
                                       });
    ExpectError(badHost, ErrorCode::InvalidNodeId);
    const auto root = scene.node(scene.root());
    ASSERT_TRUE(root);
    EXPECT_EQ(root->localTransform.tx, 3);
    EXPECT_EQ(controls.children(controls.root()), std::vector{*widget});
}

UNIT_TEST(Update, SkipsControlEditsAfterASceneFailure)
{
    Scene scene;
    Scene other;
    ui::Controls controls{other};

    const auto badNode = fungl::update(scene, controls,
                                       [&](auto& nodes, auto& widgets)
                                       {
                                           EXPECT_EQ(nodes.addGroup(other.root()), NodeId{});
                                           EXPECT_TRUE(widgets.failed());
                                           EXPECT_EQ(widgets.add(controls.root(), ui::Panel{}), ui::ControlId{});
                                       });
    ExpectError(badNode, ErrorCode::InvalidNodeId);
    EXPECT_EQ(controls.children(controls.root()), std::vector<ui::ControlId>{});
}

UNIT_TEST(Update, DefersPublicationThroughTheOutermostCallAndKeepsCancellation)
{
    Scene scene;
    ui::Controls controls{scene};
    const auto button = controls.add(controls.root(), ui::Button{.text = "Undo"});
    ASSERT_TRUE(button);
    ASSERT_TRUE(controls.arrange(*button, ButtonBox));
    EventMouse mouse{.type = EventMouse::Type::ButtonPressed, .position = InsideButton, .button = EventMouse::Button::Left};
    ASSERT_TRUE(controls.route(mouse, View));
    ASSERT_TRUE(controls.interaction().pressed);
    const auto result = fungl::update(controls,
                                      [&](auto& widgets)
                                      {
                                          widgets.setEnabled(*button, false);
                                          EXPECT_FALSE(controls.interaction().pressed);
                                          ExpectError(controls.focus(*button, View));
                                          ExpectError(controls.activate(*button, View));
                                          ExpectError(controls.route(mouse, View));
                                          ExpectError(controls.accessibility(View));
                                          EXPECT_FALSE(widgets.failed());
                                          widgets.remove({});
                                          EXPECT_TRUE(widgets.failed());
                                          EXPECT_TRUE(controls.layout(View));
                                          EXPECT_TRUE(fungl::update(controls, [&](auto& nested) { nested.setEnabled(*button, true); }));
                                          ExpectError(controls.sync(View));
                                          return controls.setText(*button, "Again");
                                      });
    ExpectError(result, ErrorCode::InvalidControlId);
    mouse.type = EventMouse::Type::ButtonReleased;
    const auto release = controls.route(mouse, View);
    ASSERT_TRUE(release);
    EXPECT_FALSE(release->action);
    const auto report = controls.sync(View);
    ASSERT_TRUE(report);
    EXPECT_TRUE(std::empty(report->failures));
    const auto info = controls.info(*button);
    ASSERT_TRUE(info);
    EXPECT_EQ(std::get<ui::Button>(info->value).text, "Again");
}

UNIT_TEST(Update, RefusesToStartAnUpdateDuringPainting)
{
    Scene scene;
    ui::Controls controls{scene};
    bool entered{};
    int paints{};
    const auto painter = [&](fungl::DrawList& list, const ui::PaintContext& context)
    {
        ++paints;
        ExpectError(fungl::update(scene, controls, [&](Nodes&, Widgets&) { entered = true; }));
        ExpectError(fungl::update(controls, [&](Widgets&) { entered = true; }));
        context.drawDefault(list);
    };
    const auto prepared = fungl::update(controls,
                                        [&](Widgets& widgets)
                                        {
                                            const auto button = widgets.add(controls.root(), ui::Button{.text = "Go"});
                                            widgets.arrange(button, ButtonBox);
                                            widgets.setPainter(button, painter);
                                        });
    ASSERT_TRUE(prepared);
    const auto report = controls.sync(View);
    ASSERT_TRUE(report);
    EXPECT_TRUE(std::empty(report->failures));
    EXPECT_FALSE(entered);
    EXPECT_EQ(paints, 1);
}

UNIT_TEST(Update, UnwindsAfterAControlCallbackThrows)
{
    Scene scene;
    ui::Controls controls{scene};
    const auto fail = [](Widgets& widgets)
    {
        widgets.remove({});
        throw std::runtime_error{"Callback failed"};
    };
    ExpectException([&] { return fungl::update(controls, fail); }, "Callback failed");
    EXPECT_TRUE(controls.sync(View));
}

UNIT_TEST(Update, AllowsRetryAfterDrawingThrows)
{
    Scene scene;
    ui::Controls controls{scene};

    bool interrupted = true;
    const auto draw = [&](fungl::DrawList& list)
    {
        list.draw(Box);

        if (interrupted)
        {
            throw std::runtime_error{"Drawing failed"};
        }
    };
    const auto capture = [&](Nodes& nodes, Widgets&) { std::ignore = nodes.add(scene.root(), Capture{draw}); };
    ExpectException([&] { return fungl::update(scene, controls, capture); }, "Drawing failed");
    EXPECT_TRUE(scene.empty());

    interrupted = false;
    ASSERT_TRUE(fungl::update(scene, controls, capture));
    EXPECT_EQ(scene.size(), 1U);
    EXPECT_TRUE(fungl::update(scene, controls, [&](auto&, auto& widgets) { return widgets.add(controls.root(), ui::Group{}); }));
    EXPECT_TRUE(controls.sync(View));
}
