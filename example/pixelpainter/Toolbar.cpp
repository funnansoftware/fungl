#include "Toolbar.h"

#include "Artwork.h"
#include "Colors.h"
#include "Painter.h"

namespace
{
    namespace ui = fungl::ui;

    constexpr auto Pencil = 0UZ;
    constexpr auto Eraser = 1UZ;
    constexpr int FullCaptions = 3;
    constexpr fungl::Color InkEdge{.r = 1, .g = 1, .b = 1, .a = 0.2F};
    constexpr ui::Palette Theme{.background = paint::Panel,
                                .foreground = paint::White,
                                .accent = paint::Mint,
                                .accentForeground = paint::Background,
                                .hovered = fungl::Color{.r = 1, .g = 1, .b = 1, .a = 0.12F},
                                .pressed = fungl::Color{.a = 0.23F},
                                .disabled = paint::Muted,
                                .disabledBackground = paint::Panel,
                                .focus = paint::Gold};
    constexpr ui::Palette Export{.background = paint::Mint, .foreground = paint::Background};
    constexpr ui::Palette SaveError{.background = paint::Coral, .foreground = paint::Background};

    [[nodiscard]] auto InkChoices(std::size_t selected) -> ui::ChoiceGroup
    {
        constexpr std::array names{"Midnight", "Slate", "Grey", "Silver", "Ivory", "Brown", "Crimson", "Red",    "Orange",
                                   "Gold",     "Lemon", "Pink", "Teal",   "Mint",  "Cyan",  "Blue",    "Violet", "Lavender"};
        static_assert(std::size(names) == std::size(Palette));
        ui::ChoiceGroup group{.name = "Ink color", .items = {}, .selected = selected};
        group.items.reserve(std::size(names));

        for (const auto& [name, pixel] : std::views::zip(names, Palette))
        {
            constexpr float maximum = 255.0F;
            const fungl::Color color{
                .r = static_cast<float>(pixel.r) / maximum, .g = static_cast<float>(pixel.g) / maximum, .b = static_cast<float>(pixel.b) / maximum};
            group.items.push_back({.name = name, .swatch = color});
        }

        return group;
    }

    auto CopyModel(ui::Update& widgets, const Toolbar& ids, const Painter& painter, int unit) -> void
    {
        const auto status = std::chrono::steady_clock::now() < painter.statusUntil ? std::string_view{painter.status} : std::string_view{};
        const auto caption = std::empty(status) ? "EXPORT PNG" : status;
        widgets.setEnabled(ids.board, !painter.dialog);
        widgets.setEnabled(ids.undo, !std::empty(painter.history));
        widgets.setChecked(ids.tile, painter.tiledPreview);
        widgets.setSelected(ids.tools, painter.erasing ? Eraser : Pencil);
        widgets.setSelected(ids.ink, painter.selected);
        widgets.setPalette(ids.save, (status == "SAVE ERROR" || status == "OPEN ERROR") ? SaveError : Export);
        widgets.setText(ids.save, unit < FullCaptions ? "PNG" : caption);
    }

    [[nodiscard]] auto Slot(fungl::Bounds box) -> fungl::Rectangle
    {
        return {.position = {.x = box.left, .y = box.top},
                .size = {.width = static_cast<int>(std::round(box.right - box.left)), .height = static_cast<int>(std::round(box.bottom - box.top))}};
    }
}

auto Toolbar::hasArea(const ui::View& view) -> bool
{
    return view.size.width > 0 && view.size.height > 0;
}

auto Toolbar::create(ui::Controls& controls, const Painter& painter) -> std::expected<Toolbar, fungl::Error>
{
    return fungl::update(
        controls,
        [&](auto& widgets)
        {
            Toolbar ids;
            widgets.setPalette(controls.root(), Theme);
            ids.board = widgets.add(controls.root(), ui::Group{});
            ids.header = widgets.add(ids.board, ui::Group{.layout = ui::Row{}});
            ids.logo = widgets.add(ids.header, ui::Group{});
            ids.title = widgets.add(ids.header, ui::Label{.text = "PIXEL PAINTER", .name = "Pixel Painter"});
            ids.commands = widgets.add(ids.header, ui::Group{});
            ids.open = widgets.add(ids.commands, ui::Button{.text = "OPEN", .name = "Open PNG"});
            ids.saveAs = widgets.add(ids.commands, ui::Button{.text = "SAVE", .name = "Save PNG as"});
            ids.undo = widgets.add(ids.commands, ui::Button{.text = "UNDO", .name = "Undo"});
            ids.clear = widgets.add(ids.commands, ui::Button{.text = "CLEAR", .name = "Clear"});
            ids.save = widgets.add(ids.commands, ui::Button{.text = "EXPORT PNG", .name = "Export PNG"});

            ids.body = widgets.add(ids.board, ui::Group{});
            ids.canvas = widgets.add(ids.body, ui::Group{});
            ids.sidebar = widgets.add(ids.body, ui::Group{});
            ids.previewSection = widgets.add(ids.sidebar, ui::Group{});
            ids.previewRow = widgets.add(ids.previewSection, ui::Group{.layout = ui::Row{}});
            ids.previewLabel = widgets.add(ids.previewRow, ui::Label{.text = "PREVIEW", .name = "Preview"});
            ids.previewCommands = widgets.add(ids.previewRow, ui::Group{});
            ids.tile = widgets.add(ids.previewCommands, ui::Toggle{.text = "TILE [T]", .name = "Tile preview", .checked = painter.tiledPreview});
            ids.savePreview = widgets.add(ids.previewCommands, ui::Button{.text = "PNG [V]", .name = "Export preview PNG"});
            ids.preview = widgets.add(ids.previewSection, ui::Group{});
            widgets.setPalette(ids.savePreview, {.foreground = paint::Mint});

            ids.inkSection = widgets.add(ids.sidebar, ui::Group{});
            ids.paletteLabel = widgets.add(ids.inkSection, ui::Label{.text = "PALETTE", .name = "Palette"});
            ids.ink = widgets.add(ids.inkSection, InkChoices(painter.selected));
            widgets.setPalette(ids.ink, {.border = InkEdge});
            ids.tools =
                widgets.add(ids.sidebar, ui::ChoiceGroup{.name = "Tool",
                                                         .items = {{.text = "PENCIL", .name = "Pencil"}, {.text = "ERASER", .name = "Eraser"}},
                                                         .selected = painter.erasing ? Eraser : Pencil});
            widgets.setPalette({.id = ids.tools, .item = Eraser}, {.accent = paint::Coral});
            return ids;
        });
}

auto Toolbar::setMetrics(ui::Update& widgets, int unit) const -> void
{
    constexpr int buttonHeight = 6;
    constexpr int logoWidth = 7;
    constexpr int editWidth = 11;
    constexpr int saveWidth = 21;
    constexpr int canvasWidth = 4 * CanvasSide;
    constexpr int previewHeight = 28;
    constexpr int columns = 6;
    const auto u = static_cast<float>(unit);
    const bool compact = unit < FullCaptions;
    const auto commandWidth = (compact ? 7.0F : 14.0F) * u;
    // At unit two, use the gap below the short rows so the bitmap captions fit.
    const auto shortGap = unit == 2 ? 0.0F : u;
    const auto shortHeight = (4 * u) - shortGap;

    widgets.setLayout(board, ui::Column{.spacing = 4 * u});
    widgets.setSizePolicy(header, {.height = ui::fixed(buttonHeight * u)});
    widgets.setSizePolicy(logo, {.width = ui::fixed(logoWidth * u)});
    widgets.setSizePolicy(title, {.width = ui::expand(), .height = ui::fixed(4 * u)});
    widgets.setLayout(commands, ui::Row{.spacing = 2 * u});
    widgets.setSizePolicy(open, {.width = ui::fixed(editWidth * u)});
    widgets.setSizePolicy(saveAs, {.width = ui::fixed(editWidth * u)});
    widgets.setSizePolicy(undo, {.width = ui::fixed(editWidth * u)});
    widgets.setSizePolicy(clear, {.width = ui::fixed(editWidth * u)});
    widgets.setSizePolicy(save, {.width = ui::fixed(saveWidth * u)});

    widgets.setLayout(body, ui::Row{.spacing = 4 * u});
    widgets.setSizePolicy(body, {.height = ui::expand()});
    widgets.setSizePolicy(canvas, {.width = ui::fixed(canvasWidth * u)});
    widgets.setSizePolicy(sidebar, {.width = ui::expand()});
    widgets.setLayout(sidebar, ui::Column{.spacing = 3 * u});

    widgets.setLayout(previewSection, ui::Column{.spacing = shortGap});
    widgets.setSizePolicy(previewSection, {.height = ui::fixed(previewHeight * u)});
    widgets.setSizePolicy(previewRow, {.height = ui::fixed(shortHeight)});
    widgets.setSizePolicy(previewLabel, {.width = ui::expand()});
    widgets.setLayout(previewCommands, ui::Row{.spacing = u});
    widgets.setSizePolicy(tile, {.width = ui::fixed(commandWidth + (2 * u))});
    widgets.setSizePolicy(savePreview, {.width = ui::fixed(commandWidth)});
    widgets.setSizePolicy(preview, {.height = ui::expand()});

    widgets.setLayout(inkSection, ui::Column{.spacing = shortGap});
    widgets.setSizePolicy(inkSection, {.height = ui::expand()});
    widgets.setSizePolicy(paletteLabel, {.height = ui::fixed(shortHeight)});
    widgets.setSizePolicy(ink, {.height = ui::expand()});
    widgets.setItemLayout(ink, ui::Grid{.columns = columns, .spacing = u});
    widgets.setSizePolicy(tools, {.height = ui::fixed(buttonHeight * u)});
    widgets.setItemLayout(tools, ui::Row{.spacing = u});

    const int scale = std::max(1, (unit + 2) / 4);
    const auto captionSize = 8.0F * static_cast<float>(scale);
    const auto titleSize = 8.0F * static_cast<float>(std::max(1, unit / 3));
    widgets.setStyle(board, {.cornerRadius = u, .borderWidth = 0.0F, .fontSize = captionSize});
    widgets.setStyle(title, {.fontSize = titleSize});

    // A textless swatch measures one line plus its border. Fit its minimum
    // inside 6-by-6 and 12-by-12 cells so the grid keeps whole-unit gaps.
    constexpr float compactInkSize = 6;
    widgets.setStyle(ink, {.borderWidth = unit == 1 ? 0.0F : 1.0F, .fontSize = compact ? compactInkSize : captionSize});

    widgets.setText(title, compact ? "PIX" : "PIXEL PAINTER");
    widgets.setText(open, compact ? "O" : "OPEN");
    widgets.setText(saveAs, compact ? "S" : "SAVE");
    widgets.setText(undo, compact ? "Z" : "UNDO");
    widgets.setText(clear, compact ? "C" : "CLEAR");
    widgets.setText(previewLabel, unit <= 4 * scale ? "VIEW" : "PREVIEW");
    widgets.setText(tile, compact ? "T" : "TILE [T]");
    widgets.setText(savePreview, compact ? "V" : "PNG [V]");
    widgets.setText({.id = tools, .item = Pencil}, compact ? "P" : "PENCIL");
    widgets.setText({.id = tools, .item = Eraser}, compact ? "E" : "ERASER");
}

auto Toolbar::arrange(ui::Controls& controls, const Painter& painter, const ui::View& view) -> std::expected<void, fungl::Error>
{
    if (!hasArea(view))
    {
        return {};
    }

    constexpr int width = 109;
    constexpr int height = 74;
    constexpr int margin = 3;
    const int unit = std::max(1, std::min(view.size.width / (width + (2 * margin)), view.size.height / (height + (2 * margin))));
    const int left = (view.size.width - (width * unit)) / 2;
    const int top = (view.size.height - (height * unit)) / 2;
    const bool rescale = !metricsApplied || layout.unit != unit;
    metricsApplied = false;
    const auto updated =
        fungl::update(controls,
                      [&](auto& widgets)
                      {
                          if (rescale)
                          {
                              setMetrics(widgets, unit);
                          }

                          widgets.arrange(board, {static_cast<float>(left), static_cast<float>(top), static_cast<float>(left + (width * unit)),
                                                  static_cast<float>(top + (height * unit))});
                          CopyModel(widgets, *this, painter, unit);
                      });

    if (!updated)
    {
        return updated;
    }

    if (auto placed = controls.layout(view); !placed)
    {
        return placed;
    }

    auto mark = controls.bounds(logo);

    if (!mark)
    {
        return std::unexpected{std::move(mark.error())};
    }

    auto drawing = controls.bounds(canvas);

    if (!drawing)
    {
        return std::unexpected{std::move(drawing.error())};
    }

    auto backdrop = controls.bounds(preview);

    if (!backdrop)
    {
        return std::unexpected{std::move(backdrop.error())};
    }

    metricsApplied = true;
    layout = {.unit = unit, .logo = {.x = mark->left, .y = mark->top}, .canvas = Slot(*drawing), .preview = Slot(*backdrop)};
    return {};
}

auto Toolbar::refresh(ui::Controls& controls, const Painter& painter) const -> std::expected<void, fungl::Error>
{
    return fungl::update(controls, [&](auto& widgets) { CopyModel(widgets, *this, painter, layout.unit); });
}

auto Toolbar::apply(const ui::Reply& reply, Painter& painter) const -> void
{
    if (painter.dialog)
    {
        return;
    }

    if (reply.activated(open))
    {
        painter.dialog = FileDialog::Mode::Open;
    }
    else if (reply.activated(saveAs))
    {
        painter.dialog = FileDialog::Mode::Save;
    }
    else if (reply.activated(undo))
    {
        painter.undo();
    }
    else if (reply.activated(clear))
    {
        painter.clear();
    }
    else if (reply.activated(save))
    {
        painter.save();
    }
    else if (reply.activated(savePreview))
    {
        painter.savePreview();
    }
    else if (const auto checked = reply.toggled(tile))
    {
        painter.tiledPreview = *checked;
    }
    else if (const auto tool = reply.chosen(tools))
    {
        painter.erasing = *tool == Eraser;
    }
    else if (const auto color = reply.chosen(ink))
    {
        painter.selected = *color;
        painter.erasing = false;
    }
}
