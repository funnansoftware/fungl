# One render state stack for windows and scenes

**All five stages are implemented.** `RenderState` describes what to apply.
Each [render target](../README.md#render-targets) owns a stack. Use
`target.statePush(state)` and `target.statePop()` directly, or construct a `RenderScope` to
balance the same operations automatically. Each draw captures its
effective state, so a pop affects only subsequent draws.

The [public contract](#public-contract) describes the C++23
[RenderTarget](../src/RenderTarget.ixx) API. Existing [scenes](../src/scene/Scene.ixx)
inherit state when submitted and support [group cameras and viewports](scene-graph.md#inherited-cameras-and-viewports).
[Shader bindings](shaders.md) work on target scopes, individual draws, groups and leaves.
Groups can [opt into render ordering](scene-graph.md#opt-in-render-ordering).
See the [worked traversal](#a-worked-traversal) and [render ordering rules](#render-ordering).
The [earlier benchmark](state-pipeline-benchmark.md) covers the mutable guard prototype.

## Drawing a frame

### Manual push and pop

```cpp
window.statePush({.viewport = playfield});
window.draw(background);

window.statePush({.camera = playerCamera});
window.draw(terrain);
window.draw(player);
window.statePop();

window.draw(healthBar);
window.statePop();
```

`statePush` returns `void`. The camera stays active until the first pop.
The health bar still uses the playfield, and the second pop restores
the state that was active before the example.

### Automatic restoration with RenderScope

A game can keep a state value between frames. Editing the value has no
effect on a window until a call explicitly uses it. A named `RenderScope`
pushes that value on construction and pops once when it leaves scope.

```cpp
RenderState game;
game.viewport = Viewport{.size = {1280, 720}};

window.clear();

{
    const RenderScope playfield{window, game};
    window.draw(background);

    {
        const RenderScope world{window, {.camera = followCamera.view()}};
        window.draw(terrain);
        window.draw(enemies);

        window.draw(player);
        drawParticles(window);
    }

    window.draw(healthBar);
    window.draw(score);
}

return window.display();
```

The player and particles use the same camera as the terrain. The HUD keeps
the playfield clip and stays fixed when the camera moves. Early returns
and exceptions unwind the remaining scopes in reverse order.

### Mixing the two forms

Both forms use one last-in, first-out stack. Each manual push needs a
manual pop. Let each `RenderScope` pop its own entry.

```cpp
window.statePush({.viewport = playfield});

{
    const RenderScope world{window, {.camera = playerCamera}};
    window.draw(scene);
}

window.draw(healthBar);
window.statePop();
```

To end the camera early, close its block. Manually popping the camera
inside that block would cause the destructor to pop the playfield.
Likewise, a manual push inside a scope must be balanced before the scope
ends. Use RAII for every level that must unwind on an early return or
exception. An outer manual push remains the caller's responsibility.

### One scene, two cameras

Here `worldScene` contains only the world. Keep the minimap overlay and
HUD outside it so they are drawn once.

```cpp
{
    const RenderScope world{window, {.camera = followCamera.view()}};
    window.draw(worldScene);

    {
        RenderState map;
        map.camera = Camera{.position = mapCenter, .zoom = 0.25F};
        map.viewport = Viewport{.position = {944, 16}, .size = {320, 180}};
        const RenderScope inset{window, map};
        window.draw(worldScene);
        window.draw(playerMarker);
    }

    window.draw(foreground);
}
```

The inset stays 16 units from the top and right of a 1280 × 720 root.
Reversing the two assignments to `map` gives the same result. The viewport
never clears by itself. Returning to the outer scope restores the player
view. For sibling panes, end the first scope before pushing the second,
or use `window.draw(worldScene, left)` and `window.draw(worldScene, right)`
with one `RenderState` per pane.

## Public contract

`Viewport`, `Camera` and `RenderState` are copyable values. An application
object can calculate a camera pose in `update()` and return it by value.
Following a target, damping, bounds and shake stay in that object.

```cpp
struct Viewport
{
    Point position{};
    Size size{};
};

struct Camera
{
    std::optional<Point> position{};
    float rotation{};
    float zoom{1.0F};
};

struct RenderState
{
    Transform2D transform{};
    std::optional<Viewport> viewport{};
    std::optional<Camera> camera{};
    std::optional<ShaderBinding> shader{};
};
```

Members of `RenderTarget`

```cpp
auto statePush(const RenderState& state) -> void;
auto statePop() noexcept -> void;
[[nodiscard]] auto viewMapping() const -> std::expected<ViewMapping, Error>;
```

The optional RAII wrapper is a separate type in `fungl`. Its public
interface only manages lifetime.

```cpp
class [[nodiscard]] RenderScope
{
public:
    RenderScope(RenderTarget& target, const RenderState& state);
    ~RenderScope() noexcept;

    RenderScope(const RenderScope&) = delete;
    RenderScope(RenderScope&&) = delete;
    auto operator=(const RenderScope&) -> RenderScope& = delete;
    auto operator=(RenderScope&&) -> RenderScope& = delete;
};
```

Bind the wrapper to a local variable. An unnamed `RenderScope{window, state};`
would immediately pop at the semicolon. A standalone
`window.statePush(state);` is the manual form and stays in effect.

### Stack ownership

- Each target owns a stack with an implicit root. `statePush`
  resolves the supplied overrides against the current top and stores
  one entry by value. Editing or destroying the input cannot affect
  that entry. Even an empty `RenderState{}` has a matching pop.
- `statePop()` removes the top entry and exposes the previous state.
  The implicit root cannot be removed. Popping at the root has no effect.
  Both operations do nothing on a closed window.
- `RenderScope` uses the same push and pop operations as manual callers.
  The stack keeps no guard registry, ownership flags or links between
  guards. Removing entries out of order is unsupported. A debug build
  can check the expected depth on scope exit to catch common mistakes.
- Growing the stack may allocate. Neither `statePush` nor the wrapper
  constructor promises `noexcept`. If allocation fails, leave the prior
  stack intact. A failed construction owes no pop. Keep pop and
  destruction nonthrowing and allocation-free. See
  [lifetime and replay](#lifetime-errors-and-replay).

### Applying a value

All six [draw overloads](../src/RenderTarget.ixx) remain available. The
[`RenderState`](../src/RenderState.ixx) aggregate keeps `transform` first
for existing positional initializers. `window.draw(object, state)` resolves
the same overrides for one submission without installing a stack entry.
A nested `window.draw` in a callback sees the active stack, so use a scope
when helpers should inherit the overrides. The larger aggregate changes
binary layout and requires clients to rebuild.

| Field | Default | Resolution |
| --- | --- | --- |
| `transform` | Identity | Compose object placement parent × local, before projection through the camera. |
| `viewport` | Unset | A child pane intersects the parent clip and resets inherited object transforms and camera before applying local fields. |
| `camera` | Unset | Inherit in the same viewport. A new viewport starts with an identity camera. An explicit camera wins in either case. |
| `shader` | Unset | Inherit through all scopes, including viewports. An assigned binding replaces the entire shader and parameter set. |

Use `state.camera = Camera{}` for identity. `state.camera.reset()` or
`state.camera = {}` removes the override. Likewise `Viewport{}` specifies
an empty pane, while an unset viewport keeps the parent. An unset camera
position follows the **unclipped** viewport midpoint. An explicit
`Point{0, 0}` centers the world origin.

Resolve placement, clip and camera from the complete value when pushing.
Reuse the result across draws while the root extent is unchanged. Keep
root-dependent inputs so a responsive resize can refresh the mapping for
new draws. Record each draw's own logical mapping for replay. Defer
validation errors to use so an unused scope contributes no frame error.

## Coordinates, resize and input

The default root follows the current window size. A caller can opt into
fitting a fixed layout independently of the starting window size.

```cpp
struct WindowOptions
{
    std::optional<Size> logicalSize{};
};

// Window
[[nodiscard]] static auto create(WindowOptions options) -> std::expected<Window, Error>;
```

| Creation | Result on resize |
| --- | --- |
| `Window::create()` | Root follows the current window, with one logical unit per window unit. |
| `Window::create({.logicalSize = Size{1280, 720}})` | Always fit 1280 × 720. At 1024 × 768 the scale is 0.8 and the origin is (0, 96). |

The responsive default preserves existing layout and hit testing in Pixel
Painter and Text Editor. Nonpositive design sizes fail with
`WindowCreationFailed`. A resize refreshes the active stack before event
callbacks. Replay retains the captured camera and pane boundaries, intersects
them with the current root and recomputes the fit and pixel scissors.

Use top-left coordinates with positive Y downward. A child rectangle is
specified in parent logical units. Its size is also its own logical extent.
Add offsets and intersect half-open rectangles in root space. Keep the
child's original origin and extent when cropped. Only the root fits.
Independent logical scaling inside a pane can follow a concrete use case.

With column vectors and clockwise angles in degrees, resolve in this order.
Compute the midpoint in floating point, including for odd-sized panes.

```text
center = viewport.size / 2
eye = camera.position.value_or(center)
view = translate(center) × rotate(−rotation) × scale(zoom) × translate(−eye)
rootPoint = viewportPlacement × view × scopeTransforms
            × drawTransform × nodeWorld × localPoint
windowPoint = rootFit × rootPoint
```

Entering a viewport restarts both object placement and camera at identity.
A helper drawing in the new pane can start at its own origin even inside
a transformed parent. A camera change alone preserves object transforms.
Clipping stays axis-aligned in parent viewport units. A centered sprite can
use its existing `origin`. For normalized geometry, a wrapper can use the
same matrix with `scene.setTransform(id, matrix)` or with a single draw.

```cpp
const auto matrix = Transform2D::translation(position) *
                    Transform2D::rotation(angle) *
                    Transform2D::scaling(64, 96) *
                    Transform2D::translation({-0.5F, -0.5F});
window.draw(unitGeometry, {.transform = matrix});
```

Keep `Window::size()` and pointer events in window units. `viewMapping()`
returns an owned snapshot with the active logical extent, placement, clip,
camera and accumulated object transform. With no pushed entries it
describes the root.
`mapping.toLocal(point, currentWindowSize)` recomputes the root fit,
rejects points outside the clip and returns `std::optional<Point>` after
inverting the mapping. Reject nonfinite or singular inputs. Add
`Transform2D::apply` and `inverse` for draw-local and node hit tests.

Save mappings when submitting interactive views and publish them after a
successful display. Test overlapping panes front to back. A window query
cannot see a later override inside a scene. A scene picker must also apply
the path's local overrides and node transform. Keep scene picking outside
the first release.

Meteor Courier draws the world and HUD in one fitted 1280 × 720 layout.
The clear color fills the margins. Text scales with the artwork.
Applications requiring whole-pixel text or art in the margins can use
responsive mode and place a clipped playfield inside it. For gameplay,
center the camera on the design midpoint and zoom to fit the pane.
Use `const RenderScope labels{window, {.camera = Camera{}}};` for labels
at integer positions inside the same clip. A pane's integer `Size` cannot
represent a fractional extent such as 562.5 units.

## Inherited scene state

### What lives on a node

An ordinary `window.draw(scene)` inherits the active window state at
submission. The optional draw argument applies next, followed by local
group overrides from root to leaf. Groups use the same resolution rules
as `RenderState`. Applying a group override leaves the window stack untouched.

The [scene module](../src/scene/Scene.ixx) provides these four methods
alongside `setTransform` and `setVisible`.

```cpp
[[nodiscard]] auto setViewport(NodeId group, std::optional<Viewport> viewport)
    -> std::expected<void, Error>;
[[nodiscard]] auto setCamera(NodeId group, std::optional<Camera> camera)
    -> std::expected<void, Error>;
[[nodiscard]] auto setShader(NodeId node, std::optional<ShaderBinding> shader)
    -> std::expected<void, Error>;
[[nodiscard]] auto setRenderOrder(NodeId group, RenderOrder order)
    -> std::expected<void, Error>;
```

- Viewport, camera and ordering belong to groups, including the root.
  `NodeInfo::renderOrder` records the local policy. A shader can also
  belong to a leaf. `std::nullopt` removes a local
  override. `ShaderBinding{}` selects the built-in shader for the drawable.
- Expose local settings in `NodeInfo`. The effective camera and shader can
  differ across two submissions of the same node. Keep them out of
  `NodeInfo::worldTransform`. A viewport on a transformed group positions
  a pane in its parent viewport. The group starts a fresh world transform
  inside the pane, then applies its own local matrix.
- Invalid IDs and wrong node kinds return `InvalidNodeId` and
  `InvalidOperation` respectively. Validate local values before publishing
  an edit. Reparenting keeps local values and recomputes inheritance.
  Removing an override reveals the parent's current value. Clearing the
  scene resets the root and its rendering options.

### A worked traversal

Suppose `window.draw(scene)` runs under a player camera and the built-in
shader. This example combines camera, viewport and shader overrides
with an optimized group. Lighting and sparkle both allow reordering.

```text
Root                                      Painter
├── World                                 shader = lighting
│   ├── Terrain
│   ├── Characters                         Painter
│   │   ├── Player
│   │   ├── Enemy                          shader = damageFlash
│   │   └── Companion
│   └── Stars                              Optimized
│       ├── Star 1
│       ├── Star 2                         shader = sparkle
│       └── Star 3
├── Minimap                               viewport = inset, camera = overview
│   ├── Map geometry
│   └── Player marker
└── HUD                                   camera = Camera{}
    └── Score
```

For example, set `scene.setShader(world, lighting)` when building the
scene and check its result. When a flash starts or ends, change only
the affected leaf. This helper returns the edit result to its caller.

```cpp
auto setDamageFlash(Scene& scene, NodeId enemy, const ShaderBinding& damageFlash, bool hit)
    -> std::expected<void, Error>
{
    if (hit)
    {
        return scene.setShader(enemy, damageFlash);
    }

    return scene.setShader(enemy, std::nullopt);
}
```

Clearing the override makes the enemy follow the group's shader again,
including any change made to lighting during the flash.

| Range | View | Shader | Order constraint |
| --- | --- | --- | --- |
| Terrain, Player | Player camera | Lighting | May batch if otherwise compatible. |
| Enemy | Player camera | Damage flash | Stays between Player and Companion. |
| Companion | Player camera | Lighting | Restores the inherited shader. |
| Stars | Player camera | Lighting or sparkle | Only this group's children may exchange places. |
| Map geometry, Player marker | Overview in the inset | Built-in | Stay inside the inset and ahead of the HUD. |
| Score | Identity in the outer viewport | Built-in | Draw last. |

Walk visible nodes in existing depth-first sibling order. At group entry
derive a child state from the inherited values. On exit resume the
parent's values. Compose parent × local transforms within each
viewport. Inherit visibility across viewport boundaries. The same rule applies whether geometry came from a
sprite, text, generated triangles or a wrapper.

The minimap here has its own geometry. To show the **same** world twice,
keep the world in its own scene and submit it twice as in the window
example. Submitting the entire tree above twice would duplicate its
minimap and HUD as well. Defer references to
another subtree until the design specifies how to reject cycles, handle
source removal and replay views nested inside the source.

## Render ordering

**Keep the tree in painter order. Optimize a separate schedule of draw
ranges.** `children()`, `moveBefore()`, reparenting, IDs and the contiguous
subtree rule retain their [current meanings](scene-graph.md#painter-order).
A camera or shader edit must never rearrange siblings or call
`RenderList::moveBefore` to improve batching.

### 1. Always batch compatible neighbors

Start with the visible ranges in painter order. Split at state and texture
boundaries, including boundaries inside one drawable. Merge adjacent
ranges only when they reference consecutive vertices in the same buffer
and agree on pipeline, texture and sampler, parameter values, effective
clip and any transforms still applied by the GPU. Geometry with transforms
already applied on the CPU can still share a batch.

Keep adjacent compatible draws together across pushes and pops.
A push and pop without a draw produce no GPU work. A retained submission still ends the
current immediate segment, even if that submission draws nothing. Keep
all window submissions in their original order.

### 2. Opt-in sorting

```cpp
enum class RenderOrder : std::uint8_t
{
    Painter,
    Optimized
};
```

Every group starts in `Painter`. To opt in, the application must know
that reordering eligible children cannot change the result. For example,
a star field might guarantee that its quads never overlap.

```cpp
if (auto result = scene.setRenderOrder(stars, fungl::scene::RenderOrder::Optimized); !result)
{
    return std::unexpected{std::move(result.error())};
}
```

The policy applies to the group's direct children only. Each subgroup
chooses its own policy and keeps its position among its siblings. Subgroups,
view changes, empty or multi-range leaves and custom shaders without
`Shader::Description::reorderable` break runs. This flag defaults to false
and applies even when the shader comes from the window. The renderer
preserves each leaf's internal order and any batch spanning a boundary.
No draw crosses an immediate segment, retained submission or render pass.

The [scheduler](../src/RenderOrdering.cpp) groups whole draws by pipeline,
then texture and parameter bytes. It visits pipelines and their keys in
order of first appearance and preserves painter order within each key.
It skips runs with more than 64 distinct keys to bound the grouping cost.

The scheduler compares predicted pipeline binds, texture binds and fragment
uniform pushes, including neighboring draws and uniforms that persist across
built-in draws. It skips permanently empty clips when finding the next bind or
parameter update. Grouping requires a lower total and no increase in pipeline binds.
If a following submission could cancel the savings, the renderer uses that
schedule only at the end of a frame. A tie keeps painter order.

| Group | Recorded order | Legal schedule | Result |
| --- | --- | --- | --- |
| Characters, painter | Lighting, Flash, Lighting | Lighting, Flash, Lighting | Overlapping characters retain their stacking. |
| Stars, optimized | Lighting 1, Sparkle 2, Lighting 3 | Lighting 1, Lighting 3, Sparkle 2 | Two pipeline runs instead of three. |

The stars row assumes three separate draw ranges and a following draw
that switches to a different pipeline. If Star 1 already batches with
Companion, the renderer preserves that batch and skips the regrouping.

**Two pipeline runs can still require three GPU draws.** Stars 1 and 3
occupy disjoint vertex ranges in the retained buffer. Bind lighting once
and draw both ranges. Do not draw the intervening vertices or repack
geometry solely to merge them. Indexing or repacking needs its own
measurement.

### 3. Consider automatic sorting later

Keep `Painter` exact. A possible future policy could allow a draw to
pass another only when the renderer proves the swap is safe. Use
conservative bounds in a common target space, after transforms and
clipping. Account for outlines, filtering and shader displacement.
Preserve the relative order of every pair that might overlap. Opaque
objects can also cover one another in this renderer.

For A, B, A, moving the last A before B only requires proving that it can
cross B. Preserve the two A draws' relative order. Unknown coverage or
side effects, invalid bounds and an exhausted search budget all fall
back to painter order. A stable sort by shader alone cannot prove this.
Measure the extra work on moving scenes before exposing another policy.

## Retained implementation

Use the [existing list-source contract](../src/RenderListSource.ixx).
Call `source.renderList()` once. Keep `Scene::renderList()` nonthrowing
and preserve the result of drawing that list directly. The renderer
must remain usable without importing `fungl.scene`.

Core exports [`detail::SceneViews`](../src/SceneViews.ixx) so the separate
`fungl.scene` module can supply its description. Its protected operations
attach the source and update an override. The public operations on
`RenderList` and `Window::draw` stay the same.

The current [scene traversal](../src/scene/Scene.cpp) records parent indices
for visible nodes with overrides and a render ID at each state transition.
[RenderList](../src/RenderList.cpp) caches this description and the two most
recently built schedules. An edit to an existing camera or pane updates the
cached group and invalidates the schedules. A structural edit or a group ordering change can
invalidate the description too. The [renderer](../src/TriangleRenderer.cpp) walks
the resolved triangle ranges and texture runs together in painter order
unless the schedule supplies a separate sequence of draw indices. Each
index still references the original geometry and resolved state.

1. **Record scene metadata.** The optional scene module maintains group
   boundaries, local overrides and leaf `RenderId` references alongside
   its persistent list. Give the list an optional, versioned description
   through a narrow internal access path. Stage changes with tree edits.
   Avoid traversal or allocation in the list getter. Ordinary lists and
   scenes without overrides retain their existing fast path.
2. **Resolve at submission.** Snapshot the window state before invoking
   user code. Resolve the description against the list's current visible
   layout. Map IDs to triangle intervals and intersect them with texture
   runs. The [current layout](../src/RenderSnapshot.cpp) can merge a
   texture across several leaves. Preserve the leaf boundaries separately
   so one shader override can split such a run. Keep world transforms
   already applied to retained geometry out of the draw matrix.
3. **Validate in source order.** Preserve the first observable error in
   painter order, including errors in empty captures. If validation can
   fail at several stages, retain the original ordinal of each candidate
   error. Finalize the optional ordering and batching only after this
   check. Do not reorder callbacks or call drawables again.
4. **Own the result.** Store an immutable schedule and captured resource
   references on [`Frame::Layer`](../src/Frame.cpp) alongside the geometry
   snapshot. Retain everything needed for redraw after CPU pages are
   released. Later scene edits, stack pops or shader parameter
   changes cannot alter an earlier submission. Reuse identical schedules
   when possible. Never retain pointers to stack entries or scene nodes.
5. **Encode commands.** Apply the current root fit to recorded root-space
   state. Select prebuilt compatible pipelines and emit only necessary
   state changes. Keep the [transform and scissor path](native-viewport-benchmark.md).
   Pushing or popping state never creates a render pass. Check the scissor
   before changing the pipeline or pushing fragment parameters. WebGPU
   validation reserves space for draws that a resize could reveal on replay.
   Permanently empty clips need no fragment space. If the reordered frame
   exceeds the fragment budget, retry the entire frame in painter order
   before reporting an error.

### What invalidates the schedule?

Keep the scene description, resolved commands and vertex storage at
separate revisions. Include the layout identity, relevant state versions
and inherited inputs in reuse checks. Preserve incremental uploads and
the older revision when a frame references both.

| Change | Required work |
| --- | --- |
| Change the window camera or draw a second pane | Resolve the view and clip for that submission. Keep node transforms and resident geometry. |
| Change a node camera or move an existing viewport | Recompute affected view ranges and batching. No geometry edit. |
| Add or remove a viewport boundary | Recompute descendant world transforms and affected vertex pages. Drop inherited submission transforms at the new boundary. |
| Change a shader, texture binding or parameters | Recheck compatible ranges, resources and permitted ordering. A state-only edit leaves vertex pages alone. |
| Change a group ordering policy | Rebuild candidate runs and the draw schedule. Keep the retained layout and vertex pages. |
| Move a node | Update affected vertex pages as today. Recompute overlap proofs if a future policy uses them. |
| Reorder, reparent, hide or replace geometry | Follow existing layout invalidation rules. Remap ranges when offsets, visibility, inherited state or boundaries change. |
| Resize or replay | Recompute the root mapping and pixel scissors. Recheck any target-dependent decisions. Never reread the live stack for replay. |

Two views are still two submissions. The current renderer can allocate
a separate GPU buffer for each submission slot. A future optimization
could share a buffer within one renderer for identical layouts and
revisions. Keep both revisions if an edit separates the draws. Across
frames, reuse a compatible older buffer for incremental uploads when
no other draw still needs its old contents.

A shader on a group shades each compatible draw. A [`ShaderBinding`](shaders.md)
owns a set of compiled pipelines and one immutable parameter version.
The renderer validates fill, sprite and text-mask compatibility in painter
order. A capture records the triangle offset of its first error, so a later
shader failure in that same capture cannot replace the earlier diagnostic.
To sample a composited group, draw it into a [render texture](../README.md#render-targets),
call `display()` and draw its texture as a sprite on another target.

## Lifetime, errors and replay

- The stack lives on the [render surface](../src/RenderSurface.cpp).
  Moving a target transfers its surface and stack.
  A `RenderScope` holds a weak reference to the original surface and
  uses the same pop implementation as `RenderTarget::statePop()`. This avoids
  keeping a closed window alive or popping a replacement window's stack.
  A scope constructed on a closed window is inert. If the original
  surface closes or expires before destruction, there is nothing to pop.
- State left on the stack across `processEvents()` also applies to
  synchronous redraw **handler draws**. Replaying a previously
  captured frame uses its own state. Neither `clear()` nor `display()`
  changes the stack. `clear()` clears the entire target and pending work,
  including errors.
- Copy inputs before a callback, getter or allocation that can reenter
  the window. Grow the stack in separate storage so an allocation handler
  can open and close a nested scope on the same surface. Direct
  `list.draw(child)` calls inside a drawable share its captured state,
  even if the callback pushes a new state. A nested
  `window.draw(...)` reads the then-current window state. Restore the
  outer recording context on return or exception. Expose transformed,
  unclipped root coordinates through `DrawList::triangles()`.
- Validate the window state and explicit argument together before calling
  a source getter. A group override cannot repair an invalid submission.
  Validate local scene values on edit and composed group views where used
  by visible entries. Nonfinite matrices or poses and nonpositive
  zoom give `InvalidTransform`. Reject nonfinite clip edges before
  intersection with an `InvalidClip` error. Empty or nonpositive
  rectangles draw no pixels while preserving callbacks and deferred
  errors. Preserve the [first-error and rollback rules](retained-rendering.md).
- For a fitted root, resolve the limiting scale as a ratio. Convert both
  edges with the same double-precision calculation, multiplying before
  dividing. Convert window edges to target pixels independently per axis
  using actual target dimensions. Clamp `ceil(pixelEdge - 0.5)` to the
  target extent. For a 1280 × 720 root in a 654 × 600 window at 1×,
  root x = 960 lands on 490.5 and both adjacent scissors use edge 490.
  Check readbacks at 1×, 1.5× and 2×. For a 4732-unit window and a
  7098-pixel target, window edge 4731 must map to pixel edge 7096.

## Evidence and implementation sequence

The [state stack benchmark](state-stack-benchmark.md) compared all three
APIs on D3D12 and Vulkan, including the larger state value, stack growth
and the wrapper's weak reference to the original surface. For 16,384
rectangles sharing one rotated camera, both stack APIs reduced completed
frame time by 36–38% compared with explicit draws. A separate test using
the same compiled draw loop put manual and scoped recording within 0.2%
for one or 64 groups. Repeated scopes added about 13–15 ns each over
manual pairs. Prefer a scope per group and keep explicit draws for a
different camera on every object.

The earlier [binding cache runs](state-pipeline-benchmark.md) on one
Radeon RX 9070 XT found roughly 24% lower completed
time on Vulkan when many retained layers could reuse bindings. D3D12 was
sensitive to workload order. Keep binding lifetime an internal decision.
The experiment used two fill shaders and an application-side traversal.
It did **not** measure sorting a real scene, and it does not establish a
speedup for automatic reordering.

### Recording a scene with 64 viewports

A Windows Release run used one retained scene with 16,384 rectangles in
64 groups. Each group had a 128 × 64 viewport and camera. A control scene
placed identical geometry with group transforms alone. The table shows
CPU time per frame for the edit, if any, and one `window.draw(scene)`.

| Operation | D3D12 | Vulkan |
| --- | ---: | ---: |
| Draw the unchanged control | 0.64 µs | 0.81 µs |
| Draw the unchanged scene with viewports | 0.77 µs | 0.89 µs |
| Move one group camera and draw | 3.78 µs | 4.35 µs |
| Move one rectangle and draw | 1.39 µs | 1.72 µs |

Values are medians of five warmed 64-frame block averages with rotating
case order. Each edit alternated between the original pose and a one-unit
horizontal shift. Untimed readbacks at 1024 × 512 matched the control
before edits. Moving the camera changed 1,024 pixels and moving a leaf
changed four. Camera edits reused geometry and resolved the visible view
ranges again. The timing excludes `display()`, which included presentation
waits. This run does not measure GPU completion time.

### Shader binding checks

The [renderer tests](../test/ShaderRendering.test.cpp) use an application
[tint shader](../test/support/Effect.slang) with a 16-byte parameter block.
The native test build counts GPU commands while presenting the frame,
before readback replays it. Both sequences use one render pass.

| Sequence | Draws | Pipeline binds | Vertex pushes | Fragment pushes |
| --- | ---: | ---: | ---: | ---: |
| Immediate rectangles, built-in → red → equal red → green → red → built-in | 5 | 3 | 1 | 3 |
| Three retained layers with different placements, red → red → green | 3 | 1 | 3 | 2 |

The mixed scene has two fills, four sprites sharing one texture and one
text mask. Two leaf overrides split the sprites into four draws. Removing
the overrides changes the total from seven draws to four with zero new
vertex uploads. The [nested draw test](../test/SceneRendering.test.cpp)
also compares every pixel with a flat reference at 1× and 1.5×.

### Group ordering measurements

A Windows Release diagnostic drew a resident 1280 × 720 scene with 64 or
2,048 disjoint opaque rectangles. Each leaf used one of two distinct fill
pipelines with identical code and the same 16-byte tint. Both camera poses
matched a pixel-by-pixel reference on D3D12 and Vulkan.

| Layout for N leaves | GPU draws | Pipeline binds |
| --- | ---: | ---: |
| Alternating, painter order | N | N |
| Alternating, optimized group | N | 2 |
| Inserted by pipeline, painter order | 2 | 2 |

All timed frames used one pass, one vertex uniform push, one fragment
uniform push and zero vertex uploads. The [sprite regression](../test/SceneRendering.test.cpp)
also reduced texture binds from five to two while retaining five draws.

The table shows **CPU microseconds per frame** for an optional one-pixel
root camera edit and `window.draw(scene)`. Each value is the median of six
16-frame block averages with two warmup frames per block and rotated case
order. The camera edit invalidated the schedule each frame.

| Leaves | Operation | Driver | Painter | Optimized | Inserted by pipeline |
| ---: | --- | --- | ---: | ---: | ---: |
| 64 | Cached | D3D12 | 0.81 | 0.87 | 0.88 |
| 64 | Cached | Vulkan | 0.98 | 0.99 | 0.93 |
| 64 | Camera edit | D3D12 | 4.47 | 7.37 | 4.29 |
| 64 | Camera edit | Vulkan | 4.92 | 8.75 | 4.60 |
| 2,048 | Cached | D3D12 | 0.80 | 0.80 | 0.83 |
| 2,048 | Cached | Vulkan | 0.92 | 1.00 | 0.91 |
| 2,048 | Camera edit | D3D12 | 77.50 | 120.27 | 65.28 |
| 2,048 | Camera edit | Vulkan | 90.95 | 132.39 | 73.26 |

Cached submissions cost about a microsecond across layouts. After an edit,
rebuilding the optimized schedule took longer than recording painter order.
Presentation waits dominated `display()` at about 4 ms. These results show
fewer binds and the cost of grouping. They do not establish a frame-time
speedup. When possible, insert compatible leaves together to cut both binds
and draws.

### Implementation stages

| Stage | Deliverable | Acceptance checks |
| --- | --- | --- |
| 1 | Root policy, values and mapping | Verify resize replay, fractional fits, shared edges, pointer round trips, singular inputs and the responsive examples. |
| 2 | Manual stack, separate RAII wrapper and explicit draws | Compare all three paths pixel for pixel. Test balanced mixed nesting, source edits after push, early returns and exceptions with RAII, root pops, failed stack growth, two windows, moves, closure, callback reentry and rejected frames. Verify adjacent equivalent states still batch and warmed draws remain allocation-free with spare capacity. |
| 3 | Ordered scene ranges and group views (implemented) | Compare a nested scene to equivalent window scopes. Draw it twice around an edit. Check that camera changes preserve world transforms and vertex revisions, and test one texture spanning two state ranges. |
| 4 | Shader bindings and adjacent batching (implemented) | Check replacement, default reset, immutable parameters, mixed geometry contracts and A → B → A restoration. Compare exact pixels and count draws, binds, pushes, passes and uploads on both backends. |
| 5 | Opt-in group ordering (implemented) | Verify unchanged IDs, sibling order, subtree boundaries, first error and snapshots. Use overlapping translucent and opaque controls in painter mode. Compare disjoint stars before and after sorting and measure the cost of building and invalidating schedules. |

### Decisions for review

The window and scene both reset inherited transforms on viewport entry.
`window.viewMapping()` covers the current window stack. A mapping for an
interactive group would also need the particular submission and the group's
inherited state. Keep painter order as the default. Prefer contiguous
compatible geometry when the application controls insertion order. Measure
the cost of rebuilding schedules for groups that change every frame.
