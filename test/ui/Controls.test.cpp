#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.ui;

namespace
{
    namespace ui = fungl::ui;
    using fungl::Bounds;
    using fungl::Color;
    using fungl::ErrorCode;
    using Mouse = fungl::EventMouse;
    constexpr fungl::Size Size{.width = 400, .height = 200};
    constexpr Bounds Box{.left = 10, .top = 10, .right = 110, .bottom = 50};
    constexpr Mouse Press{.type = Mouse::Type::ButtonPressed, .position = {.x = 20, .y = 20}, .button = Mouse::Button::Left};
    constexpr Mouse Release{.type = Mouse::Type::ButtonReleased, .position = {.x = 20, .y = 20}, .button = Mouse::Button::Left};

    struct UiControls : testing::Test
    {
        fungl::scene::Scene scene;
        ui::Controls controls{scene};
        ui::View view{.size = Size, .mapping = fungl::ViewMapping{Size}};

        auto resize(int width) -> void
        {
            const fungl::Size resized{.width = width, .height = Size.height};
            view = {.size = resized, .mapping = fungl::ViewMapping{resized}};
            ASSERT_TRUE(controls.layout(view));
        }

        auto hit(float x, float y = 20) -> std::optional<ui::Target>
        {
            const auto reply = controls.route(Mouse{.position = {.x = x, .y = y}}, view);

            if (!reply)
            {
                ADD_FAILURE() << reply.error().message;
                return {};
            }

            return reply->controlHit ? std::optional{reply->controlHit->target} : std::nullopt;
        }
    };
}

UNIT_TEST_F(UiControls, RejectsInvalidEditsAndReleasesOnlyTheRemovedTree)
{
    const auto root = controls.root();
    EXPECT_TRUE(scene.empty());
    const auto invalid = controls.add(root, ui::Button{});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, ErrorCode::InvalidOperation);
    EXPECT_FALSE(controls.add(root, ui::ChoiceGroup{"Ink", {{.swatch = Color{}}}}));
    EXPECT_FALSE(controls.add(root, ui::ChoiceGroup{"Ink", {{"One"}}, 2}));
    EXPECT_FALSE(controls.add(root, ui::ChoiceGroup{"", {{"One"}}}));
    constexpr Color invalidInk{.r = std::numeric_limits<float>::quiet_NaN()};
    EXPECT_FALSE(controls.add(root, ui::ChoiceGroup{"Ink", {{.name = "Red", .swatch = invalidInk}}}));
    EXPECT_TRUE(scene.empty());
    fungl::scene::Scene foreign;
    const auto missing = controls.add(foreign.root(), ui::Panel{});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, ErrorCode::InvalidNodeId);
    const auto leaf = scene.add(scene.root(), fungl::Rectangle{});
    ASSERT_TRUE(leaf);
    EXPECT_FALSE(controls.add(*leaf, ui::Group{}));
    EXPECT_EQ(scene.size(), 1UZ);
    const ui::Controls other{foreign};
    const auto wrong = controls.info(other.root());
    ASSERT_FALSE(wrong);
    EXPECT_EQ(wrong.error().code, ErrorCode::InvalidControlId);

    const auto button = controls.add(root, ui::Button{.text = "Z", .name = "Undo"});
    ASSERT_TRUE(button);
    EXPECT_FALSE(controls.setChecked(*button, true));
    EXPECT_FALSE(controls.setItemLayout(*button, ui::Grid{}));
    EXPECT_FALSE(controls.setVisible({*button, 0}, false));
    ASSERT_TRUE(controls.setText(*button, ""));
    EXPECT_FALSE(controls.setName(*button, ""));
    constexpr int value = 42;
    auto capture = std::make_shared<int>(value);
    const std::weak_ptr<int> lifetime = capture;
    ASSERT_TRUE(controls.setPainter(*button, [capture, value](auto&, const auto&) { EXPECT_EQ(*capture, value); }));
    capture.reset();
    const auto snapshot = controls.info(*button);
    ASSERT_TRUE(snapshot);
    EXPECT_TRUE(snapshot->customPainter);
    ASSERT_TRUE(controls.remove(*button));
    EXPECT_TRUE(lifetime.expired());
    EXPECT_EQ(std::get<ui::Button>(snapshot->value).name, "Undo");
    const auto replacement = controls.add(root, ui::Button{.text = "Replacement"});
    ASSERT_TRUE(replacement);
    EXPECT_NE(*button, *replacement);
    EXPECT_FALSE(controls.contains(*button));
    EXPECT_FALSE(controls.remove(root));
    EXPECT_TRUE(scene.contains(*leaf));
}

UNIT_TEST_F(UiControls, KeepsContentBetweenPanelAndChildAndCleansUpSurvivingHosts)
{
    auto host = scene.addGroup(scene.root());
    auto overlay = scene.addGroup(scene.root());
    ASSERT_TRUE(host && overlay);
    const auto panel = controls.add(*host, ui::Panel{});
    ASSERT_TRUE(panel);
    const auto child = controls.add(*panel, ui::Button{.text = "+"});
    ASSERT_TRUE(child);
    ASSERT_TRUE(controls.arrange(*panel, {10, 10, 180, 100}));
    ASSERT_TRUE(controls.arrange(*child, {5, 5, 40, 40}));
    const auto content = controls.contentNode(*panel);
    ASSERT_TRUE(content);
    EXPECT_EQ(controls.contentNode(*panel), *content);
    const auto terrain = scene.add(*content, fungl::Rectangle{.size = {.width = 100, .height = 80}});
    ASSERT_TRUE(terrain);
    ASSERT_TRUE(controls.setHitTest([&](auto id, auto) { return id == *terrain; }));
    EXPECT_EQ(hit(20), ui::Target{*child});
    const auto ground = controls.route(Mouse{.position = {.x = 80, .y = 30}}, view);
    ASSERT_TRUE(ground);
    EXPECT_EQ(ground->hit.transform([](const auto& pick) { return pick.id; }), *terrain);
    EXPECT_EQ(ground->hit.transform([](const auto& pick) { return pick.local; }), (fungl::Point{70, 20}));
    EXPECT_EQ(hit(150), ui::Target{*panel});
    EXPECT_FALSE(controls.attach(*panel, *content));
    EXPECT_FALSE(controls.move(*panel, *child));
    EXPECT_FALSE(controls.move(*child, controls.root(), *child));
    ASSERT_TRUE(controls.attach(*child, *overlay));
    ASSERT_TRUE(controls.arrange(*child, Box));
    ASSERT_TRUE(controls.arrange(*panel, {}));
    EXPECT_EQ(hit(20), ui::Target{*child});
    ASSERT_TRUE(controls.setEnabled(*panel, false));
    const auto disabled = controls.activate(*child, view);
    ASSERT_TRUE(disabled);
    EXPECT_FALSE(disabled->handled);
    ASSERT_TRUE(controls.setEnabled(*panel, true));
    ASSERT_TRUE(controls.attach(*child, {}));
    ASSERT_TRUE(controls.arrange(*panel, {10, 10, 180, 100}));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(*child), (Bounds{15, 15, 50, 50}));
    ASSERT_TRUE(controls.attach(*child, *overlay));
    ASSERT_TRUE(controls.arrange(*child, Box));
    ASSERT_TRUE(controls.route(Press, view));
    ASSERT_TRUE(scene.remove(*host));
    EXPECT_FALSE(controls.contains(*child));
    const auto release = controls.route(Release, view);
    ASSERT_TRUE(release);
    EXPECT_FALSE(release->action);
    const auto remaining = scene.children(*overlay);
    ASSERT_TRUE(remaining);
    EXPECT_TRUE(std::empty(*remaining));
    const auto roots = controls.children(controls.root());
    ASSERT_TRUE(roots);
    EXPECT_TRUE(std::empty(*roots));
    const auto again = controls.add(scene.root(), ui::Label{.text = "New"});
    ASSERT_TRUE(again);
    scene.clear();
    EXPECT_FALSE(controls.contains(*again));
    EXPECT_TRUE(controls.contains(controls.root()));
    ASSERT_TRUE(controls.contentNode(controls.root()));
    EXPECT_TRUE(controls.sync(view));
}

UNIT_TEST_F(UiControls, ReportsMissingAreasAndRestoresManualPlacementAfterLayout)
{
    auto parent = controls.add(controls.root(), ui::Group{ui::Column{}});
    auto omitted = controls.add(controls.root(), ui::Label{});
    auto hidden = controls.add(controls.root(), ui::Button{.text = "Hidden"});
    ASSERT_TRUE(parent && omitted && hidden);
    auto managed = controls.add(*parent, ui::Button{.text = "Save"});
    ASSERT_TRUE(managed);
    ASSERT_TRUE(controls.setVisible(*hidden, false));
    auto report = controls.sync(view);
    ASSERT_TRUE(report);
    EXPECT_EQ(report->unplaced, (std::vector{*parent, *omitted}));
    ASSERT_TRUE(controls.arrange(*omitted, {}));
    ASSERT_TRUE(controls.arrange(*parent, Box));
    EXPECT_FALSE(controls.arrange(*managed, Box));
    ASSERT_TRUE(controls.setLayout(*parent, {}));
    ASSERT_TRUE(controls.arrange(*managed, {2, 4, 20, 30}));
    ASSERT_TRUE(controls.setLayout(*parent, ui::Row{}));
    EXPECT_FALSE(controls.setLayout(*parent, ui::Grid{.columns = 0}));
    EXPECT_FALSE(controls.setSizePolicy(*managed, {.width = ui::expand(0)}));
    EXPECT_FALSE(controls.setStyle(*managed, {.fontSize = 0.0F}));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(*managed), (Bounds{10, 10, 62, 50}));
    ASSERT_TRUE(controls.setLayout(*parent, {}));
    EXPECT_FALSE(controls.bounds(*managed));
    report = controls.sync(view);
    ASSERT_TRUE(report);
    EXPECT_TRUE(std::empty(report->unplaced));
    EXPECT_EQ(controls.bounds(*managed), (Bounds{12, 14, 30, 40}));
    EXPECT_FALSE(controls.arrange(*parent, {0, 0, std::numeric_limits<float>::infinity(), 50}));
    EXPECT_EQ(controls.bounds(*parent), Box);
}

UNIT_TEST_F(UiControls, DistributesSurplusRedistributesCapsAndShrinksWeightedMinimaFirst)
{
    const auto root = controls.root();
    ASSERT_TRUE(controls.setLayout(root, ui::Row{.padding = 12, .spacing = 8}));
    auto canvas = controls.add(root, ui::Group{});
    auto aside = controls.add(root, ui::Group{});
    ASSERT_TRUE(canvas && aside);
    ASSERT_TRUE(controls.setSizePolicy(*canvas, {.width = ui::expand(3, 160)}));
    ASSERT_TRUE(controls.setSizePolicy(*aside, {.width = ui::expand(1, 120, 320.0F)}));
    constexpr int surplus = 712;
    resize(surplus);
    EXPECT_EQ(controls.bounds(*canvas), (Bounds{12, 12, 472, 188}));
    EXPECT_EQ(controls.bounds(*aside), (Bounds{480, 12, 700, 188}));
    constexpr int capped = 1512;
    resize(capped);
    EXPECT_EQ(controls.bounds(*aside), (Bounds{1180, 12, 1500, 188}));
    ASSERT_TRUE(controls.setSizePolicy(*aside, {.width = ui::fixed(120), .height = ui::fixed(30)}));
    constexpr int compressed = 192;
    resize(compressed);
    EXPECT_EQ(controls.bounds(*canvas), (Bounds{12, 12, 52, 188}));
    EXPECT_EQ(controls.bounds(*aside), (Bounds{60, 85, 180, 115}));
    constexpr int belowFixed = 88;
    resize(belowFixed);
    EXPECT_EQ(controls.bounds(*canvas), Bounds{});
    EXPECT_EQ(controls.bounds(*aside), (Bounds{16, 85, 76, 115}));
    constexpr int belowPadding = 16;
    resize(belowPadding);
    EXPECT_EQ(controls.bounds(*aside), Bounds{});
}

UNIT_TEST_F(UiControls, ReservesCaptionSpaceAndKeepsFractionalSiblingEdges)
{
    const auto root = controls.root();
    ASSERT_TRUE(controls.setLayout(root, ui::Row{.padding = 4, .spacing = 4}));
    auto title = controls.add(root, ui::Label{.text = "Untitled drawing"});
    ASSERT_TRUE(title);
    ASSERT_TRUE(controls.setSizePolicy(*title, {.width = ui::expand()}));

    for (const auto* text : {"Undo", "Clear", "Export"})
    {
        ASSERT_TRUE(controls.add(root, ui::Button{text}));
    }

    constexpr int wide = 402;
    resize(wide);
    EXPECT_EQ(controls.bounds(*title), (Bounds{4, 4, 194, 196}));
    constexpr int narrow = 246;
    resize(narrow);
    EXPECT_EQ(controls.bounds(*title), (Bounds{4, 4, 38, 196}));
    ASSERT_TRUE(controls.setLayout(root, ui::Grid{.columns = 3}));
    resize(2);
    const auto ids = controls.children(root);
    ASSERT_TRUE(ids);
    ASSERT_EQ(std::size(*ids), 4UZ);
    const auto box = controls.bounds(*title);
    ASSERT_TRUE(box);
    const auto edge = box->right;
    EXPECT_FLOAT_EQ(edge, 2.0F / 3);
    EXPECT_EQ(hit(std::nextafter(edge, 0.0F)), std::nullopt);
    EXPECT_EQ(hit(edge), ui::Target{(*ids)[1]});
    const auto last = controls.bounds((*ids)[2]);
    ASSERT_TRUE(last);
    EXPECT_EQ(last->right, 2);
}

UNIT_TEST_F(UiControls, DefersPaintingPreservesLocalUnitsAndIncludesTheViewInRasterScale)
{
    auto host = scene.addGroup(scene.root());
    ASSERT_TRUE(host);
    auto first = controls.add(*host, ui::Button{.text = "A"});
    auto second = controls.add(*host, ui::Button{.text = "B"});
    ASSERT_TRUE(first && second);
    ASSERT_TRUE(controls.arrange(*first, {0, 0, 10.4F, 40}));
    ASSERT_TRUE(controls.arrange(*second, {10.4F, 0, 10.8F, 40}));
    ASSERT_TRUE(scene.setTransform(*host, fungl::Transform2D::scaling(1.25F, 1.25F)));
    auto child = controls.add(*first, ui::Label{.text = "Key"});
    ASSERT_TRUE(child);
    ASSERT_TRUE(controls.arrange(*child, {1, 2, 9, 30}));
    int paints{};
    float raster{};
    ASSERT_TRUE(controls.setPainter(*first,
                                    [&](auto&, const ui::PaintContext& context)
                                    {
                                        ++paints;
                                        raster = context.rasterScale;
                                        EXPECT_EQ(context.size, (fungl::Size{10, 40}));
                                    }));
    EXPECT_EQ(hit(12.99F), ui::Target{*first});
    EXPECT_EQ(hit(13), ui::Target{*second});
    EXPECT_EQ(hit(13.51F), std::nullopt);
    EXPECT_EQ(controls.focus(*first, view), true);
    ASSERT_TRUE(controls.accessibility(view));
    EXPECT_EQ(paints, 0);
    EXPECT_EQ(controls.bounds(*child), (Bounds{1, 2, 9, 30}));
    view.pixelDensity = 2;
    ASSERT_TRUE(controls.sync(view));
    EXPECT_FLOAT_EQ(raster, 2.6F);
    ASSERT_TRUE(controls.setText(*first, "A"));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(paints, 1);
    ASSERT_TRUE(controls.invalidate(*first));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(paints, 2);
    ASSERT_TRUE(scene.setTransform(*host, fungl::Transform2D::scaling(0, 1)));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(paints, 2);
    EXPECT_FALSE(hit(1));
}

UNIT_TEST_F(UiControls, CascadesRulesAndKeepsDrawingOverridesLocal)
{
    const auto panel = controls.add(controls.root(), ui::Panel{});
    ASSERT_TRUE(panel);
    auto button = controls.add(*panel, ui::Toggle{.text = "Pause"});
    ASSERT_TRUE(button);
    auto shortcut = controls.add(*button, ui::Label{.text = "P"});
    ASSERT_TRUE(shortcut);
    ASSERT_TRUE(controls.arrange(*panel, {0, 0, 200, 100}));
    ASSERT_TRUE(controls.arrange(*button, Box));
    ASSERT_TRUE(controls.arrange(*shortcut, {10, 10, 40, 30}));
    constexpr Color cyan{.r = 0, .g = 1, .b = 1};
    constexpr Color black{};
    constexpr Color mint{.r = 0.35F, .g = 0.95F, .b = 0.76F};
    ASSERT_TRUE(controls.setPalette(controls.root(), ui::PaintKind::Label, {.foreground = cyan}));
    ASSERT_TRUE(controls.setPalette(*panel, ui::PaintKind::Toggle, {.foreground = mint, .accentForeground = black}));
    ASSERT_TRUE(controls.setStyle(*panel, {.fontSize = 12.0F, .padding = 8.0F}));
    ASSERT_TRUE(controls.setStyle(*panel, ui::PaintKind::Toggle, {.borderWidth = 0.0F, .fontSize = 14.0F}));
    const auto buttonStyle = controls.style(*button);
    const auto labelStyle = controls.style(*shortcut);
    const auto colors = controls.palette(*shortcut);
    ASSERT_TRUE(buttonStyle && labelStyle && colors);
    EXPECT_EQ(buttonStyle->borderWidth, 0);
    EXPECT_EQ(labelStyle->fontSize, 14);
    EXPECT_EQ(labelStyle->padding.left, 0);
    EXPECT_EQ(colors->foreground, mint);
    Color painted;
    int paints{};
    ASSERT_TRUE(controls.setPainter(*shortcut,
                                    [&](auto&, const ui::PaintContext& context)
                                    {
                                        ++paints;
                                        painted = context.captionColor();
                                    }));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(painted, mint);
    ASSERT_TRUE(controls.setChecked(*button, true));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(painted, black);
    EXPECT_EQ(controls.palette(*shortcut), *colors);
    ASSERT_TRUE(controls.setPalette(*panel, ui::PaintKind::Toggle, {}));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(paints, 3);
    const auto info = controls.info(*panel);
    ASSERT_TRUE(info);
    EXPECT_TRUE(std::empty(info->palettesByKind));
}

UNIT_TEST_F(UiControls, ProducesOwnedAccessibilityNodesInTreeOrderWithDisabledAndCoveredTargets)
{
    auto panel = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(panel);
    ASSERT_TRUE(controls.setName(*panel, "Tools"));
    auto choices =
        controls.add(*panel, ui::ChoiceGroup{.name = "Ink",
                                             .items = {{.name = "Red", .swatch = Color{.r = 1, .g = 0, .b = 0}}, {.text = "Blue"}, {.text = "Green"}},
                                             .selected = std::nullopt});
    auto undo = controls.add(*panel, ui::Button{.text = "Z", .name = "Undo"});
    ASSERT_TRUE(choices && undo);
    ASSERT_TRUE(controls.arrange(*choices, {0, 0, 150, 40}));
    ASSERT_TRUE(controls.arrange(*undo, {170, 0, 240, 40}));
    ASSERT_TRUE(controls.setTabOrder(std::array{*undo}));
    ASSERT_TRUE(controls.setEnabled({*choices, 0}, false));
    ASSERT_TRUE(controls.setPalette({*choices, 0}, {.accent = Color{0, 0, 0, 0}}));
    ASSERT_TRUE(controls.setItem(*choices, 2, {"G", "Green"}));
    ASSERT_TRUE(controls.setVisible({*choices, 2}, false));
    ASSERT_TRUE(controls.setText({*choices, 0}, "R"));
    const auto palette = controls.palette({.id = *choices, .item = 0});
    ASSERT_TRUE(palette);
    EXPECT_EQ(palette->accent.a, 0);
    EXPECT_EQ(controls.focus({*choices, 1}, view), true);
    const auto nodes = controls.accessibility(view);
    ASSERT_TRUE(nodes);
    ASSERT_EQ(std::size(*nodes), 5UZ);
    EXPECT_EQ((*nodes)[0].name, "Tools");
    EXPECT_EQ((*nodes)[0].bounds, (Bounds{0, 0, 240, 40}));
    EXPECT_EQ((*nodes)[1].role, ui::Role::RadioGroup);
    EXPECT_EQ((*nodes)[1].parent, ui::Target{*panel});
    EXPECT_EQ((*nodes)[1].bounds, (Bounds{0, 0, 150, 40}));
    EXPECT_EQ((*nodes)[2].name, "Red");
    EXPECT_EQ((*nodes)[2].parent, ui::Target{*choices});
    EXPECT_TRUE((*nodes)[2].state.test(ui::AccessibleState::Disabled));
    EXPECT_TRUE((*nodes)[3].state.test(ui::AccessibleState::Focused));
    EXPECT_FALSE((*nodes)[3].state.test(ui::AccessibleState::Checked));
    EXPECT_EQ((*nodes)[4].name, "Undo");
    const auto cover = controls.add(controls.root(), ui::Panel{});
    ASSERT_TRUE(cover);
    ASSERT_TRUE(controls.arrange(*cover, {0, 0, 150, 40}));
    const auto visible = controls.accessibility(view);
    ASSERT_TRUE(visible);
    EXPECT_EQ(std::size(*visible), 2UZ);
    EXPECT_FALSE(controls.interaction().focused);
    ASSERT_TRUE(controls.remove(*panel));
    EXPECT_EQ((*nodes)[2].name, "Red");
    const auto remaining = controls.accessibility(view);
    ASSERT_TRUE(remaining);
    EXPECT_TRUE(std::empty(*remaining));
}

UNIT_TEST_F(UiControls, RechecksAccessibilityRequestsAfterAncestorChangesAndRemoval)
{
    const auto toolbar = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(toolbar);
    const auto tile = controls.add(*toolbar, ui::Toggle{.text = "T", .name = "Tile preview"});
    ASSERT_TRUE(tile);
    ASSERT_TRUE(controls.arrange(*tile, Box));
    const auto snapshot = controls.accessibility(view);
    ASSERT_TRUE(snapshot);
    ASSERT_EQ(std::size(*snapshot), 1UZ);
    const auto target = snapshot->front().target;
    ASSERT_EQ(controls.focus(target, view), true);
    const auto action = controls.activate(target, view);
    ASSERT_TRUE(action);
    EXPECT_EQ(action->toggled(*tile), true);

    const auto expectBlocked = [&]
    {
        EXPECT_EQ(controls.focus(target, view), false);
        const auto reply = controls.activate(target, view);
        ASSERT_TRUE(reply);
        EXPECT_FALSE(reply->handled || reply->action);
    };
    ASSERT_TRUE(controls.setText(*tile, "TILE"));
    ASSERT_TRUE(controls.setEnabled(*toolbar, false));
    expectBlocked();
    const auto disabled = controls.accessibility(view);
    ASSERT_TRUE(disabled);
    ASSERT_EQ(std::size(*disabled), 1UZ);
    const auto& node = disabled->front();
    EXPECT_EQ(node.target, target);
    EXPECT_EQ(node.name, "Tile preview");
    EXPECT_EQ(node.role, ui::Role::ToggleButton);
    EXPECT_TRUE(node.state.test(ui::AccessibleState::Disabled));
    EXPECT_TRUE(node.state.test(ui::AccessibleState::Checkable));
    EXPECT_TRUE(node.state.test(ui::AccessibleState::Checked));
    EXPECT_FALSE(node.state.test(ui::AccessibleState::Focused));

    ASSERT_TRUE(controls.setEnabled(*toolbar, true));
    ASSERT_TRUE(controls.setVisible(*toolbar, false));
    expectBlocked();
    const auto hidden = controls.accessibility(view);
    ASSERT_TRUE(hidden);
    EXPECT_TRUE(std::empty(*hidden));

    ASSERT_TRUE(controls.remove(*toolbar));
    const auto focus = controls.focus(target, view);
    const auto activate = controls.activate(target, view);
    ASSERT_FALSE(focus);
    ASSERT_FALSE(activate);
    EXPECT_EQ(focus.error().code, ErrorCode::InvalidControlId);
    EXPECT_EQ(activate.error().code, ErrorCode::InvalidControlId);
}

UNIT_TEST_F(UiControls, ExposesALabelAboveAButtonWithoutInterceptingClicksAndHidesBothBehindADialog)
{
    const auto button = controls.add(controls.root(), ui::Button{.text = "Save"});
    const auto label = controls.add(controls.root(), ui::Label{.text = "Unsaved changes"});
    ASSERT_TRUE(button && label);
    ASSERT_TRUE(controls.arrange(*button, Box));
    constexpr Bounds badge{.left = 20, .top = 20, .right = 21, .bottom = 21};
    ASSERT_TRUE(controls.arrange(*label, badge));
    const auto nodes = controls.accessibility(view);
    ASSERT_TRUE(nodes);
    ASSERT_EQ(std::size(*nodes), 2UZ);
    EXPECT_EQ((*nodes)[1].role, ui::Role::Label);
    EXPECT_EQ((*nodes)[1].bounds, badge);
    EXPECT_EQ((*nodes)[1].name, "Unsaved changes");
    EXPECT_EQ(hit(20.5F, 20.5F), ui::Target{*button});
    const auto activation = controls.activate((*nodes)[1].target, view);
    ASSERT_FALSE(activation);
    EXPECT_EQ(activation.error().code, ErrorCode::InvalidOperation);

    const auto dialog = controls.add(controls.root(), ui::Panel{});
    ASSERT_TRUE(dialog);
    ASSERT_TRUE(controls.arrange(*dialog, Box));
    const auto covered = controls.accessibility(view);
    ASSERT_TRUE(covered);
    EXPECT_TRUE(std::empty(*covered));
    EXPECT_EQ(controls.focus(*button, view), false);
    const auto delayed = controls.activate((*nodes)[0].target, view);
    ASSERT_TRUE(delayed);
    EXPECT_FALSE(delayed->handled || delayed->action);
}

UNIT_TEST_F(UiControls, DistinguishesNestedChildrenFromIndependentOverlays)
{
    const auto row = controls.add(controls.root(), ui::Toggle{.text = "Archive"});
    ASSERT_TRUE(row);
    const auto left = controls.add(*row, ui::Button{.text = "Left"});
    const auto right = controls.add(*row, ui::Button{.text = "Right"});
    ASSERT_TRUE(left && right);
    ASSERT_TRUE(controls.arrange(*row, Box));
    ASSERT_TRUE(controls.arrange(*left, {0, 0, 60, 40}));
    ASSERT_TRUE(controls.arrange(*right, {60, 0, 90, 40}));
    EXPECT_EQ(hit(60), ui::Target{*left});
    EXPECT_EQ(controls.focus(*row, view), true);
    ASSERT_TRUE(controls.arrange(*right, {60, 0, 100, 40}));
    EXPECT_EQ(controls.focus(*row, view), false);
    const auto visible = controls.accessibility(view);
    ASSERT_TRUE(visible);
    EXPECT_EQ(std::size(*visible), 2UZ);
    auto overlay = scene.addGroup(scene.root());
    ASSERT_TRUE(overlay);
    ASSERT_TRUE(controls.attach(*left, *overlay));
    ASSERT_TRUE(controls.arrange(*left, {40, 10, 80, 50}));
    EXPECT_EQ(controls.focus(*row, view), false);
    EXPECT_EQ(hit(20), ui::Target{*row});
    const auto down = controls.route(Press, view);
    ASSERT_TRUE(down);
    EXPECT_TRUE(down->handled);
    const auto up = controls.route(Release, view);
    ASSERT_TRUE(up);
    EXPECT_EQ(up->toggled(*row), true);
}

UNIT_TEST_F(UiControls, IsolatesFailedCapturesAndRetriesWithoutRevivingCanceledPresses)
{
    const auto save = controls.add(controls.root(), ui::Button{.text = "Save"});
    const auto label = controls.add(controls.root(), ui::Label{.text = "Status"});
    ASSERT_TRUE(save && label);
    ASSERT_TRUE(controls.arrange(*save, Box));
    ASSERT_TRUE(controls.arrange(*label, {120, 10, 190, 50}));
    bool fail = true;
    const ui::ControlPainter painter = [&](fungl::DrawList& list, const ui::PaintContext& context)
    {
        if (fail)
        {
            fungl::Text bad;
            bad.scale = 0;
            list.draw(bad);
            return;
        }

        context.drawDefault(list);
    };
    ASSERT_TRUE(controls.setPainter(*label, painter));
    ASSERT_TRUE(controls.route(Press, view));
    auto first = controls.sync(view);
    ASSERT_TRUE(first);
    ASSERT_EQ(std::size(first->failures), 1UZ);
    const auto& failure = first->failures.front();
    EXPECT_EQ(failure.error.code, ErrorCode::TextRenderingFailed);
    EXPECT_EQ(failure.name, "Status");
    const auto release = controls.route(Release, view);
    ASSERT_TRUE(release);
    EXPECT_TRUE(release->activated(*save));
    fail = false;
    first = controls.sync(view);
    ASSERT_TRUE(first);
    EXPECT_TRUE(std::empty(first->failures));
    ASSERT_TRUE(controls.setPainter(*save, painter));
    ASSERT_TRUE(controls.route(Press, view));
    fail = true;
    ASSERT_TRUE(controls.setText(*save, "Again"));
    first = controls.sync(view);
    ASSERT_TRUE(first);
    ASSERT_EQ(std::size(first->failures), 1UZ);
    EXPECT_FALSE(controls.interaction().pressed);
    EXPECT_EQ(controls.focus(*save, view), false);
    const auto blocked = controls.route(Press, view);
    ASSERT_TRUE(blocked);
    EXPECT_EQ(blocked->controlHit.transform([](const auto& hit) { return hit.enabled; }), false);
    fail = false;
    first = controls.sync(view);
    ASSERT_TRUE(first);
    EXPECT_TRUE(std::empty(first->failures));
    const auto canceled = controls.route(Release, view);
    ASSERT_TRUE(canceled);
    EXPECT_FALSE(canceled->action);
    const auto activation = controls.activate(*save, view);
    ASSERT_TRUE(activation);
    EXPECT_TRUE(activation->activated(*save));
}

UNIT_TEST_F(UiControls, RejectsReentrantEditsAndRecoversFromThrowingCallbacks)
{
    const auto button = controls.add(controls.root(), ui::Button{.text = "Go"});
    ASSERT_TRUE(button);
    ASSERT_TRUE(controls.arrange(*button, Box));
    ASSERT_TRUE(controls.setPainter(*button,
                                    [&](auto&, const auto&)
                                    {
                                        EXPECT_TRUE(controls.info(*button));
                                        EXPECT_FALSE(controls.remove(*button));
                                        EXPECT_FALSE(controls.layout(view));
                                        EXPECT_FALSE(fungl::update(controls, [](auto&) { FAIL() << "must not dispatch"; }));
                                        throw std::runtime_error{"paint"};
                                    }));
    auto report = controls.sync(view);
    ASSERT_TRUE(report);
    ASSERT_EQ(std::size(report->failures), 1UZ);
    EXPECT_EQ(report->failures.front().error.code, ErrorCode::InvalidOperation);
    ASSERT_TRUE(controls.setPainter(*button, {}));
    report = controls.sync(view);
    ASSERT_TRUE(report);
    EXPECT_TRUE(std::empty(report->failures));
    constexpr fungl::Size extent{.width = 100, .height = 100};
    auto cover = scene.add(scene.root(), fungl::Rectangle{.size = extent});
    ASSERT_TRUE(cover);
    ASSERT_TRUE(controls.setHitTest(
        [&](auto, auto) -> bool
        {
            EXPECT_FALSE(controls.setText(*button, "Changed"));
            throw std::runtime_error{"pick"};
        }));
    const auto reply = controls.route(Press, view);
    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().code, ErrorCode::InvalidOperation);
    ASSERT_TRUE(controls.setHitTest({}));
    const auto down = controls.route(Press, view);
    ASSERT_TRUE(down);
    EXPECT_TRUE(down->handled);
    const auto up = controls.route(Release, view);
    ASSERT_TRUE(up);
    EXPECT_TRUE(up->activated(*button));
}

UNIT_TEST_F(UiControls, RejectsAMoveThroughADetachedDescendantsContentBeforeChangingEitherTree)
{
    const auto host = scene.addGroup(scene.root());
    const auto branch = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(host && branch);
    const auto menu = controls.add(*branch, ui::Panel{});
    ASSERT_TRUE(menu);
    ASSERT_TRUE(controls.attach(*menu, *host));
    const auto content = controls.contentNode(*menu);
    ASSERT_TRUE(content);
    const auto destination = controls.add(*content, ui::Panel{});
    ASSERT_TRUE(destination);
    const auto before = scene.children(*content);
    ASSERT_TRUE(before);
    const auto moved = controls.move(*branch, *destination);
    ASSERT_FALSE(moved);
    EXPECT_EQ(moved.error().code, ErrorCode::InvalidOperation);
    EXPECT_EQ(scene.children(*content), *before);
    EXPECT_EQ(controls.children(controls.root()), (std::vector{*branch, *destination}));
    ASSERT_TRUE(controls.remove(*branch));
    EXPECT_FALSE(controls.contains(*destination));
    EXPECT_TRUE(scene.contains(*host));
}

UNIT_TEST_F(UiControls, DiscardsHitsWhenThePredicateRemovesTheHostAndRecoversAtTheNextPlacement)
{
    const auto host = scene.addGroup(scene.root());
    ASSERT_TRUE(host);
    const auto save = controls.add(*host, ui::Button{.text = "Save"});
    const auto sibling = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(save && sibling);
    ASSERT_TRUE(controls.arrange(*save, Box));
    ASSERT_TRUE(controls.arrange(*sibling, Box));
    const auto cover = scene.add(scene.root(), fungl::Rectangle{.size = Size});
    ASSERT_TRUE(cover);
    ASSERT_TRUE(controls.setHitTest(
        [&](auto id, auto)
        {
            EXPECT_EQ(id, *cover);
            EXPECT_TRUE(scene.remove(*host));
            return false;
        }));
    const auto reply = controls.route(Press, view);
    ASSERT_TRUE(reply);
    EXPECT_FALSE(reply->controlHit);
    EXPECT_FALSE(controls.contains(*save));
    EXPECT_FALSE(controls.bounds(*sibling));
    ASSERT_TRUE(controls.setHitTest({}));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(*sibling), Box);
    EXPECT_EQ(controls.children(controls.root()), std::vector{*sibling});
}

UNIT_TEST_F(UiControls, HiddenRootAlsoHidesItsFirstContentGroupAndItsReplacementAfterClear)
{
    const auto root = controls.root();
    ASSERT_TRUE(controls.setVisible(root, false));

    for (int pass = 0; pass < 2; ++pass)
    {
        const auto content = controls.contentNode(root);
        ASSERT_TRUE(content);
        ASSERT_TRUE(controls.layout(view));
        const auto hidden = scene.node(*content);
        ASSERT_TRUE(hidden);
        EXPECT_FALSE(hidden->effectivelyVisible);
        ASSERT_TRUE(controls.setVisible(root, true));
        ASSERT_TRUE(controls.layout(view));
        const auto shown = scene.node(*content);
        ASSERT_TRUE(shown);
        EXPECT_TRUE(shown->effectivelyVisible);
        ASSERT_TRUE(controls.setVisible(root, false));
        scene.clear();
    }
}

UNIT_TEST_F(UiControls, FollowsThemeChangesAcrossTransparentGroupsAndMoves)
{
    constexpr Color green{.g = 1};
    constexpr Color red{.r = 1};
    constexpr Color blue{.b = 1};
    auto button = controls.add(controls.root(), ui::Toggle{.text = "Pause"});
    auto other = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(button && other);
    ASSERT_TRUE(controls.setPalette(*button, {.foreground = green, .accentForeground = red}));
    ASSERT_TRUE(controls.setStyle(*button, {.fontSize = 20.0F}));
    ASSERT_TRUE(controls.setPalette(*other, {.foreground = blue}));
    ASSERT_TRUE(controls.setStyle(*other, {.fontSize = 12.0F}));
    ASSERT_TRUE(controls.arrange(*button, Box));
    auto path = controls.add(*button, ui::Group{});
    ASSERT_TRUE(path);
    auto parent = *path;

    constexpr int depth = 32;

    for (int i = 0; i < depth; ++i)
    {
        auto group = controls.add(parent, ui::Group{});
        ASSERT_TRUE(group);
        parent = *group;
    }

    auto label = controls.add(parent, ui::Label{.text = "P"});
    ASSERT_TRUE(label);
    ASSERT_TRUE(controls.arrange(*label, Box));
    Color ink;
    float size{};
    ASSERT_TRUE(controls.setPainter(*label,
                                    [&](auto&, const ui::PaintContext& context)
                                    {
                                        ink = context.captionColor();
                                        size = context.style.fontSize;
                                    }));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(ink, green);
    EXPECT_EQ(size, 20);
    ASSERT_TRUE(controls.setChecked(*button, true));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(ink, red);
    ASSERT_TRUE(controls.setPalette(*path, ui::PaintKind::Label, {.foreground = blue}));
    ASSERT_TRUE(controls.setStyle(*path, ui::PaintKind::Label, {.fontSize = 14.0F}));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(ink, blue);
    EXPECT_EQ(size, 14);
    ASSERT_TRUE(controls.setPalette(*path, ui::PaintKind::Label, {}));
    ASSERT_TRUE(controls.setStyle(*path, ui::PaintKind::Label, {}));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(ink, red);
    EXPECT_EQ(size, 20);
    ASSERT_TRUE(controls.move(*path, *other));
    ASSERT_TRUE(controls.remove(*button));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(ink, blue);
    EXPECT_EQ(size, 12);
}

UNIT_TEST_F(UiControls, PrunesEarlierSiblingsWhoseHostsDisappearDuringCleanup)
{
    auto host = scene.addGroup(scene.root());
    auto overlay = scene.addGroup(scene.root());
    auto surviving = scene.addGroup(scene.root());
    ASSERT_TRUE(host && overlay && surviving);
    auto anchor = controls.add(*host, ui::Group{});
    ASSERT_TRUE(anchor);
    auto floating = controls.add(*anchor, ui::Group{});
    ASSERT_TRUE(floating);
    ASSERT_TRUE(controls.attach(*floating, *overlay));
    auto content = controls.contentNode(*floating);
    ASSERT_TRUE(content);
    auto earlier = controls.add(*content, ui::Group{});
    ASSERT_TRUE(earlier);
    ASSERT_TRUE(controls.move(*earlier, controls.root(), *anchor));
    auto detached = controls.add(*earlier, ui::Button{.text = "Go"});
    ASSERT_TRUE(detached);
    ASSERT_TRUE(controls.attach(*detached, *surviving));
    ASSERT_TRUE(controls.arrange(*detached, Box));
    ASSERT_TRUE(controls.layout(view));

    ASSERT_TRUE(scene.reparent(*host, *surviving));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_TRUE(controls.contains(*detached));
    ASSERT_TRUE(scene.remove(*host));
    EXPECT_FALSE(controls.contains(*floating));
    ASSERT_TRUE(controls.add(controls.root(), ui::Group{}));
    EXPECT_FALSE(controls.contains(*floating));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_FALSE(controls.contains(*earlier));
    EXPECT_FALSE(controls.contains(*detached));
    EXPECT_EQ(scene.children(*surviving), std::vector<fungl::scene::NodeId>{});
}

UNIT_TEST_F(UiControls, RevalidatesAnEqualSizeHostReplacementDuringPainting)
{
    auto host = scene.addGroup(scene.root());
    ASSERT_TRUE(host);
    auto removed = controls.add(*host, ui::Group{});
    auto sibling = controls.add(controls.root(), ui::Button{.text = "Keep"});
    ASSERT_TRUE(removed && sibling);
    ASSERT_TRUE(controls.arrange(*sibling, Box));
    ASSERT_TRUE(controls.layout(view));
    const auto before = scene.size();
    ASSERT_TRUE(controls.setPainter(*sibling,
                                    [&](auto&, const auto&)
                                    {
                                        EXPECT_TRUE(scene.remove(*host));
                                        // Replace the host, private branch and child group using new generations.
                                        for (int i = 0; i < 3; ++i)
                                        {
                                            EXPECT_TRUE(scene.addGroup(scene.root()));
                                        }

                                        EXPECT_EQ(scene.size(), before);
                                        EXPECT_FALSE(controls.contains(*removed));
                                    }));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_FALSE(controls.bounds(*sibling));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(*sibling), Box);
    EXPECT_EQ(controls.children(controls.root()), std::vector{*sibling});
}

UNIT_TEST_F(UiControls, DoesNotReuseVerifiedMembershipAcrossTemporarySceneReplacement)
{
    auto first = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(first);
    ASSERT_TRUE(controls.layout(view));
    auto original = std::move(scene);
    EXPECT_FALSE(controls.contains(*first));
    auto temporary = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(temporary);
    EXPECT_TRUE(controls.contains(*temporary));
    scene = std::move(original);
    EXPECT_FALSE(controls.contains(*temporary));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_FALSE(controls.contains(*temporary));

    auto saved = std::move(scene);
    ASSERT_TRUE(controls.layout(view));
    scene = std::move(saved);
    EXPECT_FALSE(controls.contains(*first));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.children(controls.root()), std::vector<ui::ControlId>{});
}

UNIT_TEST_F(UiControls, RechecksAnEarlierDrawingWhenALaterPainterChangesItsHost)
{
    const auto host = scene.addGroup(scene.root());
    ASSERT_TRUE(host);
    const auto first = controls.add(*host, ui::Button{.text = "First"});
    const auto second = controls.add(controls.root(), ui::Button{.text = "Second"});
    ASSERT_TRUE(first && second);
    ASSERT_TRUE(controls.arrange(*first, Box));
    ASSERT_TRUE(controls.arrange(*second, {240, 10, 340, 50}));
    std::vector<float> scales;
    ASSERT_TRUE(controls.setPainter(*first, [&](auto&, const auto& context) { scales.push_back(context.rasterScale); }));
    ASSERT_TRUE(controls.setPainter(*second, [&](auto&, const auto&) { EXPECT_TRUE(scene.setTransform(*host, fungl::Transform2D::scaling(2, 2))); }));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(scales, std::vector{1.0F});
    ASSERT_TRUE(controls.sync(view));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(scales, (std::vector{1.0F, 2.0F}));
}

UNIT_TEST_F(UiControls, PreservesUnplacedReportsAndDeferredPaintAcrossVisibilityAndProjectionChanges)
{
    const auto host = scene.addGroup(scene.root());
    ASSERT_TRUE(host);
    const auto visible = controls.add(*host, ui::Label{.text = "Ready"});
    const auto missing = controls.add(controls.root(), ui::Button{.text = "Place me"});
    ASSERT_TRUE(visible && missing);
    ASSERT_TRUE(controls.arrange(*visible, Box));
    std::vector<float> scales;
    ASSERT_TRUE(controls.setPainter(*visible, [&](auto&, const auto& context) { scales.push_back(context.rasterScale); }));
    const auto sync = [&]
    {
        const auto result = controls.sync(view);
        ASSERT_TRUE(result);
        EXPECT_EQ(result->unplaced, std::vector{*missing});
        EXPECT_TRUE(std::empty(result->failures));
    };
    sync();
    sync();
    ASSERT_TRUE(scene.setVisible(*host, false));
    ASSERT_TRUE(controls.invalidate(*visible));
    sync();
    sync();
    EXPECT_EQ(scales, std::vector{1.0F});
    ASSERT_TRUE(scene.setVisible(*host, true));
    sync();
    ASSERT_TRUE(scene.setCamera(*host, fungl::Camera{.zoom = 2}));
    sync();
    view.pixelDensity = 2;
    sync();
    view.mapping = view.mapping.nested({.transform = fungl::Transform2D::scaling(2, 2)});
    sync();
    EXPECT_EQ(scales, (std::vector{1.0F, 1.0F, 2.0F, 4.0F, 8.0F}));
    ASSERT_TRUE(controls.arrange(*missing, {120, 10, 220, 50}));
    const auto result = controls.sync(view);
    ASSERT_TRUE(result);
    EXPECT_TRUE(std::empty(result->unplaced));
}

UNIT_TEST_F(UiControls, RefreshesProgrammaticValuesAndInteractionsWithoutAnyLayoutEdits)
{
    const auto toggle = controls.add(controls.root(), ui::Toggle{.text = "Pause"});
    ASSERT_TRUE(toggle);
    ASSERT_TRUE(controls.arrange(*toggle, Box));
    fungl::EnumFlags<ui::ControlState> state;
    int captures{};
    ASSERT_TRUE(controls.setPainter(*toggle,
                                    [&](auto&, const auto& context)
                                    {
                                        state = context.state;
                                        ++captures;
                                    }));
    using enum ui::ControlState;
    ASSERT_TRUE(controls.sync(view));
    ASSERT_TRUE(controls.setChecked(*toggle, true));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_TRUE(state.test(Checked));
    ASSERT_TRUE(controls.setChecked(*toggle, true));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(captures, 2);
    ASSERT_TRUE(controls.activate(*toggle, view));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_FALSE(state.test(Checked));
    ASSERT_TRUE(controls.focus(*toggle, view));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_TRUE(state.test(Focused));
    ASSERT_TRUE(controls.route(Press, view));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_TRUE(state.test(Pressed));
    EXPECT_TRUE(state.test(Hovered));
    controls.cancel();
    ASSERT_TRUE(controls.sync(view));
    EXPECT_FALSE(state.test(Pressed));
    EXPECT_FALSE(state.test(Focused));
}

UNIT_TEST_F(UiControls, RefreshesChoiceItemsWithoutMovingTheirBoxes)
{
    const auto group = controls.add(controls.root(), ui::ChoiceGroup{.name = "Tools", .items = {{.text = "Pen"}, {.text = "Fill"}}});
    ASSERT_TRUE(group);
    const ui::Target first{.id = *group, .item = 0};
    const ui::Target second{.id = *group, .item = 1};
    ASSERT_TRUE(controls.arrange(*group, Box));
    Color accent;
    fungl::EnumFlags<ui::ControlState> state;
    ASSERT_TRUE(controls.setPainter(*group,
                                    [&](auto&, const auto& context)
                                    {
                                        if (context.target == second)
                                        {
                                            state = context.state;
                                            accent = context.palette.accent;
                                        }
                                    }));
    using enum ui::ControlState;
    ASSERT_TRUE(controls.sync(view));
    EXPECT_FALSE(state.test(Checked));
    ASSERT_TRUE(controls.setSelected(*group, 1));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_TRUE(state.test(Checked));
    ASSERT_TRUE(controls.activate(first, view));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_FALSE(state.test(Checked));
    constexpr Color red{.r = 1};
    ASSERT_TRUE(controls.setPalette(second, {.accent = red}));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_EQ(accent, red);
    ASSERT_TRUE(controls.setEnabled(second, false));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_TRUE(state.test(Disabled));
    ASSERT_TRUE(controls.setItem(*group, 1, {.text = "Fill"}));
    ASSERT_TRUE(controls.sync(view));
    EXPECT_FALSE(state.test(Disabled));
}
