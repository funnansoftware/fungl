# Reusable UI controls

The optional C++23 module `fungl.ui` keeps control values in a registry. Applications build a
tree with IDs, set properties on those IDs and handle actions as each
window event arrives. Any control can have children. Use
[`fungl::update`](#scoped-updates) to check a series of changes once,
including [scene nodes and controls together](#updating-a-scene-and-controls-together).

| Task | Call |
| --- | --- |
| Create and style a subtree with one result | `fungl::update(controls, callback)` |
| Update a scene and controls in one scope | `fungl::update(scene, controls, callback)` |
| Create a transparent toolbar | `controls.add(controls.root(), ui::Group{})` |
| Lay out its children horizontally | `controls.setLayout(toolbarId, ui::Row{.spacing = 8})` |
| Give the title the remaining width | `controls.setSizePolicy(titleId, {.width = ui::expand()})` |
| Arrange swatches in six columns | `controls.setItemLayout(inkId, ui::Grid{.columns = 6, .spacing = 1})` |
| Read an application drawing's slot | `controls.bounds(canvasId)` after layout |
| Draw scene content inside a panel | `widgets.contentNode(panelId)` as the parent for `nodes.add` |
| Draw a child above the rest of the UI | `widgets.attach(menuId, overlayNode)`, then arrange in overlay coordinates |
| Create a solid container | `controls.add(toolbarId, ui::Panel{})` |
| Give the toolbar a child | `controls.add(toolbarId, ui::Button{"Save"})` |
| Attach a toolbar to an existing scene group | `controls.add(radarNode, ui::Panel{})` |
| Shorten one tool's caption | `controls.setText({toolsId, eraserIndex}, "E")` |
| Read the window's size, mapping, density and UI scale | `ui::View::fromWindow(window)` |
| Decide which scene leaves block controls | `controls.setHitTest(accepts)` once per registry |
| Move an existing control before a sibling | `controls.move(saveId, toolbarId, undoId)` |
| Set an inherited property | `controls.setStyle(toolbarId, {.cornerRadius = 8.0F})` |
| Style just the buttons in a subtree | `controls.setStyle(toolbarId, ui::PaintKind::Button, {.cornerRadius = 4.0F})` |
| Override one item's accent | `controls.setPalette(ui::Target{toolsId, 1}, {.accent = coral})` |
| Handle a click, tap or keyboard activation | `reply->activated(saveId)` after `controls.route(event, view)` |
| Prepare a frame and inspect paint failures | `controls.sync(view)` |

Choose the [parent](#attaching-to-a-scene) by its ID. Pass a `ControlId`
for an ordinary child or a `scene::NodeId` to attach the control directly
to an existing scene group. Both calls create just the requested control.
`controls.add` returns a checked result. Inside a scoped update,
`widgets.add` gives the callback an ID it can use immediately. Check
the result of the whole scope before using IDs outside it.

Link `fungl::ui` to use [`Controls`](../src/ui/Controls.ixx) and
[scoped edits](../src/ui/Update.ixx). [Instrument Panel](../example/instrumentpanel/Dashboard.cpp)
shares a scene with the instruments. [Pixel Painter](../example/pixelpainter/Toolbar.cpp)
keeps a separate toolbar scene and [routes input](../example/pixelpainter/ToolbarInput.cpp)
before passing events to the canvas. Both examples publish accessibility
snapshots through [AppKit and browser adapters](#platform-integration).

The control tree governs lifetime, inherited
properties, Tab order and accessibility. Ordinary children follow their
parent automatically. Use [`contentNode`](#content-nodes) for scene content
inside a control and [`attach`](#attaching-to-a-scene) for exceptional
placement. Containers arrange their children automatically. `route` resolves
pending layout before picking and returns actions immediately. Only `sync`
runs painters. The [decisions for review](#decisions-for-review) explain the
tradeoffs, including construction, traversal and failed drawings.

[First example](#a-first-look) · [Scoped updates](#scoped-updates) ·
[Content inside a control](#content-nodes) · [Scene and controls together](#updating-a-scene-and-controls-together) ·
[Pixel Painter toolbar](#pixel-painter-toolbar) · [Event timing](#when-actions-run) ·
[Hierarchy](#control-hierarchy) · [Automatic layout](#layout-management) ·
[Layout caching](#layout-and-paint-caches) · [Style and palette](#inherited-style-and-palette) ·
[API reference](#public-api) · [Registry methods](#controls) ·
[Reply queries](#actions-and-interaction-state) · [Input](#input-and-focus) ·
[Paint failures](#sync-failures) ·
[Accessibility](#accessibility) · [Examples](#usage-examples) ·
[Checks](#prototype-checks)

## A first look

The examples assume the `fungl::ui` target and these imports.

```cpp
import std;
import fungl;
import fungl.scene;
import fungl.ui;

namespace ui = fungl::ui;
```

Construct one registry with `ui::Controls controls{scene}`. This example adds
a toolbar, a Save button and a shortcut label **inside the button**.
The application keeps the returned IDs. This first example uses manual
placement so the coordinate system is visible. With a [layout](#layout-management)
the parent assigns its children's rectangles automatically.

```cpp
struct SaveBar
{
    ui::ControlId toolbar;
    ui::ControlId save;
    ui::ControlId shortcut;
};

[[nodiscard]] auto AddSaveBar(ui::Controls& controls) -> std::expected<SaveBar, fungl::Error>
{
    return fungl::update(controls, [&](auto& widgets)
    {
        SaveBar bar;
        bar.toolbar = widgets.add(controls.root(), ui::Group{});
        bar.save = widgets.add(bar.toolbar, ui::Button{"Save"});
        bar.shortcut = widgets.add(bar.save, ui::Label{"Ctrl+S"});
        return bar;
    });
}

[[nodiscard]] auto PlaceSaveBar(ui::Controls& controls, SaveBar bar) -> std::expected<void, fungl::Error>
{
    return fungl::update(controls, [&](auto& widgets)
    {
        widgets.arrange(bar.toolbar, {20, 12, 480, 64});
        widgets.arrange(bar.save, {8, 6, 208, 46});
        widgets.arrange(bar.shortcut, {128, 0, 200, 40});
    });
}
```

The label lets clicks through to Save. Drawing **Ctrl+S** leaves the
shortcut binding to the application. Moving the toolbar moves both
descendants. The [Pixel Painter toolbar](#pixel-painter-toolbar) uses
the same pattern for a header, a sidebar and a palette of 18 colors.

### Scoped updates

Use `fungl::update(controls, callback)` to build a toolbar, arrange it
after a resize or refresh it from the model. For one change, a direct
call such as `return controls.setText(id, text);` already gives the
caller a single checked result.

| Pass to `fungl::update` | Callback receives | Example |
| --- | --- | --- |
| `controls, callback` | `ui::Update& widgets` | [Build the toolbar](#create-the-toolbar) |
| `scene, callback` | `fungl::scene::Update& nodes` | [Build a ship](scene-graph.md#building-a-ship) |
| `scene, controls, callback` | `nodes` then `widgets` | [Build a radar and its controls](#updating-a-scene-and-controls-together) |

The lambda runs once, synchronously. Use `auto&` in a lambda or name
the [`ui::Update&`](#update) parameter in a helper. Operations take
effect in order with the same validation as their individually checked
counterparts. UI setters stay silent. Only [`sync`](#arrange-and-draw)
runs UI painters. Scene additions can capture artwork immediately.

| Callback outcome | Result of `fungl::update` |
| --- | --- |
| Returns a value `T`, as in `AddSaveBar` | `std::expected<T, fungl::Error>` containing the value on success |
| Returns `void`, as in `PlaceSaveBar` | `std::expected<void, fungl::Error>` |
| Returns `std::expected<T, fungl::Error>`, including `T = void` | That same result type, checked once by the caller |
| A scoped operation fails and the callback returns | The first scoped error wins, even if the callback also reports an error. Preserve the code and diagnostic and add the scoped call site. |

**What happens on failure?** Suppose adding Save succeeds and adding
the shortcut fails. The toolbar and Save still exist. After the first
failure, later calls through either supplied object skip their work,
including validation and drawable capture. A failed or skipped addition
returns a default, invalid ID. The callback continues running, so argument
evaluation and assignments to captured variables still happen. Keep IDs
local and return them together to publish them only on success.
`widgets.failed()` and `nodes.failed()` read the same flag in a combined
call. Check it before doing expensive work outside the supplied objects.

**Using checked helpers.** A direct call such as `controls.setText` or a
nested `fungl::update` has its own result. These calls still run after a
scoped failure. Check them locally or return their result. Here the
caller checks one result for both construction and the caption change.

```cpp
[[nodiscard]] auto AddDocumentBar(ui::Controls& controls, std::string_view caption)
    -> std::expected<SaveBar, fungl::Error>
{
    return fungl::update(controls, [&](auto& widgets) -> std::expected<SaveBar, fungl::Error>
    {
        auto bar = AddSaveBar(controls);

        if (bar)
        {
            widgets.setText(bar->save, caption);
        }

        return bar;
    });
}
```

Here `AddSaveBar` opens its own update. Returning its failure propagates
the error. Passing an existing `ui::Update&` to a helper instead shares
the caller's first error and skips work after a failure.

**Earlier changes remain in place.** There is no automatic rollback.
For a dedicated scene, discard partial setup before retrying. In a shared
registry, create a control with a checked call outside the scope, then
configure it and add descendants inside the scope. On failure, remove
the new subtree by its saved ID as in the [radar example](#radar-range-buttons).
Use individual checked calls when recovery depends on which step failed.
The [shared result rules](scene-graph.md#what-one-result-covers) also
cover exceptions and errors reported later by the renderer.

### When actions run

`window.handleEvent(handler)` registers the handler. During
[`processEvents()` or `waitEvents()`](../src/RenderWindow.cpp), the window
dispatches each pending input event to that handler. Call `route` there.
On a successful button release the reply already contains `Activated`.
Apply it before returning from the handler.

```cpp
template <typename Save, typename Fallback>
[[nodiscard]] auto HandleInput(ui::Controls& controls, SaveBar bar, const fungl::Event& event,
                               const ui::View& view, Save&& saveDocument, Fallback&& handleOther)
    -> std::expected<void, fungl::Error>
{
    auto reply = controls.route(event, view);

    if (!reply)
    {
        return std::unexpected{std::move(reply.error())};
    }

    if (reply->activated(bar.save))
    {
        return saveDocument();
    }

    if (reply->handled)
    {
        return {};
    }

    return handleOther(event, *reply);
}
```

Both application functions above return `std::expected<void, fungl::Error>`.
The fallback sees the whole reply, including `controlHit`. A wheel over
Save can go to a scrolling ancestor without zooming a map underneath it.
A press can be handled with no action. Releasing outside cancels the click.
The [complete counter](#a-complete-counter) shows registration and drawing.

| Step | What happens |
| --- | --- |
| `controls.route(event, view)` | Apply pending geometry before picking and commit any value change. Window events bypass placement. No painter runs. |
| `route` returns | Inspect one `Reply` containing at most one action. Apply the command or update the model immediately. |
| Before returning to the window | Refresh affected controls with silent setters. The next event can observe the new state, even within the same batch. |
| Before drawing | Call `sync(view)` once for the latest state, inspect its [report](#sync-failures), draw the scene and present. |

There is **no second event queue, polling step or frame wait for UI actions**.
Window event delivery, layout checks, picking and application work still
take time. A long save performed inline delays subsequent input. A burst
of pointer moves can change hover many times before the next frame.
Only the final appearance needs painting.

## Control catalog

| Value | Purpose | Type-specific edits | User action |
| --- | --- | --- | --- |
| `Group` | Transparent container for a toolbar, row or application drawing. No hit target or Tab stop. | Set a layout or place children manually | None |
| `Panel` | A surface behind its children. Solid by default. No Tab stop. | Set `solid` at creation, set a layout or install a painter | None |
| `Label` | Read-only text, such as a counter or shortcut. Pointer hits pass through. | `setText` | None |
| `Button` | Perform a command such as Save, Undo or Reset. | `setText` | `Activated` |
| `Toggle` | Switch an independent setting such as tiled preview or automatic flight. | `setText`, `setChecked` | `Toggled` with the new value |
| `ChoiceGroup` | Choose at most one radar range, tool or ink color. | `setItem`, `setSelected`, `setItemLayout` | `Chosen` with an optional previous index and a concrete selected index |

Use a **`Group`** for a transparent container. A **`Panel`** draws a surface.
By default it stops presses in gaps between children. Use
`ui::Panel{.solid = false}` for a decorative badge that lets a press
reach the button underneath. Its interactive children still receive input.
A **`ChoiceGroup`** owns an ordered list of **`ChoiceItem`** values.
Pencil and Eraser are two items in one tool selector. A named color swatch
is another kind of item. Each item has a box, an accessible name and an
input target. The group supplies the selection, style and navigation rules.
A layout can change the number of columns without changing item identity.

The application chooses layout rules and owns gestures, shortcuts, undo
history, file operations and the model. Fungl computes managed boxes.
Checkbox presentation, scrolling, editable text, menus and dialogs
remain future work.

## Control hierarchy

`Controls::root()` is a permanent `ControlId`. It behaves as a transparent
group at the scene origin and supplies application-wide defaults.
`add(controlId, value)` appends an ordinary child. It follows its parent,
inherits UI properties, shares its lifetime and uses local coordinates.
A [scene attachment](#attaching-to-a-scene) can change where a control
draws. The control tree still determines its effective flags, style,
palette, lifetime and default traversal.

```text
controls.root()                    Group
└── toolbar                        Group
    ├── save                       Button
    │   └── shortcut               Label
    ├── undo                       Button
    └── tools                      ChoiceGroup
        ├── Pencil                 Target{tools, 0}
        └── Eraser                 Target{tools, 1}
```

The last two entries are item targets. Only rows with a `ControlId` can
parent another control. A child added to `tools` belongs to the group as
a whole and never becomes a selectable item implicitly. A decorative
label passes pointer events through. An interactive child takes priority
over its parent where they overlap, including for hover. See the
[separate keyboard rule](#nested-targets) for a child in the middle of a row.

`move(id, parent, before)` inserts an existing subtree before a direct
child of `parent`. Omit `before` to append. Keep the ID, local overrides,
flags, callbacks, size policies and explicit local boxes. Invalidate
both parents' layouts and recompute inheritance. A move preserves
eligible focus and cancels a press immediately if the new ancestry
hides or disables it.
Later siblings sharing a scene parent draw on top of earlier ones.
Use [`setTabOrder`](#tab-order-and-exclusive-choices) to change keyboard
order independently of stacking.

### Content nodes

Use `contentNode(id)` to put **application scene nodes inside a control**.
It returns the ID of a scene group between the control's own drawing and
its child controls. A map can follow its panel while the zoom buttons
remain above the roads.

```cpp
struct MapIds
{
    ui::ControlId panel;
    fungl::scene::NodeId terrain;
    fungl::scene::NodeId roads;
    ui::ControlId zoomIn;
    ui::ControlId zoomOut;
};

[[nodiscard]] auto AddMap(fungl::scene::Scene& scene, ui::Controls& controls,
                          const fungl::Sprite& terrain, const fungl::Drawable auto& roads)
    -> std::expected<MapIds, fungl::Error>
{
    return fungl::update(scene, controls, [&](auto& nodes, auto& widgets)
    {
        MapIds map;
        map.panel = widgets.add(controls.root(), ui::Panel{});
        widgets.arrange(map.panel, {20, 20, 420, 320});

        const auto content = widgets.contentNode(map.panel);
        map.terrain = nodes.add(content, terrain);
        map.roads = nodes.add(content, roads);

        map.zoomIn = widgets.add(map.panel, ui::Button{"+", "Zoom in"});
        map.zoomOut = widgets.add(map.panel, ui::Button{"-", "Zoom out"});
        widgets.arrange(map.zoomIn, {352, 12, 388, 48});
        widgets.arrange(map.zoomOut, {352, 56, 388, 92});
        return map;
    });
}
```

```text
Panel
├── Background and border       drawn by the UI
├── Content group               returned by contentNode(panel)
│   ├── Terrain                 application sprite
│   └── Roads                   application drawing
├── Zoom in                     child button
└── Zoom out                    child button
```

- `controls.contentNode(id)` returns a checked `scene::NodeId`. The scoped
  form returns that ID directly, or an invalid ID after failure. The
  registry creates the group on demand, including for a transparent
  `Group`. Repeated calls return the same ID while the group is live.
  Use a control ID for the whole selector. Items have no separate group.
- The group's origin is the top left of the assigned box in the control's
  local units. Moving, hiding or removing the panel moves, hides or removes
  its content. The layout measures controls independently of scene geometry.
  Use [`bounds`](#reading-layout-bounds) to size content when layout changes.
  There is no implicit clip. A [viewport](scene-graph.md#inherited-cameras-and-viewports)
  needs its own placement when the panel moves.
- The registry owns the group. Add and edit application nodes beneath it.
  Create a subgroup to apply a camera, transform or viewport. Leave the
  returned group's transform, parent, order and lifetime to the registry.
  Removing the control removes **all** nodes beneath its content group.
  Reparent any application nodes that must survive first.
- Use `widgets.add(map.panel, value)` for a child control. Passing the
  content group's scene ID to `add` always selects the scene overload and
  gives the new control the UI root as parent. See [hit testing](#routing-one-event)
  for how application leaves participate in picking.

### Attaching to a scene

Use **one registry per scene**. Both `Controls` and `ui::Update` have two
`add` overloads. Choose the first argument according to what should
move the new control.

| First argument | UI parent and inheritance | Placement |
| --- | --- | --- |
| `ControlId` | The specified control | Its layout or a box in its local coordinates |
| `scene::NodeId` | `controls.root()` | A box in the existing scene group's local coordinates |

If `radarNode` already contains the radar artwork, pass it directly to
`widgets.add(radarNode, ui::Panel{})` in a controls-only update. When
the artwork and controls are created together, use the combined call.

The scene overload accepts a live group in the registry's scene. That
group supplies transforms, clipping, scene visibility and stacking.
The caller lends the group without transferring ownership. The added control appears directly in
`children(controls.root())`. Even `add(scene.root(), value)` uses
explicit scene placement. Use `add(controls.root(), value)` for a
child of the UI root's automatic layout.

**Placing a child elsewhere.** Use `attach(id, host)` when a child should
keep its control parent and draw in a different scene group. For example,
a menu can inherit its button's theme and disabled state while drawing
outside a clipped toolbar.

```cpp
[[nodiscard]] auto PlaceMenu(ui::Controls& controls, ui::ControlId menu,
                             fungl::scene::NodeId overlay, fungl::Bounds box)
    -> std::expected<void, fungl::Error>
{
    return fungl::update(controls, [&](auto& widgets)
    {
        widgets.attach(menu, overlay);
        widgets.arrange(menu, box);
    });
}
```

Create `menu` with `widgets.add(button, ui::Panel{})`. Supply an overlay
group in front of the toolbar. Compute the box in overlay coordinates and
refresh it when the button moves. Attaching changes the scene parent
immediately. It keeps the ID, UI parent and position in Tab and snapshot
order. It places the branch at the front of the host and removes it from
the UI parent's layout. Reattaching to the same host is a no-op.

- A UI ancestor's hidden or disabled flag still reaches the branch.
  Removing that ancestor removes the branch even if the host survives.
  Transforms, clips and scene visibility follow the host. An empty box
  or clipped scene group on the original branch alone cannot hide an
  overlay outside it. Close the overlay when its anchor is no longer usable.
- `attach(id, std::nullopt)` restores ordinary placement. A parent layout
  takes over or the prior parent-local manual box is restored. Keep
  host-local boxes separate. A new host starts without a box, so arrange
  the control there. The scene overload starts
  with the same placement as an attached child of the UI root.
- Reordering within the same UI parent preserves the attachment. Different
  hosts stack independently. Moving to another UI parent clears the
  attachment. Reject attaching the UI root, a foreign or missing host,
  a leaf, or any change that creates a cycle through a control, its
  content or a scene ancestor. Validate before changing either tree.

In [Instrument Panel](../example/instrumentpanel/Dashboard.cpp), attach
the range selector to `pane.group`. The camera and clipping of
`pane.content` belong to the instrument. Raising the portal leaves Tab
order intact. Hide the scene group to hide its artwork and controls
together. Update any nested
[viewport](scene-graph.md#inherited-cameras-and-viewports) when the
portal moves because the viewport establishes its own placement.

### Updating a scene and controls together

This simplified Instrument Panel example starts with a scene and its
registry, `ui::Controls controls{scene}`. Use a background rectangle
starting at the radar's local origin. Place the group at (16, 56) so the
40-unit toolbar above the artwork starts at (16, 16) in the default
view. The new group ID goes straight from `nodes.addGroup` to
`widgets.add`.

```cpp
struct RadarBar
{
    fungl::scene::NodeId radar;
    fungl::scene::NodeId artwork;
    ui::ControlId bar;
    ui::ControlId reset;
};

[[nodiscard]] auto AddRadarBar(fungl::scene::Scene& scene, ui::Controls& controls,
                               const fungl::Rectangle& background) -> std::expected<RadarBar, fungl::Error>
{
    return fungl::update(scene, controls, [&](auto& nodes, auto& widgets)
    {
        RadarBar ids;
        ids.radar = nodes.addGroup(scene.root());
        nodes.setTransform(ids.radar, {.tx = 16, .ty = 56});
        ids.artwork = nodes.add(ids.radar, background);

        ids.bar = widgets.add(ids.radar, ui::Panel{.layout = ui::Row{.padding = 4}});
        ids.reset = widgets.add(ids.bar, ui::Button{"Reset"});
        widgets.setSizePolicy(ids.reset, {.width = ui::expand()});
        widgets.arrange(ids.bar, {0, -40, 120, 0});
        return ids;
    });
}
```

```text
Control tree                  Scene placement
controls.root()               radar
└── bar                       ├── artwork
    └── reset                 └── bar
                                  └── reset
```

Check the `AddRadarBar` result once before using its four IDs. Moving
`ids.radar` moves the artwork, panel and button together. Moving
`ids.bar` moves only the panel and button. Reset inherits the panel's
style, palette and enabled state. Handle a click with
`reply.activated(ids.reset)`. Pass `ids.radar` and `ids.reset` to
[`SetRadarState`](scene-graph.md#updating-a-scene-and-controls-together)
to change the pose and enable Reset in one `void` callback.

The example uses the registry's scene because it passes scene IDs between
the two APIs. A combined update can also edit a separate world scene and
a toolbar in its own scene. Only operations that use a node require it to
belong to the receiving scene.

Both supplied objects share the first error. If the scene rejects the group
addition, no artwork or controls are created. If the panel addition
fails, the radar group and artwork survive. For a shared scene that
needs cleanup, create the group with `scene.addGroup` before the scope
and keep its checked ID. On failure, check `scene.remove` on that group.
Removing the scene group also invalidates any attached controls.
Removing just `ids.bar` through `controls.remove` leaves the artwork
and scene group intact.

### Storage and application wrappers

`Control` is a variant of ordinary data values. The registry owns the
records, hierarchy, interaction state, layout and drawing caches. Fungl needs no virtual
control base class, RTTI-based dispatch or heap object per control.
Strings, lists, scene data and optional custom callbacks can still allocate.
Only applications that install a custom painter incur its type-erased
call when painting that target. Buttons store no command callbacks.

Use a slot and generation for indexed ID lookup, with registry ownership
checked as well. Keep IDs stable when storage grows or compacts. A removed
ID stays invalid even when the slot is reused. Keep storage layout private.
Start with parent, child and sibling links and a depth-first order rebuilt
on structural edits. Map private scene leaf IDs directly to targets. Measure
[picking, text preparation and uploads](#performance-checks) before
splitting records into arrays or sharing resolved styles by index.

Applications can map IDs to commands, ECS entities or their own
polymorphic widgets. A wrapper borrows the registry and holds an ID.
It can forward `setText` or dispatch an action to a callback. The
registry must outlive the wrapper. Removal can invalidate the ID sooner.
Every action has an `id`. An application can use a map of IDs to widgets
with virtual handlers. Dispatch after `route` returns, when editing the
tree is safe. Keep the handler alive through the call even if it removes
its control.

```cpp
template <typename Widgets>
auto Dispatch(const ui::Reply& reply, const Widgets& widgets) -> void
{
    if (!reply.action)
    {
        return;
    }

    const auto id = std::visit([](const auto& action) { return action.id; }, *reply.action);

    if (const auto it = widgets.find(id); it != std::end(widgets))
    {
        auto widget = it->second;
        widget->onAction(*reply.action);
    }
}
```

Here the map stores `std::shared_ptr` values. A command table or a simple
`if (reply.activated(save))` works without an object layer.

## Layout management

**`arrange` assigns a box. A layout decides how to divide it.** For
example, `controls.arrange(save, {20, 10, 120, 50})` places Save at
(20, 10) in its parent with a width of 100 and a height of 40. These
are left, top, right and bottom edges. The same box drives drawing,
picking, keyboard eligibility and accessibility.

With a layout, add children in the desired order and give the **parent**
the available space. Its layout supplies the children's boxes. Each
child can in turn manage its own children. Moving or resizing a
container never requires rebuilding its controls.

| Parent's layout | How it places visible children |
| --- | --- |
| None | The application calls `arrange` for each child. Useful for overlays, freely dragged panels and custom geometry. |
| `Row` | Left to right. Children can share surplus width and fill the row height. |
| `Column` | Top to bottom. Children can share surplus height and fill the column width. |
| `Grid` | Fill equal cells across each row, then start the next row. Distribute available width and height across the tracks. |

### A full-window layout

Here a root row fills the logical view, a column stacks the commands
and a grid places ordinary buttons. Neither initial placement nor a
window resize needs a call to `arrange`. The application can draw in
the transparent workspace using its [computed bounds](#reading-layout-bounds).

```cpp
struct WorkspaceIds
{
    ui::ControlId canvas, sidebar, save, tools, pencil, eraser;
};

[[nodiscard]] auto CreateWorkspace(ui::Controls& controls) -> std::expected<WorkspaceIds, fungl::Error>
{
    return fungl::update(controls, [&](auto& widgets)
    {
        WorkspaceIds ids;
        const auto root = controls.root();
        widgets.setLayout(root, ui::Row{.padding = 12, .spacing = 8});

        ids.canvas = widgets.add(root, ui::Group{});
        ids.sidebar = widgets.add(root, ui::Group{.layout = ui::Column{.spacing = 8}});
        widgets.setSizePolicy(ids.canvas, {.width = ui::expand(3, 160)});
        widgets.setSizePolicy(ids.sidebar, {.width = ui::expand(1, 120, 320.0F)});

        ids.save = widgets.add(ids.sidebar, ui::Button{"Save"});
        widgets.setSizePolicy(ids.save, {.height = ui::fixed(40)});

        ids.tools = widgets.add(ids.sidebar, ui::Group{.layout = ui::Grid{.columns = 2, .spacing = 6}});
        widgets.setSizePolicy(ids.tools, {.height = ui::expand()});
        ids.pencil = widgets.add(ids.tools, ui::Button{"Pencil"});
        ids.eraser = widgets.add(ids.tools, ui::Button{"Eraser"});
        return ids;
    });
}
```

The canvas gets three shares of **extra** width and the sidebar gets
one. Once the sidebar reaches 320, the canvas gets the rest. Save keeps
its height while the grid grows vertically. These are independent
command buttons. [Pixel Painter](#pixel-painter-toolbar) instead needs
one selection and one Tab stop for its tools.

### Which control supplies the box?

- **Root.** `setLayout(controls.root(), …)` uses the rectangle from
  (0, 0) to [`view.mapping.size()`](../src/ViewMapping.ixx) divided by
  [`view.scale`](#identity-and-layout) in logical units. Supply a new view
  on resize. A fixed logical size keeps its layout across presentation changes.
- **Embedded container.** Under a manual parent, arrange the container
  once at startup and again when its available rectangle changes.
  Under a managed parent, its size policy participates in that parent's
  layout. `setLayout` controls the children. `setSizePolicy` controls
  how the container itself fits its parent.
- **Ordinary children.** Any ordinary control can manage children,
  including a button containing a label. `Group` and `Panel` also
  accept the layout at creation. An empty transparent group is useful
  as a spacer or an application drawing slot. A container's own
  drawing and its child layout share the same local area.
- **[Attached controls](#attaching-to-a-scene).** A host supplies an
  origin and no intrinsic size. Skip this branch when measuring and
  arranging its logical parent. Call `arrange` on the attached control in
  host-local units. Its own layout places its children normally. The UI
  root itself rejects `arrange`.

Exactly one source controls a child's box. For a child added by
`ControlId` without a scene attachment, the parent layout takes precedence
over stored manual placement. Reject direct `arrange` on its managed
children with `InvalidOperation`. Clearing the layout
with `std::nullopt` restores manual placement. A child with no stored
box follows the [unplaced rules](#arrange-and-draw). Moving a child
changes which parent supplies its box. Its size policy travels with it.

### Size policies and alignment

Use [`SizePolicy`](#layout-values) independently on width and height.
`setSizePolicy` replaces the pair. Unspecified axes return to the
content default. The parent supplies a slot even when a child has no
intrinsic drawing.

| Axis policy | Preferred length | Behavior along a row or column |
| --- | --- | --- |
| `fixed(100)` | 100 | Minimum, preferred and maximum all equal 100. |
| `content()` | Measured content | Use the preferred length when possible. No share of extra length. |
| `expand(2)` | Measured content | Take two shares of extra length. `expand()` takes one. |
| `expand(1, 120, 320.0F)` | Content clamped to 120–320 | Grow to 320, then redistribute any unused share. |

`padding` insets the container. Use `.padding = 12` for four equal edges
or `.padding = ui::Insets{.left = 63, .right = 21}` for the uneven
[Instrument Panel header](../example/instrumentpanel/PanelLayout.cpp).
`spacing` goes only between visible participants. Hiding a child
removes its slot and gap. Disabling, clipping or covering it keeps both.

A row's main axis is horizontal. A column's is vertical. `main` places
the run when surplus remains. `cross` places each child on the other
axis. Start, center and end take zero, half and all of the free space
before the aligned object, respectively.

| Column 300 units wide, no padding | Save at its preferred width of 52 | Child with `.width = ui::expand()` |
| --- | --- | --- |
| `ui::Column{}` | Fills 300 | Fills 300 |
| `ui::Column{.cross = ui::Align::Start}` | Starts at 0 | Fills 300 |
| `ui::Column{.cross = ui::Align::Center}` | Starts at 124 | Fills 300 |
| `ui::Column{.cross = ui::Align::End}` | Starts at 248 | Fills 300 |

By default, stretch up to each child's maximum and center a smaller
child. Explicit `cross` keeps preferred breadth unless the child's
weight on that axis is positive. A weighted child fills up to its
maximum. Apply the requested alignment to any space left over.
Limit each breadth to the space available, even in a shortage.

### Choice items and grids

A `ChoiceGroup` always has **one outer box**. The parent layout assigns
it or the application supplies it with `arrange(id, box)` under a manual
parent or in a scene host. Both ordinary children and selectable items
use this local origin.

- `setLayout(id, layout)` places ordinary child controls.
- `setItemLayout(id, layout)` places the indexed items of a selector.
  Use a `Row` for equal widths, a `Column` for equal heights or a `Grid`
  for multiple rows. Passing `std::nullopt` restores the default row
  with no padding or gaps. Reject item layouts on other control kinds.

For example, [four radar ranges](#radar-range-buttons) share one row.
A 191-unit box with three 5-unit gaps leaves 44 units per button.
Arbitrary per-item rectangles are deferred.

A grid uses the requested column count, even on a partial last row.
Derive its row count from the visible participants. After padding and
gaps, divide each axis equally. Ordinary controls fill their cells up
to their maxima and center any smaller extent. Weight affects linear
layouts only. Selector items always fill their cells, including the
full breadth of an item row or column. `main` and `cross` have no
effect on item layouts. Hidden items leave the flow but keep their
original indices. Changing columns updates arrow navigation without
changing selection, identity or Tab order.

### Measure and arrange

Use the [Instrument Panel layout](../example/instrumentpanel/LinearLayout.cpp)
and its [limited-space tests](../test/LinearLayout.test.cpp) as a starting
point. The UI layout adds weights, unbounded expansion and grids.

**Measure from leaves to root.** Keep fractional dimensions. Compute
the preferred size and the minimum separately.

- A caption prefers its full logical width and the measured height
  of one line. For the [bitmap font](../src/TextLines.cpp) this is
  seven units at size eight.
  Its minimum width is the smaller of that width and the width of
  `...`. An empty label reserves one line. A swatch without text starts
  with a square of one line height. Include [caption padding and border
  space](#caption-placement) in both sizes. An empty group starts at
  zero. Give custom drawings a preferred size through their policy.
  Measuring never invokes a painter or inspects captured vertices.
- A row sums child widths and takes the largest height. Swap axes for
  a column. Equal grid tracks use the largest cell requirement times
  the track count. An equal item row or column uses the largest item
  along its main axis for every slot. Include gaps and layout padding
  once. Skip manually placed children, including branches with a scene
  host. Empty layouts need only padding.
- Use the larger of the control's own and its children's requirements
  on each axis. A caption and a child layout can overlap. For a button
  with a title and shortcut in one row, give the button a name and put
  **both** captions in child labels. Apply the button's reserved border
  to that layout as well.
- Raise the minimum to the policy minimum, then cap it at the policy
  maximum. Clamp the explicit or measured preference to those limits.
  The default maximum is unlimited, even for a container of fixed
  children. A fixed size takes precedence over content measurements.

**Arrange from root to leaves.** Start a row or column at the clamped
preferred lengths and subtract the gaps from the available length.

1. Share surplus in proportion to positive weights. Remove capped
   children and repeat until all space or capacity is used.
2. In a shortage, shrink the weighted children to their minima first,
   then the remaining children to theirs. Within each group distribute
   the deficit in proportion to the room above each minimum. This lets
   an expanding title shorten before adjacent command buttons do.
3. If the minima still do not fit, compress weighted minima toward zero
   in proportion to their lengths. Only then compress the remaining
   minima and gaps proportionally, including fixed children. Equal
   tracks compress together with their gaps and stay equal. An empty
   inner box yields empty child boxes.

Compute each shared edge once. Keep the [exact logical edges](#fractional-bounds-and-hit-testing)
for layout and input. Put any arithmetic remainder at the final edge.

For example, put an expanding **Untitled drawing** label next to
**Undo**, **Clear** and **Export** in a row with 4 units each of
padding and spacing. With the default bitmap theme the title prefers
190 units and the buttons need 52, 64 and 76. The row fits at 402.
At 246 the title shows only `...` (34 units) and the buttons still
fit. Below that, their captions start to shorten too.

Increase a six-column grid's width by 60 while holding
padding and spacing constant. Each column gains 10 units. Scaling the
grid's scene ancestor instead changes its projection and leaves the
logical column widths alone.

## Inherited style and palette

Every control starts with a built-in appearance. Use `ui::Style` for
geometry and typography and `ui::Palette` for colors by role. The
built-in painter uses both with the target's current state.

Resolve each property separately along the UI parent chain. A control
added by scene ID inherits from the UI root. Changing the scene host
with `attach` leaves the UI path intact. In this example the toolbar
sets a corner radius, Save chooses mint text and its child shortcut
requests a smaller font.

```cpp
[[nodiscard]] auto StyleSaveBar(ui::Controls& controls, SaveBar bar) -> std::expected<void, fungl::Error>
{
    constexpr fungl::Color cyan{.g = 1, .b = 1};
    constexpr fungl::Color mint{.r = 0.35F, .g = 0.95F, .b = 0.76F};
    constexpr ui::Style style{.borderWidth = 2.0F, .fontSize = 16.0F};
    constexpr ui::Palette palette{.foreground = cyan};

    return fungl::update(controls, [&](auto& widgets)
    {
        widgets.setStyle(controls.root(), style);
        widgets.setPalette(controls.root(), palette);
        widgets.setStyle(bar.toolbar, {.cornerRadius = 8.0F});
        widgets.setPalette(bar.save, {.foreground = mint});
        widgets.setStyle(bar.shortcut, {.fontSize = 12.0F});
    });
}

[[nodiscard]] auto StyleDialog(ui::Controls& controls, ui::ControlId dialog)
    -> std::expected<void, fungl::Error>
{
    constexpr fungl::Color light{.r = 0.94F, .g = 0.95F, .b = 0.97F};
    constexpr fungl::Color dark{.r = 0.10F, .g = 0.12F, .b = 0.16F};

    return fungl::update(controls, [&](auto& widgets)
    {
        widgets.setPalette(dialog, ui::PaintKind::Panel, {.surface = light, .foreground = dark});
        widgets.setStyle(dialog, ui::PaintKind::Panel, {.cornerRadius = 24.0F, .borderWidth = 0.0F});
        widgets.setStyle(dialog, ui::PaintKind::Button, {
            .padding = ui::Insets{.left = 8, .top = 4, .right = 8, .bottom = 4}});
    });
}
```

The first example resolves the following values.

| Resolved property | Root | Toolbar | Save | Shortcut |
| --- | --- | --- | --- | --- |
| Font size | 16 | 16 | 16 | **12** |
| Border width | 2 | 2 | 2 | 2 |
| Corner radius | 4 | **8** | 8 | 8 |
| Foreground | Cyan | Cyan | **Mint** | Mint |

### Styling a control kind

`StyleDialog` gives the dialog panel and its nested panels a light
surface, dark text and round corners. Buttons keep their own colors
and corners. The last call pads the caption of every button in the
dialog. The same rule can start at a transparent group or the UI root.

Use `setStyle(id, kind, style)` or `setPalette(id, kind, palette)` to
target a [`PaintKind`](#style-palette-and-inspection) throughout that
subtree, including `id` itself if it matches. `ChoiceItem` targets the
items of selectors. A `Group` can carry rules for descendants even
though it has no drawing. For each field, stop at the first value.

1. At the control itself, check the general override first, then the
   matching kind. A local edit wins over a theme applied at that node.
2. Visit ancestors nearest first. At each one check the matching kind,
   then its general override. A nearer ancestor wins even when a more
   distant one specifies the kind.
3. Use the [registry default](#resolved-values). General `padding` and
   `captionAlign` apply only to the control where they were set. Only
   rules for a matching kind can supply those fields from an ancestor.
   Child labels also follow the [caption rules](#drawing-a-control)
   for the surface they occupy.

### Editing a theme

- `setStyle` and `setPalette` each **replace one local set of properties**.
  General settings, each kind and each item have separate sets. Omitted
  fields resume lookup. Explicit zero and fully transparent colors count
  as values. `controls.setPalette(bar.save, {})` clears Save's general
  colors. `controls.setStyle(dialog, ui::PaintKind::Button, {})` clears
  only the button rule on that dialog.
- `info(id)` returns a snapshot. Its `style` and `palette` contain only
  that control's general settings. `stylesByKind` and `palettesByKind`
  hold the local rules. To change one property, edit the corresponding
  copy and pass it back to the setter.
- `style(id)` and `palette(id)` return the [resolved values](#resolved-values)
  used for layout and painting. In the example, Save's local `fontSize`
  is empty and its resolved `fontSize` is 16. Changing the root font
  size to 20 changes Save to 20. Shortcut keeps its local 12.
- Cache resolved properties. On a change, resolve affected descendants
  and repaint only when their drawing inputs change. A panel's `surface`
  can change without repainting any default button. A custom painter can
  read every exposed field, so any change to its resolved values matters.
  Changing the root foreground leaves Save's mint override intact.
  Changing the toolbar's font size leaves Shortcut at 12. Explicit
  boxes stay put. Text metrics can resize content-sized controls and
  move their siblings.
- Compare local overrides when deciding whether a setter changed anything.
  Setting a local color equal to today's inherited color pins it through
  future theme changes. Include the [effective caption color](#drawing-a-control)
  in repaint decisions. Checking a parent toggle can change a child
  label's text color even when its resolved palette stays the same.

### Palette overrides for choice items

Pass the selector ID to set its palette or `{id, index}` to change
just one item. Both the checked and scoped APIs accept the same
[targets](#identity-and-layout). The [Pixel Painter example](#create-the-toolbar)
sets a coral accent on Eraser while Pencil uses the toolbar's mint.

| Lookup order for each color | Example |
| --- | --- |
| Item override | `widgets.setPalette(ui::Target{tools, 1}, {.accent = coral})` |
| Selector general override, then its `ChoiceItem` rule | `widgets.setPalette(tools, {.foreground = white})` |
| Each ancestor's `ChoiceItem` rule, then its general override | `widgets.setPalette(toolbar, ui::PaintKind::ChoiceItem, {.focus = gold})` |
| Registry default | The built-in theme supplies the remaining roles. |

The item override belongs to the slot at that index. `setItem` can
replace a compact caption or swatch without losing its overrides.
`widgets.setPalette(ui::Target{tools, 1}, {})` clears just that slot.
Group edits leave item overrides in place. Ordinary children of the
selector inherit from the selector. A swatch's actual ink always
comes from `ChoiceItem::swatch`.

The item shares its selector's resolved style and painter.
`palette(id)` reads the selector's resolved colors, including matching
`ChoiceItem` rules. `palette({id, index})` additionally checks the item
override first. Read local overrides from `info(id)` using `palette`,
`palettesByKind` and `itemPalettes[index]`.

### State inherited from parents

Hiding a parent hides its subtree. Disabling a parent leaves its visible
controls drawn and blocks their activation. Each descendant keeps its
own local flags. Disable Undo when its history is empty, disable the
toolbar, then enable the toolbar again. Undo stays disabled.

Hiding or disabling a control cancels a press anywhere in its subtree
immediately, even if the application restores it before the next sync.
The same rule applies when an item becomes hidden or disabled during
its own press. A late release cannot fire the canceled action.

In the snapshot returned by `info(id)`, `flags` describes local settings.
`effectiveFlags` combines disabled and hidden flags along the control
path. Picking also checks actual scene visibility, clipping and overlap.
Captions, names, checked values and selection belong to individual
controls. The registry determines hover, capture and focus per target.

### Faces and control options

The earlier draft used `Face` for custom drawing and `ControlOptions`
for setup. The API separates those responsibilities.

| Earlier draft | Proposed API |
| --- | --- |
| `add(sceneParent, value, ControlOptions)` | Use `add(sceneParent, value)` to keep the existing scene placement or `add(controlParent, value)` to follow another control. Set local properties on the returned ID. |
| `ControlOptions::accent` | `setPalette(id, {.accent = color})` |
| A separate result check after every setter | Keep direct calls for individual errors or use `fungl::update(controls, callback)` to check related changes together. |
| Painter that changes only one item's colors | `setPalette(ui::Target{group, index}, palette)` |
| `Face`, `FaceState` | `PaintContext` and `ControlState` give the painter resolved inputs for one draw. |
| `FacePainter`, `ControlOptions::face` | Optional `ControlPainter` installed with `setPainter` on one control. |
| `ChoiceOption`, `options`, `setOption`, `Target::option` | `ChoiceItem`, `items`, `setItem`, `Target::item` |
| `ToggleStyle::Button` | Use `Toggle` with the default button presentation. |
| `std::get_if` on `Reply::action` | The same variant remains available alongside `activated`, `toggled` and `chosen`. |
| `sync` inside `route`, `focus`, `activate` and `accessibility` | Check placement and eligibility without painting. Call `sync` before drawing and inspect its [paint failures](#sync-failures). |
| Global creation order | Depth-first control order by default, with an optional host override. |
| One application-supplied box per control or choice item | Assign one outer box per control, manually or through a parent layout. Use `setItemLayout` for its choices. |
| `setOption` to change a caption | Use `setText({id, index}, text)` to preserve the item's other properties. |
| Application helpers reading window size and density | `ui::View::fromWindow(window)` reads the mapping and computes the UI scale. Store the hit test on `Controls`. |
| `ui::Announce` | Keep the status callback in the application or platform adapter. |

## Public API

The control types below belong to `fungl::ui`. The [update overloads](#update-overloads)
belong to `fungl`. Private storage and implementation details are omitted.
Fallible operations use
[`std::expected` and the existing `fungl::Error`](../src/Error.ixx).
Sets of on/off options use [`EnumFlags`](../src/EnumFlags.ixx).
The declarations omit DLL linkage. For shared Windows builds follow the
[scene module's convention](../src/scene/NodeId.ixx) for `export extern "C++"`.
Apply `extern "C++"` also to the unexported resolved records used in
public return types. Check imports and linking from a separate application.

### Layout values

The registry stores [layout rules](#layout-management) as ordinary
values. The functions below construct policies for a single axis.

```cpp
enum class Align : std::uint8_t
{
    Start,
    Center,
    End
};

struct Insets
{
    float left{};
    float top{};
    float right{};
    float bottom{};
};

struct Padding : Insets
{
    constexpr Padding(float all = 0) noexcept : Insets{all, all, all, all}
    {
    }

    constexpr Padding(Insets sides) noexcept : Insets{sides}
    {
    }
};

struct Row
{
    Padding padding{};
    float spacing{};
    Align main{Align::Start};
    std::optional<Align> cross{};
};

struct Column
{
    Padding padding{};
    float spacing{};
    Align main{Align::Start};
    std::optional<Align> cross{};
};

struct Grid
{
    std::size_t columns{1};
    Padding padding{};
    float spacing{};
};

using Layout = std::variant<Row, Column, Grid>;

struct AxisPolicy
{
    float minimum{};
    std::optional<float> preferred{};
    std::optional<float> maximum{};
    float weight{};
};

[[nodiscard]] constexpr auto fixed(float length) -> AxisPolicy;
[[nodiscard]] constexpr auto content(float minimum = 0, std::optional<float> maximum = {}) -> AxisPolicy;
[[nodiscard]] constexpr auto expand(float weight = 1, float minimum = 0, std::optional<float> maximum = {})
    -> AxisPolicy;

struct SizePolicy
{
    AxisPolicy width{};
    AxisPolicy height{};
};
```

`Padding` intentionally accepts a number for uniform insets and
`Insets` for named edges. This makes `.padding = 12` unambiguously
set all four sides. A vacant `cross` stretches the children.

A vacant `preferred` uses measured content and a vacant `maximum` has
no upper limit. Weight zero opts out of surplus on the main axis.
`SizePolicy{}` uses `content()` on both axes. Validate finite, nonnegative
dimensions, insets, spacing and weights, ordered limits and a positive
column count. `expand` requires a positive weight. Reject invalid
values at the checked call or scoped update before replacing the old policy.

### Values

```cpp
struct Group
{
    std::optional<Layout> layout{};
};

struct Panel
{
    std::optional<Layout> layout{};
    bool solid{true};
};

struct Label
{
    std::string text{};
    std::string name{};
};

struct Button
{
    std::string text{};
    std::string name{};
};

struct Toggle
{
    std::string text{};
    std::string name{};
    bool checked{};
};

enum class ControlFlags : std::uint8_t
{
    None = 0b00000000,
    Disabled = 0b00000001,
    Hidden = 0b00000010
};

struct ChoiceItem
{
    std::string text{};
    std::string name{};
    std::optional<Color> swatch{};
    EnumFlags<ControlFlags> flags{};
};

enum class ChoiceMode : std::uint8_t
{
    Buttons,
    Radio
};

struct ChoiceGroup
{
    std::string name;
    std::vector<ChoiceItem> items;
    std::optional<std::size_t> selected{0};
    ChoiceMode mode{ChoiceMode::Radio};
};

using Control = std::variant<Group, Panel, Label, Button, Toggle, ChoiceGroup>;
```

Text and accessible names are owned UTF-8. A label can start empty or
supply a stable name, as in `ui::Label{"VIEW", "Preview"}`. An empty
name follows the caption. Buttons and toggles require a caption or an
explicit accessible name at creation and after each edit. For a button
composed of child labels, use `ui::Button{.name = "Save"}`. An explicit
name such as **Pause** stays stable when the caption changes to **Resume**.

Both `controls.add(parent, value)` and `widgets.add(parent, value)` use the
same control values. Put required data in the value. Use setters for
local overrides and application factories for recurring combinations.
Visitors over `Control` should have a fallback for future control kinds.

A `ChoiceGroup` requires a name and at least one item. Its `name` is the
same property updated by `setName`. Selection defaults to index zero.
Supply `.selected = std::nullopt` or call `setSelected(id, std::nullopt)`
to show no selection, for example when a custom zoom matches no preset.
A present index must be in range. The first subsequent choice reports an
empty `previous` and a concrete `selected`. Clicking the selected item
again still returns `Chosen`. Setters stay silent.
Each item needs a caption or a named swatch. A swatch's color belongs to
the artwork. Changing the UI palette leaves the ink colors intact.

Use `setText({tools, eraser}, "E")` for a caption change. It preserves
the item's name, swatch, flags and palette. Use `setItem(id, index, item)`
to replace the entire `ChoiceItem` in that slot. Its separate palette
stays attached to the index. Validate the resulting item before either
edit takes effect. Create a new selector to change membership or order.

Hiding or disabling an item preserves its index and any existing
selection. The selector's effective flags apply to every item together
with the item's own flags. `ChoiceMode` determines keyboard navigation
and accessible roles. A painter can give either mode its own appearance.

### Identity and layout

```cpp
struct Target;

class ControlId
{
public:
    ControlId() noexcept;
    [[nodiscard]] auto operator==(const ControlId&) const noexcept -> bool;
    [[nodiscard]] operator Target() const noexcept;
};

struct Target
{
    ControlId id;
    std::optional<std::size_t> item{};

    [[nodiscard]] auto operator==(const Target&) const noexcept -> bool = default;
};

struct View
{
    Size size;
    ViewMapping mapping;
    float pixelDensity{1};
    float scale{1};

    [[nodiscard]] static auto fromWindow(const Window& window) -> std::expected<View, Error>;
};
```

A `ControlId` is an opaque, copyable handle local to one `Controls`
instance. Its default value is invalid. Generation checks prevent a stale
handle from addressing a replacement. Store IDs in application state for
the session. Persist meaningful values such as the selected range.
The module specializes `std::hash` for `ControlId` and `Target`, so both
can be map keys. An [accessibility adapter](#accessibility) needs that to
assign its own platform IDs.

A `ControlId` converts to `Target{id}` with no item index. The conversion
is one-way. Tree operations always take control IDs. Use `{id, index}`
to address a particular item. The index stays stable as a palette
changes from six columns to three.

| Operation | Pass `id` | Pass `{id, index}` |
| --- | --- | --- |
| `setName`, `setEnabled`, `setVisible` | Change the control, including a selector as a whole | Change one item's local property |
| `setText` | Change a label, button or toggle caption | Change one item's caption |
| `setPalette`, `palette` | Set local or read resolved control colors | Set local or read resolved item colors |
| `bounds` | Read the control's outer box | Read the item's box |
| `focus`, `activate` | Address a button or toggle | Address an individual choice |

Only a selector accepts an index. Require an in-range index for item
operations. A selector has no caption or action of its own. Use its
name for accessibility and address an item for focus or activation.

`View::fromWindow(window)` checks `window.size()`, `window.viewMapping()`,
`window.pixelDensity()` and `window.displayScale()`. Forward any error.
For offscreen targets or tests construct a `View` directly. Refresh the
view on a size, mapping, density or display scale change. Install the
[application hit test](#routing-one-event) once on `Controls`.

**UI units and pixels.** `pixelDensity` counts device pixels per window
unit. `scale` converts a UI layout unit to a root mapping unit. Both
must be finite and positive. Follow the [window sizing rules](../README.md)
for a window without a fixed logical size.

- Use `displayScale() / pixelDensity()` as the default `scale`. At 150%
  display scale and density 1, a 100-unit button spans 150 window units.
  At density 1.5 and display scale 1.5 it spans 100 window units and
  the same 150 device pixels. Apply the scale once on the UI root.
- With fixed logical sizing, default to 1 and let the mapping handle
  the fit. The `ViewMapping::logicalSize()` accessor returns the
  stored `std::optional<Size>`. Comparing the two extents cannot detect
  a fixed size when they happen to match.
- Scene attachments start in host coordinates. They inherit their host's
  transform. An overlay outside the UI root may need the same scale set on
  its own group. Content under `contentNode` already follows its control.
  Pixel Painter uses its own window fit and explicitly sets `scale = 1`.
- A mapping reflects the render state active when it was read. If drawing
  applies an additional camera or viewport, apply that state to the mapping
  used for input and sync as well. See [the counter](#a-complete-counter).

### Style, palette and inspection

`Style` and `Palette` are the two appearance types applications use.
Set fields locally or supply a rule for [one control kind](#styling-a-control-kind).
An empty `Style{}` or `Palette{}` clears the chosen set of overrides.

```cpp
enum class PaintKind : std::uint8_t
{
    Panel,
    Label,
    Button,
    Toggle,
    ChoiceItem
};

struct Style
{
    std::optional<float> cornerRadius{};
    std::optional<float> borderWidth{};
    std::optional<float> fontSize{};
    std::optional<Padding> padding{};
    std::optional<Align> captionAlign{};
};

struct Palette
{
    std::optional<Color> surface{};
    std::optional<Color> background{};
    std::optional<Color> foreground{};
    std::optional<Color> accent{};
    std::optional<Color> accentForeground{};
    std::optional<Color> border{};
    std::optional<Color> hovered{};
    std::optional<Color> pressed{};
    std::optional<Color> disabled{};
    std::optional<Color> disabledBackground{};
    std::optional<Color> focus{};
};

struct ControlInfo
{
    Control value;
    std::optional<ControlId> parent;
    std::optional<scene::NodeId> sceneParent;
    std::string name;
    EnumFlags<ControlFlags> flags;
    EnumFlags<ControlFlags> effectiveFlags;
    std::optional<Layout> layout;
    std::optional<Layout> itemLayout;
    SizePolicy sizePolicy;
    std::optional<Bounds> manualBounds;
    Style style;
    Palette palette;
    std::map<PaintKind, Style> stylesByKind;
    std::map<PaintKind, Palette> palettesByKind;
    std::vector<Palette> itemPalettes;
    bool customPainter{};
};
```

Metrics use logical units. Reject nonfinite values, negative dimensions
and nonpositive font sizes. Use `Style{.padding = 12.0F}` for uniform
caption padding or name individual sides with `Insets`.

`info` returns a snapshot that remains readable after removal. `parent`
identifies the UI parent. `sceneParent` holds the borrowed group's ID
only while the control is directly attached to it. Each child records
only its own attachment. `manualBounds` gives the stored manual box
for the current host or, when detached, the UI parent. It remains
available when hidden or under automatic layout. Read current
placement separately with `bounds`. Kind maps omit empty overrides.
`itemPalettes` has one entry per original selector index, including
hidden items, and is empty for other controls.

The explicit `name` can be empty when the caption supplies it. Any
`name` member of the control value reflects the same property.
`customPainter` records whether a painter is installed. The registry
keeps the callback and its captures. `Group::layout` and
`Panel::layout` initialize the same property as `setLayout`. Their
snapshot values follow later edits. Layout and size policies are local.

#### Resolved values

The registry caches the result of [inheritance](#inherited-style-and-palette).
The following records show the field types and built-in defaults used by
`style(id)`, `palette(target)` and `PaintContext`. Define them in
the module interface without exporting their names. Callers can use
`auto` and read each field directly after checking the result.

```cpp
struct ResolvedStyle
{
    float cornerRadius{4};
    float borderWidth{1};
    float fontSize{16};
    Padding padding{};
    Align captionAlign{Align::Center};
};

struct ResolvedPalette
{
    Color surface{.r = 0.08F, .g = 0.10F, .b = 0.15F};
    Color background{.r = 0.15F, .g = 0.19F, .b = 0.27F};
    Color foreground{.r = 0.96F, .g = 0.98F, .b = 1};
    Color accent{.r = 0.35F, .g = 0.85F, .b = 0.95F};
    Color accentForeground{.r = 0.04F, .g = 0.06F, .b = 0.10F};
    Color border{.r = 0.35F, .g = 0.39F, .b = 0.45F};
    Color hovered{.r = 0.96F, .g = 0.98F, .b = 1, .a = 0.12F};
    Color pressed{.r = 0.04F, .g = 0.06F, .b = 0.10F, .a = 0.40F};
    Color disabled{.r = 0.62F, .g = 0.66F, .b = 0.73F};
    Color disabledBackground{.r = 0.15F, .g = 0.19F, .b = 0.27F};
    Color focus{.r = 1, .g = 1, .b = 1};
};
```

#### Caption placement

Labels default to `Align::Start` (left). Buttons, toggles and choice
items default to `Align::Center`. Set `captionAlign` to start, center
or end for horizontal placement. Center every caption vertically.
Reserve the following space on **each edge**, even when idle.

| Drawing | Reserved width on one edge |
| --- | --- |
| Label | Zero |
| Panel | `borderWidth` for its surface |
| Button, toggle, choice item | Zero for a zero border, otherwise `borderWidth + 2` |

This keeps the caption still when a border grows. For example, the
bitmap word **Save** at size 16 measures 46 × 14. The default button
reserves 3 on every side, so its preferred box is 52 × 20.

Inset the text by the reserved border and then `Style::padding`.
Default caption padding is zero. Inset a button or toggle's child
layout by the same reserved border and its own layout padding. Give
that layout the desired extra padding when composing a button from
labels. A panel's layout uses its layout padding directly. Manual
coordinates, the control's hit box and the origin of any content
node stay unchanged. A control's own caption draws underneath its
children and takes no slot in their layout.

### Font sizing

Use one typeface per registry. The bitmap font has a base line spacing
of 8 units and a default `fontSize` of 16. A loaded font uses its creation
size as both base size and registry default. Keep the default separate
from overrides so clearing the root style restores it.

The loaded font keeps the layout face at its original size. It creates
up to two additional faces on demand for the most recently used raster
sizes. Alternating between two sizes reuses their glyphs. Each caption
still uses its exact projected size.

A loaded font also remembers up to 64 short, single-line captions at
non-default raster scales. Repeated captions with the same text and
exact scale can share a prepared layout across controls and colors.
At a new scale, the font rasterizes the caption and reuses a previous
mask only when its dimensions and every pixel match. This lets a
renderer reuse the uploaded texture without rounding text sizes.

Use `fontSize / baseSize` for caption layout and drawing. For example,
12 units on the bitmap font means a scale of 1.5. Keep fractional sizes
through measurement, centering and clipping. For a loaded font, multiply
the [projected raster scale](#arrange-and-draw) by this ratio once.
Validate the full text, measure candidate prefixes at UTF-8 boundaries
without rasterizing them and prepare only the fitted caption. Use
[`Font::measure`](../src/Font.cpp) or bitmap metrics for probes.
[`Text::size`](../src/Text.cpp) can prepare a new mask for every probe.
Try the full caption first. If it is too wide, append `...` to the
longest prefix that fits with the dots. Omit the caption when neither
the full text nor the dots fit, or when the available height is too
small. Retain the accessible name. Test the logical text area after
insets, including at a fractional preferred width.
Translate those metrics into the [paint canvas](#fractional-bounds-and-hit-testing)
before applying its fit so rounding that canvas cannot truncate a caption.

[`Text::measure(text)`](../src/Text.ixx) measures an unscaled caption
without rasterizing it. For a loaded font, [`Font::size()`](../src/Font.ixx)
gives the base size. [`DrawList::draw(object, transform)`](../src/DrawList.ixx)
applies a local transform while preserving the current clip, shader and
blend state.

### Drawing a control

```cpp
enum class ControlState : std::uint8_t
{
    None = 0b00000000,
    Hovered = 0b00000001,
    Pressed = 0b00000010,
    Focused = 0b00000100,
    Checked = 0b00001000,
    Disabled = 0b00010000
};

struct PaintContext
{
    Target target;
    PaintKind kind;
    std::string_view text;
    std::optional<Color> swatch;
    EnumFlags<ControlState> state;
    Size size;
    float rasterScale{1};
    ResolvedStyle style;
    ResolvedPalette palette;

    [[nodiscard]] auto captionColor() const -> Color;
    auto drawCaption(DrawList& list, Bounds box, Align align) const -> void;
    auto drawDefault(DrawList& list) const -> void;
};

using ControlPainter = std::function<void(DrawList&, const PaintContext&)>;
```

**Default drawing.** A panel draws `surface`, normal border and rounded
corners in every state. A label draws only its caption. For buttons,
toggles and choice items, choose the normal or checked row first.
`Checked` applies to a checked toggle and the selected item. Apply the
first matching state in the table below the two base rows. Disabled
takes priority over pressed, then hovered. A target looks pressed while
releasing would activate it.

| State | Fill | Caption | Border |
| --- | --- | --- | --- |
| Normal | `background` | `foreground` | `border` |
| Checked | `accent` | `accentForeground` | `accent` |
| Disabled | Mix 80% toward `disabledBackground` | `disabled` | Mix 55% toward opaque `pressed` |
| Pressed | Composite `pressed` over the base fill | Keep base color | Opaque `pressed` |
| Hovered | Composite `hovered` over the base fill | Keep base color | Opaque `hovered` |

- Overlays preserve the underlying checked or status color at the
  default alpha. Pair a dark `accent` with a light `accentForeground`.
  Choose `disabled` and `disabledBackground` together. A button with a
  custom fill still fades toward the theme's disabled background.
- Increase a nonzero `borderWidth` by two units when checked or pressed,
  otherwise by one on hover. A zero border leaves the swatch feedback
  described below available. Draw `focus` independently
  of the border. Allow three units around the outer focus ring. A later
  sibling or viewport can cover it.
- A swatch always shows its actual ink color. Use light or dark text
  according to the swatch, with `disabled` for disabled text. Draw
  an inset selection mark. With a zero border, use a one-unit inset
  edge for hover, press and disabled feedback. Limit edge decoration
  to leave visible ink, even for small swatches. Never tint the ink.
- On a panel, a label takes the panel's resolved foreground unless a
  closer foreground or matching `Label` rule applies. At the panel
  itself its `Label` rule takes precedence over the panel caption color.
  A nearer panel supersedes a more distant `Label` color rule.
- A button or toggle forms a boundary for `Label` rules from above it.
  Labels inside it use its font size and current caption color unless
  the label, an intervening control or a matching rule on the button
  or toggle overrides them. This makes a shortcut follow the checked
  color `accentForeground`. A disabled label always uses `disabled`.
  For text outside the surface, use an explicit foreground or a sibling.

`palette(id)` is independent of interaction state. The label's paint
context folds its inherited caption color into `foreground` for this
draw. `captionColor()` and `drawDefault` compute colors from the current
context, including edits to a copy made by a [custom painter](#a-custom-painter).
Edits to one drawing never change descendants' resolved properties.

**Custom drawing.** Install a painter for exceptional cases. A painter
is local to its control. A selector calls it once per item being painted,
with the index in `target.item`. An empty painter restores the default.
Call `context.drawDefault(list)` to draw the built-in appearance once
without invoking the custom painter recursively, then add decoration.
For an icon and text, reserve space for the icon, then pass the remaining
local canvas rectangle to `context.drawCaption(list, box, align)`.
This helper draws only the fitted caption with its font and current
caption color. It treats `box` as the final text area, applies no
additional padding or border and centers vertically. A replacement
painter supplies all feedback, including the focus ring. This lets the
panel keep its [inner ring](../example/instrumentpanel/PanelButton.cpp).
`Group` is structural and has no drawing callback.

- Draw from the top left of the local canvas. The registry
  [fits the canvas to the precise box](#fractional-bounds-and-hit-testing).
  For loaded fonts, include the [caption scale](#font-sizing) when
  setting `Text::rasterScale` from the context.
- `sync` repaints when content, interaction, size, raster scale, resolved
  appearance or the painter changes. Call `invalidate(id)` for changes
  to external data read by the callback.
- The draw list, context and text bytes are borrowed during the call.
  Copy any text needed later. Keep captured references alive until
  replacement, removal or registry destruction. Leave the scene and
  controls unchanged during painting. The same
  [callback restrictions](#ownership-and-errors) apply to application
  hit tests.

### Actions and interaction state

```cpp
struct Activated
{
    ControlId id;
};

struct Toggled
{
    ControlId id;
    bool checked{};
};

struct Chosen
{
    ControlId id;
    std::optional<std::size_t> previous{};
    std::size_t selected{};
};

using Action = std::variant<Activated, Toggled, Chosen>;

enum class TabPolicy : std::uint8_t
{
    Wrap,
    Leave
};

enum class TabExit : std::uint8_t
{
    None,
    Forward,
    Backward
};

struct ControlHit
{
    Target target;
    Point local;
    bool enabled{};
};

struct Reply
{
    bool handled{};
    std::optional<Action> action{};
    std::optional<ControlHit> controlHit{};
    std::optional<scene::Pick> hit{};
    TabExit tabExit{TabExit::None};

    [[nodiscard]] auto activated() const noexcept -> std::optional<ControlId>;
    [[nodiscard]] auto activated(ControlId id) const noexcept -> bool;
    [[nodiscard]] auto toggled(ControlId id) const noexcept -> std::optional<bool>;
    [[nodiscard]] auto chosen(ControlId id) const noexcept -> std::optional<std::size_t>;
};

struct Interaction
{
    std::optional<Target> hovered{};
    std::optional<Target> focused{};
    std::optional<Target> pressed{};
    bool armed{};
};
```

The queries inspect the same optional `Action` and never consume it.
Apply the action once. For a large set of commands, check the optional
returned by `activated()` and look up its ID in an application-owned
command map.

| Query | Successful match | Other replies |
| --- | --- | --- |
| `activated()` | ID of the button in `Activated` | `std::nullopt` |
| `activated(id)` | `true` for `Activated` on that button | `false` |
| `toggled(id)` | New checked value, including `false` | `std::nullopt` |
| `chosen(id)` | Selected item index, including `0` | `std::nullopt` |

An `if (auto checked = reply.toggled(id))` condition tests whether a value
is present. Use `*checked` for the value. Inspect the `Chosen` alternative
of `reply.action` to read the prior selection. `previous` is empty when
the group had no selection. A user choice always supplies a concrete
`selected` index. `handled` tells the host when to stop routing the
original input.

On a pointer event, `controlHit` identifies the front control or the
target captured by that pointer. `local` is measured from the target
box's top left in layout units and can be outside it during capture.
The registry has already accounted for the mapping, scene transforms
and any UI scale. Pass the original window position to `route`.
`enabled` tells a host gesture handler whether the target accepts input.
`hit` is reserved for an application scene leaf. At most one of these
two fields is present. Key events and programmatic activation have
neither. See [routing one event](#routing-one-event) for examples.

**Setters are silent.** Shortcuts, undo and rejected changes can update
controls without triggering the same command again. Setting the same
local value does nothing, so an application can copy its whole model into the
controls from [one function](#refresh-from-the-model) after every change.
The panel needs this because shortcuts, the wheel, steering and Reset all
change values that its controls display.

**Selecting the current item still returns `Chosen`.** Compare
`previous` with `selected` if only a change matters. In
[Pixel Painter](../example/pixelpainter/Painter.cpp), clicking red while
erasing returns to Pencil even if red was already selected. Suppressing
that event would leave the eraser active.

`interaction()` reports the last interaction state including immediate
cancellations. A layout or stacking edit is reflected after the next
placement check. During pointer capture `hovered` can differ from
the captured target returned in `controlHit`.

### Accessibility types

```cpp
enum class Role : std::uint8_t
{
    Label,
    Button,
    ToggleButton,
    Group,
    RadioGroup,
    RadioButton
};

enum class AccessibleState : std::uint8_t
{
    None = 0b00000000,
    Disabled = 0b00000001,
    Focused = 0b00000010,
    Checkable = 0b00000100,
    Checked = 0b00001000
};

struct AccessibleNode
{
    Target target;
    std::optional<Target> parent;
    Role role;
    std::string name;
    Bounds bounds;
    EnumFlags<AccessibleState> state;

    [[nodiscard]] auto operator==(const AccessibleNode&) const -> bool = default;
};
```

### Frame report

```cpp
struct PaintFailure
{
    Target target;
    std::string name;
    Error error;
};

struct SyncReport
{
    std::vector<PaintFailure> failures;
    std::vector<ControlId> unplaced;
};
```

A successful `sync` means the scene is ready to draw. Each entry in
`failures` identifies a drawing that could not be refreshed and owns
the original error. Both vectors are usually empty.

`unplaced` lists controls missing a required manual box, once each in
UI tree order. For example, adding a button to a root without
a layout reports that button until the application calls `arrange`.
Report the container when a layout lacks its area. Its managed children
obtain their boxes from that layout. Skip hidden branches, the root,
manual groups that need only an origin and controls with an explicitly
empty box. Clipping and occlusion never cause an entry. See
[how controls get their boxes](#arrange-and-draw).

### Update

`fungl::update` lends the callback a `ui::Update&`. Pass it by
reference to helpers such as [`SetToolbarMetrics`](#arrange-on-startup-and-resize).
Never retain it, capture it in a painter or return a reference to it.

```cpp
class Update
{
public:
    Update(const Update&) = delete;
    Update(Update&&) = delete;
    auto operator=(const Update&) -> Update& = delete;
    auto operator=(Update&&) -> Update& = delete;

    [[nodiscard]] auto failed() const noexcept -> bool;
    [[nodiscard]] auto add(ControlId parent, Control value,
                           std::source_location where = std::source_location::current()) -> ControlId;
    [[nodiscard]] auto add(scene::NodeId parent, Control value,
                           std::source_location where = std::source_location::current()) -> ControlId;
    [[nodiscard]] auto contentNode(ControlId id,
                                   std::source_location where = std::source_location::current()) -> scene::NodeId;
    auto attach(ControlId id, std::optional<scene::NodeId> host,
                std::source_location where = std::source_location::current()) -> void;
    auto move(ControlId id, ControlId parent, std::optional<ControlId> before = {},
              std::source_location where = std::source_location::current()) -> void;
    auto remove(ControlId id, std::source_location where = std::source_location::current()) -> void;

    auto setName(Target target, std::string_view name, std::source_location where = std::source_location::current()) -> void;
    auto setEnabled(Target target, bool enabled, std::source_location where = std::source_location::current()) -> void;
    auto setVisible(Target target, bool visible, std::source_location where = std::source_location::current()) -> void;
    auto setText(Target target, std::string_view text, std::source_location where = std::source_location::current()) -> void;
    auto setChecked(ControlId id, bool checked, std::source_location where = std::source_location::current()) -> void;
    auto setSelected(ControlId id, std::optional<std::size_t> index,
                     std::source_location where = std::source_location::current()) -> void;
    auto setItem(ControlId id, std::size_t index, ChoiceItem item,
                 std::source_location where = std::source_location::current()) -> void;

    auto setStyle(ControlId id, Style style, std::source_location where = std::source_location::current()) -> void;
    auto setStyle(ControlId id, PaintKind kind, Style style,
                  std::source_location where = std::source_location::current()) -> void;
    auto setPalette(Target target, Palette palette, std::source_location where = std::source_location::current()) -> void;
    auto setPalette(ControlId id, PaintKind kind, Palette palette,
                    std::source_location where = std::source_location::current()) -> void;
    auto setPainter(ControlId id, ControlPainter painter,
                    std::source_location where = std::source_location::current()) -> void;
    auto invalidate(ControlId id, std::source_location where = std::source_location::current()) -> void;

    auto setLayout(ControlId id, std::optional<Layout> layout,
                   std::source_location where = std::source_location::current()) -> void;
    auto setItemLayout(ControlId id, std::optional<Layout> layout,
                       std::source_location where = std::source_location::current()) -> void;
    auto setSizePolicy(ControlId id, SizePolicy policy,
                       std::source_location where = std::source_location::current()) -> void;
    auto arrange(ControlId id, Bounds box, std::source_location where = std::source_location::current()) -> void;
    auto setHitTest(std::function<bool(scene::NodeId, Point)> accepts,
                    std::source_location where = std::source_location::current()) -> void;
    auto setTabOrder(std::span<const ControlId> order, std::source_location where = std::source_location::current()) -> void;
};
```

Use the borrowed object for calls that should share the first failure.
`failed()` stays false until a scoped call fails. Each default `where`
records the caller in the diagnostic. A skipped `contentNode` returns an
invalid scene ID. See [what one result covers](scene-graph.md#what-one-result-covers)
for callback results and error precedence.

### Controls

```cpp
class [[nodiscard]] InputSuspension
{
public:
    ~InputSuspension() noexcept;
    InputSuspension(const InputSuspension&) = delete;
    InputSuspension(InputSuspension&& other) noexcept;
    auto operator=(const InputSuspension&) -> InputSuspension& = delete;
    auto operator=(InputSuspension&&) -> InputSuspension& = delete;
};

class Controls
{
public:
    explicit Controls(scene::Scene& scene);
    Controls(scene::Scene& scene, const Font& font);
    ~Controls();
    Controls(const Controls&) = delete;
    Controls(Controls&&) = delete;
    auto operator=(const Controls&) -> Controls& = delete;
    auto operator=(Controls&&) -> Controls& = delete;

    [[nodiscard]] auto root() const -> ControlId;
    [[nodiscard]] auto add(ControlId parent, Control value) -> std::expected<ControlId, Error>;
    [[nodiscard]] auto add(scene::NodeId parent, Control value) -> std::expected<ControlId, Error>;
    [[nodiscard]] auto contentNode(ControlId id) -> std::expected<scene::NodeId, Error>;
    [[nodiscard]] auto attach(ControlId id, std::optional<scene::NodeId> host) -> std::expected<void, Error>;
    [[nodiscard]] auto move(ControlId id, ControlId parent, std::optional<ControlId> before = {})
        -> std::expected<void, Error>;
    [[nodiscard]] auto children(ControlId parent) const -> std::expected<std::vector<ControlId>, Error>;
    [[nodiscard]] auto contains(ControlId id) const -> bool;
    [[nodiscard]] auto info(ControlId id) const -> std::expected<ControlInfo, Error>;
    [[nodiscard]] auto remove(ControlId id) -> std::expected<void, Error>;

    [[nodiscard]] auto setName(Target target, std::string_view name) -> std::expected<void, Error>;
    [[nodiscard]] auto setEnabled(Target target, bool enabled) -> std::expected<void, Error>;
    [[nodiscard]] auto setVisible(Target target, bool visible) -> std::expected<void, Error>;
    [[nodiscard]] auto setText(Target target, std::string_view text) -> std::expected<void, Error>;
    [[nodiscard]] auto setChecked(ControlId id, bool checked) -> std::expected<void, Error>;
    [[nodiscard]] auto setSelected(ControlId id, std::optional<std::size_t> index) -> std::expected<void, Error>;
    [[nodiscard]] auto setItem(ControlId id, std::size_t index, ChoiceItem item) -> std::expected<void, Error>;

    [[nodiscard]] auto setStyle(ControlId id, Style style) -> std::expected<void, Error>;
    [[nodiscard]] auto setStyle(ControlId id, PaintKind kind, Style style) -> std::expected<void, Error>;
    [[nodiscard]] auto setPalette(Target target, Palette palette) -> std::expected<void, Error>;
    [[nodiscard]] auto setPalette(ControlId id, PaintKind kind, Palette palette) -> std::expected<void, Error>;
    [[nodiscard]] auto style(ControlId id) const -> std::expected<ResolvedStyle, Error>;
    [[nodiscard]] auto palette(Target target) const -> std::expected<ResolvedPalette, Error>;
    [[nodiscard]] auto setPainter(ControlId id, ControlPainter painter) -> std::expected<void, Error>;
    [[nodiscard]] auto invalidate(ControlId id) -> std::expected<void, Error>;

    [[nodiscard]] auto setLayout(ControlId id, std::optional<Layout> layout) -> std::expected<void, Error>;
    [[nodiscard]] auto setItemLayout(ControlId id, std::optional<Layout> layout) -> std::expected<void, Error>;
    [[nodiscard]] auto setSizePolicy(ControlId id, SizePolicy policy) -> std::expected<void, Error>;
    [[nodiscard]] auto arrange(ControlId id, Bounds box) -> std::expected<void, Error>;
    [[nodiscard]] auto layout(const View& view) -> std::expected<void, Error>;
    [[nodiscard]] auto bounds(Target target) const -> std::expected<Bounds, Error>;
    [[nodiscard]] auto sync(const View& view) -> std::expected<SyncReport, Error>;

    [[nodiscard]] auto setHitTest(std::function<bool(scene::NodeId, Point)> accepts) -> std::expected<void, Error>;
    auto setTabPolicy(TabPolicy policy) -> void;
    [[nodiscard]] auto setTabOrder(std::span<const ControlId> order) -> std::expected<void, Error>;
    [[nodiscard]] auto tabOrder() const -> std::vector<ControlId>;
    [[nodiscard]] auto focus(Target target, const View& view) -> std::expected<bool, Error>;
    [[nodiscard]] auto activate(Target target, const View& view) -> std::expected<Reply, Error>;
    [[nodiscard]] auto interaction() const -> Interaction;
    [[nodiscard]] auto route(const Event& event, const View& view) -> std::expected<Reply, Error>;
    auto cancel() -> void;
    [[nodiscard]] auto suspend() -> InputSuspension;
    [[nodiscard]] auto accessibility(const View& view) -> std::expected<std::vector<AccessibleNode>, Error>;
};
```

### Update overloads

The `fungl.ui` module exports these two overloads in namespace `fungl`.
The [scene overload and shared callback constraint](scene-graph.md#scene-update-interface)
use the same rules. Each owner supplies a typed reference in argument
order. Check **owner types first** so an `auto&` callback is instantiated
only for the matching overload. Deduce the return type in the definition,
omitted here. A trailing `invoke_result_t` can instantiate the wrong
lambda body when both modules are imported.

```cpp
namespace fungl
{
    template <typename Owner, typename F>
        requires std::same_as<Owner, ui::Controls> && detail::UpdateCallback<F, ui::Update&>
    [[nodiscard]] auto update(Owner& controls, F&& callback);

    template <typename SceneOwner, typename ControlOwner, typename F>
        requires std::same_as<SceneOwner, scene::Scene> && std::same_as<ControlOwner, ui::Controls>
                 && detail::UpdateCallback<F, scene::Update&, ui::Update&>
    [[nodiscard]] auto update(SceneOwner& scene, ControlOwner& controls, F&& callback);
}
```

The two update objects share a private first-error record. Only the
internal factory constructs them. An owned result, `void` or
`std::expected<T, fungl::Error>` yields [one checked result](#scoped-updates).
Reject references and other error types. A combined call accepts separate
scenes. Each operation checks the ownership of IDs it actually receives.

### Ownership and errors

Keep the application-owned scene at a stable address on the window
thread until all its controls are destroyed. The font overload retains
the loaded font as [`Text`](../src/Text.ixx) does. Layout and input can
run without a live window.

- **Create.** `root()` is a permanent group. Allocate its private scene
  data on the first addition or request for its content node. Constructing
  `Controls` leaves an empty scene empty. Both [`add` overloads](#attaching-to-a-scene)
  return the ID of the requested control. The registry owns its private
  nodes and [content groups](#content-nodes). `children`
  returns direct IDs in current UI sibling order. Only the root has no
  UI parent in `info`.
- **Edit.** Preserve IDs during edits. Apply the
  [type-specific rules](#control-catalog). Programmatic selection may
  restore a disabled item. A selector's name must remain nonempty.
  Reject moving the root, forming a cycle or inserting before a control
  outside the destination's direct children. Moving before itself in
  the same parent has no effect. Validate before committing. A failed
  addition or move leaves the tree and order as they were immediately
  before that operation. Earlier operations in the same
  [scope](#scoped-updates) remain effective, including press cancellation.
- **During a scoped update.** Direct checked edits, queries, `layout`
  and nested updates on the same registry work independently, even
  after a scoped failure. Each reports its own result. Mutations take
  effect immediately. Earlier IDs can therefore become invalid before
  the callback ends. Forward helper errors explicitly. Use the same
  `Update&` for helpers that should skip work together.
- **Publishing changes.** Finish the outermost update on a registry
  before asking it to `route`, `focus`, `activate`, `sync` or produce
  an accessibility snapshot. These calls could dispatch input or expose
  a partly configured tree. A premature call returns `InvalidOperation`
  to its caller without changing the scoped result. No automatic layout,
  painting or event dispatch occurs when an update ends.
- **Exceptions.** An exception that escapes the update callback propagates
  after the scope releases its guards, even if an operation had already
  failed. A later update can retry. Keep the existing [scene capture](scene-graph.md#callbacks-during-capture)
  behavior and the separate [painter and picking rules](#sync-failures).
- **Remove.** Removing a control invalidates every descendant ID.
  Release painters and clear affected focus, capture,
  restoration and explicit Tab entries. Preserve the
  [traversal position](#tab-order-and-exclusive-choices). Remove private
  nodes even in surviving hosts. Preserve borrowed groups and unrelated
  nodes. Content under the control's own content group goes with it.
  Destroying the registry removes its private subtrees.
- **External deletion.** `contains` checks the control ancestry, private
  scene nodes and any borrowed host. Deleting a host immediately
  invalidates controls attached to it and their UI descendants, including
  those drawn elsewhere. Prune orphaned records and surviving private
  branches at the next placement check.
  `scene.clear()` leaves only the UI root valid, even if controls were
  added directly to `scene.root()`. The next request for the root's
  content node creates a fresh group. Old releases and adapter requests
  cannot address a replacement.
- **Errors.** Add `ErrorCode::InvalidControlId` for default, stale or
  foreign control IDs. A missing or foreign scene host returns
  `InvalidNodeId`. A scene leaf as host, removal of the root, invalid
  moves, wrong control kind, invalid item, appearance or layout return
  `InvalidOperation`. Include the operation and reason. Preserve underlying
  scene and text diagnostics.
- **Painting and picking.** Painters and the registry hit test may inspect
  values. They must leave the registry and scene unchanged. Reject
  reentrant registry edits, updates, routing, placement and painting
  before mutation. Report `InvalidOperation` to the attempted call.
  For calls without an error channel, report it to the enclosing
  operation and leave state untouched.
  A rejected `suspend()` returns an inert guard. Release the callback
  guard on every exit, including exceptions. Application action handlers
  run after this guard is gone. The [underlying scene](scene-graph.md#callbacks-during-capture)
  can independently permit edits. Revalidate IDs and host ancestry after
  calling user code. Discard stale hits or captures and invalidate affected
  placement if the scene changed. The UI cannot undo external scene edits.

### Arrange and draw

1. **Supply space.** Use the [automatic root](#which-control-supplies-the-box)
   or call `arrange` in parent-local units for manually positioned
   controls. Use left and top inclusive, right and bottom exclusive
   [bounds](../src/Bounds.ixx). Reject reversed or nonfinite edges and
   extents too large for a local canvas.
   - A single box positions the control and establishes its local origin
     for ordinary children. A caption edit leaves an explicit box intact.
     A managed box can change when content changes.
   - A manual `Group` without a box or layout starts at its parent's
     origin. A container with a layout needs an assigned area. A missing
     required box hides the local branch and appears in
     [`SyncReport::unplaced`](#frame-report). An explicitly empty box
     suppresses the local branch intentionally. Layout adds no implicit
     clip. A child with its own [scene attachment](#attaching-to-a-scene)
     takes placement from its host even outside this branch.
   - A selector uses a [single box](#choice-items-and-grids) for its
     items and ordinary children. An empty item hides only that item.
2. **Resolve layout before input.** Supply a `View` with window size,
   the [mapping used to draw](scene-graph.md#picking-and-bounds), scale
   and pixel density. Window events such as close and focus loss bypass
   placement. Update the view and any manual boxes after a resize.
   Before the next hit test, `route`, `focus`, `activate` and `accessibility`
   resolve pending layout and recheck eligibility as needed, subject to
   [suspension](#application-gestures). Input sees new boxes even within
   a batch. These calls use cached metrics and never paint or prepare glyphs.
3. **Sync** before drawing. `sync(view)` also resolves pending layout,
   checks placement and updates dirty drawings. For
   `PaintContext::rasterScale`, multiply the larger projected local axis
   length in window units by pixel density. Include the mapping, root
   or host scale, ancestor transforms and canvas fit exactly once. Clipping
   a label leaves its scale unchanged. Skip singular placements.
   Pointer positions remain in window units.
4. **Draw** once a [frame report](#frame-report) is available. Report
   individual failures, call `window.draw(scene)` and check
   `window.display()`. The scene can also draw to a render texture.

### Reading layout bounds

Use `controls.layout(view)` when application drawing or hit testing needs
current rectangles before the next route or sync. It resolves pending
measurements and arrangements and places scene nodes without painting
or dispatching actions. Calls that already perform placement need no
separate layout pass. Treat explicit layout as a placement operation
under the [callback guards](#ownership-and-errors).

After a successful pass, `bounds(id)` reads the assigned box in logical
coordinates relative to the UI root or the branch's borrowed scene
group. Accumulate ancestor layout offsets up to that boundary. Exclude
the group's transform, camera, projection, clipping and decorations.
This works for empty transparent groups with no vertices. For the main
UI tree, multiply by `view.scale` before projecting through the mapping.
For a scene attachment, apply the host's transform and view mapping.
The [content group](#content-nodes) already has its control's placement.
[`Scene::bounds`](scene-graph.md#picking-and-bounds) answers a different
question about projected, clipped geometry.

`bounds({group, i})` reads one item's box. `bounds(group)` reads the
assigned outer box, including padding and unused grid space. An
unplaced or layout-hidden control or item has empty bounds. Reject
an invalid ID or index as usual. If a pending layout change could affect the
result, return `InvalidOperation` until placement succeeds. Pass the
latest view to `layout` after an external resize. A bounds read itself
does no hidden layout work.

### Layout and paint caches

The registry caches local data per control and per item. A layout
assigns the top-left translation on each private scene group. The
scene composes it with ancestor transforms. Leave children in their
parent's logical units. Moving an application-owned host with
[`Scene::setTransform`](../src/scene/Scene.ixx) requires one scene edit.
There is no need to rewrite each descendant's layout box.

| Cached result | What can invalidate it | Where work stops |
| --- | --- | --- |
| **Measure** — minimum, preferred and maximum sizes | Caption, font metrics, effective padding, border width, size or layout policy, visibility, child order, membership or change of host | Propagate up participating ancestors until the measured requirements stay the same or a layout boundary is reached. |
| **Arrange** — local rectangles and item edges | Changed requirements, assigned extent, spacing, alignment, grid columns or participating children | Redistribute the affected container. Update moved origins. Descend into child layouts only where their available size or own layout inputs changed. |
| **Paint** — retained local drawing and prepared text | Content, effective colors, interaction, drawing size, fitted text, raster scale, painter or explicit `invalidate` | Recapture changed visible targets at `sync`. Reuse prepared text when its inputs match. |

- Cache intrinsic caption metrics when text or the font changes, before
  input can need them. A checked edit that cannot obtain required
  metrics reports the error and leaves that operation unapplied.
  Logical font-size changes can rescale cached metrics. Fitting and
  rasterization belong to paint. A painter never runs to measure a
  control. A fixed outer size can stop propagation while its contents
  still need local arrangement or painting.
- A layout edit can change positions even when its aggregate size stays
  the same. Mark that container for arrangement independently of upward
  measurement. On a move, update both the old and new branches. Immediate
  cancellation and inherited flags still apply. Hiding a control removes
  its slot. Disabling it, changing a color or hovering leaves layout intact.
- Translation and rotation leave local sizes intact. A change in
  `view.scale` can change the space available to the root. Reflow only
  when **available logical space** or a layout input changes. Scene
  zoom and pixel density alone affect projection and may require a new
  text mask or drawing. Moving an explicit box without resizing it
  changes only its local translation.
- A built-in painter depends on roles it actually uses. Changing only
  `surface` can repaint a panel while all of its buttons stay clean.
  A custom painter can inspect the entire resolved context. Treat any
  change to that context as a paint dependency.
- After a successful paint pass, `sync` can skip the entire paint loop
  when the scene revision, view and interaction still match and no edit
  requires work. This also covers repeated setters that leave values
  unchanged. A changed input triggers per-target comparisons. Failed
  draws remain eligible for retry. The registry still checks input
  eligibility and reports unplaced controls on an idle frame.
- Scene placement and picking have their own dependencies. Changes to
  transforms, visibility, stacking, a viewport, mapping or application
  hit predicate can change hover, focus, capture and accessible bounds
  with completely clean layout caches. Recheck against the current
  scene before using a hit. Track external changes or conservatively
  recheck when they cannot be observed. A clean layout alone never
  guarantees that all input or drawing work is free.

The registry checks scene membership separately from picking. A node
edit that changes geometry or placement can invalidate a stationary
hover without invalidating control IDs. The registry reuses a hover
result only for the same position, window size, mapping and scene
revision. If it had to call the application's hit predicate, it calls
it again on the next check. Installing a new predicate clears the
remembered result.

### Fractional bounds and hit testing

Keep the layout's floating-point edges for input. Test the pointer in
the parent's coordinate system against the original half-open box.
Subtract the box origin for `ControlHit::local`. Represent each target's
exact box independently of the drawing, for example with two transparent
triangles using the original edges. Use this geometry for picking,
clipping, focus and accessibility even before the first paint.

For each positive extent, round to the nearest whole unit with a minimum
of one to obtain `PaintContext::size`. Scale **only the drawing** by
the exact extent divided by that canvas extent on each axis. Children
inherit the original translation and keep the parent's layout units.

For example, adjacent boxes spanning 0 to 10.4 and 10.4 to 20.8 each
get a 10-unit canvas scaled by 1.04 horizontally. A point at 10.4
belongs only to the second box. Independently inverting the two canvas
fits can lose this shared edge. Even a 0.4-unit box gets a one-unit
canvas scaled down to fit.

Keep fractional shared edges even when three columns must fit in two
device pixels. Rounding each column up to one pixel would overflow the
row. Test snapping text origins and strokes in the renderer separately
at several display scales. Preserve exact layout, pointer positions and
focus eligibility while comparing sharpness. A camera or rotated group
can change the pixel grid without changing a local box.

Skip drawing leaves in pointer picks. A label's box participates only
in [accessibility](#accessibility) queries. Captions and focus rings
cannot enlarge the hit area. For transparent geometry submitted through
the scene, set alpha to zero and check both
`scene.setShader(leaf, fungl::ShaderBinding{})` and
`scene.setBlend(leaf, fungl::BlendMode::Alpha)` during creation.
This keeps an [inherited shader](shaders.md) from revealing the box
or rejecting its fill geometry. The visible drawing keeps the
application's shader and blend settings.

### Sync failures

Create empty drawing leaves during `add`. Paint through `Scene::update`
from the first sync onward. A [text preparation failure](scene-graph.md#scene-failures)
during `Scene::add` can be deferred to `display()`. An update reports
it immediately and preserves the last successful capture.

| Outcome | Registry behavior | Application response |
| --- | --- | --- |
| View or placement fails | Cancel the active press if its geometry cannot be trusted. Return `std::unexpected` with the original error. | Correct the problem before drawing or retrying input. |
| One target fails to paint | Record its target, accessible name and original error in `SyncReport::failures`. Keep it dirty and continue with independent controls. | Report the failure and draw the rest of the scene. |
| A manual box is missing | List the affected control in `SyncReport::unplaced`. | Supply a box or a parent layout. |
| All drawings succeed | Return an empty failure list. | Check `unplaced` and draw the available controls. |

A newly arranged control can receive input before the first draw. Once
its first paint **fails**, hide the control and its descendants until
a successful retry. After a failed refresh, keep the last good drawing
only while it still represents the same content, value, enabled state
and geometry. Otherwise hide the affected branch. For a selector,
consider all items together so an old check cannot mark a second item.

While a failure persists, exclude the affected branch from focus,
activation and snapshots. Retained solid boxes still block click-through
and report `enabled == false`. Cancel capture within that branch and
clear its pressed feedback on retry. Preserve unrelated capture. A
broken status label cannot cancel a press on Save. Retry on the next
`sync` even when the failure itself suppressed visibility. Recheck
eligibility on failure and recovery. A retry never revives a canceled
press.

Contain a throwing painter at the callback boundary, discard its partial
drawing and report an `InvalidOperation` paint failure with context.
A throwing hit test installed by `setHitTest` fails the enclosing operation
with `InvalidOperation`. A failed placement has no usable frame report.

## Input and focus

### Routing one event

Follow the [synchronous dispatch sequence](#when-actions-run). Pass the
original [`fungl::Event`](../src/Events.ixx) to `route`. Pass the whole
`Reply` to the host for unhandled events. In particular, a wheel event
over Save has a `controlHit`. The host can offer it to a scrolling
ancestor without zooming the map underneath.

**Application hit testing.** Install a predicate once with
`controls.setHitTest(accepts)`. It stays with the registry across view
changes. Keep captures valid until replacement or registry destruction.
Replacing the predicate invalidates cached hit results. Each pointer hit
test uses one front-to-back scene pick.
For an application leaf, the predicate receives the node ID and local
point, like [`Scene::pick`](../src/scene/Scene.ixx). Return true for a
solid portal frame and false for decorative drawings. Passing `{}`
to `setHitTest` restores the default of passing through application
leaves. The same rule governs focus, activation and accessibility.

In a panel's [content node](#content-nodes), the predicate can accept
map features between the panel background and its child controls.
Drawings in a button, toggle or selector's content node let clicks
through to that control. Child controls have their own hit rules.
Keep the predicate [read-only](#ownership-and-errors). The registry
rechecks that the target and its scene host still exist before using
the result.

| Result | Example | Host response |
| --- | --- | --- |
| `handled`, action present | Release over Undo | Apply the action once. |
| `handled`, `controlHit` on a panel | Primary press on a solid panel's exposed surface | For a draggable, enabled panel, [take over the gesture](#drag-a-panel). Otherwise stop. |
| `handled`, no action | Press, captured drag, canceled release, disabled control or a right click | Stop here. Starting a canvas stroke would be a second response to the same input. |
| Unhandled, `controlHit` present | Hover motion or wheel over a control | Update host hover or offer the wheel to a scrolling ancestor. |
| Unhandled, `hit` present | Press or wheel on the front portal frame | Use the application `scene::Pick` and its local point. |
| Unhandled, `tabExit` set | Tab reaches the edge of an embedded UI | Transfer focus to the host in the requested direction. |
| Unhandled, no hit or exit | Shortcut, empty space or window event | Continue with the application's own handler. |

A panel is solid by default. It consumes presses even between children
and can capture the primary pointer for tracking. Its release never
activates it. Use `ui::Panel{.solid = false}` for a badge on a button.
The badge draws normally and lets hits through to the button. Its
children remain independently interactive. A disabled solid target
still blocks a press, with `controlHit->enabled` false. A wheel over a
control is unhandled unless a press is active. Use `info(id)` to walk
the logical parents if needed.

**Ordinary mouse motion stays unhandled outside pointer capture.**
`route` updates hover so Pixel Painter can
[clear the highlighted cell](../example/pixelpainter/Painter.cpp)
when the pointer leaves the canvas. During capture, the reply gives
the owner's local point even outside its box. The frontmost hit still
determines hover and whether release would fire.

**Window events always reach the host.** Handle `EventWindow` without
layout, picking or painting, even after a placement failure. Return an
unhandled reply with no action or hit. Closing can then proceed while a
layout is invalid. On resize, the host can supply new boxes and a fresh
view before the next placement check.

### One owner per input sequence

The first press determines who receives its matching release, key
repeats and touch moves. Track this separately from the **one active
press** that can capture or arm a target. A consumed right click or
a touch on a disabled button has an owner even though it can never
activate anything.

- Match a mouse by device and button, a touch by device and finger,
  and a key by keyboard and key. Host-owned sequences stay unhandled.
  Consume competing presses, their follow-up events, the wheel and
  Tab while a pointer is captured or a key is armed. A competing
  pointer gets no `controlHit`. It leaves the active gesture, keyboard
  focus and Tab position alone.
- A captured button stays pressed when the pointer leaves its box.
  Disarm it until the pointer returns. On `EventMouse::Type::Left`,
  clear hover, disarm a captured mouse press and return unhandled.
  Keep keyboard focus and any armed key. Recheck the next pointer
  position, including a release without a preceding move. Touch leaves
  no hover behind.
- **Enter**, keypad **Enter** and **Space** arm the focused target.
  Only the matching release activates it, even if modifiers change.
  Losing eligibility cancels the armed key. Mouse motion can change
  hover during a key press. With no focus or pending press, Space
  reaches the application's pause shortcut. Leave
  Control, Alt, AltGr and Super shortcuts to the host.
- If the UI consumed a key press, its repeats stay handled and produce
  no second action. Holding a radio arrow cannot steer the aircraft.
  Repeats after an unhandled Tab exit belong to the host.
- **Escape** or `cancel()` clears the press and keyboard focus. With
  neither to clear, Escape is unhandled. Cancel immediately on hiding,
  disabling or removing the target, on touch cancellation or on a
  routing error. A canceled UI press still consumes its remaining
  events until release or the end of ownership. It never fires.
- Focus loss, hiding the window, minimizing, resizing and closing
  cancel the active press. Clear sequence ownership on window focus
  loss or `suspend()`. An unmatched release cannot start an action.
  Check platform ordering when switching windows with Enter held.
  A release generated during focus loss must never activate a button.
- Deliver one usable stream per physical press to both the UI and the
  host. Filter confirmed synthetic duplicates before dispatch. A known
  duplicate reaching `route` during normal routing returns handled with
  no action, hit or change to ownership. The
  [event translation](../src/PointerEvents.cpp) keeps the pen mouse
  stream and marks the paired touch stream synthetic. The
  [event tests](../test/EventMouse.test.cpp) inject both streams.
  Confirm the behavior with pen hardware as well.

### Application gestures

When an unhandled press starts a canvas stroke or portal drag, or the
application takes over a [panel press](#drag-a-panel), store
the move-only guard returned by `suspend()` **in the gesture**. A local
variable in the press handler would expire before the next event.
The first guard cancels the pending press, releases UI ownership of
input sequences and clears hover. Moving a guard transfers its
responsibility. Destroying the last guard restores
routing. All guards must be destroyed before their `Controls` instance.

While suspended, `route` returns every event unhandled without a pick or
Tab exit. `focus` returns false and `activate` returns an unhandled reply.
Those three calls skip placement. Drawing and accessibility snapshots still work.
The application follows the original pointer even over a control and
ignores a second finger, the wheel or Tab. The panel already
[tests this rule](../test/PanelInput.test.cpp) for portal drags.

Destroy the gesture on release, cancellation, focus loss, resize or
failure. This [also releases its guard](#keep-a-gesture-across-events).
Hover returns with the next motion.

### Nested targets

An uncaptured pointer press goes to the frontmost accepting target
at the pointer. Keyboard focus, `activate` and the accessibility snapshot
instead test the **center of the clipped box**. A covering sibling,
application frame or foreground overlay blocks the center. An exposed edge
can still receive a pointer click. This preserves the
[panel's overlap rule](../example/instrumentpanel/Dashboard.cpp).

For that center test only, look past ordinary child controls and their
descendants to find the target beneath. A branch [attached to another
scene group](#attaching-to-a-scene) participates in its host's stacking
order, even when its logical parent is the target.
For example, a toggle row with a small Delete button at its center has
two keyboard stops. Clicking Delete never toggles the row. If solid
ordinary descendants cover the entire clipped row, omit the row as a
target and keep its children eligible. Test the union of their visible
boxes in the row's coordinates. Reuse exact shared layout edges so
rounding adjacent drawings cannot create a gap in coverage. Projected
bounding rectangles alone can overstate coverage after rotation.
Groups, labels and panels with `solid = false` never cover another
target for these tests.

### Tab order and exclusive choices

By default, traverse the control tree depth first, parent before children
in current sibling order. A button added later to a header stays in the
header's part of the sequence. A selector contributes its item stops
before its ordinary children. Visit a scene-attached control at its
place under its logical parent. `add(sceneGroup, value)` starts it at
the UI root. `attach(id, host)` preserves its existing place. Raising a
portal in the scene leaves that order intact.

`setTabOrder` is an optional **host-wide** override for cases such as
alternating between two columns. List distinct interactive IDs first,
then visit unlisted IDs in tree order. Reject duplicates, stale IDs,
groups, panels and labels. An empty span restores the default. A move
preserves listed IDs. `tabOrder()` returns an owned copy of that explicit
list, empty by default. It excludes the implicit tail and preserves entries
for temporarily hidden controls. The override affects only keyboard traversal.
Components that share a registry should leave the global order to the
host. **Tab** and **Shift+Tab** skip disabled, hidden, clipped-out or
[covered](#nested-targets) stops and never raise a portal.

Choose how traversal ends with `setTabPolicy`.

| Policy | At the last forward or first backward stop | No eligible stops |
| --- | --- | --- |
| `Wrap` (default) | Wrap to the other end. With one stop, stay there. | Return unhandled with no exit. |
| `Leave` | Return an unhandled reply with `tabExit` set to `Forward` or `Backward`, even with a single stop. | Return the same directional exit immediately. |

On entry, start at the first eligible stop for Tab or the last for
Shift+Tab. A directional exit clears focus, the saved window focus and
the remembered Tab position. It carries no action or hit. The host
handles the exit before checking shortcuts. A captured press consumes
Tab, and modified application shortcuts never request an exit.

**Losing focus keeps the place in the Tab order.** The next Tab continues
from there. For example, if Undo becomes disabled after its last step,
Tab moves on to Clear. The pointer rows below apply to a new press
that starts its own gesture. A competing press while Space is held
leaves the focused button armed. A new gesture, `focus()` or `cancel()`
discards any pending window focus restoration.

| Event | Keyboard focus | Next Tab |
| --- | --- | --- |
| Pointer press on a button, toggle or choice item | Cleared | Continues from that control |
| Pointer press elsewhere | Cleared | Continues from the previous focus |
| Focused target covered, hidden or disabled | Cleared when found ineligible at the next placement check | Continues from its position |
| Focused control or ancestor removed | Cleared on removal | Continues from the gap in the order |
| Window loses focus | Save and clear focus. After `Focused`, restore it at the next placement check if still eligible. | Continues from the restored focus or the saved position |
| Resize | Kept if the target is still eligible | Continues from the current focus |
| **Escape** or `cancel()` | Cleared | Starts from the beginning |
| Directional Tab exit | Cleared, including any pending restoration | Starts at the entry end for the traversal direction |

| `ChoiceMode` | Tab behavior | Arrow keys | Example |
| --- | --- | --- | --- |
| `Buttons` | Each eligible item gets a stop in item order. | Leave them to the host. | The four radar ranges keep separate stops. Arrows still steer the aircraft. |
| `Radio` | One stop for the group. Enter on the selected item if eligible. If the selection is empty or ineligible, enter on the first eligible item. | Left and Right select the previous or next eligible item and wrap in item order. Up and Down stay in the column and wrap at its ends. | Pencil and Eraser, or a palette with one stop for all 18 swatches. |

Use the current [item layout](#choice-items-and-grids) to find rows
and columns. Hidden items leave the flow. Disabled or covered items
keep their cells and navigation skips them. Skip missing cells in the
last row. With eligible items in just one row, Up and Down act like
Left and Right. To Tab into an offscreen row, the host must scroll it
into view before routing Tab.

Moving into a selector with Tab leaves the value unchanged. Skip a
group with no eligible items. A radio arrow move changes focus and
selects in one step, returning one `Chosen`. If `setSelected` changes a
focused radio group's selection, move focus to the new item at the
next placement check, before processing another arrow key. Only do
this while focus remains in the group and the new item is eligible.
Clearing the selection or selecting an ineligible item leaves the
existing focus in place while it stays eligible. Setters remain silent.

## Accessibility

`accessibility(view)` returns an owned snapshot for a platform adapter.
Each entry has a stable target, optional parent target, role, name,
clipped window bounds, effective enabled state and focus. Emit entries
in depth-first UI order across scene groups, independent of any keyboard
override. Match by `Target` and compare nodes with `operator==` to
identify changes.

The snapshot can gather candidates for multiple clipped centers in one
scene traversal. It still calls the hit predicate in control order and
tests candidates front to back at each center. If the predicate changes
the scene, the current center keeps its original candidates and later
centers use fresh picks. Dense overlaps can also fall back to individual
picks to bound temporary candidate storage.

- Omit empty, hidden, fully clipped and [covered](#nested-targets)
  targets. Keep exposed disabled controls with `AccessibleState::Disabled`.
  Link each entry to its nearest exposed logical parent, or leave
  `parent` empty for top-level entries.
- Use a label's clipped layout box even when no text fits. Test the
  center at the label's position in scene order so a dialog in front
  hides it and a button behind it does not. The box never intercepts
  pointer events. Omit labels without a name or text.
- Skip the root and unnamed structural groups and panels. A named
  `Group` or `Panel` with exposed children supplies a `Group` node
  enclosing those children. Neither adds a Tab stop.
- For a choice group, emit a parent with `Target{group}` and the union of
  its exposed items' bounds, followed by items identified by
  `Target{group, i}`. Omit a selector with no exposed items. Visit its
  ordinary children independently after the items. Use `Group`
  with `ToggleButton` children for button mode and `RadioGroup` with
  `RadioButton` children for radio mode. A toggle uses `ToggleButton`.
  Only toggles and items are `Checkable`. With an empty selection,
  every item lacks `Checked`, including a focused item.

The adapter calls `focus` to move focus or `activate` to perform the same
action as a successful release. A request can arrive after another portal
covers its target. That isn't an error. `focus` returns false and `activate`
returns an unhandled reply if the target is disabled, hidden, covered or
suspended, or if another press is active. Labels, panels and group
parents return `InvalidOperation`. Stale or foreign IDs return
`InvalidControlId`. Check `contains` first if the control may have
been removed. Route the returned action through the same application
code. An explicit name keeps **Export PNG** stable while the visible caption
changes to **PNG** or a save status.

### Status announcements

Keep transient messages separate from the snapshot. The application
or platform adapter owns the callback and chooses its type. Send one
owned string per completed operation, even when two messages are
identical. An empty callback discards messages. The registry has no
announcement queue. Announcing a result leaves the control name and
focus unchanged.

For example, [Pixel Painter](../example/pixelpainter/Painter.cpp) can
announce an export error even when its compact button still says **PNG**.
Send it when the command finishes. Refreshing the controls, reading a
snapshot, redrawing or expiring the visible status must never repeat it.

### Platform integration

The [example bridge](../example/accessibility/Bridge.cpp) associates each
`Target` with a stable ID for the lifetime of the example. It publishes
changes in the snapshot or window size. Platform requests wake the event
loop, even when the simulation is paused. The loop checks the target
against the current view before moving focus or applying an action.
Applications using `fungl.ui` supply their own host integration.

- **macOS.** The [AppKit adapter](../example/accessibility/Mac.mm) attaches
  a view to the borrowed window from [`Window::cocoaWindow()`](../src/RenderWindow.ixx).
  It maps clipped bounds to screen coordinates and reports changes to
  layout, names, values and focus. Toggles appear as checkboxes. Tab wraps.
- **Browser.** The [page](../example/accessibility/shell.html.in) provides
  one canvas and links before and after it. The [DOM adapter](../example/accessibility/Controls.js)
  mirrors the exposed controls, using pressed buttons for toggles and
  radio buttons for radio choices. Pointer events still reach the canvas.
  With `TabPolicy::Leave`, the host follows `Reply::tabExit` to focus a
  page link. Reversing direction enters at the corresponding end.
- **Export results.** Pixel Painter sends one explicit announcement per
  completion. AppKit uses a high-priority announcement and Chrome uses
  `document.ariaNotify`. Browsers without that method get a live log.

### Desktop and browser verification

The [shared controls review](roadmap.md#2-ui-and-layout) used macOS 26.5.1
on Apple silicon with Metal and Chrome 159.0.8154.113 with WebGPU. The
existing snapshot fields covered both adapters. Keep the stable target
and parent, role, name, state flags and clipped bounds. Keep focus
separate from activation. Choosing the selected swatch again can return
to Pencil, while a setter that refreshes selection stays silent.

| Check | Result |
| --- | --- |
| Instrument Panel in AppKit and Chrome | Focus and activation worked with the panel paused. Raising the flight display removed covered range buttons. Shift+Tab from the covered **80** position reached **Reset**. Tiling restored the buttons. |
| Pixel Painter in AppKit and Chrome | Swatches exposed names and radio selection. **Undo** kept its name when labeled **Z**. Clearing the artwork enabled Undo. Reselecting Red from Eraser restored Pencil. |
| Browser keyboard | Tab and Shift+Tab left and re-entered the canvas with several stops, one stop (45 × 22) and no stops (22 × 12). Tab during a portal drag stayed in the canvas. Returning to a paused tab preserved focus. |
| Live VoiceOver in Pixel Painter | On both hosts, VoiceOver read control names, roles and selection. Two deliberately failed saves produced two spoken “PNG export failed” messages. Redrawing added none. The name and focus stayed on **Export PNG**. |

The native walkthrough drove the running examples through AppKit. The
browser walkthrough used the built pages in Chrome. The overlap checks
used platform accessibility trees and input. The spoken walkthrough
covered Pixel Painter. These checks cover the example controls only.
The drawing grid and instruments have no equivalent screen reader
interaction. Other native systems, browsers, readers and the live log
fallback still need separate checks.

After [configuring the builds](roadmap.md#resume-on-another-machine), run
the following from the repository root. The WebGPU suite uses the
project's VS Code webview. The [Chrome check](../test/accessibility/browser.mjs)
uses a temporary profile, a loopback server and the browser accessibility
tree. It forces two download failures and counts notifications, then
checks the PNG headers and dimensions of two successful downloads on
disk. Repeat the [screen reader check](#preserve-existing-behavior) to
verify speech.

```sh
cmake --build --preset arm64-macos-clang-debug --target examples fungl-tests fungl-allocation-tests
ctest --preset arm64-macos-clang-debug-unit --output-on-failure
SDL_GPU_DRIVER=metal ctest --preset arm64-macos-clang-debug-gpu --output-on-failure

source ./emsdk/emsdk_env.sh
cmake --build --preset arm64-macos-emcc-release --target instrumentpanel pixelpainter fungl-tests fungl-unit-tests
ctest --preset arm64-macos-emcc-release-unit --output-on-failure
ctest --preset arm64-macos-emcc-release-gpu --output-on-failure -V
node test/accessibility/browser.mjs build/arm64-macos-emcc-release/example \
  "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
```

All 519 native unit checks, 327 native GPU suite checks, 454 Node checks
and 56 webview cases passed. The [AppKit test](../test/accessibility/Mac.test.mm)
checks screen bounds, hit testing, focus and stale requests. The
[control](../test/ui/ControlsRendering.test.cpp), [panel](../test/InstrumentPanelRendering.test.cpp)
and [painter](../test/Painter.test.cpp) rendering tests compare captured
pixels on the same backend and probe focus, captions and control states.
Fresh and restored frames must match exactly. The panel's color probes
allow one level of variation per RGB channel and require exact alpha.
The tests keep reference images in memory and require no stored goldens.

## Usage examples

- [Run a counter](#a-complete-counter) with the window event loop.
- [Use binary settings](#binary-settings) with a toggle button.
- [Add a selector to a scene group](#radar-range-buttons) inside a portal.
- [Drag a panel](#drag-a-panel) by its exposed surface.
- [Build Pixel Painter's toolbar](#pixel-painter-toolbar) and follow a click from input to repaint.
- [Customize a painter](#a-custom-painter) when the palette alone cannot express a drawing.
- [Keep a gesture across events](#keep-a-gesture-across-events) with a suspension guard.
- [Announce a save result](#announce-a-save-result) without changing focus.

### A complete counter

Put the [imports](#a-first-look)
at the top of the file. The counter creates two controls once.
The button works with a click, a tap or
**Tab** followed by **Enter**. Each activation updates the label.
The window waits for events between frames.

```cpp
auto main() -> int
{
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto label = controls.add(controls.root(), ui::Label{"Count 0"});

    if (!label)
    {
        std::cerr << label.error().message << '\n';
        return 1;
    }

    const auto add = controls.add(controls.root(), ui::Button{"Add one"});

    if (!add)
    {
        std::cerr << add.error().message << '\n';
        return 1;
    }

    if (auto placed = controls.arrange(*label, {16, 16, 176, 48}); !placed)
    {
        std::cerr << placed.error().message << '\n';
        return 1;
    }

    if (auto placed = controls.arrange(*add, {16, 56, 176, 96}); !placed)
    {
        std::cerr << placed.error().message << '\n';
        return 1;
    }

    unsigned count = 0;
    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    window->handleEvent(
        [&](const fungl::Event& event) -> std::expected<void, fungl::Error>
        {
            const auto* change = std::get_if<fungl::EventWindow>(&event);

            if (change && change->type == fungl::EventWindow::Type::Closed)
            {
                controls.cancel();
                window->close();
                return {};
            }

            auto view = ui::View::fromWindow(*window);

            if (!view)
            {
                return std::unexpected{std::move(view.error())};
            }

            auto reply = controls.route(event, *view);

            if (!reply)
            {
                return std::unexpected{std::move(reply.error())};
            }

            if (reply->activated(*add))
            {
                return controls.setText(*label, std::format("Count {}", ++count));
            }

            return {};
        });

    while (window->isOpen())
    {
        const auto view = ui::View::fromWindow(*window);

        if (!view)
        {
            std::cerr << view.error().message << '\n';
            return 1;
        }

        const auto synced = controls.sync(*view);

        if (!synced)
        {
            std::cerr << synced.error().message << '\n';
            return 1;
        }

        if (!std::empty(synced->unplaced))
        {
            std::cerr << "A counter control needs a box.\n";
            return 1;
        }

        for (const auto& failure : synced->failures)
        {
            std::cerr << failure.name << " failed to paint. " << failure.error.message << '\n';
        }

        window->clear({0.035F, 0.05F, 0.105F});
        window->draw(scene);

        if (auto displayed = window->display(); !displayed)
        {
            std::cerr << displayed.error().message << '\n';
            return 1;
        }

        if (auto waited = window->waitEvents(); !waited)
        {
            std::cerr << waited.error().message << '\n';
            return 1;
        }
    }

    return 0;
}
```

The counter uses the default root view and fixed boxes.
`View::fromWindow` reads the mapping active at that instant. An event
handler may run outside the render scope used to draw the scene. For a
draw-time camera, apply `view->mapping = view->mapping.nested({.camera = camera});`
to the fresh view before routing and syncing. Apply extra state only once. The
[window handler](../src/EventHandler.ixx) accepts the whole event variant,
so the counter handles close explicitly. The window is destroyed first,
while everything captured by its handler is still alive.

### Binary settings

Use a fixed accessible name even when a narrow toolbar shows just **T**.
For a keyboard shortcut, change the model and call `setChecked` on the
displayed toggle.

```cpp
[[nodiscard]] auto AddPreviewSetting(ui::Controls& controls, ui::ControlId parent, bool tiled)
    -> std::expected<ui::ControlId, fungl::Error>
{
    return controls.add(parent, ui::Toggle{.text = "T", .name = "Tile preview", .checked = tiled});
}
```

### Radar range buttons

The [radar scene group](../example/instrumentpanel/Dashboard.cpp) already
exists. Pass its `scene::NodeId` directly to `controls.add`. A single
`ChoiceGroup` supplies all four buttons. The returned ID is enough to
style, arrange or remove the entire selector.

In this example, the instruments share one registry. Create
the selector with a checked call so the application keeps its ID if a
later setup operation fails.

```cpp
[[nodiscard]] auto AddRanges(ui::Controls& controls, fungl::scene::NodeId radarNode)
    -> std::expected<ui::ControlId, fungl::Error>
{
    auto ranges = controls.add(radarNode, ui::ChoiceGroup{
        .name = "Radar range",
        .items = {{"10", "10 nautical miles"}, {"20", "20 nautical miles"},
                  {"40", "40 nautical miles"}, {"80", "80 nautical miles"}},
        .selected = 2,
        .mode = ui::ChoiceMode::Buttons});

    if (!ranges)
    {
        return std::unexpected{std::move(ranges.error())};
    }

    auto setup = fungl::update(controls, [&](auto& widgets)
    {
        widgets.setStyle(*ranges, {.cornerRadius = 4.0F, .borderWidth = 1.0F});
        widgets.setItemLayout(*ranges, ui::Row{.spacing = 5});
        widgets.arrange(*ranges, {320, -41, 511, -7});
    });

    if (!setup)
    {
        if (auto removed = controls.remove(*ranges); !removed)
        {
            return std::unexpected{std::move(removed.error())};
        }

        return std::unexpected{std::move(setup.error())};
    }

    return ranges;
}
```

The [title bar](../example/instrumentpanel/PanelLayout.cpp) sits above
the radar's local origin. The 191 × 34 box gives the four 44-unit buttons
left edges at 320, 369, 418 and 467. Index 2 selects **40 NM**. Button
mode keeps four Tab stops and leaves arrow keys to the aircraft.
Dragging the radar moves the buttons through the existing scene group.
Removing the selector leaves the radar and its artwork intact.

### Drag a panel

Create the draggable surface with `controls.add(parent, ui::Panel{})`,
arrange its box and add its children normally. In the mouse handler,
pass the successful reply to this helper **before** returning on
`reply.handled`. A press on a child button never starts the drag.

```cpp
struct PanelDrag
{
    std::uint32_t device;
    fungl::Point offset;
    ui::InputSuspension suspension;
};

auto BeginPanelDrag(std::optional<PanelDrag>& drag, ui::Controls& controls, ui::ControlId panel,
                    const fungl::EventMouse& mouse, const ui::Reply& reply) -> void
{
    if (drag || mouse.synthetic || mouse.type != fungl::EventMouse::Type::ButtonPressed
        || mouse.button != fungl::EventMouse::Button::Left)
    {
        return;
    }

    const auto& hit = reply.controlHit;

    if (hit && hit->enabled && hit->target.id == panel)
    {
        std::ignore = drag.emplace(PanelDrag{mouse.device, hit->local, controls.suspend()});
    }
}
```

While suspended, handle motion from the initiating mouse in the
application. For a child of the UI root, use `view.mapping.toLocal`
and divide the resulting coordinates by `view.scale`. For an attachment,
map through the host instead. In parent-local units, subtract `offset`
and call `arrange` at the new origin with the original size.
End the drag on the matching left release or cancellation. Destroying
the gesture [restores input routing](#application-gestures).

### Pixel Painter toolbar

Keep the original [109 × 74 design](../example/pixelpainter/Layout.cpp)
centered on a whole-number scale so the canvas stays pixel aligned.
Set `view.scale = 1` on each fresh view. The board supplies its own fit
in window units. Keep the window's pixel density for text. The
application supplies **one outer box**. Nested rows and columns
place every control. The ink selector supplies its own six-column grid.
[Pixel Painter's layout](../example/pixelpainter/Layout.cpp) uses the
resulting canvas and preview boxes for drawing and hit testing.

The diagram and snippets omit the two file pickers. In the
[working toolbar](../example/pixelpainter/Toolbar.cpp), **Open PNG** and
**Save PNG as** come before **Undo** in the command row.

```text
controls.root()                     Manual placement in the UI scene
└── board                Column     One explicit box
    ├── header           Row
    │   ├── logo         Group      Space for application artwork
    │   ├── title        Label      Expands horizontally
    │   └── commands     Row        Undo, Clear, Export PNG
    └── body             Row        Expands vertically
        ├── canvas       Group      Space for the 16 × 16 drawing
        └── sidebar      Column     Expands horizontally
            ├── previewSection  Column
            │   ├── previewRow  Row
            │   │   ├── previewLabel     Expands horizontally
            │   │   └── previewCommands  Row of Tile and preview export
            │   └── preview     Group    Space for the preview image
            ├── inkSection      Column   Expands vertically
            │   ├── paletteLabel
            │   └── ink         ChoiceGroup with a 6 × 3 item grid
            └── tools           ChoiceGroup with an equal-width item row
```

The transparent slots reserve space without intercepting pointer events.
The [application drawing](../example/pixelpainter/View.cpp) and canvas
input use the same [resolved boxes](#drawing-and-picking-the-artwork).
Tab skips the structural groups, labels and disabled commands. Each
selector remains one stop.

Read the snippets with the [imports](#a-first-look) and
[`example/pixelpainter`](../example/pixelpainter/) as an include directory.
The application owns `fungl::scene::Scene scene`, `ui::Controls controls{scene}`,
its `Painter` and the returned `ToolbarIds`. The working example wraps
these IDs and layout helpers in [`Toolbar`](../example/pixelpainter/Toolbar.h).
The [event handler](../example/pixelpainter/ToolbarInput.cpp) calls
[`Painter::clear()`](../example/pixelpainter/Painter.cpp) for the Clear
command. The application owns the [export callback](#announce-a-save-result).

[Theme](#reusable-colors-and-ink) · [Tree](#create-the-toolbar) ·
[Layout](#arrange-on-startup-and-resize) · [Artwork](#drawing-and-picking-the-artwork) ·
[Actions](#apply-one-action) · [Refresh](#refresh-from-the-model) ·
[Event handling](#route-an-event-and-prepare-a-frame)

#### Reusable colors and ink

A `ui::Palette` names the roles a theme supplies. Pixel Painter's
`Palette` array holds the [18 pixel colors](../example/pixelpainter/Artwork.cpp).
Convert those once to swatches in the same order the painter uses for ink.
Changing a theme cannot change the contents of a pixel.

```cpp
#include "Artwork.h"
#include "Painter.h"

namespace paint
{
    inline constexpr fungl::Color Background{.r = 0.085F, .g = 0.086F, .b = 0.15F};
    inline constexpr fungl::Color Panel{.r = 0.17F, .g = 0.17F, .b = 0.26F};
    inline constexpr fungl::Color White{.r = 0.96F, .g = 0.95F, .b = 1};
    inline constexpr fungl::Color Muted{.r = 0.63F, .g = 0.64F, .b = 0.78F};
    inline constexpr fungl::Color Mint{.r = 0.35F, .g = 0.95F, .b = 0.76F};
    inline constexpr fungl::Color Coral{.r = 1, .g = 0.4F, .b = 0.48F};
}

constexpr auto Pencil = 0UZ;
constexpr auto Eraser = 1UZ;

namespace theme
{
    inline constexpr fungl::Color Gold{.r = 1, .g = 0.8F, .b = 0.28F};
    inline constexpr fungl::Color Glow{.r = 1, .g = 1, .b = 1, .a = 0.12F};
    inline constexpr fungl::Color Shade{.a = 0.23F};

    inline constexpr fungl::Color InkEdge{.r = 1, .g = 1, .b = 1, .a = 0.2F};

    inline constexpr ui::Palette Default{
        .background = paint::Panel,
        .foreground = paint::White,
        .accent = paint::Mint,
        .accentForeground = paint::Background,
        .hovered = Glow,
        .pressed = Shade,
        .disabled = paint::Muted,
        .disabledBackground = paint::Panel,
        .focus = Gold};

    inline constexpr ui::Palette Export{.background = paint::Mint, .foreground = paint::Background};
    inline constexpr ui::Palette Error{.background = paint::Coral, .foreground = paint::Background};
}

[[nodiscard]] auto InkChoices(std::size_t selected) -> ui::ChoiceGroup
{
    constexpr std::array names{"Midnight", "Slate", "Grey", "Silver", "Ivory", "Brown",
                               "Crimson", "Red", "Orange", "Gold", "Lemon", "Pink",
                               "Teal", "Mint", "Cyan", "Blue", "Violet", "Lavender"};
    static_assert(std::size(names) == std::size(Palette));
    ui::ChoiceGroup group{.name = "Ink color", .items = {}, .selected = selected};
    group.items.reserve(std::size(names));

    for (const auto& [name, pixel] : std::views::zip(names, Palette))
    {
        constexpr float maximum = 255.0F;
        const fungl::Color color{.r = pixel.r / maximum, .g = pixel.g / maximum, .b = pixel.b / maximum};
        group.items.push_back({.name = name, .swatch = color});
    }

    return group;
}
```

#### Create the toolbar

Build the tree once. The header and preview row have no gaps between
their label and the following group. Set those layouts at creation.
The other containers get their scale-dependent spacing in
[`SetToolbarMetrics`](#arrange-on-startup-and-resize). If setup fails,
discard this dedicated registry and scene before retrying.

```cpp
struct ToolbarIds
{
    ui::ControlId board, header, logo, title, commands, undo, clear, save;
    ui::ControlId body, canvas, sidebar;
    ui::ControlId previewSection, previewRow, previewLabel, previewCommands, tile, savePreview, preview;
    ui::ControlId inkSection, paletteLabel, ink, tools;
};

[[nodiscard]] auto CreateToolbar(ui::Controls& controls, const Painter& painter)
    -> std::expected<ToolbarIds, fungl::Error>
{
    return fungl::update(controls, [&](auto& widgets)
    {
        ToolbarIds ids;
        const auto root = controls.root();
        widgets.setPalette(root, theme::Default);

        ids.board = widgets.add(root, ui::Group{});
        ids.header = widgets.add(ids.board, ui::Group{.layout = ui::Row{}});
        ids.logo = widgets.add(ids.header, ui::Group{});
        ids.title = widgets.add(ids.header, ui::Label{"PIXEL PAINTER", "Pixel Painter"});
        ids.commands = widgets.add(ids.header, ui::Group{});
        ids.undo = widgets.add(ids.commands, ui::Button{"UNDO", "Undo"});
        ids.clear = widgets.add(ids.commands, ui::Button{"CLEAR", "Clear"});
        ids.save = widgets.add(ids.commands, ui::Button{"EXPORT PNG", "Export PNG"});
        widgets.setPalette(ids.save, theme::Export);

        ids.body = widgets.add(ids.board, ui::Group{});
        ids.canvas = widgets.add(ids.body, ui::Group{});
        ids.sidebar = widgets.add(ids.body, ui::Group{});
        ids.previewSection = widgets.add(ids.sidebar, ui::Group{});
        ids.previewRow = widgets.add(ids.previewSection, ui::Group{.layout = ui::Row{}});
        ids.previewLabel = widgets.add(ids.previewRow, ui::Label{"PREVIEW", "Preview"});
        ids.previewCommands = widgets.add(ids.previewRow, ui::Group{});
        ids.tile = widgets.add(ids.previewCommands, ui::Toggle{
            .text = "TILE [T]", .name = "Tile preview", .checked = painter.tiledPreview});
        ids.savePreview = widgets.add(ids.previewCommands, ui::Button{"PNG [V]", "Export preview PNG"});
        ids.preview = widgets.add(ids.previewSection, ui::Group{});
        widgets.setPalette(ids.savePreview, {.foreground = paint::Mint});

        ids.inkSection = widgets.add(ids.sidebar, ui::Group{});
        ids.paletteLabel = widgets.add(ids.inkSection, ui::Label{"PALETTE", "Palette"});
        ids.ink = widgets.add(ids.inkSection, InkChoices(painter.selected));
        widgets.setStyle(ids.ink, {.borderWidth = 1.0F});
        widgets.setPalette(ids.ink, {.border = theme::InkEdge});
        ids.tools = widgets.add(ids.sidebar, ui::ChoiceGroup{
            .name = "Tool",
            .items = {{.text = "PENCIL", .name = "Pencil"}, {.text = "ERASER", .name = "Eraser"}},
            .selected = painter.erasing ? Eraser : Pencil});
        widgets.setPalette({ids.tools, Eraser}, {.accent = paint::Coral});
        return ids;
    });
}
```

Pencil takes the root's mint accent. Eraser overrides just the accent,
so both still inherit the same caption, hover, pressed and focus roles.
The preview export button uses mint **text**. The main export button
uses a mint **background**. A plain button never becomes checked.
The palette gets a faint white edge around each swatch. The swatch
name and ink come from `InkChoices`, even when the theme changes.

#### Arrange on startup and resize

Keep the integer scale and centering rule from the application. A
design unit is the largest whole number of window units that leaves
three units of margin on each side, with a minimum scale of one.
Tiny windows can give the board a negative origin. Its layout stays
intact and the view clips the result.

```cpp
struct ToolbarFit
{
    int unit;
    fungl::Bounds area;

    [[nodiscard]] auto compact() const -> bool
    {
        return unit < 3;
    }
};

[[nodiscard]] auto FitToolbar(fungl::Size size) -> ToolbarFit
{
    constexpr int width = 109;
    constexpr int height = 74;
    constexpr int margin = 3;
    const int unit = std::max(1, std::min(size.width / (width + 2 * margin),
                                         size.height / (height + 2 * margin)));
    const int left = (size.width - width * unit) / 2;
    const int top = (size.height - height * unit) / 2;
    return {.unit = unit,
            .area = {.left = static_cast<float>(left),
                     .top = static_cast<float>(top),
                     .right = static_cast<float>(left + width * unit),
                     .bottom = static_cast<float>(top + height * unit)}};
}
```

The helper below sets **sizes and gaps**. The rows and columns compute
positions. The header stretches the command group across its height
and centers a title four design units high. It reserves space for
the logo, leaves the title width flexible and measures the command
group from its three fixed buttons. The body reserves a square canvas.
The sidebar gets the remaining width.

At a scale of two, the preview commands and palette label each use
the two units of space normally left below them. An eight-unit bitmap
font then fits without shrinking its strokes. The preview image and
swatches stay in place.

```cpp
auto SetToolbarMetrics(ui::Update& widgets, const ToolbarIds& ids, const ToolbarFit& fit) -> void
{
    const auto u = static_cast<float>(fit.unit);
    const bool compact = fit.compact();
    const auto actionWidth = (compact ? 7.0F : 14.0F) * u;
    const auto shortGap = fit.unit == 2 ? 0.0F : u;
    const auto shortHeight = 4 * u - shortGap;

    widgets.setLayout(ids.board, ui::Column{.spacing = 4 * u});
    widgets.setSizePolicy(ids.header, {.height = ui::fixed(6 * u)});
    widgets.setSizePolicy(ids.logo, {.width = ui::fixed(7 * u)});
    widgets.setSizePolicy(ids.title, {.width = ui::expand(), .height = ui::fixed(4 * u)});
    widgets.setLayout(ids.commands, ui::Row{.spacing = 2 * u});
    widgets.setSizePolicy(ids.undo, {.width = ui::fixed(11 * u)});
    widgets.setSizePolicy(ids.clear, {.width = ui::fixed(11 * u)});
    widgets.setSizePolicy(ids.save, {.width = ui::fixed(21 * u)});

    widgets.setLayout(ids.body, ui::Row{.spacing = 4 * u});
    widgets.setSizePolicy(ids.body, {.height = ui::expand()});
    widgets.setSizePolicy(ids.canvas, {.width = ui::fixed(64 * u)});
    widgets.setSizePolicy(ids.sidebar, {.width = ui::expand()});
    widgets.setLayout(ids.sidebar, ui::Column{.spacing = 3 * u});

    widgets.setLayout(ids.previewSection, ui::Column{.spacing = shortGap});
    widgets.setSizePolicy(ids.previewSection, {.height = ui::fixed(28 * u)});
    widgets.setSizePolicy(ids.previewRow, {.height = ui::fixed(shortHeight)});
    widgets.setSizePolicy(ids.previewLabel, {.width = ui::expand()});
    widgets.setLayout(ids.previewCommands, ui::Row{.spacing = u});
    widgets.setSizePolicy(ids.tile, {.width = ui::fixed(actionWidth + 2 * u)});
    widgets.setSizePolicy(ids.savePreview, {.width = ui::fixed(actionWidth)});
    widgets.setSizePolicy(ids.preview, {.height = ui::expand()});

    widgets.setLayout(ids.inkSection, ui::Column{.spacing = shortGap});
    widgets.setSizePolicy(ids.inkSection, {.height = ui::expand()});
    widgets.setSizePolicy(ids.paletteLabel, {.height = ui::fixed(shortHeight)});
    widgets.setSizePolicy(ids.ink, {.height = ui::expand()});
    widgets.setItemLayout(ids.ink, ui::Grid{.columns = 6, .spacing = u});
    widgets.setSizePolicy(ids.tools, {.height = ui::fixed(6 * u)});
    widgets.setItemLayout(ids.tools, ui::Row{.spacing = u});

    const int scale = std::max(1, (fit.unit + 2) / 4);
    const auto captionSize = 8.0F * static_cast<float>(scale);
    const auto titleSize = 8.0F * static_cast<float>(std::max(1, fit.unit / 2));
    widgets.setStyle(ids.board, {.cornerRadius = u, .borderWidth = 0.0F, .fontSize = captionSize});
    widgets.setStyle(ids.title, {.fontSize = titleSize});

    widgets.setText(ids.title, compact ? "PAINT" : "PIXEL PAINTER");
    widgets.setText(ids.undo, compact ? "Z" : "UNDO");
    widgets.setText(ids.clear, compact ? "C" : "CLEAR");
    widgets.setText(ids.previewLabel, fit.unit <= 4 * scale ? "VIEW" : "PREVIEW");
    widgets.setText(ids.tile, compact ? "T" : "TILE [T]");
    widgets.setText(ids.savePreview, compact ? "V" : "PNG [V]");
    widgets.setText({ids.tools, Pencil}, compact ? "P" : "PENCIL");
    widgets.setText({ids.tools, Eraser}, compact ? "E" : "ERASER");
}

[[nodiscard]] auto ArrangeToolbar(ui::Controls& controls, const ToolbarIds& ids, const ToolbarFit& fit,
                                  std::optional<int> previousUnit = {}) -> std::expected<void, fungl::Error>
{
    return fungl::update(controls, [&](auto& widgets)
    {
        if (previousUnit != fit.unit)
        {
            SetToolbarMetrics(widgets, ids, fit);
        }

        widgets.arrange(ids.board, fit.area);
    });
}
```

At startup omit `previousUnit`. On resize pass the last successfully
applied unit. If only the center changes, the board moves through a
single local translation. The children's local boxes stay cached.
On failure discard the saved unit so a retry reapplies all metrics.

The sidebar is 41 units wide. The preview image gets 24 units of
height. The ink grid gets 20, enough for three rows of 6 with two
gaps of 1. Each of its six columns is also 6 wide. The two tools
split the remaining row into widths of 20 with a gap of 1. These
are **results** in design units. The application never builds arrays
of button or swatch rectangles. Down from Red (7) still reaches
Mint (13). `setText` changes **ERASER** to **E** while preserving its
accessible name, flags and coral accent.

#### Drawing and picking the artwork

Use one placement pass to read the two empty groups. Their boxes include
the board's origin even when recentering leaves the local layout intact.
Pixel Painter computes its own scale from the window size. Use a
window-sized mapping with `view.scale = 1` for placement, input and
drawing. This keeps the UI root in window units.

Here the application draws its images directly and needs their boxes.
If the images become retained scene nodes, the two groups can instead
supply [content nodes](#content-nodes) for drawing in local coordinates.

```cpp
struct ArtworkBoxes
{
    fungl::Bounds canvas;
    fungl::Bounds preview;
};

[[nodiscard]] auto ReadArtworkBoxes(ui::Controls& controls, const ToolbarIds& ids, const ui::View& view)
    -> std::expected<ArtworkBoxes, fungl::Error>
{
    if (auto placed = controls.layout(view); !placed)
    {
        return std::unexpected{std::move(placed.error())};
    }

    auto canvas = controls.bounds(ids.canvas);

    if (!canvas)
    {
        return std::unexpected{std::move(canvas.error())};
    }

    auto preview = controls.bounds(ids.preview);

    if (!preview)
    {
        return std::unexpected{std::move(preview.error())};
    }

    return ArtworkBoxes{.canvas = *canvas, .preview = *preview};
}
```

The [canvas and preview drawing](../example/pixelpainter/View.cpp) and
[application input](../example/pixelpainter/Painter.cpp) would consume
these boxes instead of deriving the same positions independently. Keep
the canvas's 16 × 16 pixel mapping, half-open cell tests and integer
tile size of `4 * fit.unit` in the application. Use the whole preview
backdrop for input even when the texture is centered inside it.

| Window | Unit | Board origin | Tile button | What to check |
| --- | --- | --- | --- | --- |
| 960 × 640 | 8 | (44, 24) | 128 × 24 at (668, 104) | The 512 × 512 canvas starts at (44, 104). |
| 390 × 844 | 3 | (31, 311) | 48 × 9 at (265, 341) | Check that **TILE [T]** fits at font size 8. |
| 260 × 180 | 2 | (21, 16) | 18 × 8 at (205, 36) | **T** and **V** use font size 8. The preview still starts at (157, 44). |
| 45 × 22 | 1 | (−32, −26) | 9 × 3 at (60, −16) | The canvas starts at (−32, −16). A hit at the window origin picks cell (8, 4). |

The unit-one case tests clipping and picking. Keep its original
rectangles and [omit captions that cannot fit](#font-sizing), including
the three-unit preview row. Preserve control names for accessibility.

#### Apply one action

`route` has already changed the control when the application receives
the reply. The toggle's new value can be `false` and the chosen item can
be zero. Each optional tests for a matching action.

```cpp
auto Apply(const ui::Reply& reply, const ToolbarIds& ids, Painter& painter) -> void
{
    if (reply.activated(ids.undo))
    {
        painter.undo();
    }
    else if (reply.activated(ids.clear))
    {
        painter.clear();
    }
    else if (reply.activated(ids.save))
    {
        painter.save();
    }
    else if (reply.activated(ids.savePreview))
    {
        painter.savePreview();
    }
    else if (auto checked = reply.toggled(ids.tile))
    {
        painter.tiledPreview = *checked;
    }
    else if (auto tool = reply.chosen(ids.tools))
    {
        painter.erasing = *tool == Eraser;
    }
    else if (auto color = reply.chosen(ids.ink))
    {
        painter.selected = *color;
        painter.erasing = false;
    }
}
```

#### Refresh from the model

Use one silent update after an action, shortcut, canvas change or export
status change. The model owns the selection and Undo history. In compact
mode a failed save still says **PNG** but turns coral. Restore
`theme::Export` when the status expires. Clearing the override would
expose the root's dark button background.

```cpp
[[nodiscard]] auto RefreshToolbar(ui::Controls& controls, const ToolbarIds& ids,
                                  const Painter& painter, const ToolbarFit& fit)
    -> std::expected<void, fungl::Error>
{
    const auto status = std::chrono::steady_clock::now() < painter.statusUntil ? painter.status : std::string_view{};
    const auto caption = std::empty(status) ? "EXPORT PNG" : status;

    return fungl::update(controls, [&](auto& widgets)
    {
        widgets.setEnabled(ids.undo, !std::empty(painter.history));
        widgets.setChecked(ids.tile, painter.tiledPreview);
        widgets.setSelected(ids.tools, painter.erasing ? Eraser : Pencil);
        widgets.setSelected(ids.ink, painter.selected);
        widgets.setPalette(ids.save, status == "SAVE ERROR" ? theme::Error : theme::Export);
        widgets.setText(ids.save, fit.compact() ? "PNG" : caption);
    });
}
```

#### Route an event and prepare a frame

Call `CreateToolbar` once. Set `view.scale = 1` and compute
`fit = FitToolbar(view.size)` at startup and on resize. Check
`ArrangeToolbar`, `RefreshToolbar` and `ReadArtworkBoxes` in order.
Save the new fit and boxes only on success. A change to layout rules or
reserved space also requires new artwork boxes. In the
[window handler](../example/pixelpainter/main.cpp), apply an action
before testing whether the control consumed the input. Return the
complete reply so the fallback can distinguish controls from canvas.

```cpp
[[nodiscard]] auto RouteToolbar(ui::Controls& controls, const ToolbarIds& ids, Painter& painter,
                                const ToolbarFit& fit, const fungl::Event& event, const ui::View& view)
    -> std::expected<ui::Reply, fungl::Error>
{
    auto reply = controls.route(event, view);

    if (!reply)
    {
        return std::unexpected{std::move(reply.error())};
    }

    if (reply->action)
    {
        Apply(*reply, ids, painter);

        if (auto refreshed = RefreshToolbar(controls, ids, painter, fit); !refreshed)
        {
            return std::unexpected{std::move(refreshed.error())};
        }
    }

    if ((reply->handled || reply->controlHit) && (std::holds_alternative<fungl::EventMouse>(event)
                                                 || std::holds_alternative<fungl::EventTouch>(event)))
    {
        painter.hover.reset();
    }

    return reply;
}
```

For an unhandled event, inspect `controlHit` before sending pointer
input to the canvas. Keep shortcuts and window handling available to
the application. The preview image toggles tiling on press. A canvas
stroke holds a [suspension guard](#keep-a-gesture-across-events)
until it ends. Refresh after those model changes before routing another
event or reading an accessibility snapshot.

**Status expiry.** Check `RefreshToolbar` immediately before each `sync`
as well. Equal settings leave caches clean. If the app sleeps between
frames, request a frame when `painter.statusUntil` arrives. This restores
the export caption and color without another input event or announcement.

| Red is already selected and Eraser is active | Result |
| --- | --- |
| Press Red | The swatch captures the pointer. No action yet. |
| Release over Red | `route` returns `Chosen{ids.ink, 7, 7}` in this handler. |
| Apply and refresh | The ink stays red. `setSelected(ids.tools, Pencil)` restores Pencil silently. The next canvas press can draw red immediately. |
| Draw | Call `controls.sync(view)`, check the [report](#sync-failures), draw the artwork and toolbar scene in order, then check `window.display()`. |

### A custom painter

Per-item palette overrides handle the tool colors. For an optional
top-aligned title, pass `DrawTitle` to `widgets.setPainter(ids.title, DrawTitle)`.
Use `drawCaption` to reuse fitting, the selected font and state colors.
The box below occupies the first line of the title's local canvas.

```cpp
auto DrawTitle(fungl::DrawList& list, const ui::PaintContext& context) -> void
{
    const auto height = std::min(context.style.fontSize, static_cast<float>(context.size.height));
    context.drawCaption(list, {0, 0, static_cast<float>(context.size.width), height}, ui::Align::Start);
}
```

The walkthrough uses the default focus ring and swatch decoration.
See the [rendering tests](../test/ui/ControlsRendering.test.cpp) for
their appearance and hit areas.

### Keep a gesture across events

Store the pointer identity and suspension guard together. The canvas
owns an optional `Stroke` for the length of the gesture. Call this helper
only after an unhandled touch press hits the canvas.

```cpp
struct Stroke
{
    std::uint64_t device;
    std::uint64_t finger;
    ui::InputSuspension suspension;
};

auto BeginStroke(std::optional<Stroke>& active, ui::Controls& controls, const fungl::EventTouch& press) -> void
{
    if (!active)
    {
        std::ignore = active.emplace(Stroke{press.device, press.finger, controls.suspend()});
    }
}
```

Process motion and release only for the matching device and finger.
Call `active.reset()` on completion or cancellation. Discarding the
gesture for any reason releases the guard, including when the canvas
itself is destroyed.

### Announce a save result

Call this helper once from the application's
[save completion handler](../example/pixelpainter/Painter.cpp). The
application defines `Announce` here. An adapter can announce the
result even when the caption stays **PNG**.

```cpp
using Announce = std::function<void(std::string)>;

auto ReportExport(const Announce& announce, const std::expected<void, fungl::Error>& result) -> void
{
    if (announce)
    {
        announce(result ? "PNG exported" : "PNG export failed");
    }
}
```

## Decisions for review

Controls are values, IDs identify them, and applications can wrap
those IDs in their own objects. These decisions affect what callers
write and which behavior they can depend on.

| Topic | API decision | Reason |
| --- | --- | --- |
| [Scoped updates](#scoped-updates) | Check the owner type before the callback. Return IDs, `void` or a checked result with `fungl::Error`. | Generic lambdas work across modules. One result covers calls made through both supplied objects, even with separate scenes. |
| [Helpers](#ownership-and-errors) | Allow direct checked edits and independent nested updates. Keep input, snapshots and sync outside the outermost registry update. | Helpers and application wrappers remain usable. Passing the existing `Update&` shares the first error. |
| [Construction](#values) | Use `text`, then `name` on labels, buttons and toggles. Set `checked` last on toggles. | A second string supplies an accessible name consistently. |
| [Hierarchy](#attaching-to-a-scene) | Keep both `add` overloads. Call `attach` when an existing control needs another scene host. | A toolbar on a radar inherits UI defaults from the root. A menu on an overlay keeps the button as its UI parent. |
| [Content](#content-nodes) | Return a stable scene group between a control's background and children. | A map moves with its panel. The panel's zoom buttons remain in front. |
| [Layout](#layout-management) | Default to cross-axis stretch. Explicit alignment uses preferred sizes. Shrink weighted children first. Support per-edge padding. | A title can shorten without shrinking adjacent commands. |
| [Caption fit](#caption-placement) | Left-align labels, center other captions and reserve the largest border. Allow local or kind-specific alignment. | Hovering or pressing a button leaves room for the same text. |
| [Window view](#identity-and-layout) | Separate UI scale from pixel density. Install one hit test on the registry. | New views preserve the portal hit rule. Fixed logical views and Pixel Painter can keep their own fit. |
| [Layout bounds](#reading-layout-bounds) | Keep exact logical edges for layout, input and snapshots. | Drawing a caption on a whole-pixel boundary should leave adjacent hit regions intact. |
| [Caching](#layout-and-paint-caches) | Track measurement, arrangement and drawing separately. Store placement in local scene transforms. | Moving a panel preserves child layout. Resizing it can redistribute space. Input sees the result before paint. |
| [Nested interaction](#nested-targets) | Keep panels solid by default. Set `solid = false` on decoration. Give interactive children priority. | A badge lets a press reach the button. A fully covered row cannot fire invisibly. |
| [Appearance](#styling-a-control-kind) | Resolve properties individually and optionally limit a rule to one `PaintKind`. | A panel can have a light surface and dark labels while its buttons keep their own theme. |
| [Item properties](#identity-and-layout) | Use `Target` for operations shared by controls and items. Accept a plain `ControlId` for the whole control. | A caption edit keeps the item's flags, name, swatch and custom accent. |
| [Input](#when-actions-run) | Keep one synchronous `Reply` with at most one action. Pair pointer target and local point in `controlHit`. | Handlers can act immediately, start a panel drag or reject an edit with a silent setter. |
| [Frame report](#frame-report) | Return `std::expected<SyncReport, Error>`. Report unplaced controls and failed targets separately. | The first missing box is easy to find. A bad caption cannot stop unrelated input. |
| [Traversal](#tab-order-and-exclusive-choices) | Use tree order by default. Retain `setTabOrder` as a host override. | Independent keyboard order can cross containers without changing stacking or inherited properties. |
| [Choice](#control-catalog) | Keep indexed items with an optional selection. A `Chosen` action always identifies an item. | Applications can show a custom value between presets and still detect reselection. |

**Why distinguish activation from change?** Qt 6 Widgets exposes
separate `idClicked` and `idToggled` signals and can group buttons
independently of their layout. [Qt QButtonGroup](https://doc.qt.io/qt-6/qbuttongroup.html).
Qt can also emit `toggled` after `setChecked`.
[Qt QAbstractButton](https://doc.qt.io/qt-6/qabstractbutton.html#toggled).
Here a setter updates the control silently. That lets a shortcut update
the model and refresh the control without invoking the shortcut again.

**Still to validate before freezing the API**

- Compare [scoped setup](#create-the-toolbar) in a dedicated registry
  with [explicit cleanup](#radar-range-buttons) in a shared one.
  Consider automatic rollback separately if those recovery paths
  prove insufficient. Keep fluent control references and polymorphic
  wrappers in application code for now.
- Verify [font sizing](#font-sizing) with loaded and bitmap fonts before
  committing to new `Font` or `DrawList` methods.
- Repeat [focus transfer and notification checks](#desktop-and-browser-verification)
  for each new host, including entry and exit with one stop.
- Try equal grid tracks and automatic placement in both applications
  before considering explicit cell coordinates, spans or variable track
  sizes. Check whether fixed dimensions suffice for a square canvas.
- Exercise [content and attachments](#content-nodes) in a map panel,
  a clipped list and a menu outside its toolbar. Check host deletion,
  viewport placement, input and focus restoration. The application owns
  modal behavior, including shortcuts, scrolling and pending gestures.
- Compare fractional rendering with snapped text and strokes at several
  display scales. Keep layout coordinates exact during the comparison.
- Defer mutable selector membership until item identity and focus can
  survive reordering. A localized or repeated accessible name cannot
  reliably identify an item. Scrolling, animation, variable grid tracks
  and single-field theme edits can follow real application needs.

## Prototype checks

See the [registry](../test/ui/Controls.test.cpp),
[allocation recovery](../test/ui/ControlsAllocation.test.cpp),
[layout](../test/ui/ControlLayout.test.cpp), [input](../test/ui/ControlsInput.test.cpp),
[painting](../test/ui/ControlsRendering.test.cpp) and [scoped update](../test/Update.test.cpp)
tests alongside the [Instrument Panel](../test/PanelInput.test.cpp) and
[Pixel Painter](../test/Painter.test.cpp) tests. The [desktop and browser
verification](#desktop-and-browser-verification) records the API review
and walkthroughs for [roadmap step 4](roadmap.md#2-ui-and-layout). Use the
checklist below for regressions, additional platforms and profiling.

### Migration order

1. Check all three [update overloads](#update-overloads) with the same
   imports in each supported toolchain. Establish the shared result and
   scoped diagnostic rules before porting the examples.
2. Introduce indexed IDs, both `add` overloads, optional selection,
   `contentNode`, `attach` and subtree operations. Preserve application
   scene ownership and test both directions of integration.
3. Add the cascade, rules by kind, caption metrics and per-item overrides.
   Adapt [linear measurement and arrangement](../example/instrumentpanel/LinearLayout.cpp)
   for weights, asymmetric padding, grids and selectors. Compare cached
   measurements and arrangements with a full layout.
4. Use exact boxes for placement, input and snapshots. Add display scale,
   hit testing, pass-through panels and traversal. Keep painting in
   `sync`. Verify custom painters and [frame reports](#frame-report).
5. Port both applications. Use direct and scoped helpers, wire Pixel
   Painter's export callback and compare behavior and appearance.
6. Verify native and browser focus transfer, input ownership and
   accessibility with the platform adapters.

### New behavior to verify

| Exercise | Expected result |
| --- | --- |
| Complete an update | Return a group of IDs and use them in a second, `void` callback. Compare with direct calls for hierarchy, values, silent setters and dirty drawings. No callback is retained. |
| Check overloads | Import both modules and use `auto&` for scene-only, controls-only and combined lambdas. Check typed callbacks, reject reference results and foreign error types, and link a separate DLL consumer. |
| Compose helpers | Call a checked helper and a nested update on the same registry. Return `std::expected<T, Error>` for an ID bundle and for `void`. Test helper failure, scoped failure and both together. Require a single result and the first scoped error with its call site. |
| Fail a UI update | Disable a pressed control, fail an addition, then try another addition and a setter. Check the first error, invalid IDs, discarded result, preserved cancellation and skipped setter. Remove the partial subtree by its saved parent ID and retry. |
| Combine a scene and controls | Create a radar panel and Reset button. Change pose and enabled state together. Repeat with independent world and UI scenes. Accept either pair. Fail only the operation that uses an invalid or foreign node. |
| Share the first error | Fail a node addition then try a control addition. Reverse the failure order and check that a skipped drawable is never captured. Preserve earlier nodes and controls. Check that the callback continues, its result is discarded and cleanup through a saved parent works. |
| Check update boundaries | After a scoped failure check both `failed()` flags, direct cleanup, nested calls and explicit layout. During the outermost edit reject routing, focus, activation, snapshots and `sync` independently. Confirm observation works again after return. |
| Unwind an update | Throw before and after a recorded error. Verify propagation, guard cleanup and retry for controls alone and with a scene. Repeat with a throwing drawable. |
| Resize a nested layout | Exercise the [workspace](#a-full-window-layout) with spare width, a capped sidebar, a shortage and an empty inner box. Check the 3-to-1 surplus split, redistributed excess, alignment and compressed gaps. Resize before a click in the same event batch. Hit the new box without painting. |
| Fit a narrow row | Compare the title and three commands at widths 402 and 246, then below the minima. Check all cross alignments, capped expansion, one-sided padding and a three-column grid only two pixels wide. |
| Switch placement modes | Enable a parent layout, reject direct placement of a managed child, then clear the layout and recover its saved manual box. Reject zero columns, reversed size limits and nonfinite values without disturbing valid placement. |
| Reflow a selector | Add 60 units to a six-column grid. Each cell gains 10 in width. Hide one item, disable another and change the column count. Verify the partial last row, stable indices and selection, arrow neighbors and Tab order. |
| Draw inside a panel | Fetch `contentNode` twice, add two leaves and a zoom button, then move and hide the panel. Check stacking, click ownership and removal of content. Preserve unrelated application nodes. |
| Attach an overlay | Move a child out of its managed layout and arrange it on a host. Check inherited flags, style, traversal and removal with the parent. Detach and recover prior placement. Test a deleted host, a nested viewport and cycles. |
| Diagnose placement | Add an unplaced button, a hidden one, a group awaiting layout and an explicitly empty box. Report only the missing placements. Supply their boxes and verify the next report clears. |
| Read artwork bounds | Check an empty group's box after `layout`, `route` and `sync`. Move the board and reject stale reads until placement succeeds. Compare an item, its selector's padded box, a hidden child and a container attached to a transformed scene group. |
| Read a window view | Compare `fromWindow` with explicit scale, mapping and density at 100%, 125% and 150%. Test equal window and fixed logical extents, a draw-time camera, an overlay and a closed window. Verify one hit predicate survives every refresh. |
| Edit an item | Give Eraser an accent and disable it. Shorten its caption and verify the name, flags and palette survive. Test item visibility, group visibility, swatch ink, theme changes, clearing a palette and out-of-range indices. Compare direct calls with scoped updates. |
| Nest controls | Move a fractional-width button with a child shortcut label. The child keeps its local layout units. A hit over the label reaches the button. An interactive child can capture its own press. |
| Cover a row | Test a decorative badge, an interactive child and a solid panel. Verify pointer, Tab, activation and snapshot eligibility at shared edges during fractional resize. Repeat with an independently attached overlay and a portal frame. |
| Add by scene group | Attach two controls to one group and a third to another. Check root inheritance, `children`, `info`, placement independent of the root layout and picks after moving the group. Reject a leaf or foreign node. Delete the first group and verify immediate invalidation of its branches only. |
| Change parents | Reorder a scene-attached toolbar at the root. Verify that its scene parent stays the same. Move it under a panel and check that the panel now supplies placement and inheritance. |
| Move a branch | Reparent a focused subtree before a sibling. Check identity, inherited values, sibling stacking, depth-first Tab and snapshot order. Reject a cycle or foreign sibling without partial changes. A host Tab override must leave stacking and snapshot order intact. |
| Drag a panel | Press exposed surface, a child and a disabled panel. Verify target, local point outside during capture, wheel routing and no accidental canvas stroke. Try a second pointer while Space is armed. |
| Remove a subtree | Remove a toolbar attached to a scene group during capture. All descendant IDs become stale, the release does nothing and the group and artwork survive. Clear the scene, verify that even controls under `scene.root()` are stale and reuse the UI root. |
| Propagate state | Disable Undo, disable the toolbar, then re-enable the toolbar. Undo stays disabled. Hide or disable an ancestor or pressed item and restore it before release without a sync. No action fires. |
| Resolve appearance | Override the root, toolbar and button independently. Check explicit zero and transparent color. Change the theme, then clear an override. Verify the latest inherited value, unchanged sibling caches and a refresh of the compact export error color. |
| Theme one kind | Apply a light panel rule, padded buttons, a local button accent and a nested panel. Test precedence, clearing and the label boundary. Inspect local kind overrides, manual bounds and item colors after removal. |
| Combine states | Check a toggle and its shortcut in every state. Verify caption contrast after a local palette edit, a visible selected swatch at zero border width, unchanged ink and local padding. |
| Fit text | Try sizes 12 and 16, a loaded font created at 24 and different pixel densities. Shorten a long UTF-8 caption without preparing an oversized mask. A clipped label with no room for dots still has an accessible name and box. |
| Reserve caption space | Size a button by its caption. Press, hover and check it without losing text. Compare left, center and right alignment and `drawCaption` beside an icon. Check an empty label and a swatch without text. |
| Handle one event | Deliver press, release and another input in one event batch. Apply the action before handling the third event. Check the application model before drawing. A canceled release produces no action. |
| Defer painting | Cross 50 buttons, request focus, activate and inspect the snapshot. Count zero painter calls until `sync`. Draw only final changes. |
| Isolate a failed paint | Fail a label during an unrelated press. Verify a named failure with the original error, successful sibling draws and an actionable release. Fail the pressed target instead. Check initial failure, stale value, retry, cancellation and late release. Fail placement separately. |
| Guard callbacks | Attempt registry edits from a painter and a hit test. Reject them before mutation. Remove a host externally and revalidate targets. Throw from each callback, check the error path and retry. |
| Keep one owner | Check right-button release, disabled touch moves and release, radio arrow repeats, repeats after Tab exit and an extra finger. Hide an entire row and navigate with Up and Down. Verify one activation per physical pen press. |
| Inspect a reply | Start a selector with `std::nullopt`. Choose zero, reselect it and clear it silently. Query each reply twice. Verify a focused radio selection, a toggle becoming false and unmatched IDs. |
| Handle interruptions | Leave and reenter while pressed, click while Space is armed, lose focus and cancel restoration. Close after a failed layout. Check wheel input over Save reaches the host with `controlHit`. |
| Inspect accessibility | Verify parent targets, stable names, inherited disabled state, hidden ancestors, labels behind a dialog and choice items. Removing a subtree invalidates requests to its old targets. |

### Performance checks

Compare wide and deep trees, unchanged frames, a leaf edit, a branch
edit and a root theme change. For a repeatable workload, route
pointer motion over 200 controls sharing a scene with 5,000 symbols.
Repeat with the controls in their own scene and measure accessibility
snapshots separately at 1,000 controls.

- Count measurements, arrangements, scene transform writes and paints
  independently. After initial placement, repeat unchanged calls and
  setters. Expect no layout work or scan for dirty controls. Count
  scene eligibility checks separately.
- Translate a board, then rotate and scale its host. Keep local boxes
  and measurements. Verify updated picks and scale-sensitive drawings.
  Resize a window with a fixed logical view, then change the logical
  extent. Only the latter should redistribute the root's children.
- Change a palette, then a caption, then a grid's column count. Check
  which ancestors were measured and which children were arranged.
  Combine edits before routing. Compare cached results with a fresh
  layout and check that unrelated branches stayed clean.
- Compare one pick per accessible target with a shared traversal over
  the same application leaves. Verify the same centers, clips, stacking
  and accepted hits. Count predicate calls as well as elapsed time.
- Count allocations, text preparations, repaints and bytes uploaded.
  Alternate sizes 12 and 16 in a loaded font at density 1.5. Compare
  one scaled face with the [two-face cache](../src/Font.cpp). Choose a
  base size other than 18 or 24 so both sizes need a scaled face. During
  continuous resize, measure glyph reuse and sharpness with the exact
  canvas fit and with reusable raster sizes.
- Change only a panel's `surface` with 200 ordinary buttons underneath.
  Measure inherited resolution separately from repainting and verify
  that only drawings that use the changed role are recaptured. Repeat
  with a custom painter that reads the full palette.
- Compare a separate UI scene, as in Pixel Painter,
  with a shared scene. Prefer a separate scene when all controls draw above the
  application. Keep one shared scene when controls must interleave
  with portals, as in Instrument Panel.

### Preserve existing behavior

| Exercise | Evidence to collect |
| --- | --- |
| Retain the Instrument Panel | Extend the [traversal and cancellation tests](../test/PanelInput.test.cpp) with the focus rules below. Verify the tree alone yields Tile, Pause, Reset, range group and Auto. Check a portal raise before the next draw. Compare idle, focused and pressed frames with the [rendering tests](../test/InstrumentPanelRendering.test.cpp). |
| Try Pixel Painter | Verify compact captions, disabled Undo, tool selection, reselecting red from Eraser, shortcut synchronization, canceled clicks and strokes crossing the toolbar. Check that the highlighted cell clears over the toolbar. Extend [Painter tests](../test/Painter.test.cpp). |
| Compare appearance | Match the panel's Auto and Pause colors, Pixel Painter's Eraser and its export error, including compact mode. At 390 × 844 the preview's Tile button is only 48 × 9 units. Check that its focus outline is visible and its caption is readable. Focus a swatch in the middle of the palette at small sizes, and a control beside a viewport edge. |
| Exercise the contract without a window | Check failed additions, stale and foreign IDs, item bounds, setter silence, order after relabeling and removal during capture. Arrange the four ranges with one box. Reject a reversed box and verify the prior positions and four Tab stops survive. Test both modes with disabled, hidden and covered items. |
| Compare Pixel Painter geometry | Compare the [nested toolbar](#pixel-painter-toolbar) with [expected positions](../test/Layout.test.cpp) at 960 × 640, 390 × 844, 260 × 180 and 45 × 22. Allow the [compact row adjustment](#drawing-and-picking-the-artwork) at unit 2. Check every swatch, both tools, the preview controls and both drawing slots. Preserve offscreen and shared-edge cases in the [layout tests](../test/Layout.test.cpp). |
| Interrupt a gesture | During a portal drag and a canvas stroke, try a second finger, the wheel and Tab. Cancel each gesture and check that controls respond again. Move a guard and nest two guards. Only destruction of the last owner restores routing. |
| Check rendering and picking | Compare fresh and updated scenes after resize and density changes. Check the panel's inner ring and the default outer ring separately. Captions and rings must leave hit areas unchanged. A covered control cannot activate through a frame. |
| Check shared edges | Use separate buttons for unequal widths of 10.4 and 0.4 units. Repeat with equal fractional cells in a selector. Scale the parent fractionally and probe both sides of the shared edge. Only the right or lower neighbor owns the exact edge. |
| Check inherited drawing state | Put a text-only custom painter under a text-only shader. Verify that the invisible hit rectangle receives clicks and adds neither visible pixels nor a shader error. |
| Traverse a browser canvas | Test zero, one and several eligible stops. Check Tab and Shift+Tab exits, re-entry and capture. Keep standalone wrapping unchanged. |
| Use a screen reader | Check role, name, value, focus and activation on a native platform and in the browser. Verify swatch names, Undo when labeled Z and covered controls. Trigger two identical export failures. Expect two announcements with no extra on redraw, no name change and no focus move. Record the platform, reader and remaining gaps. |

**Instrument Panel.** Check [keyboard focus and traversal](../example/README.md#keyboard-focus-and-buttons)
after each of these changes.

- After a click, **Tab** continues from the clicked button.
- Resizing preserves focus on an eligible button.
- Focus returns when the window becomes active again.
- If a raised portal covers the focused **80** button, **Shift+Tab** moves
  to **Reset**, the previous uncovered control.

**Pixel Painter.** The [window loop](../example/pixelpainter/main.cpp)
draws the control scene over the canvas and preview. Pressing the preview
itself toggles tiling. The [Painter tests](../test/Painter.test.cpp) cover
toolbar actions, canceled clicks and repeated export failure announcements.
