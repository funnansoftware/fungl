# Reusable UI controls

**Draft for review.** This proposes an optional C++23 module, `fungl.ui`,
built on [`fungl.scene`](scene-graph.md#the-optional-scene-module). The
module and signatures below are proposals. The design draws on the
[Instrument Panel](../example/README.md#keyboard-focus-and-buttons)
and [Pixel Painter](../example/README.md#pixel-painter).

An application creates one `ui::Controls` for its scene, adds controls to
scene groups and keeps their IDs. The layout assigns rectangles. Each
event goes to `route`, which returns whether the UI handled it and any
action to apply. Before drawing the scene, `sync` updates the changed
faces. Moving a parent moves its controls and their hit areas together.
A control has a default face, and an application can draw its own.

**Review goal.** Can both examples use the same controls while keeping
their own layouts, drawing and shortcuts? Try reading the
[counter example](#a-complete-counter) as an application author, then check the
[decisions for review](#decisions-for-review).

[Catalog](#control-catalog) · [First example](#a-first-look) ·
[Types](#public-api) · [Faces](#faces-and-control-options) ·
[Methods](#controls) · [Input and focus](#input-and-focus) ·
[Accessibility](#accessibility) · [Usage examples](#usage-examples) ·
[Prototype checks](#prototype-checks)

## Control catalog

Start with four types. Create each with `controls.add(parent, value, options)`.
The table lists the type-specific operations on the returned ID. All four
share [placement, visibility, naming, inspection and removal](#controls).

| Control | Purpose and example | Edits on `Controls` | User action |
| --- | --- | --- | --- |
| `Label` | Read-only text such as a title, counter or status. Lets pointer hits pass through and has no Tab stop. | `setText` | None |
| `Button` | Perform a command once. Examples include Undo, Save, Tile and Reset. | `setText` | `Activated` |
| `Toggle` | Switch an independent setting on or off, such as tiled preview or automatic flight. The button style highlights the face while on. A future check box style would show a check mark beside the label. | `setText`, `setChecked` | `Toggled` with the new value |
| `ChoiceGroup` | Keep exactly one option selected. Use for radar ranges, Pencil and Eraser, or a palette of named colors. | `setOption`, `setSelected` | `Chosen` with the previous and selected indices |

A `ChoiceOption` is one target within a group. A color swatch is an option
with a color and an accessible name. A row of buttons, a column of
radio buttons and a grid of swatches can use the same selection logic.
Each option gets its own rectangle. The group imposes no geometry.

The first prototype uses `ToggleStyle::Button`. Keep `ToggleStyle::CheckBox`
in the design for review and defer implementing it until an example needs
a separate check indicator.

Keep a toolbar, row or column as a layout of controls. The application
still owns canvas strokes, portal dragging, the flight simulation, saved
layouts, undo history and file operations. Scrolling, editable text,
menus, dialogs and a general styling system need separate examples and
reviews. A hold-to-record gesture would also need a different contract
from a command that fires on release.

### A first look

Use these imports for the [usage examples](#usage-examples). The proposed
module exports types in `fungl::ui`. Existing applications can keep using
`fungl` and `fungl.scene` independently.

```cpp
import std;
import fungl;
import fungl.scene;
import fungl.ui;

namespace ui = fungl::ui;
```

For a compact toolbar, display **Z** and announce **Undo**. Keep the ID
when switching between the short and long captions.

```cpp
[[nodiscard]] auto AddUndo(ui::Controls& controls, fungl::scene::NodeId toolbar, bool canUndo)
    -> std::expected<ui::ControlId, fungl::Error>
{
    const auto flags = canUndo ? ui::ControlFlags::None : ui::ControlFlags::Disabled;
    return controls.add(toolbar, ui::Button{"Z"}, {.name = "Undo", .flags = flags});
}

[[nodiscard]] auto PlaceUndo(ui::Controls& controls, ui::ControlId undo, fungl::Bounds box, bool compact)
    -> std::expected<void, fungl::Error>
{
    if (auto result = controls.setText(undo, compact ? "Z" : "Undo"); !result)
    {
        return result;
    }

    return controls.arrange(undo, box);
}
```

In Pixel Painter, pass `layout.undo.bounds()` from the existing
[layout](../example/pixelpainter/Layout.cpp). Copy its availability from
the history in the application's [refresh function](#palette-and-actions).

## Public API

The following declarations share the namespace `fungl::ui`. Private storage
and implementation details are omitted. Fallible operations use
[`std::expected` and the existing `fungl::Error`](../src/Error.ixx).
Sets of on/off options use [`EnumFlags`](../src/EnumFlags.ixx).

### Values

```cpp
struct Label
{
    std::string text;
};

struct Button
{
    std::string text;
};

enum class ToggleStyle : std::uint8_t
{
    Button,
    CheckBox
};

struct Toggle
{
    std::string text;
    bool checked{};
    ToggleStyle style{ToggleStyle::Button};
};

enum class ControlFlags : std::uint8_t
{
    None = 0b00000000,
    Disabled = 0b00000001,
    Hidden = 0b00000010
};

struct ChoiceOption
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
    std::vector<ChoiceOption> options;
    std::size_t selected{};
    ChoiceMode mode{ChoiceMode::Radio};
};

using Control = std::variant<Label, Button, Toggle, ChoiceGroup>;
```

- Text and names are owned UTF-8. An empty name follows the display text.
  A group requires a name. A textless option requires both a swatch and
  a name. An interactive control must have a visible caption or swatch.
  A label may start empty.
- A group must have at least one option and a valid zero-based selection.
  Indices keep their meaning for the lifetime of the group. `setOption`
  replaces one option in place. To change membership or reorder options,
  create a new group. Disabling the selected option preserves the value
  until another selection is made. Disabling or hiding the group applies
  to every option. A hidden option keeps its index.
- When a toggle's caption changes with its value, give it a fixed name.
  The panel's pause button reads **Resume** while checked. Name it
  **Pause**, so a screen reader announces "Pause, pressed".

### Identity and layout

```cpp
class ControlId
{
public:
    ControlId() noexcept;
    [[nodiscard]] auto operator==(const ControlId&) const noexcept -> bool;
};

struct Target
{
    ControlId id;
    std::optional<std::size_t> option{};

    [[nodiscard]] auto operator==(const Target&) const noexcept -> bool = default;
};

struct View
{
    Size size;
    ViewMapping mapping;
    float pixelDensity{1};
    std::function<bool(scene::NodeId, Point)> accepts{};
};
```

A `ControlId` is an opaque, copyable handle local to one `Controls`
instance. Its default value is invalid. Generation checks prevent a stale
handle from addressing a replacement. Store IDs in application state for
the session. Persist meaningful values such as the selected range.
The module specializes `std::hash` for `ControlId` and `Target`, so both
can be map keys. An [accessibility adapter](#accessibility) needs that to
assign its own platform IDs.

Use `Target{save}` for a single control and `Target{palette, 7}` for the
eighth option. Per-target operations on a group require the option index.
Group-wide edits use only its ID. The index stays stable as a palette
changes from six columns to three.

### Faces and control options

```cpp
enum class FaceState : std::uint8_t
{
    None = 0b00000000,
    Hovered = 0b00000001,
    Pressed = 0b00000010,
    Focused = 0b00000100,
    Checked = 0b00001000,
    Disabled = 0b00010000
};

struct Face
{
    Target target;
    std::string_view text;
    std::optional<Color> swatch;
    EnumFlags<FaceState> state;
    Size size;
    float rasterScale{1};
};

using FacePainter = std::function<void(DrawList&, const Face&)>;

struct ControlOptions
{
    std::string name{};
    EnumFlags<ControlFlags> flags{};
    std::optional<Color> accent{};
    FacePainter face{};
};

struct ControlInfo
{
    Control value;
    std::string name;
    EnumFlags<ControlFlags> flags;
    std::optional<Color> accent;
    bool customFace{};
};
```

**Default face.** Leave `face` empty. Checked, disabled, hovered, pressed
and focused states have distinct feedback, and `accent` overrides the
highlight color. Text uses the loaded font's size, or the bitmap font at
scale 2. Text that doesn't fit is shortened with `...`. The focus outline
has a light and a dark band just outside the box, so leave about 3 units
between targets. A neighbor drawn later can cover a closer outline, and a
parent's viewport can clip it.

For the Instrument Panel, use a custom face to keep the
[two-band focus ring](../example/instrumentpanel/PanelButton.cpp) **inside** the button.
Its [rendering test](../test/InstrumentPanelRendering.test.cpp) requires
every changed pixel to stay within the button. Test the default face's
outer ring separately. Neither ring enlarges the hit area.

**Custom face.** Supply a `FacePainter` to draw a control yourself. It
replaces the whole default face, including the focus outline. A group uses
one painter for all its options and passes the index in `target`.

- Draw from the top left of a local canvas of `size` whole units, as
  [`Rectangle`](../src/Rectangle.ixx) expects. The registry
  [fits that canvas to the exact box](#fractional-bounds-and-hit-testing).
  Drawing past an edge is allowed. Only the assigned box receives hits.
- `Pressed` is set only while releasing would activate the target. `Checked`
  covers both a toggle that is on and the selected option.
- Assign `rasterScale` to a [`Text`](../src/Text.ixx) that uses a loaded
  font. The bitmap font ignores it.
- `sync` calls the painter when the text, value, state, size or raster scale
  changes. Call `invalidate(id)` when anything else it reads has changed.
  For example, Pixel Painter's compact export button keeps the caption
  **PNG** but [turns coral](../example/pixelpainter/View.cpp) after an error.
- The painter borrows the draw list, the face and the bytes behind
  `Face::text` for this call only. Copy any text needed later. Leave the
  scene and controls unchanged. Keep anything captured by reference alive
  until removal or registry destruction.

`info()` copies the control data and reports whether a custom painter is
installed. It never copies the callback into the snapshot. The snapshot's
`name` is the explicit name, which can be empty when the caption supplies it.

Both examples need custom faces to keep their appearance. The panel's
[Auto button](../example/instrumentpanel/Dashboard.cpp) stays highlighted and
switches between cyan and amber. Pixel Painter gives Pencil and Eraser
[different highlight colors](#a-custom-face) and scales its captions with
the window.

### Actions and interaction state

```cpp
struct Activated
{
    ControlId id;
};

struct Toggled
{
    ControlId id;
    bool checked;
};

struct Chosen
{
    ControlId id;
    std::size_t previous;
    std::size_t selected;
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

struct Reply
{
    bool handled{};
    std::optional<Action> action{};
    std::optional<scene::Pick> hit{};
    TabExit tabExit{TabExit::None};
};

struct Interaction
{
    std::optional<Target> hovered{};
    std::optional<Target> focused{};
    std::optional<Target> pressed{};
    bool armed{};
};
```

One event returns at most one action. A successful activation updates
the control value before returning. Apply the action to the application
model after routing returns. `info()` returns an owned snapshot, including
the current checked or selected value.

**Setters are silent.** Shortcuts, undo and rejected changes can update
controls without triggering the same command again. Setting the current
value does nothing, so an application can copy its whole model into the
controls from [one function](#palette-and-actions) after every change.
The panel needs this because shortcuts, the wheel, steering and Reset all
change values that its controls display.

**Selecting the current option still returns `Chosen`.** Compare
`previous` with `selected` if only a change matters. In
[Pixel Painter](../example/pixelpainter/Painter.cpp), clicking red while
erasing returns to Pencil even if red was already selected. Suppressing
that event would leave the eraser active.

`interaction()` reports the state after the last `sync` or input call.
If a shortcut raises a portal, call `sync` before reading it.

### Accessibility types

```cpp
enum class Role : std::uint8_t
{
    Label,
    Button,
    ToggleButton,
    CheckBox,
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
    Role role;
    std::string name;
    Bounds bounds;
    EnumFlags<AccessibleState> state;
};

using Announce = std::function<void(std::string)>;
```

### Controls

```cpp
class [[nodiscard]] InputSuspension
{
public:
    ~InputSuspension() noexcept;
    InputSuspension(const InputSuspension&) = delete;
    InputSuspension(InputSuspension&&) noexcept;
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

    [[nodiscard]] auto add(scene::NodeId parent, Control value, ControlOptions options = {})
        -> std::expected<ControlId, Error>;
    [[nodiscard]] auto contains(ControlId id) const -> bool;
    [[nodiscard]] auto info(ControlId id) const -> std::expected<ControlInfo, Error>;
    [[nodiscard]] auto remove(ControlId id) -> std::expected<void, Error>;

    [[nodiscard]] auto setName(ControlId id, std::string_view name) -> std::expected<void, Error>;
    [[nodiscard]] auto setEnabled(ControlId id, bool enabled) -> std::expected<void, Error>;
    [[nodiscard]] auto setVisible(ControlId id, bool visible) -> std::expected<void, Error>;
    [[nodiscard]] auto setText(ControlId id, std::string_view text) -> std::expected<void, Error>;
    [[nodiscard]] auto setChecked(ControlId id, bool checked) -> std::expected<void, Error>;
    [[nodiscard]] auto setSelected(ControlId id, std::size_t index) -> std::expected<void, Error>;
    [[nodiscard]] auto setOption(ControlId id, std::size_t index, ChoiceOption option) -> std::expected<void, Error>;
    [[nodiscard]] auto invalidate(ControlId id) -> std::expected<void, Error>;

    [[nodiscard]] auto arrange(ControlId id, Bounds box) -> std::expected<void, Error>;
    [[nodiscard]] auto arrange(ControlId group, std::span<const Bounds> boxes) -> std::expected<void, Error>;
    [[nodiscard]] auto sync(const View& view) -> std::expected<void, Error>;

    auto setTabPolicy(TabPolicy policy) -> void;
    [[nodiscard]] auto setTabOrder(std::span<const ControlId> order) -> std::expected<void, Error>;
    [[nodiscard]] auto focus(Target target, const View& view) -> std::expected<bool, Error>;
    [[nodiscard]] auto activate(Target target, const View& view) -> std::expected<Reply, Error>;
    [[nodiscard]] auto interaction() const -> Interaction;
    [[nodiscard]] auto route(const Event& event, const View& view) -> std::expected<Reply, Error>;
    auto cancel() -> void;
    [[nodiscard]] auto suspend() -> InputSuspension;
    [[nodiscard]] auto accessibility(const View& view) -> std::expected<std::vector<AccessibleNode>, Error>;
};
```

### Ownership and errors

Create one `Controls` for a window's interactive scene on the window thread.
The application owns the scene. Keep it at a stable address until after
`Controls` is destroyed. The scene-only constructor uses the bitmap
font. The font overload retains the face as [`Text`](../src/Text.ixx) does.
The controls have no dependency on a live window for layout or input tests.

- **Add.** Pass an application-owned scene group, including `scene.root()`.
  Each control owns a private subtree under that parent. Each interactive
  target has a face to draw and a transparent hit box the size of its
  assigned rectangle. The application can transform, clip, hide or raise
  the parent. Leave the private nodes to `Controls`.
- **Edit.** Text, value, appearance and position changes preserve IDs and
  scene leaves. `setText` accepts the three single controls. `setChecked`
  accepts a toggle. `setSelected` and `setOption` accept a
  group. Programmatic selection may restore a disabled option.
- **Remove.** `remove` drops the subtree, tab entry and any active input
  for that ID. Destruction removes the remaining owned subtrees. If the
  host deletes an ancestor or clears the scene, `contains` immediately
  returns false for the affected IDs and the next sync discards their
  records. A late release cannot activate a replacement.
- **Fail.** A missing scene parent returns `InvalidNodeId`. A leaf parent,
  stale or foreign control, wrong control kind, invalid option, wrong
  number of boxes or invalid argument returns `InvalidOperation`. Include
  the operation and reason in the message. Reject invalid edits before
  changing state. Clean up partial additions. Propagate text and scene
  errors unchanged.

### Arrange and draw

1. **Arrange** each control in its parent's coordinates. Pass one box for
   a single control, or one box per option in option order for a group.
   A group call places every option or changes nothing. Use left and top
   inclusive, right and bottom exclusive [bounds](../src/Bounds.ixx).
   An unarranged target or a zero-sized box occupies no space and takes no
   input. Reject reversed or nonfinite edges and extents too large for
   the local canvas. Changing text keeps the assigned rectangle.
2. **Sync** after edits and before drawing. Supply the window size, the
   [view used for this draw](scene-graph.md#picking-and-bounds) and a
   positive finite pixel density. Apply placement changes as transforms.
   Recapture only invalidated faces and those whose content, state,
   size or raster scale changed. Use the larger of the two local unit
   axis lengths in window units, multiplied by pixel density, for text
   raster scale. Include the canvas fit and ancestor transforms. Clipping
   a label must leave its scale unchanged. Skip singular placements.
   Pointer positions stay in window units.
3. **Draw** the scene once with `window.draw(scene)`, then check
   `window.display()`. An application can also draw to a render texture.

This version has no measurement. Both examples assign button sizes in
their own layouts. Add it when a layout needs to size a control to its text.

The host updates layout after a resize and before the next pick.
Before inspecting targets, `route`, `focus`, `activate` and `accessibility`
synchronize pending edits and recheck eligibility. This makes a change
in stacking order effective even between two input events in one frame.
After an action, sync again before drawing to show its effects.

### Fractional bounds and hit testing

Keep the layout's floating-point edges. For each positive extent, round
to the nearest whole unit with a minimum of one to obtain `Face::size`.
Apply the same [transform](../src/Transform2D.ixx) to the face and its
transparent hit rectangle. Scale the canvas by the exact width divided
by the canvas width and the exact height divided by the canvas height,
then translate to the original left and top edges.

For example, adjacent boxes spanning 0 to 10.4 and 10.4 to 20.8 each
get a 10-unit canvas scaled by 1.04 horizontally. Both use the shared
edge at 10.4. Rounding only the widths would leave a gap. Even a
0.4-unit box gets a one-unit canvas scaled down to fit.

For interactive targets use the hit leaf alone for
[scene picks and bounds](scene-graph.md#picking-and-bounds), including
focus checks and accessibility. Skip the face when picking. A label
has no hit leaf. Use its clipped face bounds for accessibility.
A long caption or outer ring can extend beyond the rectangle. Shorten
default captions to fit. A scene viewport would
[reset inherited placement](scene-graph.md#inherited-cameras-and-viewports).

The hit leaf is still submitted for drawing. Give it zero alpha and
explicitly set `scene.setShader(hit, fungl::ShaderBinding{})` and
`scene.setBlend(hit, fungl::BlendMode::Alpha)`. Check both results during
creation. This keeps an [inherited shader](shaders.md) from making the
rectangle visible or rejecting its fill geometry. The face keeps the
application's shader and blend settings.

### Sync failures

Create empty face leaves during `add`. Paint through `Scene::update`
from the first sync onward. A [text preparation failure](scene-graph.md#scene-failures)
during `Scene::add` can be deferred to `display()`. An update reports
it immediately and preserves the last successful capture.

Every failed sync cancels the active press, clears `armed` and leaves
the failed and unprocessed edits pending. Invalidate the previously
pressed face so the retry also clears its feedback. This rule applies
to direct calls and syncs inside `route`, `focus`, `activate` and
`accessibility`. A late release produces no action, even after a
successful retry. Return the original error and skip drawing until
sync succeeds. If a painter throws, perform the same cleanup before
propagating the exception.

## Input and focus

### Routing one event

Pass the original [`fungl::Event`](../src/Events.ixx) to `route`. It uses
one front-to-back scene pick for each pointer hit test. `View::accepts`
decides whether an application leaf blocks controls behind it. It receives
the leaf ID and local point, like [`Scene::pick`](../src/scene/Scene.ixx).
An empty predicate lets all application leaves pass through. Supply a
predicate for solid portal frames and skip decorative shadows and artwork.
The predicate must leave the scene and controls unchanged.

| Result | Example | Host response |
| --- | --- | --- |
| `handled`, no action | Press, captured drag, canceled release or disabled face. Also a right or middle press over a control. | Stop here. Starting a canvas stroke would be a second response to the same input. |
| `handled`, action present | Release over Undo | Apply the action once. |
| Unhandled, `hit` present | Press or wheel on the front portal frame | Use the returned `scene::Pick`, including its local point, to start the application gesture. |
| Unhandled, `tabExit` is `Forward` or `Backward` | Tab reaches the edge of an embedded UI | Move focus outside the UI in that direction. |
| Unhandled, neither hit nor exit | A shortcut, empty space, the wheel over a control or a window event | Continue with the application's own handler. |

**Motion is handled only during a captured press.** Otherwise `route`
updates hover and returns the event unhandled. Pixel Painter needs that
motion to [clear its highlighted cell](../example/pixelpainter/Painter.cpp)
when the pointer moves from the canvas to the toolbar.

The registry tracks one active press. Capture the initiating mouse
and button, touch device and finger, or keyboard and key. Ignore synthetic
mouse and touch duplicates. A second device cannot steal or finish the
press. While armed or captured, consume competing presses, the wheel and
Tab without redirecting the pending action. If `route` returns an error,
it has already canceled the press, so a lost release cannot leave a
control pressed.

- A pressed target stays captured when the pointer leaves. `armed` is true
  while releasing would activate it. Re-entering rearms it. Test the final
  release position, even without a preceding move. Touch leaves no hover behind.
- **Enter**, keypad **Enter** and **Space** arm the focused target. Only the
  matching key release activates it. Repeats do nothing. Mouse motion can
  change hover during a key press. With no focus or pending press, Space
  reaches the application's pause shortcut. Leave shortcuts modified by
  Control, Alt, AltGr or Super to the host. Always process the matching
  release, even if the modifiers have changed.
- **Escape** or `cancel()` clears the press and keyboard focus without
  firing. With neither to clear, Escape is unhandled and the application
  can use it.
- Focus loss, hide, minimize, resize and close cancel the press. Return
  these events unhandled so the application can manage its lifecycle.
  A canceled touch or unavailable target drops its pending press.
  Ignore late releases.

### Application gestures

When an unhandled press starts a canvas stroke or portal drag, store
the move-only guard returned by `suspend()` **in the gesture**. A local
variable in the press handler would expire before the next event.
The first guard cancels any pending press and clears hover. Moving a
guard transfers its responsibility. Destroying the last guard restores
routing. All guards must be destroyed before their `Controls` instance.

While suspended, `route` returns every event unhandled without a pick or
Tab exit. `focus` returns false and `activate` returns an unhandled reply.
Those three calls skip sync. Drawing and accessibility snapshots still work.
The application follows the original pointer even over a control and
ignores a second finger, the wheel or Tab. The panel already
[tests this rule](../test/PanelInput.test.cpp) for portal drags.

Destroy the gesture on release, cancellation, focus loss, resize or
failure. This [also releases its guard](#keep-a-gesture-across-events).
Hover returns with the next motion.

### Tab order and exclusive choices

Default traversal follows creation order. `setTabOrder` lists distinct
interactive IDs first, followed by unlisted ones in creation order.
Reject duplicates, stale IDs and labels. An empty span restores the
default. **Tab** and **Shift+Tab** move without raising a portal. Skip
disabled, hidden and fully clipped targets. For keyboard focus, also
require the center of the clipped scene bounds to pick that target.
An exposed edge can still receive a pointer click. This matches the
[panel's overlap rule](../example/instrumentpanel/Dashboard.cpp).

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
Tab moves on to Clear instead of starting over.

| Event | Keyboard focus | Next Tab |
| --- | --- | --- |
| Pointer press on a control | Cleared | Continues from that control |
| Pointer press elsewhere | Cleared | Continues from the previous focus |
| Focused target covered, hidden, disabled or removed | Cleared at the next sync or input call | Continues from its position |
| Window loses focus | Cleared, then restored with the window's `Focused` event if still eligible | Continues from the restored focus |
| Resize | Kept if the target is still eligible | Continues from the current focus |
| **Escape** or `cancel()` | Cleared | Starts from the beginning |
| Directional Tab exit | Cleared, including any pending restoration | Starts at the entry end for the traversal direction |

| `ChoiceMode` | Tab behavior | Arrow keys | Example |
| --- | --- | --- | --- |
| `Buttons` | Each eligible option gets a stop in option order. | Leave them to the host. | The four radar ranges keep separate stops. Arrows still steer the aircraft. |
| `Radio` | One stop for the group. Enter on the selected option or the first eligible alternative. | Left and Right select the previous or next eligible option and wrap in option order. Up and Down stay in the column and wrap at its ends. | Pencil and Eraser, or a palette with one stop for all 18 swatches. |

Use the arranged boxes to find a column. Two options share one if either
box spans the other's horizontal center. In a single row, Up and Down act
like Left and Right.

Moving into a group with Tab leaves the value unchanged. A radio arrow
move changes focus and selects in one step, returning one `Chosen`.
Skip a group with no eligible options. A disabled face still blocks
pointer input. Hidden targets and labels let the pick continue.

## Accessibility

`accessibility(view)` returns an owned snapshot for a platform adapter.
Expose each visible control's role, name, clipped window bounds, effective
enabled state and focus. Omit empty, hidden and fully clipped targets.
Use the keyboard center pick for interactive faces, including disabled
ones. Omit covered faces and groups with no exposed children. Keep exposed
disabled faces in the snapshot with `AccessibleState::Disabled`.
For a choice group, emit a parent with `Target{group}` and the union of
its children's bounds, followed by options identified by `Target{group, i}`.
Use `Group` with `ToggleButton` children for button mode and `RadioGroup`
with `RadioButton` children for radio mode. A toggle's style selects
`ToggleButton` or `CheckBox`. Only toggles and options are `Checkable`.

The adapter calls `focus` to move focus or `activate` to perform the same
action as a successful release. A request can arrive after another portal
covers its target. That isn't an error. `focus` returns false and `activate`
returns an unhandled reply if the target is disabled, hidden, covered or
suspended, or if another press is active. Labels, group parents and stale
IDs return `InvalidOperation`. Check `contains` first if the control may
have been removed. Route the returned action through the same application
code. An explicit name keeps **Export PNG** stable while the visible caption
changes to **PNG** or a save status.

### Status announcements

Keep transient messages separate from the snapshot. The host can pass
an optional `Announce` callback from the accessibility adapter to the
application. Send one owned string per completed operation, even when two
messages are identical. An empty callback discards messages. The registry
doesn't queue them. Announcing a result leaves the control name and focus
unchanged.

For example, [Pixel Painter](../example/pixelpainter/Painter.cpp) can
announce an export error even when its compact button still says **PNG**.
Send it when the command finishes. Refreshing the controls, reading a
snapshot, redrawing or expiring the visible status must never repeat it.

### Platform integration

The following work remains before an application can connect a bridge.

- **Native window.** Platform accessibility APIs attach to a window, and
  [`RenderWindow`](../src/RenderWindow.ixx) doesn't expose a native handle.
  Build the bridge inside `fungl` or add a hook for it. Decide this
  before freezing the snapshot types.
- **Browser.** A canvas has no accessible children. The bridge needs matching
  DOM elements that forward focus and activation.
- **Leaving the canvas.** Set `TabPolicy::Leave` for an embedded canvas.
  The host must let the browser advance focus or explicitly transfer it
  to the next or previous page element if the event has already been
  consumed. Returning an unhandled reply inside fungl alone cannot do
  that. Check both directions and re-entry.
- **Change notifications.** Map snapshot changes and explicit announcements
  to the platform's notifications. Verify each save result is spoken once.

Don't claim accessibility support until these are done and a screen reader
walkthrough passes.

## Usage examples

- [Run a counter](#a-complete-counter) with the window event loop.
- [Use binary settings](#binary-settings) with a toggle button or check box.
- [Place a group](#radar-range-buttons) inside a portal.
- [Draw a custom face](#a-custom-face) for Pencil and Eraser.
- [Handle selections](#palette-and-actions) and copy the model back to the controls.
- [Keep a gesture across events](#keep-a-gesture-across-events) with a suspension guard.
- [Announce a save result](#announce-a-save-result) without changing focus.

### A complete counter

Put the [imports](#a-first-look) at the top of this file. The counter
creates two controls once. The button works with a click, a tap or
**Tab** followed by **Enter**. Each activation updates the label.
The window waits for events between frames.

```cpp
[[nodiscard]] auto CurrentView(const fungl::Window& window) -> std::expected<ui::View, fungl::Error>
{
    auto size = window.size();

    if (!size)
    {
        return std::unexpected{std::move(size.error())};
    }

    auto density = window.pixelDensity();

    if (!density)
    {
        return std::unexpected{std::move(density.error())};
    }

    return ui::View{*size, fungl::ViewMapping{*size}, *density};
}

auto main() -> int
{
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto label = controls.add(scene.root(), ui::Label{"Count 0"});

    if (!label)
    {
        std::cerr << label.error().message << '\n';
        return 1;
    }

    const auto add = controls.add(scene.root(), ui::Button{"Add one"});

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

            auto view = CurrentView(*window);

            if (!view)
            {
                return std::unexpected{std::move(view.error())};
            }

            auto reply = controls.route(event, *view);

            if (!reply)
            {
                return std::unexpected{std::move(reply.error())};
            }

            if (reply->action)
            {
                const auto* command = std::get_if<ui::Activated>(&*reply->action);

                if (command && command->id == *add)
                {
                    return controls.setText(*label, std::format("Count {}", ++count));
                }
            }

            return {};
        });

    while (window->isOpen())
    {
        const auto view = CurrentView(*window);

        if (!view)
        {
            std::cerr << view.error().message << '\n';
            return 1;
        }

        if (auto synced = controls.sync(*view); !synced)
        {
            std::cerr << synced.error().message << '\n';
            return 1;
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

The counter uses the default root view and fixed boxes. With a logical
size or camera, use the window's checked `viewMapping()` result and
`nested(state)` for any extra state passed to `draw`. The
[window handler](../src/EventHandler.ixx) accepts the whole event variant,
so the counter handles close explicitly. The window is destroyed first,
while everything captured by its handler is still alive.

### Binary settings

Both proposed styles report `Toggled`. The first prototype uses the
toolbar branch. The preferences branch illustrates the deferred check
box style. For a keyboard shortcut, change the model and call
`setChecked` on the displayed control.

```cpp
[[nodiscard]] auto AddPreviewSetting(ui::Controls& controls, fungl::scene::NodeId parent,
                                     bool toolbar, bool tiled)
    -> std::expected<ui::ControlId, fungl::Error>
{
    if (toolbar)
    {
        return controls.add(parent, ui::Toggle{"Tile", tiled}, {.name = "Tile preview"});
    }

    return controls.add(parent, ui::Toggle{"Tile preview", tiled, ui::ToggleStyle::CheckBox});
}
```

### Radar range buttons

Add the range selector once to the radar's scene group so it travels
with the portal. The selected index of 2 means 40 NM. Store the returned
ID in the dashboard before assigning any rectangles.

```cpp
[[nodiscard]] auto AddRanges(ui::Controls& controls, fungl::scene::NodeId radar)
    -> std::expected<ui::ControlId, fungl::Error>
{
    ui::ChoiceGroup ranges{
        .options = {{"10", "10 nautical miles"}, {"20", "20 nautical miles"},
                    {"40", "40 nautical miles"}, {"80", "80 nautical miles"}},
        .selected = 2,
        .mode = ui::ChoiceMode::Buttons};
    return controls.add(radar, std::move(ranges), {.name = "Radar range"});
}
```

During layout, call `controls.arrange(ranges, PanelLayout::rangeButtons())`
with that ID and the panel's [four boxes](../example/instrumentpanel/PanelLayout.cpp).
Check the result. If the count or a rectangle is invalid, correct the
boxes and retry with the same ID. The previous placement remains intact.
If the dashboard abandons setup, remove the group and check the result.

### A custom face

Pixel Painter highlights Pencil in mint and Eraser in coral, and scales
their captions with the window. One painter draws both options using the
colors from the current [view](../example/pixelpainter/View.cpp). This
one adds a focus outline. Add hover and press feedback the same way.

```cpp
auto DrawTool(fungl::DrawList& list, const ui::Face& face) -> void
{
    constexpr fungl::Color background{0.085F, 0.086F, 0.15F};
    constexpr fungl::Color panel{0.17F, 0.17F, 0.26F};
    constexpr fungl::Color white{0.96F, 0.95F, 1};
    constexpr fungl::Color mint{0.35F, 0.95F, 0.76F};
    constexpr fungl::Color coral{1, 0.4F, 0.48F};

    // A tool button is six layout units tall.
    const int unit = face.size.height / 6;
    const auto radius = static_cast<float>(unit);
    const bool selected = face.state.test(ui::FaceState::Checked);
    const auto highlight = face.target.option == 1UZ ? coral : mint;

    if (face.state.test(ui::FaceState::Focused))
    {
        constexpr int ring = 2;
        list.draw(fungl::Rectangle{.position = {-ring, -ring},
                                   .size = {face.size.width + (2 * ring), face.size.height + (2 * ring)},
                                   .color = white,
                                   .radius = radius + ring});
    }

    list.draw(fungl::Rectangle{.size = face.size, .color = selected ? highlight : panel, .radius = radius});
    fungl::Text label;
    label.text = face.text;
    label.scale = std::max(1, (unit + 2) / 4);
    label.color = selected ? background : white;

    if (const auto size = label.size())
    {
        const fungl::Point space{static_cast<float>(face.size.width - size->width),
                                 static_cast<float>(face.size.height - size->height)};
        label.position = space * 0.5F;
    }

    // Always draw so sync can report a text preparation failure.
    list.draw(label);
}

[[nodiscard]] auto AddTools(ui::Controls& controls, fungl::scene::NodeId sidebar)
    -> std::expected<ui::ControlId, fungl::Error>
{
    ui::ChoiceGroup tools{.options = {{.text = "Pencil"}, {.text = "Eraser"}}};
    return controls.add(sidebar, std::move(tools), {.name = "Tool", .face = DrawTool});
}
```

### Palette and actions

Here are two sample colors. Pixel Painter would supply its
[18 colors](../example/pixelpainter/Artwork.cpp) in palette order, then
pass one `layout.swatch(i).bounds()` per color to `arrange`.

```cpp
[[nodiscard]] auto AddPalette(ui::Controls& controls, fungl::scene::NodeId sidebar)
    -> std::expected<ui::ControlId, fungl::Error>
{
    ui::ChoiceGroup palette{
        .options = {{.name = "Red", .swatch = fungl::Color{1, 0, 0}},
                    {.name = "Blue", .swatch = fungl::Color{0, 0, 1}}}};
    return controls.add(sidebar, std::move(palette), {.name = "Ink color"});
}
```

Keep two functions beside the model. `Apply` turns an action into a model
change. `Refresh` copies the model into every control.

```cpp
struct Toolbar
{
    ui::ControlId undo;
    ui::ControlId preview;
    ui::ControlId tools;
    ui::ControlId palette;
};

struct PaintSettings
{
    bool canUndo{};
    bool tiled{};
    bool erasing{};
    std::size_t color{};
};

auto Apply(const ui::Action& action, const Toolbar& toolbar, PaintSettings& settings) -> void
{
    if (const auto* toggle = std::get_if<ui::Toggled>(&action); toggle && toggle->id == toolbar.preview)
    {
        settings.tiled = toggle->checked;
    }

    if (const auto* choice = std::get_if<ui::Chosen>(&action))
    {
        if (choice->id == toolbar.tools)
        {
            settings.erasing = choice->selected == 1;
        }
        else if (choice->id == toolbar.palette)
        {
            settings.color = choice->selected;
            settings.erasing = false;
        }
    }
}

[[nodiscard]] auto Refresh(ui::Controls& controls, const Toolbar& toolbar, const PaintSettings& settings)
    -> std::expected<void, fungl::Error>
{
    if (auto result = controls.setEnabled(toolbar.undo, settings.canUndo); !result)
    {
        return result;
    }

    if (auto result = controls.setChecked(toolbar.preview, settings.tiled); !result)
    {
        return result;
    }

    if (auto result = controls.setSelected(toolbar.tools, settings.erasing ? 1 : 0); !result)
    {
        return result;
    }

    return controls.setSelected(toolbar.palette, settings.color);
}
```

Dispatch commands such as Undo to the application. Pass the toggle and
selection actions to `Apply`. Call `Refresh` after either path and after
a keyboard shortcut. Choosing red while erasing now moves the tool
selector back to Pencil. If the application rejects a change, `Refresh`
restores the old value.

Forward only unhandled input to canvas and shortcut handlers. When a
press starts a stroke, [suspend the controls](#application-gestures) until
it ends. Today [Pixel Painter](../example/pixelpainter/Painter.cpp)
performs toolbar commands on press. Moving them to release enables
cancellation. Painting and right-button erasing still begin on press.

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
[save completion handler](../example/pixelpainter/Painter.cpp). A
screen reader can hear the result even when the caption stays **PNG**.

```cpp
auto ReportExport(const ui::Announce& announce, const std::expected<void, fungl::Error>& result) -> void
{
    if (announce)
    {
        announce(result ? "PNG exported" : "PNG export failed");
    }
}
```

## Decisions for review

**Why distinguish activation from change?** Qt 6 Widgets exposes
separate `idClicked` and `idToggled` signals and can group buttons
independently of their layout. [Qt QButtonGroup](https://doc.qt.io/qt-6/qbuttongroup.html).
This draft keeps that distinction in one `Chosen` result with two
indices. Qt can also emit `toggled` after `setChecked`.
[Qt QAbstractButton](https://doc.qt.io/qt-6/qabstractbutton.html#toggled).
Here a setter updates the control silently. That lets a shortcut update
the model and refresh the control without invoking the shortcut again.

| Question | Recommendation | What to look for in review |
| --- | --- | --- |
| How should applications hold controls? | Use one opaque ID type and report wrong-kind edits as errors. `NodeId` already treats groups and leaves this way. | Do wrong-kind calls survive past the first run of either example? If so, reconsider typed handles. |
| Who commits a user edit? | Update the control and return one typed action. The application then refreshes the controls from its model. | Would either example need to validate a change before showing it? |
| How should exclusive choices navigate? | Keep separate Tab stops for radar buttons and a single stop for radio choices. Up and Down follow palette columns. | Check arrow steering in the panel. Every arrow move in the palette also selects a color and leaves the eraser. |
| How much presentation belongs here? | Provide one default face and let a painter replace it. Leave colors, corner radius and text scale to the painter. | Can both examples reproduce their current appearance? Do they repeat enough code to justify more built-in styling? |
| Which controls earn a place in the first release? | Prototype `Label`, `Button`, `ChoiceGroup` and `Toggle` with its button style. Defer implementing `ToggleStyle::CheckBox`. | Which example setting would benefit from a separate check indicator? |
| Who owns input during an application gesture? | Keep an `InputSuspension` guard in the active gesture. | Can every cancellation path discard the gesture, including an error in an event handler? |
| How should Tab cross a UI boundary? | Wrap in standalone windows. Use `Leave` and honor both directional exits in embedded views. | Can a user leave and re-enter a canvas containing only one button? |
| Where does the accessibility bridge live? | Decide before freezing the snapshot types. The [bridge needs support from `fungl`](#accessibility). | Prototype one native platform and the browser. |

## Prototype checks

Leave [roadmap step 4](roadmap.md#2-ui-and-layout) open until the prototype
has been used in both examples and reviewed.

| Exercise | Evidence to collect |
| --- | --- |
| Retain the Instrument Panel | Keep [existing traversal and cancellation tests](../test/PanelInput.test.cpp), apart from the changes below. Set the order to Tile, Pause, Reset, range group and Auto. Check a portal raise before the next draw. Compare idle, focused and pressed frames with the [rendering tests](../test/InstrumentPanelRendering.test.cpp). |
| Try Pixel Painter | Keep its [existing box layout](../example/pixelpainter/Layout.cpp). Verify compact captions, disabled Undo, tool selection, reselecting red from Eraser, shortcut synchronization, canceled clicks and strokes crossing the toolbar. Check that the highlighted cell clears over the toolbar. Extend [Painter tests](../test/Painter.test.cpp). |
| Compare appearance | Match the panel's Auto and Pause colors, Pixel Painter's Eraser and its export error, including compact mode. At 390 × 844 the preview's Tile button is only 48 × 9 units. Check that its focus outline is visible and its caption is readable. Focus a swatch in the middle of the palette at small sizes, and a control beside a viewport edge. |
| Exercise the contract without a window | Check failed additions, stale and foreign IDs, option bounds, setter silence, order after relabeling and removal during capture. Place the four ranges with three boxes, retry with four and verify a single group and four Tab stops. Test both modes with disabled, hidden and covered options. |
| Check ownership | Retain a `ControlInfo` snapshot after removal. Verify its strings are intact and the painter and its captures have been released. |
| Recover from a failed sync | Fail the first paint and a later update. During a press, fail a direct sync and a sync inside each input or accessibility call. Retry and deliver the late release. Expect no action or pressed feedback. |
| Interrupt a gesture | During a portal drag and a canvas stroke, try a second finger, the wheel and Tab. Cancel each gesture and check that controls respond again. Move a guard and nest two guards. Only destruction of the last owner restores routing. |
| Check rendering and picking | Compare fresh and updated scenes after resize and density changes. Check the panel's inner ring and the default outer ring separately. Captions and rings must leave hit areas unchanged. A covered control cannot activate through a frame. |
| Check shared edges | Place adjacent 10.4-unit boxes and a 0.4-unit box, then scale the parent fractionally. Check for gaps and overlaps. Probe both sides of each shared edge. |
| Check inherited drawing state | Put a text-only custom face under a text-only shader. Verify that the invisible hit rectangle receives clicks and adds neither visible pixels nor a shader error. |
| Traverse a browser canvas | Test zero, one and several eligible stops. Check Tab and Shift+Tab exits, re-entry and capture. Keep standalone wrapping unchanged. |
| Use a screen reader | Check role, name, value, focus and activation on a native platform and in the browser. Verify swatch names, Undo when labeled Z and covered controls. Trigger two identical export failures. Expect two announcements with no extra on redraw, no name change and no focus move. Record the platform, reader and remaining gaps. |

**Changes to the panel.** Keeping the Tab position changes four behaviors.

- After a click, **Tab** continues from the clicked button instead of
  starting at **Tile**.
- A resize no longer clears an eligible button's focus.
- Focus returns when the window becomes active again.
- If a raised portal covers the focused **80** button, **Shift+Tab** moves
  to **Reset**, the previous uncovered control, instead of **Auto**.

Only the last one contradicts an [existing test](../test/PanelInput.test.cpp).
Update that test and the [example's focus rules](../example/README.md#keyboard-focus-and-buttons),
and add tests for the other three.

**Work in Pixel Painter.** It links only `fungl` and draws everything
immediately. Link `fungl::scene` and the new module, keep drawing the
canvas and preview as it does now, then draw the control scene on top.
Clicking the preview image also toggles tiling, so keep that as an
application hit. Its tests press **Clear** and **Tile** through
`Painter::press`. Move those cases to the new actions.
