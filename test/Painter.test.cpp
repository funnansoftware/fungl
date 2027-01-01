#include "Test.h"

#include "../example/pixelpainter/Artwork.h"
#include "../example/pixelpainter/Colors.h"
#include "../example/pixelpainter/Painter.h"
#include "../example/pixelpainter/Toolbar.h"

namespace
{
    namespace ui = fungl::ui;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using Keyboard = fungl::EventKeyboard;
    using Key = Keyboard::Key;

    constexpr fungl::Size WindowSize{.width = 960, .height = 640};
    constexpr fungl::Size Compact{.width = 260, .height = 180};
    constexpr fungl::Size Portrait{.width = 390, .height = 844};
    constexpr fungl::Size Canvas{.width = CanvasSide, .height = CanvasSide};
    constexpr fungl::Pixel Transparent{.a = 0};
    constexpr Layout CanvasOnly{.unit = 1, .canvas = {.size = {.width = 64, .height = 64}}};

    struct PainterInput : testing::Test
    {
        fungl::scene::Scene scene;
        ui::Controls controls{scene};
        ui::View view{.size = WindowSize, .mapping = fungl::ViewMapping{WindowSize}};
        std::unique_ptr<Painter> model;
        std::unique_ptr<Toolbar> toolbar;

#ifndef FUNGL_NODE_TESTS
        [[nodiscard]] auto capture(fungl::RenderTexture& target) -> std::expected<fungl::Image, fungl::Error>
        {
            const auto frame = controls.sync(view);

            if (!frame)
            {
                return std::unexpected{frame.error()};
            }

            EXPECT_TRUE(std::empty(frame->failures));
            EXPECT_TRUE(std::empty(frame->unplaced));
            target.clear(paint::Background);
            target.draw(scene);
            return target.display().and_then([&] { return target.capture(); });
        }
#endif

    protected:
        auto SetUp() -> void override
        {
            auto image = fungl::Image::create(Canvas, Transparent);
            ASSERT_TRUE(image) << image.error().message;
            model = std::make_unique<Painter>(std::move(*image));
            auto created = Toolbar::create(controls, *model);
            ASSERT_TRUE(created) << created.error().message;
            toolbar = std::make_unique<Toolbar>(std::move(*created));
            resize(WindowSize);
        }

        auto resize(fungl::Size size) -> void
        {
            view = {.size = size, .mapping = fungl::ViewMapping{size}};
            const auto placed = toolbar->arrange(controls, *model, view);
            ASSERT_TRUE(placed) << placed.error().message;
        }

        auto route(const fungl::Event& event) -> ui::Reply
        {
            auto reply = toolbar->route(controls, *model, event, view);
            EXPECT_TRUE(reply) << reply.error().message;
            return std::move(reply).value_or(ui::Reply{});
        }

        auto click(ui::Target target) -> ui::Reply
        {
            const auto bounds = controls.bounds(target);

            if (!bounds)
            {
                ADD_FAILURE() << bounds.error().message;
                return {};
            }

            const fungl::Point point{.x = bounds->left, .y = bounds->top};
            const auto press = route(Mouse{.type = Mouse::Type::ButtonPressed, .position = point, .button = Mouse::Button::Left});
            EXPECT_TRUE(press.handled);
            EXPECT_FALSE(press.action);
            return route(Mouse{.type = Mouse::Type::ButtonReleased, .position = point, .button = Mouse::Button::Left});
        }

        auto expectIgnored(const fungl::Event& event) -> void
        {
            EXPECT_FALSE(route(event).handled);
            EXPECT_FALSE(toolbar->stroke);
            EXPECT_FALSE(model->erasing);
        }

        auto expectExportColor(fungl::Color color) -> void
        {
            ASSERT_TRUE(toolbar->refresh(controls, *model));
            ASSERT_TRUE(controls.accessibility(view));
            const auto info = controls.info(toolbar->save);
            ASSERT_TRUE(info);
            EXPECT_EQ(std::get<ui::Button>(info->value).text, "PNG");
            EXPECT_EQ(info->name, "Export PNG");
            EXPECT_EQ(info->palette.background, color);
        }

        auto key(Key code) -> void
        {
            std::ignore = route(Keyboard{.key = code});
            std::ignore = route(Keyboard{.type = Keyboard::Type::Released, .key = code});
        }
    };
}

UNIT_TEST(Painter, CombinesInterpolatedStrokesUntilTheNextUpload)
{
    auto image = fungl::Image::create(Canvas, Transparent);
    ASSERT_TRUE(image) << image.error().message;
    Painter painter{std::move(*image)};
    const auto& layout = CanvasOnly;
    constexpr int last = CanvasSide - 1;
    constexpr int first = last - 4;
    painter.press(layout, layout.tile(last, first).position);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = last, .y = first, .width = 1, .height = 1}));
    painter.drag(layout, layout.tile(first, first).position);
    painter.endStroke();
    EXPECT_EQ(painter.image.getPixel(first + 1, first), Palette[Painter::RedSwatch]);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = first, .y = first, .width = 5, .height = 1}));

    painter.press(layout, layout.tile(first, last).position);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = first, .y = first, .width = 5, .height = 5}));
    EXPECT_EQ(std::size(painter.history), 2U);
}

UNIT_TEST_F(PainterInput, UnchangedCellsNeedNeitherAnUploadNorAnUndoStep)
{
    auto& painter = *model;
    const auto& layout = toolbar->layout;
    painter.press(layout, layout.canvas.position, true);
    painter.endStroke();
    EXPECT_TRUE(click(toolbar->clear).activated(toolbar->clear));
    EXPECT_FALSE(painter.dirty);
    EXPECT_TRUE(std::empty(painter.history));

    painter.press(layout, layout.canvas.position);
    painter.dirty.reset();
    painter.press(layout, layout.canvas.position);
    EXPECT_FALSE(painter.dirty);
    EXPECT_EQ(std::size(painter.history), 1U);
    painter.drag(layout, layout.tile(1, 0).position);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = 1, .width = 1, .height = 1}));
}

UNIT_TEST_F(PainterInput, ClearAndUndoOnlyMarkCellsThatChange)
{
    auto& painter = *model;
    const auto& layout = toolbar->layout;
    constexpr fungl::TextureRect cell{.x = 4, .y = 9, .width = 1, .height = 1};
    painter.press(layout, layout.tile(cell.x, cell.y).position);
    painter.dirty.reset();

    painter.endStroke();
    EXPECT_TRUE(click(toolbar->clear).activated(toolbar->clear));
    EXPECT_EQ(painter.dirty, cell);
    EXPECT_EQ(painter.image.getPixel(cell.x, cell.y), Transparent);
    painter.dirty.reset();
    painter.undo();
    EXPECT_EQ(painter.dirty, cell);
    EXPECT_EQ(painter.image.getPixel(cell.x, cell.y), Palette[Painter::RedSwatch]);
    painter.dirty.reset();
    painter.undo();
    EXPECT_EQ(painter.dirty, cell);
    EXPECT_EQ(painter.image.getPixel(cell.x, cell.y), Transparent);
}

UNIT_TEST_F(PainterInput, TilingOnlyChangesThePreviewSource)
{
    auto& painter = *model;
    const auto& layout = toolbar->layout;
    constexpr fungl::TextureRect single{.width = CanvasSide, .height = CanvasSide};
    constexpr fungl::TextureRect tiled{.width = 3 * CanvasSide, .height = 3 * CanvasSide};
    EXPECT_EQ(painter.previewSource(), single);
    painter.press(layout, layout.preview.position, true);
    EXPECT_EQ(painter.previewSource(), single);

    const auto preview = route(Mouse{.type = Mouse::Type::ButtonPressed, .position = layout.preview.position, .button = Mouse::Button::Left});
    EXPECT_FALSE(preview.handled);
    EXPECT_FALSE(preview.controlHit);
    std::ignore = route(Mouse{.type = Mouse::Type::ButtonReleased, .position = layout.preview.position, .button = Mouse::Button::Left});
    EXPECT_EQ(painter.previewSource(), tiled);
    EXPECT_FALSE(painter.dirty);
    EXPECT_TRUE(std::empty(painter.history));

    constexpr int last = CanvasSide - 1;
    painter.press(layout, layout.tile(last, last).position);
    painter.endStroke();
    ASSERT_TRUE(toolbar->refresh(controls, painter));
    EXPECT_EQ(click(toolbar->tile).toggled(toolbar->tile), false);
    EXPECT_EQ(painter.previewSource(), single);
    EXPECT_EQ(painter.image.size(), Canvas);
    EXPECT_EQ(painter.image.getPixel(last, last), Palette[Painter::RedSwatch]);
    EXPECT_EQ(painter.dirty, (fungl::TextureRect{.x = last, .y = last, .width = 1, .height = 1}));
    EXPECT_EQ(std::size(painter.history), 1U);
}

#ifndef FUNGL_NODE_TESTS
GPU_TEST(Painter, CapturesTheCurrentPreviewIncludingPendingEdits)
{
    auto image = fungl::Image::create(Canvas, Transparent);
    ASSERT_TRUE(image) << image.error().message;
    Painter painter{std::move(*image)};
    const auto& layout = CanvasOnly;
    constexpr fungl::Size size{.width = 192, .height = 192};
    const auto red = Palette[Painter::RedSwatch];
    painter.press(layout, layout.canvas.position);
    painter.endStroke();
    const auto single = painter.capturePreview();
    ASSERT_TRUE(single) << single.error().message;
    ASSERT_EQ(single->size(), size);
    constexpr int scale = size.width / CanvasSide;
    EXPECT_EQ(single->getPixel(scale - 1, scale - 1), red);
    EXPECT_EQ(single->getPixel(scale, scale), Transparent);

    // Export a new corner before the next window draw uploads that edit.
    constexpr int last = CanvasSide - 1;
    painter.togglePreview();
    painter.press(layout, layout.tile(last, last).position);
    painter.endStroke();
    ASSERT_TRUE(painter.dirty);
    const auto tiled = painter.capturePreview();
    ASSERT_TRUE(tiled) << tiled.error().message;
    ASSERT_EQ(tiled->size(), size);
    constexpr int tile = size.width / 3;

    for (int y = 0; y < size.height; y += tile)
    {
        for (int x = 0; x < size.width; x += tile)
        {
            EXPECT_EQ(tiled->getPixel(x, y), red);
            EXPECT_EQ(tiled->getPixel(x + (tile / 2), y + (tile / 2)), Transparent);
            EXPECT_EQ(tiled->getPixel(x + tile - 1, y + tile - 1), red);
        }
    }

    EXPECT_EQ(painter.image.size(), Canvas);
    EXPECT_EQ(std::size(painter.history), 2U);
    EXPECT_FALSE(painter.dirty);
    EXPECT_TRUE(painter.tiledPreview);
}
#endif

UNIT_TEST_F(PainterInput, CompactControlsKeepNamesAndSelectionAcrossShortcuts)
{
    resize(Compact);
    const auto undo = controls.info(toolbar->undo);
    ASSERT_TRUE(undo);
    EXPECT_EQ(std::get<ui::Button>(undo->value).text, "Z");
    EXPECT_EQ(undo->name, "Undo");
    EXPECT_TRUE(undo->flags.test(ui::ControlFlags::Disabled));
    EXPECT_FALSE(click(toolbar->undo).action);
    const auto tools = controls.info(toolbar->tools);
    ASSERT_TRUE(tools);
    const auto& eraser = std::get<ui::ChoiceGroup>(tools->value).items[1];
    EXPECT_EQ(eraser.text, "E");
    EXPECT_EQ(eraser.name, "Eraser");
    const auto colors = controls.palette({.id = toolbar->tools, .item = 1});
    ASSERT_TRUE(colors);
    EXPECT_EQ(colors->accent, paint::Coral);
    key(Key::E);
    EXPECT_TRUE(model->erasing);

    const auto red = click({.id = toolbar->ink, .item = Painter::RedSwatch});
    EXPECT_EQ(red.chosen(toolbar->ink), Painter::RedSwatch);

    if (red.action)
    {
        EXPECT_EQ(std::get<ui::Chosen>(*red.action).previous, Painter::RedSwatch);
    }

    EXPECT_FALSE(model->erasing);
    const auto switched = controls.info(toolbar->tools);
    ASSERT_TRUE(switched);
    EXPECT_EQ(std::get<ui::ChoiceGroup>(switched->value).selected, 0U);

    EXPECT_EQ(click({toolbar->tools, 1}).chosen(toolbar->tools), 1U);
    EXPECT_TRUE(model->erasing);
    key(Key::P);
    EXPECT_FALSE(model->erasing);
    key(Key::T);
    EXPECT_TRUE(model->tiledPreview);
    EXPECT_EQ(click(toolbar->tile).toggled(toolbar->tile), false);
    EXPECT_FALSE(model->tiledPreview);

    resize(WindowSize);
    const auto expanded = controls.info(toolbar->undo);
    ASSERT_TRUE(expanded);
    EXPECT_EQ(std::get<ui::Button>(expanded->value).text, "UNDO");
    EXPECT_EQ(controls.focus({toolbar->ink, Painter::RedSwatch}, view), true);
    key(Key::Down);
    EXPECT_EQ(model->selected, Painter::RedSwatch + 6);
}

UNIT_TEST_F(PainterInput, CompactNamesDescribeTheCommandAndTheInk)
{
    resize(Compact);
    const auto nodes = controls.accessibility(view);
    ASSERT_TRUE(nodes) << nodes.error().message;
    const auto undo = std::ranges::find(*nodes, ui::Target{.id = toolbar->undo}, &ui::AccessibleNode::target);
    ASSERT_NE(undo, std::end(*nodes));
    EXPECT_EQ(undo->role, ui::Role::Button);
    EXPECT_EQ(undo->name, "Undo");
    EXPECT_TRUE(undo->state.test(ui::AccessibleState::Disabled));
    const ui::Target ink{.id = toolbar->ink, .item = Painter::RedSwatch};
    const auto red = std::ranges::find(*nodes, ink, &ui::AccessibleNode::target);
    ASSERT_NE(red, std::end(*nodes));
    EXPECT_EQ(red->role, ui::Role::RadioButton);
    EXPECT_EQ(red->name, "Red");
    EXPECT_EQ(red->parent, ui::Target{toolbar->ink});
    EXPECT_TRUE(red->state.test(ui::AccessibleState::Checked));
}

UNIT_TEST_F(PainterInput, CrossingTheToolbarClearsHoverAndReleasingElsewhereCancels)
{
    const auto button = controls.bounds(toolbar->tile);
    ASSERT_TRUE(button);
    const fungl::Point point{.x = button->left, .y = button->top};
    const auto origin = toolbar->layout.canvas.position;
    std::ignore = route(Mouse{.position = origin});
    EXPECT_EQ(model->hover, 0);
    const auto motion = route(Mouse{.position = point});
    EXPECT_FALSE(motion.handled);
    EXPECT_EQ(motion.controlHit.transform([](const ui::ControlHit& hit) { return hit.target; }), ui::Target{toolbar->tile});
    EXPECT_FALSE(model->hover);

    const auto press = route(Mouse{.type = Mouse::Type::ButtonPressed, .position = point, .button = Mouse::Button::Left});
    EXPECT_TRUE(press.handled);
    EXPECT_FALSE(model->tiledPreview);
    const auto release = route(Mouse{.type = Mouse::Type::ButtonReleased, .position = origin, .button = Mouse::Button::Left});
    EXPECT_TRUE(release.handled);
    EXPECT_FALSE(release.action);
    EXPECT_FALSE(model->tiledPreview);
    EXPECT_TRUE(std::empty(model->history));
}

UNIT_TEST_F(PainterInput, TouchStrokeIgnoresOtherPointersWheelAndTabUntilCancellation)
{
    const auto tile = controls.bounds(toolbar->tile);
    ASSERT_TRUE(tile);
    const fungl::Point point{.x = tile->left, .y = tile->top};
    const auto origin = toolbar->layout.canvas.position;
    std::ignore = route(Touch{.device = 2, .finger = 3, .position = origin});
    ASSERT_TRUE(toolbar->stroke);
    EXPECT_EQ(model->image.getPixel(0, 0), Palette[Painter::RedSwatch]);

    std::ignore = route(Touch{.type = Touch::Type::Moved, .device = 2, .finger = 3, .position = point});
    EXPECT_FALSE(model->hover);
    std::ignore = route(Touch{.device = 2, .finger = 4, .position = point});
    std::ignore = route(Touch{.type = Touch::Type::Released, .device = 2, .finger = 4, .position = point});
    std::ignore = route(Mouse{.type = Mouse::Type::WheelScrolled, .position = point});
    key(Key::Tab);
    key(Key::E);
    EXPECT_FALSE(controls.interaction().focused);
    EXPECT_FALSE(model->erasing);
    EXPECT_FALSE(model->tiledPreview);
    EXPECT_TRUE(toolbar->stroke);

    const auto end = toolbar->layout.tile(5, 0).position;
    std::ignore = route(Touch{.type = Touch::Type::Moved, .device = 2, .finger = 3, .position = end});
    EXPECT_EQ(model->image.getPixel(5, 0), Palette[Painter::RedSwatch]);
    EXPECT_EQ(model->image.getPixel(4, 0), Transparent);
    EXPECT_EQ(std::size(model->history), 1U);
    std::ignore = route(Touch{.type = Touch::Type::Canceled, .device = 2, .finger = 3, .position = point});
    EXPECT_FALSE(toolbar->stroke);
    EXPECT_EQ(click(toolbar->tile).toggled(toolbar->tile), true);
    EXPECT_TRUE(click(toolbar->undo).activated(toolbar->undo));
    EXPECT_EQ(model->image.getPixel(0, 0), Transparent);
    EXPECT_EQ(model->image.getPixel(5, 0), Transparent);
}

UNIT_TEST_F(PainterInput, MouseStrokeKeepsItsButtonAndReleasesTheGuardOnResize)
{
    const auto origin = toolbar->layout.canvas.position;
    const auto draw = Mouse{.type = Mouse::Type::ButtonPressed, .device = 3, .position = origin, .button = Mouse::Button::Left};
    std::ignore = route(draw);
    std::ignore = route(Mouse{.type = Mouse::Type::ButtonReleased, .device = 3, .position = origin, .button = Mouse::Button::Right});
    EXPECT_TRUE(toolbar->stroke);
    std::ignore = route(Mouse{.type = Mouse::Type::ButtonReleased, .device = 4, .position = origin, .button = Mouse::Button::Left});
    EXPECT_TRUE(toolbar->stroke);
    std::ignore = route(fungl::EventWindow{.type = fungl::EventWindow::Type::Resized});
    EXPECT_FALSE(toolbar->stroke);
    EXPECT_FALSE(model->hover);
    resize(Portrait);
    EXPECT_TRUE(click(toolbar->undo).activated(toolbar->undo));
    EXPECT_EQ(model->image.getPixel(0, 0), Transparent);
}

UNIT_TEST_F(PainterInput, AWindowWithoutAreaIgnoresInputUntilTheNextResize)
{
    const auto origin = toolbar->layout.canvas.position;

    for (const auto size : {fungl::Size{}, fungl::Size{.height = WindowSize.height}, fungl::Size{.width = WindowSize.width}})
    {
        SCOPED_TRACE(std::format("{} x {}", size.width, size.height));
        std::ignore = route(fungl::EventWindow{.type = fungl::EventWindow::Type::Resized});
        resize(size);
        expectIgnored(Mouse{.type = Mouse::Type::ButtonPressed, .position = origin, .button = Mouse::Button::Left});
        expectIgnored(Touch{.type = Touch::Type::Pressed, .position = origin});
        expectIgnored(Keyboard{.key = Key::E});
        resize(WindowSize);
        EXPECT_EQ(toolbar->layout.canvas.position, origin);
        EXPECT_TRUE(click(toolbar->clear).activated(toolbar->clear));
    }
}

UNIT_TEST_F(PainterInput, AToolbarCreatedWithoutAWindowAreaIsPlacedByTheFirstResize)
{
    fungl::scene::Scene emptyScene;
    ui::Controls fresh{emptyScene};
    auto created = Toolbar::create(fresh, *model);
    ASSERT_TRUE(created) << created.error().message;
    const auto waiting = created->arrange(fresh, *model, {.size = {}, .mapping = fungl::ViewMapping{fungl::Size{}}});
    ASSERT_TRUE(waiting) << waiting.error().message;
    ASSERT_TRUE(created->refresh(fresh, *model));

    const auto placed = created->arrange(fresh, *model, view);
    ASSERT_TRUE(placed) << placed.error().message;
    EXPECT_EQ(created->layout.canvas.position, toolbar->layout.canvas.position);
    const auto frame = fresh.sync(view);
    ASSERT_TRUE(frame) << frame.error().message;
    EXPECT_TRUE(std::empty(frame->unplaced));
}

UNIT_TEST_F(PainterInput, SaveFailureAnnouncementsDoNotRepeatOnRefreshOrExpiry)
{
    resize(Compact);
    std::vector<std::string> messages;
    model->announce = [&](std::string message) { messages.push_back(std::move(message)); };
    ASSERT_EQ(controls.focus(toolbar->clear, view), true);
    model->exportPng = [](const fungl::Image&, Png)
    { return std::unexpected{fungl::Error{.code = fungl::ErrorCode::ImageSaveFailed, .message = "Test write failure"}}; };

    key(Key::S);
    key(Key::S);
    expectExportColor(paint::Coral);
    model->statusUntil = {};
    expectExportColor(paint::Mint);
    EXPECT_EQ(messages, (std::vector<std::string>{"PNG export failed", "PNG export failed"}));
    EXPECT_EQ(controls.interaction().focused, ui::Target{toolbar->clear});
}

#ifndef FUNGL_NODE_TESTS
GPU_TEST_F(PainterInput, SmallTileCaptionSurvivesFocusAndAResize)
{
    resize(Portrait);
    auto target = fungl::RenderTexture::create(Portrait);
    ASSERT_TRUE(target) << target.error().message;
    const auto idle = capture(*target);
    ASSERT_TRUE(idle) << idle.error().message;
    ASSERT_EQ(idle->size(), Portrait);
    ASSERT_EQ(controls.focus(toolbar->tile, view), true);
    const auto focused = capture(*target);
    ASSERT_TRUE(focused) << focused.error().message;
    constexpr fungl::Bounds tile{.left = 265, .top = 341, .right = 313, .bottom = 350};
    EXPECT_EQ(controls.bounds(toolbar->tile), tile);
    constexpr auto width = static_cast<std::size_t>(Portrait.width);
    int bright = 0;
    int ring = 0;

    for (const auto& [index, before, after] : std::views::zip(std::views::iota(0UZ), idle->pixels(), focused->pixels()))
    {
        const auto row = index / width;
        const fungl::Point point{.x = static_cast<float>(index % width), .y = static_cast<float>(row)};
        constexpr int white = 220;

        if (tile.contains(point) && before.g > white && before.b > white)
        {
            EXPECT_EQ(before, after);
            ++bright;
        }

        if (before != after && !tile.contains(point))
        {
            ++ring;
        }
    }

    // At size eight, the seven visible glyphs in "TILE [T]" need 47 of the 48 columns.
    EXPECT_GT(bright, 70);
    EXPECT_GT(ring, 120);
    resize(Compact);
    resize(Portrait);
    const auto restored = capture(*target);
    ASSERT_TRUE(restored) << restored.error().message;
    EXPECT_TRUE(std::ranges::equal(focused->pixels(), restored->pixels()));
}

GPU_TEST_F(PainterInput, CompactFailureColorMatchesEraserWithoutRecoloringTheInk)
{
    resize(Compact);
    key(Key::E);
    model->status = "SAVE ERROR";
    model->statusUntil = std::chrono::steady_clock::time_point::max();
    ASSERT_TRUE(toolbar->refresh(controls, *model));
    ASSERT_EQ(controls.focus({toolbar->ink, Painter::RedSwatch}, view), true);

    auto target = fungl::RenderTexture::create(Compact);
    ASSERT_TRUE(target) << target.error().message;
    const auto failed = capture(*target);
    ASSERT_TRUE(failed) << failed.error().message;

    // Sample the left of each caption and the center of the focused red swatch.
    const auto coral = failed->getPixel(203, 157);
    ASSERT_TRUE(coral);
    EXPECT_LT(coral->g, coral->r);
    EXPECT_EQ(failed->getPixel(201, 22), *coral);
    EXPECT_EQ(failed->getPixel(177, 126), Palette[Painter::RedSwatch]);

    model->statusUntil = {};
    ASSERT_TRUE(toolbar->refresh(controls, *model));
    const auto expired = capture(*target);
    ASSERT_TRUE(expired) << expired.error().message;
    EXPECT_EQ(expired->getPixel(203, 157), *coral);
    const auto mint = expired->getPixel(201, 22);
    ASSERT_TRUE(mint);
    EXPECT_GT(mint->g, mint->r);
}
#endif

UNIT_TEST_F(PainterInput, OpenAndSaveAsAreAvailableInCompactModeAndBlockEditsWhilePending)
{
    resize(Compact);
    EXPECT_TRUE(click(toolbar->open).activated(toolbar->open));
    EXPECT_EQ(model->dialog, FileDialog::Mode::Open);
    key(Key::E);
    EXPECT_FALSE(model->erasing);
    std::ignore = route(Mouse{.type = Mouse::Type::ButtonPressed, .position = toolbar->layout.canvas.position, .button = Mouse::Button::Left});
    EXPECT_FALSE(toolbar->stroke);
    model->finishDialog(false);
    ASSERT_TRUE(toolbar->refresh(controls, *model));
    EXPECT_TRUE(click(toolbar->saveAs).activated(toolbar->saveAs));
    EXPECT_EQ(model->dialog, FileDialog::Mode::Save);
}

UNIT_TEST_F(PainterInput, OpenAndSaveAsShortcutsIgnoreRepeats)
{
    std::ignore = route(Keyboard{.key = Key::O, .repeat = true});
    EXPECT_FALSE(model->dialog);
    key(Key::O);
    EXPECT_EQ(model->dialog, FileDialog::Mode::Open);
    model->finishDialog(false);
    ASSERT_TRUE(toolbar->refresh(controls, *model));
    std::ignore = route(Keyboard{.key = Key::S, .modifiers = Keyboard::Modifiers::Super});
    EXPECT_EQ(model->dialog, FileDialog::Mode::Save);
}

UNIT_TEST_F(PainterInput, BackgroundingEndsAnUnfinishedStroke)
{
    const auto origin = toolbar->layout.canvas.position;
    std::ignore = route(Mouse{.type = Mouse::Type::ButtonPressed, .position = origin, .button = Mouse::Button::Left});
    ASSERT_TRUE(toolbar->stroke);
    std::ignore = route(fungl::EventWindow{.type = fungl::EventWindow::Type::Backgrounding});
    EXPECT_TRUE(model->suspended);
    EXPECT_FALSE(toolbar->stroke);
    EXPECT_FALSE(model->hover);
    key(Key::E);
    EXPECT_FALSE(model->erasing);
    EXPECT_TRUE(route(Keyboard{.key = Key::W}).handled);
    std::ignore = route(fungl::EventWindow{.type = fungl::EventWindow::Type::Resumed});
    EXPECT_FALSE(model->suspended);
    key(Key::E);
    EXPECT_TRUE(model->erasing);
}

UNIT_TEST_F(PainterInput, PendingSaveSurvivesSuspensionUntilTheDialogFinishes)
{
    using Type = fungl::EventWindow::Type;
    std::ignore = route(Keyboard{.key = Key::S, .modifiers = Keyboard::Modifiers::Super});
    ASSERT_EQ(model->dialog, FileDialog::Mode::Save);
    std::ignore = route(fungl::EventWindow{.type = Type::Backgrounded});
    EXPECT_TRUE(model->suspended);
    std::ignore = route(fungl::EventWindow{.type = Type::Resuming});
    EXPECT_TRUE(model->suspended);
    std::ignore = route(fungl::EventWindow{.type = Type::Resumed});
    EXPECT_FALSE(model->suspended);
    EXPECT_EQ(model->dialog, FileDialog::Mode::Save);
    model->finishDialog(true);
    EXPECT_FALSE(model->dialog);
}
