# Scene graph and draw-time transforms

This page describes two additions to [retained rendering](retained-rendering.md)
and records the design measurements against baseline `69b9c98`.

- **`RenderState`** controls placement, the viewport, the camera and the
  [fragment shader](shaders.md) and the [blend mode](../README.md#blend-modes).
  Apply it to a single `RenderTarget::draw` or share it across several draws.
- **`fungl.scene`** is an optional module. It adds an ordered tree of groups and
  drawables over one `RenderList`.

Start with [`RenderState`](../src/RenderState.ixx), [`RenderTarget`](../src/RenderTarget.ixx)
and the [scene interface](../src/scene/Scene.ixx). Run the
[multi-view benchmark](multi-view-scene-benchmark.md) against the current renderer.
Earlier prototypes and measurements are in the ignored build tree, listed in the
[local experiment map](#local-experiment-map).

A scene inherits the active state of its window or render texture when submitted. Groups can
[change the camera or start a viewport](#inherited-cameras-and-viewports)
for their descendants. Siblings draw in painter order by default. A group
can [opt into fewer state changes](#opt-in-render-ordering) when drawing
its leaves in a different order preserves the result.

[`fungl::update`](#scoped-updates) lets
a caller check several scene operations once. It can also
[update a scene and controls together](#updating-a-scene-and-controls-together),
even when the controls draw in a separate scene.
The existing [`Scene` methods](#the-optional-scene-module) remain available.
See the [scoped update tests](../test/Update.test.cpp) for failure and lifetime cases.

## Decisions

| Topic | Decision | Basis |
| --- | --- | --- |
| Camera | Supply a `Camera` through the window's render state or a scene group. Moving the camera preserves object transforms and retained geometry. | In the original [camera placement](#camera-placement) experiment a retained pan fell from 3.838 to 0.242 ms and uploaded nothing. A [camera through the tree](#a-camera-through-the-tree) cost more than immediate drawing. |
| Scope of the state | Use `RenderScope` for a set of draws and the explicit state argument for a single draw. | The measurements below used the original transform-only prototype. See the [state stack benchmark](state-stack-benchmark.md) for scoped draws. |
| Ordinary drawing | Keep the direct path for immediate shapes when the effective transform is identity and no viewport clips them. | [Immediate recording](#immediate-recording-and-completed-frames) |
| Retained safety | Hold a strong surface owner from before snapshot creation through layer append. Restore the previous deferred error when a rejected draw cannot append its layer. Stop tuning the cost until an application shows a frame-time problem. | [Retained ownership](#retained-ownership-and-rollback): about 7.8 ns per cached list submission. |
| Scene packaging | A separate optional module provides a tree over a retained list. An internal description passes state and ordering to core without a dependency on `fungl.scene`. | Design. The tree's own share was 0.4 to 1.0 ms of edit time per frame for 100,000 leaves when [one level of groups moves](#transform-propagation). |
| Root | Give the root a real ID. Use one explicit-parent signature for each creation operation. The root survives `clear()`, resets its placement and follows the tree on a move. `size()` excludes it. | Design |
| Node kinds | Groups and leaves are fixed kinds. Only groups have children. | Design. One ordering rule covers every case. |
| Edits | Edit by ID. Reparenting keeps local transforms. | Design. It needs no matrix inverse and stays defined under a zero scale. |
| Scoped updates | Use `fungl::update` for several immediate operations with one checked result. Keep `Scene::update` for recapturing one leaf. | [Shared failure handling](#scoped-updates) preserves successful work and the atomic guarantee of [`setTransforms`](#batched-transforms). |
| Math | Add translation, scaling, clockwise rotation and parent-times-local composition to core. | Design. Every application would otherwise write the same helper. |
| Paint order | Keep one contiguous interval per subtree. Use a later group for overlays and separate submissions for frequently changing content. | [Edits on one list](#edits-on-one-list): one structural edit costs about one immediate frame. |
| Propagation | Resolve each command eagerly. Use [`setTransforms`](#batched-transforms) to apply a pose with overlapping subtrees in one command. | [Transform propagation](#transform-propagation): equal for one moving level, 15.39 against 2.85 ms for 20-deep chains. |
| Callbacks | Revalidate the same IDs after capture and preserve independent callback edits. This includes the root. | Design. It matches `RenderList`. |
| Errors | Add `InvalidNodeId` and `InvalidOperation` to core. Keep `InvalidRenderId` for public render IDs. | Design |
| Inspection | `NodeInfo` carries traversal links. Hashing of IDs and a combined reparent-and-reorder operation are deferred. | Design |

See [open questions](#open-questions) for follow-up measurements and implementation choices.

## Recommended API

### RenderState in core

The [core module](../src/Module.ixx) exports [`RenderState`](../src/RenderState.ixx)
and [`RenderScope`](../src/RenderScope.ixx). A window accepts the same state
for a `Drawable`, a `RenderList` or a `RenderListSource` such as a scene.

```cpp
struct RenderState
{
    Transform2D transform{};
    std::optional<Viewport> viewport{};
    std::optional<Camera> camera{};
    std::optional<ShaderBinding> shader{};
    std::optional<BlendMode> blend{};
};

// Public members of Window
auto statePush(const RenderState& state) -> void;
auto statePop() noexcept -> void;
[[nodiscard]] auto viewMapping() const -> std::expected<ViewMapping, Error>;
auto draw(const Drawable auto& object) -> void;
auto draw(const Drawable auto& object, RenderState state) -> void;
auto draw(const RenderList& list) -> void;
auto draw(const RenderList& list, RenderState state) -> void;
auto draw(const RenderListSource auto& source) -> void;
auto draw(const RenderListSource auto& source, RenderState state) -> void;
```

Passing `RenderState{}` has the same effect as omitting the argument. Both
inherit the active window state. An explicit state overrides it for one
submission. A named `RenderScope` pushes a state on construction and pops it
on destruction, including during exception unwinding. These operations use
the same stack as `statePush` and `statePop`. Balance manual pushes separately.

```cpp
import std;
import fungl;

[[nodiscard]] auto render(fungl::Window& window, const fungl::Sprite& background,
                          const fungl::RenderList& world, const fungl::Text& score,
                          fungl::Camera camera) -> std::expected<void, fungl::Error>
{
    window.clear();

    {
        const fungl::RenderScope view{window, {.camera = camera}};
        window.draw(background);
        window.draw(world);
    }

    window.draw(score);
    return window.display();
}
```

The same body accepts a scene when the parameter type is changed to
`const fungl::scene::Scene&` and the optional module is imported. A
[list source](../src/RenderListSource.ixx) returns exactly `const RenderList&` from its
const getter. Call it once for a valid draw. A type that also satisfies `Drawable`
follows the immediate path. Pass its list explicitly for retention.

### Transform2D helpers in core

[`Transform2D`](../src/Transform2D.ixx) supports aggregate initializers.
Positive angles rotate objects clockwise in the window's downward Y axis,
consistent with `Sprite`. The factories and product perform arithmetic only. Validate
results at the existing edit and draw boundaries.

```cpp
// Static members of Transform2D
[[nodiscard]] static constexpr auto translation(Point offset) noexcept -> Transform2D;
[[nodiscard]] static constexpr auto scaling(float x, float y) noexcept -> Transform2D;
[[nodiscard]] static auto rotation(float degrees) noexcept -> Transform2D;

// Members of Transform2D
[[nodiscard]] constexpr auto apply(Point point) const noexcept -> Point;
[[nodiscard]] auto inverse() const noexcept -> std::optional<Transform2D>;

// Free function in fungl
[[nodiscard]] constexpr auto operator*(const Transform2D& parent, const Transform2D& local) noexcept -> Transform2D;
```

For example, `Transform2D::translation(position) * Transform2D::rotation(bank)` rotates
a ship about its local origin and then places it in the world. These helpers serve flat
`RenderList` users too.

### Error codes in core

Scene edits use `InvalidNodeId` and `InvalidOperation` from
[`fungl::ErrorCode`](../src/Error.ixx). `InvalidRenderId` covers operations
on a public render ID. Scene callers only see node IDs.

### The optional scene module

A `fungl::scene::Scene` owns an ordered tree and one persistent
[`fungl::RenderList`](retained-rendering.md). Groups let an application move, hide or
reorder several drawables together. The scene computes each drawable's world transform,
visibility and painter position. The list owns captured geometry and produces
snapshots. The renderer applies the view supplied to each draw and handles uploads.

Linking the scene target opts an application in. It brings in `fungl` as a public
dependency.

```cmake
target_link_libraries(game PRIVATE fungl::scene)
```

The module `fungl.scene` exports `Scene`, `NodeId`, `NodeInfo`, `Pick`, `RenderOrder`
and `TransformEdit` in `fungl::scene`. A scene is default constructible, move-only
and usable without a window. Edits take IDs
so callers can keep a reference to a node across a scene move without storing the
address of its owner. These are the public operations on `Scene`.

```cpp
[[nodiscard]] auto root() const -> NodeId;
[[nodiscard]] auto addGroup(NodeId parent) -> std::expected<NodeId, Error>;
[[nodiscard]] auto add(NodeId parent, const Drawable auto& object) -> std::expected<NodeId, Error>;
[[nodiscard]] auto update(NodeId id, const Drawable auto& object) -> std::expected<void, Error>;

[[nodiscard]] auto setTransform(NodeId id, Transform2D local) -> std::expected<void, Error>;
[[nodiscard]] auto setTransforms(std::span<const TransformEdit> edits) -> std::expected<void, Error>;
[[nodiscard]] auto setViewport(NodeId group, std::optional<Viewport> viewport) -> std::expected<void, Error>;
[[nodiscard]] auto setCamera(NodeId group, std::optional<Camera> camera) -> std::expected<void, Error>;
[[nodiscard]] auto setShader(NodeId id, std::optional<ShaderBinding> shader) -> std::expected<void, Error>;
[[nodiscard]] auto setBlend(NodeId id, std::optional<BlendMode> blend) -> std::expected<void, Error>;
[[nodiscard]] auto setRenderOrder(NodeId group, RenderOrder order) -> std::expected<void, Error>;
[[nodiscard]] auto setVisible(NodeId id, bool visible) -> std::expected<void, Error>;
[[nodiscard]] auto moveBefore(NodeId id, std::optional<NodeId> before) -> std::expected<void, Error>;
[[nodiscard]] auto reparent(NodeId id, NodeId parent) -> std::expected<void, Error>;
[[nodiscard]] auto remove(NodeId id) -> std::expected<void, Error>;
auto clear() noexcept -> void;

[[nodiscard]] auto node(NodeId id) const -> std::expected<NodeInfo, Error>;
[[nodiscard]] auto children(NodeId parent) const -> std::expected<std::vector<NodeId>, Error>;
[[nodiscard]] auto localBounds(NodeId leaf) const -> std::expected<Bounds, Error>;
[[nodiscard]] auto bounds(NodeId id, Size windowSize, const ViewMapping& view) const -> std::expected<Bounds, Error>;
[[nodiscard]] auto pick(Point position, Size windowSize, const ViewMapping& view,
                        const std::function<bool(NodeId, Point)>& accepts = {}) const -> std::optional<Pick>;
[[nodiscard]] auto contains(NodeId id) const noexcept -> bool;
[[nodiscard]] auto size() const noexcept -> std::size_t;
[[nodiscard]] auto empty() const noexcept -> bool;
[[nodiscard]] auto renderList() const noexcept -> const RenderList&;
```

- **Root.** `root()` identifies a permanent group. It can be inspected, transformed,
  hidden and used as a parent. It cannot be removed, reordered, reparented or updated
  with geometry. `contains(root())` is true even when `empty()` is true.
- **Groups and leaves.** Only groups can have children. A group has no render entry.
  Each leaf has exactly one private `RenderId`, even when hidden or when its drawable
  emits zero triangles. Node kinds are fixed. `update` replaces a leaf's capture,
  preserving all node properties.
- **Creation.** Append to the end of the chosen sibling list, initially visible with
  identity local transform. Pass `scene.root()` for top-level additions. One fallible
  signature per operation keeps parent validation uniform at every depth.
- **Identity.** A copyable, equality-comparable `NodeId` belongs to one logical scene.
  It survives growth, sibling moves, reparenting and moving the scene. Move assignment
  invalidates the destination's old IDs, including its root. The original root ID
  follows the tree. The moved-from scene is empty and reusable with a fresh root.
  `contains` returns false for default, foreign and stale IDs.
- **Inspection.** `node` returns a `NodeInfo` value with optional `NodeId` fields
  `parent`, `firstChild` and `nextSibling`, a boolean `isGroup`, matrices
  `localTransform` and `worldTransform`, and booleans `visible` (local) and
  `effectivelyVisible`. Its optional `viewport`, `camera`, `shader` and `blend` record
  local overrides.
  `renderOrder` records the local group policy and defaults to `RenderOrder::Painter`.
  Only the root lacks a parent. Follow the links for traversal
  without allocating a vector. `children(id)` returns an independent ordered copy of
  the immediate children, empty for a leaf. `size` excludes the root.
- **Removal.** `remove` invalidates the whole subtree. Other IDs and their relative
  order survive. `clear()` removes every descendant and resets the root to visible
  with identity transform, painter order and no local overrides. Its ID survives the reset.
- **Position under a new parent.** Use `reparent` then `moveBefore`.

**Cost of edits.** Placing one leaf changes one entry. Placing a group visits all its
descendants. Moving nested groups repeatedly visits overlapping subtrees. Adding,
removing, changing effective visibility or changing retained order can force a full
repack and upload of the visible list on the next draw. In the
[100,000-rectangle runs](#edits-on-one-list), moving one entry took 0.37 ms per frame,
hiding one took 2.89 ms, and replacing one entry by removing and adding in a separate
100-item list took 0.32 ms for the whole frame. Keep frequently spawned particles or
bullets in a separate list or draw them immediately. Submit that layer with the same
camera when it belongs in the world. Those items cannot inherit a group transform.

**Building a scene.** When loading many sibling groups in order, populate each
group as you create it if the input allows. Filling pre-created groups from first
to last can take [quadratic time](#constructing-sibling-groups).

### Scoped updates

The free function `fungl::update` calls a lambda once,
synchronously. For a single operation, the existing checked call such as
`scene.setVisible(id, false)` is still the shortest path. For several
related operations, use the supplied `scene::Update&` and check the
result of the whole call.

| Call | Callback parameters, in order | Exported by |
| --- | --- | --- |
| `fungl::update(scene, callback)` | `scene::Update& nodes` | `fungl.scene` |
| [`fungl::update(controls, callback)`](ui-controls.md#scoped-updates) | `ui::Update& widgets` | `fungl.ui` |
| [`fungl::update(scene, controls, callback)`](#updating-a-scene-and-controls-together) | `scene::Update& nodes`, `ui::Update& widgets` | `fungl.ui` |

#### Building a ship

This is the scoped alternative to the three checked additions in
[the moving ship example](#example-moving-a-ship). The group ID is
usable immediately. Add the flame first so the hull draws over its base.

```cpp
import std;
import fungl;
import fungl.scene;

struct ShipNodes
{
    fungl::scene::NodeId ship;
    fungl::scene::NodeId flame;
    fungl::scene::NodeId hull;
};

[[nodiscard]] auto AddShip(fungl::scene::Scene& scene, const fungl::Sprite& exhaust,
                           const fungl::Sprite& hull) -> std::expected<ShipNodes, fungl::Error>
{
    return fungl::update(scene, [&](fungl::scene::Update& nodes)
    {
        ShipNodes ids;
        ids.ship = nodes.addGroup(scene.root());
        ids.flame = nodes.add(ids.ship, exhaust);
        ids.hull = nodes.add(ids.ship, hull);
        return ids;
    });
}

[[nodiscard]] auto UpdateShip(fungl::scene::Scene& scene, ShipNodes ids, fungl::Transform2D pose,
                              const fungl::Sprite& nextExhaust) -> std::expected<void, fungl::Error>
{
    return fungl::update(scene, [&](auto& nodes)
    {
        nodes.setTransform(ids.ship, pose);
        nodes.update(ids.flame, nextExhaust);
    });
}
```

Check `AddShip` before using the IDs. Call `UpdateShip` when both the pose
and the flame image change. `nodes.update` performs the same single-leaf
capture as `Scene::update`. When only the pose changes, call
`scene.setTransform(ids.ship, pose)` directly to reuse both drawings.

#### What one result covers

An update remembers the first failure of an operation through the
supplied `Update` objects. On normal return that error takes precedence
over the callback's result. Otherwise the result follows this table.

| Callback returns | Caller receives |
| --- | --- |
| An owned value `T`, such as `ShipNodes` | `std::expected<T, fungl::Error>` containing that value |
| `void` | A successful `std::expected<void, fungl::Error>` |
| `std::expected<T, fungl::Error>`, including `T = void` | The callback's own success or error in that same type |

Return a checked result to propagate an application error. For example,
a callback can end with `return UpdateShip(scene, ids, pose, nextExhaust);`.
The caller still checks a single `std::expected<void, fungl::Error>`.
A bare `return;` in a `void` callback reports only scoped failures.

- **Scoped calls.** Each operation runs immediately with the usual
  validation. Keep the first error code and diagnostic and add the
  scoped call's file and line. Then `nodes.failed()` returns true and
  later calls through the same scope skip validation and work. A failed
  or skipped addition returns an invalid ID. Skipped calls never capture
  a drawable.
- **Direct calls and nested updates.** A call on `scene` or a new
  `fungl::update` has its own result, even on the same scene. It still
  runs after a scoped failure. Check it or return it to the caller.
  Check `nodes.failed()` before calling `UpdateShip` if it should run
  only on success. Pass the existing `Update&` to a helper to share the
  outer result. See [an example of a checked helper](ui-controls.md#scoped-updates).
- **Callback code.** The lambda continues to run after a scoped failure.
  Argument expressions and assignments can still have side effects.
  Keep IDs local until the result succeeds. Removal can invalidate an ID
  at any point.
- **Earlier changes stand.** If the flame capture fails in `UpdateShip`,
  the new pose remains and the previous flame drawing survives. For
  cleanup in a shared scene, create a parent group with a checked call
  before the scope and remove that subtree on failure. Check the removal.
- `nodes.setTransforms` keeps the [atomic batch](#batched-transforms)
  guarantee for that call alone. Repeated `setTransform` calls still
  propagate individually. The scope introduces no command queue, deferred
  validation, implicit drawing or rollback.
- The usual [capture rules](#callbacks-during-capture) apply. A text
  error deferred by `add` can still surface at `display()`. Exceptions
  escaping the callback, including drawable and allocation exceptions,
  propagate after scope cleanup. Even if a call recorded an error first,
  an escaping exception prevents a normal return.

#### Scene update interface

The `fungl.scene` module exports `scene::Update` and the scene
overload below. The callback borrows the update object for the duration
of the call. Pass it by reference to helpers, as in
[Pixel Painter](ui-controls.md#arrange-on-startup-and-resize).
Use the original scene for queries and `clear()`. Keep the scene and
any participating registry alive at stable addresses throughout the call.

This sketch includes the common callback constraint from core. The
function templates deduce their return types in their definitions,
omitted here.

```cpp
namespace fungl::scene
{
    class Update
    {
    public:
        Update(const Update&) = delete;
        Update(Update&&) = delete;
        auto operator=(const Update&) -> Update& = delete;
        auto operator=(Update&&) -> Update& = delete;

        [[nodiscard]] auto failed() const noexcept -> bool;
        [[nodiscard]] auto addGroup(NodeId parent, std::source_location where = std::source_location::current()) -> NodeId;
        [[nodiscard]] auto add(NodeId parent, const Drawable auto& object,
                               std::source_location where = std::source_location::current()) -> NodeId;
        auto update(NodeId id, const Drawable auto& object, std::source_location where = std::source_location::current()) -> void;

        auto setTransform(NodeId id, Transform2D local, std::source_location where = std::source_location::current()) -> void;
        auto setTransforms(std::span<const TransformEdit> edits,
                           std::source_location where = std::source_location::current()) -> void;
        auto setViewport(NodeId group, std::optional<Viewport> viewport,
                         std::source_location where = std::source_location::current()) -> void;
        auto setCamera(NodeId group, std::optional<Camera> camera,
                       std::source_location where = std::source_location::current()) -> void;
        auto setShader(NodeId id, std::optional<ShaderBinding> shader,
                       std::source_location where = std::source_location::current()) -> void;
        auto setBlend(NodeId id, std::optional<BlendMode> blend,
                      std::source_location where = std::source_location::current()) -> void;
        auto setRenderOrder(NodeId group, RenderOrder order, std::source_location where = std::source_location::current()) -> void;
        auto setVisible(NodeId id, bool visible, std::source_location where = std::source_location::current()) -> void;
        auto moveBefore(NodeId id, std::optional<NodeId> before,
                        std::source_location where = std::source_location::current()) -> void;
        auto reparent(NodeId id, NodeId parent, std::source_location where = std::source_location::current()) -> void;
        auto remove(NodeId id, std::source_location where = std::source_location::current()) -> void;
    };
}

namespace fungl::detail
{
    template <typename T>
    inline constexpr bool UpdateValue = std::is_void_v<T> ||
        (std::is_object_v<T> && !std::is_array_v<T> && !std::same_as<T, std::in_place_t> && !std::same_as<T, std::unexpect_t>);

    template <typename E>
    inline constexpr bool UpdateValue<std::unexpected<E>> = false;

    template <typename T, typename E>
    inline constexpr bool UpdateValue<std::expected<T, E>> = std::same_as<E, Error>;

    template <typename F, typename... Args>
    concept UpdateCallback = std::invocable<F, Args...> && UpdateValue<std::remove_cv_t<std::invoke_result_t<F, Args...>>>;
}

namespace fungl
{
    template <typename Owner, typename F>
        requires std::same_as<Owner, scene::Scene> && detail::UpdateCallback<F, scene::Update&>
    [[nodiscard]] auto update(Owner& scene, F&& callback);
}
```

Check the owner type **before** testing the callback. With both modules
imported, this lets an `auto&` lambda call `nodes.setTransform` without
the compiler also instantiating its body with a `ui::Update&`. Keep
`invoke_result_t` out of the trailing return type for the same reason.
The constraint excludes reference results and `std::expected` with a
different error type. To return an error directly, give the lambda an
explicit `std::expected<T, fungl::Error>` return type.

Share the constraint, callback invocation and first-error handling in
core. An internal factory constructs both kinds of `Update` with private
constructors and the same error record for one call. Keep the overloads
with their optional modules so `fungl` can build alone and `fungl.scene`
can build without `fungl.ui`. The [UI overloads](ui-controls.md#update-overloads)
follow the same contract. For Windows DLLs, give `scene::Update` the
same `export extern "C++"` linkage as [`NodeId`](../src/scene/NodeId.ixx).

### Updating a scene and controls together

The [radar toolbar example](ui-controls.md#updating-a-scene-and-controls-together)
builds the artwork and attaches a Reset button to its scene group.
Later, the application can move that group and enable or disable Reset
with a single checked call. The button follows the group automatically.

```cpp
import std;
import fungl;
import fungl.scene;
import fungl.ui;

[[nodiscard]] auto SetRadarState(fungl::scene::Scene& scene, fungl::ui::Controls& controls,
                                 fungl::scene::NodeId radar, fungl::ui::ControlId reset,
                                 fungl::Transform2D pose, bool canReset) -> std::expected<void, fungl::Error>
{
    return fungl::update(scene, controls, [&](auto& nodes, auto& widgets)
    {
        nodes.setTransform(radar, pose);
        widgets.setEnabled(reset, canReset);
    });
}
```

`nodes` and `widgets` share one error record. An invalid pose skips
`widgets.setEnabled` and both `failed()` queries become true. A stale
button ID leaves a successful move in place. Check the result before
proceeding with [input and drawing](ui-controls.md#arrange-and-draw).
The scope never calls `route`, `sync` or `display` on its own.

Direct edits, nested updates and explicit `layout` calls return their
own results. Wait for the outermost update on the registry to finish
before calling `route`, `focus`, `activate`, `accessibility` or `sync`.
Calling one early returns `InvalidOperation` to that caller and leaves
the scope's error record unchanged.

The scene and registry can be independent. For example, a map in one
scene can move while a toolbar in another scene changes state. Each
operation validates IDs against its own owner. Passing a map node to
`widgets.add` for a toolbar backed by another scene fails at that call
with `InvalidNodeId`.

When they share a scene, choose the relationship that fits the content.

| Goal | Scoped call | Ownership and placement |
| --- | --- | --- |
| Put a control in an application group | `widgets.add(radar, ui::Panel{})` | The panel follows the group and inherits UI properties from the control root. |
| Put scene nodes inside a control | `nodes.add(widgets.contentNode(panel), terrain)` | The registry owns the [content group](ui-controls.md#content-nodes). Its descendants draw above the panel background and below ordinary child controls. Removing the panel removes the subtree. |
| Draw a child control in a separate overlay | `widgets.attach(menu, overlay)` | The menu keeps its UI parent. Its box uses the overlay's coordinates. Use `widgets.attach(menu, std::nullopt)` to restore ordinary placement. |

Use the [control-parent overload](ui-controls.md#attaching-to-a-scene)
of `add` for ordinary child controls. A content node belongs to the
registry's scene. Edit the application's descendants through that scene
and leave the group itself under UI control. The group adds no clip.
An application [viewport](#inherited-cameras-and-viewports) inside it
still resets inherited placement and camera.

Scene capture keeps the [usual rules](#callbacks-during-capture) for
independent edits and ID revalidation. During a UI painter or hit-test
callback, keep the participating scene and registry read-only. The
[UI callback restrictions](ui-controls.md#ownership-and-errors) also
apply to nested updates.

### Batched transforms

Use `setTransform` to move one node. When a parent and child both move in the
same frame, pass their new local transforms to `setTransforms` together.
For example, this moves a ship and places its turret relative to the ship.

```cpp
using fungl::scene::TransformEdit;
const std::array pose{
    TransformEdit{.id = ship, .local = {.tx = 120, .ty = 80}},
    TransformEdit{.id = turret, .local = {.tx = 12}},
};
return scene.setTransforms(pose);
```

The order of parent and child edits does not matter. If a node appears more
than once, its last edit wins. Every ID must belong to the scene and every local
transform must be finite, including superseded entries. The scene checks world
transforms only for the final pose. If any check fails, all nodes and the
retained list stay unchanged. An empty batch succeeds.

For independent branches, individual calls took less CPU time at every
size in the [sparse edit benchmark](multi-view-scene-benchmark.md#sparse-and-independent-branches).
Batching saved work when several moving ancestors shared the same leaves.
The benefit depends on the number of descendants and the size of the scene.

### Inherited cameras and viewports

In a 1280 × 720 logical window, suppose the root contains world objects followed
by two groups, `minimap` and `hud`. Configure them once, then draw with a moving
player camera. The minimap has its own camera and only clips its own children.
The HUD ignores the player camera and uses the outer viewport.

```cpp
auto ConfigureViews(fungl::scene::Scene& scene, fungl::scene::NodeId minimap,
                    fungl::scene::NodeId hud) -> std::expected<void, fungl::Error>
{
    const fungl::Viewport inset{.position = {944, 16}, .size = {320, 180}};

    if (auto result = scene.setViewport(minimap, inset); !result)
    {
        return result;
    }

    const fungl::Camera overview{.position = fungl::Point{640, 360}, .zoom = 0.25F};

    if (auto result = scene.setCamera(minimap, overview); !result)
    {
        return result;
    }

    return scene.setCamera(hud, fungl::Camera{});
}

auto Draw(fungl::Window& window, const fungl::scene::Scene& scene, fungl::Point player) -> void
{
    window.draw(scene, {.camera = fungl::Camera{.position = player}});
}
```

- A group, including the root, inherits the window stack, the optional draw
  argument and then each ancestor's overrides in order. A camera replaces the
  current camera while preserving placement. Leaving a group restores its
  parent's state. The window stack stays unchanged.
- `scene.setCamera(hud, std::nullopt)` resumes inheritance. `Camera{}` selects
  an identity view. `scene.setViewport(minimap, std::nullopt)` removes the
  viewport boundary and keeps any local camera. `Viewport{}` clips everything.
- A viewport starts at the parent viewport's origin plus its own position.
  It resets inherited placement and camera, then applies the group's local
  transform and camera. Ancestor clips and visibility still apply. Assigning
  the two fields in either order produces the same view.
- A [circular mask](../README.md#circular-viewport-masks) is relative to
  the viewport's unclipped origin. Child viewports intersect all inherited
  rectangles and circles. To remove only the local mask, pass the same
  viewport with `mask` set to `std::nullopt`.
- `NodeInfo::worldTransform` describes placement inside the nearest viewport.
  The view depends on the draw. `window.viewMapping()` describes the window
  stack and cannot select a group inside a submitted scene. For an interactive
  pane that needs pointer mapping, use a window scope and capture its mapping.

### Picking and bounds

Use the same view for a draw and a query. Save `window.viewMapping()`
inside the scope that draws the scene, or construct `ViewMapping{size}`
for a responsive root and `ViewMapping{size, logicalSize}` for a fixed
layout. Apply a draw's extra state with `view.nested(state)`. Pass the
current window size to the query so logical fitting and letterboxing
follow a resize. Rebuild the mapping if the layout or camera changes.

**With the [UI view](ui-controls.md#identity-and-layout)**,
pass the original pointer in window units. The UI root carries its
layout scale. A control attached to a scene group uses the group's
placement. The `ViewMapping::logicalSize()` query exposes the
stored optional logical size so `ui::View::fromWindow` can recognize
a fixed fit even when the logical and window extents coincide.

`scene.pick(pointer, size, view)` returns the first visible leaf in
reverse painter order whose local box contains the pointer. The result
is a [Pick](../src/scene/Pick.ixx) with the leaf's `id` and the point
`local` before node transforms. A miss returns `std::nullopt`. The query
uses the current scene, including edits since the last display. It keeps
logical sibling order even for optimized groups. Keep overlapping layers
in painter order when visual stacking matters.

The query follows inherited cameras and intersected viewport clips.
A pointer on a circle's rim counts if it also lies inside every other
clip. A clipped part of a symbol lets a pick reach a leaf behind it.
It uses [ViewMapping::toLocal](../src/ViewMapping.cpp) and the inverse
world transform before checking the half-open local box. A pointer on
the left or top edge counts. A pointer on the right or bottom edge does
not. Hidden subtrees are skipped. A singular placement skips the affected
leaf, but a nested viewport can still start a fresh coordinate system.

The default test includes gaps in a drawable and transparent pixels in
a sprite. It doesn't read GPU textures or evaluate shaders. For a more
specific shape, supply a predicate that accepts a node ID and a local
point. Return false to keep looking behind that candidate. For example,
the [editor](../example/sceneeditor/SceneEditor.cpp) centers a round
sticker at its local origin.

```cpp
auto PickLayer(const fungl::scene::Scene& scene, fungl::scene::NodeId sticker,
               fungl::Point pointer, fungl::Size size, const fungl::ViewMapping& view)
    -> std::optional<fungl::scene::Pick>
{
    constexpr float radius = 76;
    const auto accepts = [sticker](fungl::scene::NodeId id, fungl::Point local)
    {
        return id != sticker || fungl::LengthSquared(local) < radius * radius;
    };
    return scene.pick(pointer, size, view, accepts);
}
```

The [Instrument Panel](../example/instrumentpanel/Dashboard.cpp) uses a
predicate to accept buttons and the solid part of each portal frame. Labels,
instrument artwork and shadows let the query continue. This keeps an exposed
button clickable under a shadow while a frame covering the button blocks it.
Raising a portal group changes which control wins the next pick.

For the [UI controls](ui-controls.md#routing-one-event), install
the application's frame predicate once with `controls.setHitTest`.
The registry tests its own targets and applies the same occlusion
rules when checking keyboard focus and accessibility.

For repeated picks with a predicate, the scene can group leaves in a
spatial grid for each run of leaves sharing a view. A grid cell narrows
the search. The scene still tests the exact local boxes in reverse
painter order and gathers candidates before calling the predicate.
Repainting a leaf with the same local bounds can reuse the grid.
Changes to placement, bounds, visibility, order or the view invalidate
it. Small or frequently changing scenes use the ordinary traversal.

Use `scene.localBounds(leaf)` for the box enclosing the captured vertices
even if the leaf is hidden. A sprite's own origin and rotation are already
part of the capture. Use a node transform for rotation when the local box
should turn with the sprite. Passing a group to `localBounds` gives
`InvalidOperation`. Both bounds queries reject stale or foreign IDs with
`InvalidNodeId`.

`scene.bounds(id, size, view)` encloses the four projected corners of
each visible leaf's local box, clips each result to the view and combines
them for a group. This gives a conservative axis-aligned selection frame
in window units. It can include empty corners and parts covered by other
leaves. Empty geometry, hidden leaves, noninvertible transforms and boxes
fully outside the clip contribute an empty `Bounds`. For a box outside
the scene graph, use `view.toWindow(box, size, transform)` directly.

Queries walk the tree without recursion. The first bounds query for a
capture inspects its vertices and caches the local box, including an
empty result. Replacing the capture starts a new cache. Placement,
visibility and camera edits reuse the local box and apply the current
projection and clip. Queries never call the drawable again. The default pick stops
at the first match. With a predicate, the scene collects box hits first
and then calls application code in order, skipping IDs removed during
the query. Changes to geometry or stacking take effect on the next query.

### Inherited shaders

`scene.setShader(group, binding)` applies a [fragment shader](shaders.md)
to each compatible draw in the group. Leaves can override it individually.
Use `scene.setShader(leaf, fungl::ShaderBinding{})` to select the built-in
shader or `scene.setShader(leaf, std::nullopt)` to resume inheritance.
A viewport keeps its inherited shader. Changing a shader preserves sibling
order, captured geometry and vertex revisions. Unsupported input kinds
produce `IncompatibleShader` at `display()` in painter order.

### Inherited blend modes

`scene.setBlend(group, fungl::BlendMode::Additive)` applies a
[blend mode](../README.md#blend-modes) to each draw in the group. Leaves can
override it individually. Use `scene.setBlend(leaf, fungl::BlendMode::Alpha)`
to select alpha blending or `scene.setBlend(leaf, std::nullopt)` to resume
inheritance. A viewport keeps its inherited mode, and a shader override keeps
it too. Changing a mode preserves sibling order, captured geometry and vertex
revisions. A value outside `BlendMode` returns `InvalidBlendMode` and leaves
the node unchanged.

### Example: moving a ship

In [Meteor Courier](../example/meteorcourier/Ship.cpp), the ship has its own scene.
Its root moves and rotates the hull and flame together. The flame's local transform
places it at the tail, and adding the flame first lets the hull cover its base.
The [window](../example/meteorcourier/main.cpp) fits the 1280 × 720 logical
playfield and clips overflow. In the [view](../example/meteorcourier/View.cpp),
a scoped camera scrolls both copies of each star layer. The second copy has a
local translation of one playfield height upward. The ship and HUD draw after
all three camera scopes have ended.

In a larger scene, give the ship its own group under the world root. This example
assumes the exhaust and hull sprites are already positioned in ship coordinates.

```cpp
import std;
import fungl;
import fungl.scene;

struct World
{
    fungl::scene::Scene scene;
    fungl::scene::NodeId ship;
    fungl::scene::NodeId flame;
};

[[nodiscard]] auto makeWorld(const fungl::Sprite& exhaust, const fungl::Sprite& hull)
    -> std::expected<World, fungl::Error>
{
    World world;
    auto ship = world.scene.addGroup(world.scene.root());

    if (!ship)
    {
        return std::unexpected{std::move(ship.error())};
    }

    world.ship = *ship;
    auto flame = world.scene.add(world.ship, exhaust);

    if (!flame)
    {
        return std::unexpected{std::move(flame.error())};
    }

    world.flame = *flame;

    if (auto body = world.scene.add(world.ship, hull); !body)
    {
        return std::unexpected{std::move(body.error())};
    }

    return world;
}

[[nodiscard]] auto render(fungl::Window& window, World& world, fungl::Transform2D pose,
                          fungl::Camera camera, const fungl::RenderList& sky, const fungl::Text& score)
    -> std::expected<void, fungl::Error>
{
    if (auto moved = world.scene.setTransform(world.ship, pose); !moved)
    {
        return moved;
    }

    window.clear();
    window.draw(sky);
    window.draw(world.scene, {.camera = camera});
    window.draw(score);
    return window.display();
}
```

Call `makeWorld` once. When the flame animation changes frames, check the result of
`world.scene.update(world.flame, nextExhaust)`. Moving the ship never captures either
sprite again. The sky and score use the surrounding window state. To pan, change
`camera.position`, the world point at the center of the viewport. To draw a
second view, submit the same scene with another viewport and camera. Each draw
keeps the state it captured.

## Rules

### The draw-time view

- **Order.** Apply each leaf's world transform, then the accumulated object
  placement from `RenderState::transform`, then the camera. The viewport
  places and clips the result in the window's logical coordinates. By default
  these match window units. Setting `WindowOptions::logicalSize` fits and
  centers a fixed layout, including overlays drawn outside the camera scope.
- **Viewport.** A child viewport's position is relative to the parent viewport's
  origin. Its clip intersects the parent's clip. Entering the child resets both
  inherited object placement and the camera before applying any transform or
  camera supplied with that viewport. A scene group with a viewport keeps its
  local transform and starts a new chain of world transforms.
- **Camera.** Within a viewport, an omitted camera inherits the active camera.
  Use `Camera{}` to restore an identity view for a HUD. The camera centers on
  the unclipped viewport midpoint when its position is unset.
- **Retained draws.** Each pending layer captures the list revision, resolved
  transform and clip. A redraw replays those values with the current window
  mapping. The view stays outside the snapshot, layout, revision and upload
  decisions. Two draws of the same snapshot on one target
  [share a vertex buffer](retained-rendering.md#how-reuse-works) and can use
  different views. Use `setTransform(id, ...)` for an object that moves
  relative to the world.
- **Immediate draws.** A composite's `list.draw(child)` inherits the state captured
  for that composite. A nested `window.draw(...)` uses the current window stack
  plus its own optional argument. An override passed to the outer draw affects
  only that submission. Restore the enclosing view on return or throw.
  Clearing the current segment discards its contents and keeps the active
  callback scope. A retained draw still separates segments, even when its
  list is empty.
- **Observation.** `DrawList::triangles()` and copies must expose transformed positions
  exactly once. A callback's temporary transform pointer must never escape through a
  copy, move, queued frame or exceptional exit.
- **Validation.** A closed window ignores every overload, including source getters.
  Each draw validates the effective state before calling a drawable or getter.
  A scene group cannot repair an invalid submission. Group setters reject leaf
  IDs with `InvalidOperation` and validate local views immediately. Errors in
  composed views are reported in visible painter order at `display()`.
  Nonfinite transform or camera values and nonpositive camera zoom produce
  `ErrorCode::InvalidTransform`. Nonfinite viewport edges or mask parameters produce
  `ErrorCode::InvalidClip`. Finite shear, reflection and singular object
  matrices are valid. `display()` reports the first error in draw order.
  A rejected retained draw still seals the current segment if recording
  succeeds. Preserve the
  [existing display and recovery contract](retained-rendering.md#frame-composition).
- **WebGPU.** A frame can use up to 3,969 vertex uniform pushes with the current
  SDL WebGPU backend. Equal adjacent views share a push. Empty segments use none.
  A frame exceeding the budget returns `PresentationFailed` from `display()`
  before upload, preserving the last submitted frame.

### Scene transforms and visibility

`setTransform` replaces the node's local [affine transform](../src/Transform2D.ixx).
The root starts visible with identity transform. Its world transform and effective
visibility equal its local values. A group with a viewport uses its local matrix
as its world matrix. Otherwise apply the child's local matrix first, then the
parent's world matrix. Visibility always crosses viewport boundaries. With
linear part `A` and translation `t`,

```text
A_world = A_parent × A_local
t_world = A_parent × t_local + t_parent
effectivelyVisible = parent.effectivelyVisible && visible
```

For example, a parent that doubles both axes and translates by (10, 20) places a child
at local (3, 4) at world (16, 28). Recompute from local values on every edit.
Reflections, shear and zero scale are valid. Validate every coefficient of the input
and all resulting world matrices, including those of hidden descendants. Two finite
matrices can produce an out-of-range product.

**Use transforms for placement and cameras for the view.** Changing the root
transform each frame visits the whole tree. Changing an existing camera
updates the view without modifying descendant placement or vertex pages.
Magnifying either a group or a view scales captured outlines, circle facets and text
masks. Use `update` when the capture itself must change.

`setVisible` changes only the node's own flag. Hiding the ship leaves the flame's local
flag intact. If the flame is switched off while the ship is hidden, revealing the ship
shows only the hull.

### Painter order

Read sibling lists from first to last, descending into each group before advancing to
its next sibling. The list contains the resulting sequence of leaves, including hidden
leaves. Each subtree occupies one contiguous interval, possibly empty. By
default the GPU draws visible leaves in this order.

| Edit | Rule |
| --- | --- |
| `moveBefore(id, before)` | Move the whole subtree before a sibling. `std::nullopt` means last among the current siblings. Moving before itself or to its current position succeeds without a change. |
| `reparent(id, parent)` | Append the subtree to another group, including `root()`. Preserve local transforms and visibility. The world placement can change. The current parent is a no-op. |
| `add(parent, object)` | Insert after the parent's existing descendants, even if other groups already follow the parent. |

For example, suppose the root holds a ship group, an empty effects group and a label,
in that order. This sequence also works when the flame is hidden.

| Edit | Retained order |
| --- | --- |
| Initial ship with flame and hull | flame, hull, label |
| Add a spark to effects | flame, hull, spark, label |
| Move effects before the ship | spark, flame, hull, label |
| Reparent the flame to effects | spark, flame, hull, label |
| Remove effects | hull, label |

Reparenting in the fourth row changes what moves with the ship even though the paint
order stays the same.

To paint every health bar above every ship, put the bars in a later top-level group and
copy each ship's world position there. A child of the ship stays inside that ship's
interval. To put an immediate draw between two sets of leaves, submit two scenes or
lists with the same view. They have independent trees.

### Opt-in render ordering

For a group of stars that never overlap, allow fungl to group draws by
pipeline, texture and shader parameters. Set the policy once when building
the scene. Draw the scene as usual.

```cpp
if (auto result = scene.setRenderOrder(stars, fungl::scene::RenderOrder::Optimized); !result)
{
    return std::unexpected{std::move(result.error())};
}

window.draw(scene);
```

**You guarantee that changing the order of eligible leaves preserves the
image on every frame.** The renderer does no overlap test. Two opaque
objects can cover one another just as two translucent objects can blend
differently. Keep `RenderOrder::Painter` for order-dependent groups.

The policy applies only to direct leaf children of this group. Each subgroup
keeps its own policy and position. A subgroup, a change of view, a drawable
with several texture or geometry ranges, or a custom shader without
[`reorderable`](shaders.md) stops a run. The same rules apply at the root.
Pass `RenderOrder::Painter` to restore the default.

Only the GPU draw schedule can change. Traversal, error reporting, captured
geometry and previously submitted frames keep their original order. The
renderer can keep painter order when grouping saves no state changes.
Grouping disjoint vertex ranges can save binds while leaving the draw
count unchanged. If you control insertion order, storing compatible leaves
together can also reduce draws. See the [measurements](push-state-plan.md#group-ordering-measurements).

### Scene failures

An individual operation returning an error makes no change of its own.
A [scoped update](#scoped-updates) preserves earlier successful operations.

| Failure | Result |
| --- | --- |
| Default, stale or foreign node ID, including a parent or sibling target | `ErrorCode::InvalidNodeId` |
| Child of a leaf, view or render order on a leaf, invalid render order, geometry update of a group, non-sibling ordering target, cycle or forbidden root edit | `ErrorCode::InvalidOperation` |
| Nonfinite local or composed transform, nonfinite camera pose or nonpositive zoom | `ErrorCode::InvalidTransform` |
| Nonfinite viewport position, mask center or radius | `ErrorCode::InvalidClip` |
| Blend mode outside `BlendMode` | `ErrorCode::InvalidBlendMode` |
| Text preparation during add | Keep the leaf. `display()` reports the error if that capture is visible in the submitted frame. |
| Text preparation during update | Forward the original error immediately and keep the previous capture. |

### Callbacks during capture

**Check the same IDs before and after capture. Independent callback edits stand.**
Never hold a slot reference across a callback.

- Guard the newly appended render entry until the node is linked. Remove it if
  validation, slot allocation or ID issuance fails. Use the original parent's current
  placement. After a callback clears the scene, only the root survives. If the callback
  moves the tree away, even the old root is foreign to the receiver. Never silently
  redirect an addition to a replacement parent.
- For an update, copy the leaf's render ID before capture. The list rechecks that ID
  before replacing geometry. If the callback removed the leaf, report a stale node.
  Preserve changes the callback made to a surviving leaf's placement.
- Let drawable exceptions propagate after discarding the partial capture. Keep the list
  object alive across `clear` and scene moves so the running capture can finish.
  Allocation can throw as in core.

### Allocation failure in draws

| Where the allocation fails | Required outcome |
| --- | --- |
| Retained snapshot, scene view resolution or layer append, either overload | Propagate the exception. Preserve earlier submissions and the immediate segment. Retry on the same surviving window without clearing. A successful snapshot can remain cached after failed growth. |
| Nonfinite view, diagnostic allocation | Keep the original surface alive and preserve earlier errors. No user draw or getter runs. |
| Retained rejection after recording a diagnostic, layer append throws | Save the previous deferred error before recording. Restore it in the catch path and rethrow. Restore a clean slot or an earlier error as appropriate. |
| Immediate append | Geometry already appended can remain. Clear and re-record the frame after failure. Retrying just the object can blend a partial draw twice. |

A retained retry guarantee concerns a surviving frame. A replacement window must stay
independent. Whole-object rollback for immediate geometry would require a separate API
decision.

`display()` holds the original surface through validation, cleanup and presentation.
Copying the first deferred error can allocate. If an allocation handler replaces
the window, the failed submission belongs to the original surface and the
replacement keeps its pending frame.

## Implementation notes

### Core rendering and ownership

1. **Retained.** In [RenderTarget.cpp](../src/RenderTarget.cpp), copy `surface_` into a strong
   local owner before evaluating `list.snapshot()`. Use that owner for
   [frame append](../src/Frame.cpp) until it returns or throws. Capture the
   full inherited state before calling the source getter. Keep the view cache
   alive during resolution and give a nested draw its own scratch storage.
   If an allocation handler clears a plain list or adds the first scene override
   during cache creation, finish the draw from its snapshot. Only publish a new
   cache while the layout and view inputs still match.
2. **Immediate.** A homogeneous segment can carry one GPU transform. When a different
   view arrives or the triangles are observed, apply pending positions once on the CPU.
   Keep subsequent mixed geometry batched in order. Compare coefficients by value,
   including differently signed zeros. A byte comparison is only an optional shortcut
   for a known finite match.
3. **Borrowing.** Borrow the pending list only for exact synchronous `Rectangle`,
   `Triangle`, `Line`, `Circle` and `Ellipse` draws with a proven nonallocating path.
   Fall back to ownership for possible growth, derived or custom drawables, diagnostics
   and any unprotected callback scope. Recheck conservative triangle bounds when
   tessellation changes. The prototype uses 2/10 for plain/outlined unrounded
   rectangles, 1/7 for triangles, 2 for lines and up to three triangles per curved
   segment. Rounded rectangles require the conservative maximum or the owning path.
4. **GPU.** Extend the vertex uniform in [Triangle.slang](../src/Triangle.slang) and its
   producer in [TriangleRenderer.cpp](../src/TriangleRenderer.cpp) together. The
   prototype uses three four-float vectors for projection, linear terms and
   translation. Bind the first nonempty view and push again only when it changes. Skip
   empty segments, preserve texture runs and restore the surrounding view for overlays. Validate
   the uniform budget on WebGPU before assuming many views will fit.

### Scene storage and edits

Store the list directly in `Scene` and keep the tree in a private `Scene::State`. Each
occupied slot holds the node's local and derived state, an optional render ID and links
to its parent, first and last children and previous and next siblings. Use slot indices
for links so growing storage cannot break them. Pair the slot index with a nonzero
generation issued across scenes. Reuse vacant slots with a fresh generation. Exhaustion
must never wrap and revive an ID.

Transfer the root token on move and leave a moved-from scene with no issued token.
Allow `root()` to issue one on first use, including after a move. This keeps moves and
`clear()` nonthrowing. The getter omits `noexcept` so ID exhaustion can follow the
[core policy](../src/RenderSlots.cpp).

**Finish propagation during edits.** A successful command leaves the list ready for
submission. Deferring the work to `renderList()` would leave no way to report an
invalid transform through [`RenderTarget::draw`](../src/RenderTarget.ixx). Callers need no separate
commit step.

1. Validate all IDs and node kinds. For reparenting, walk up from the proposed parent
   and reject the move if the chain reaches the moving node.
2. For a transform, visibility or parent change, traverse the affected subtree parent
   first. Stage new world values in reusable scratch storage. Check for overflow before
   changing links, local values or any list entry. Use iterative traversal for deep
   trees, including during removal.
3. Commit the validated changes without calling user code. Forward only changed world
   transforms and effective visibility to `setTransform` and `setVisible`. Keep hidden
   leaves current. Always record a changed local value even when the parent masks its
   effect.
4. For insertions and moves, find the first leaf after the subtree in its new position,
   skipping empty groups. Use its render ID as the anchor, or `std::nullopt` at the
   end. Visit the subtree's leaves **in reverse order**. For each leaf, call
   `list.moveBefore(leaf, anchor)`, then set `anchor = leaf`. An already adjacent entry
   stays in place. Empty groups only need tree links.

A leaf transform takes constant scene work. A group transform visits its subtree, so
repeatedly moving a large parent can be expensive. Reparenting also checks the ancestor
chain, and finding an anchor can scan past empty branches. Structural changes and
effective visibility changes can still cause the [renderer](hybrid-retained-renderer.md)
to repack the entire list on the next draw. Scenes without view overrides
skip view resolution entirely.

`Scene::setTransforms` uses the same staging and commit steps. A reusable table
maps each node slot to its final [`TransformEdit`](../src/scene/TransformEdit.ixx).
The scene starts at changed nodes with no changed ancestor and walks their
descendants once. A child edit can prevent overflow from a parent edit in the
same batch. Until all checks and scratch allocations succeed, the scene and
retained list keep their previous values. The [multi-view benchmark](multi-view-scene-benchmark.md#batched-transforms)
measures this approach on nested groups.

Pass the original concrete `Drawable` straight to
[`RenderList::add` or `update`](../src/RenderList.ixx). This preserves compact captures
for eligible shapes, support for noncopyable objects, and ownership of textures and
text masks. The scene stores no pointers to source objects.

### Submission and packaging

`Scene` satisfies [`RenderListSource`](../src/RenderListSource.ixx) and exposes only a
const list reference. It has no `draw(DrawList&)` method. Each `window.draw(scene)` or
`window.draw(scene, state)` captures one revision at that point in the frame via the
ordinary list-source overload. Editing, moving or destroying the scene cannot affect a
queued draw. Multiple windows can capture different revisions. Use the same main-thread
and resource lifetime rules as
[retained rendering](retained-rendering.md#entry-semantics).

Drawing `scene.renderList()` directly preserves group views. The list caches
a description of visible groups and the first render ID at each change of
view. At submission it resolves the groups against the draw state and maps
those IDs to triangle offsets in the current layout. Adjacent ranges with
identical transforms, clips, shader bindings and blend modes merge. A texture run can cross a view boundary
and a view can span multiple texture runs. Both use one retained vertex stream.

The [renderer](../src/TriangleRenderer.cpp) fits the innermost circle to
the target in physical pixels. Built-in shaders test that circle in the
fragment stage. For additional circles, or all circles with a custom shader,
the renderer intersects each row with the circles and combines identical
rows into scissor rectangles. These rectangles never overlap, so a translucent
symbol blends once. Each rectangle adds a draw per material. Prefer a
single circular mask around the panel when possible.

The list caches two resolved schedules so two alternating views can reuse them.
Each queued layer owns its schedule. Editing a camera, changing a shader or blend mode, or
moving an existing viewport invalidates the resolved draws while preserving geometry. Adding or
removing a viewport can also change descendant placement and vertex pages.

Keep the public module partitions under `src/scene/` and re-export them from
[`Module.ixx`](../src/scene/Module.ixx). Register the
`fungl_scene` library in its own CMake file with `EXCLUDE_FROM_ALL`, alias it as
`fungl::scene` and link `fungl` publicly. An application linking only `fungl` needs no
scene build or import. The error codes and math helpers live in core. Draw-time
transforms are a separate core feature usable without the optional module.

Follow `BUILD_SHARED_LIBS` for both libraries. For Windows DLL builds, export scene
symbols and extend [runtime staging](../cmake/fungl_stage_runtime.cmake) for
executables that link the scene target. Include the target in analysis and coverage
builds.

## Data

Two separate campaigns produced these numbers. They end their timings at different
points, so their rows are not comparable with each other.

| | Scene and list edits | Draw-time transforms |
| --- | --- | --- |
| Question | What do tree edits and list edits cost on the public list today? | What does a per-draw transform save, and what do the safety fixes cost? |
| Code under test | Production `src` and a propagation-only tree | Isolated prototypes of `RenderState`. The camera table uses a production control. The later tables compare one prototype with an earlier one. |
| Target | One 1280 × 720 window with unthrottled presentation | 1280 × 720 offscreen |
| Timing ends | When `display()` returns. Nothing waits for the GPU. | After the GPU drains, amortized across a block |
| Statistic | Median of three runs | Median of matched differences between paired runs |

Both started from commit `69b9c98` and ran on Windows with MSVC x64 Release, static
libraries and a Radeon RX 9070 XT. The scene runs and the retained guard series
recorded a Ryzen 9 9950X3D. Every timed shape is a plain 5 × 5 rectangle.

### Scene and list edits

Milliseconds per frame, lower is better. Each value is the median of three runs. Within
a run, each value is the median of nine blocks of 32 frames after 16 warmup frames.
**Edit** covers the application's edit calls. **Frame** adds list submission, which
generates the snapshot, and `display()`. Both are wall time for the calls on the main
thread.

#### Edits on one list

| ms per frame | 10,000 rectangles | 100,000 rectangles |
| --- | ---: | ---: |
| Nothing changes | 0.21 | 0.38 |
| Move one entry | 0.22 | 0.37 |
| Hide or show one entry | 0.39 | 2.89 |
| Remove one, add one | 0.33 | 2.94 |
| Reorder one | 0.31 | 2.83 |
| Immediate drawing | 0.40 | 2.83 |
| Remove one, add one in a second list of 100 | 0.20 | 0.32 |

Adding, removing, reordering, or changing the visibility of one entry invalidates the
list's layout. The next draw regenerates and uploads every visible entry. For a group,
`setVisible` and `remove` are structural edits too. A frame with a structural edit
costs about one immediate frame, and no more. The cost stays with the list that
changed.

Moving 1% of the entries as one packed run cost 0.24 ms at 10,000 rectangles and
0.37 ms at 100,000. The rows for 1,000 rectangles were within noise of each other and
are omitted.

#### A camera through the tree

| 100,000 rectangles | ms per frame |
| --- | ---: |
| Retained, nothing changes | 0.38 |
| Immediate drawing | 2.83 |
| Retained, a root group moves every frame | 5.15 |
| The same world transforms written straight to a flat list | 3.63 |

Moving a group changes the world transform of every leaf under it. The list then
regenerates and uploads each of those leaves. The last row shows that most of the cost
is list work. The tree adds the rest. The immediate row comes from the list
measurement above. It uses the same number and size of rectangles in different
positions.

#### Transform propagation

**Eager** finishes propagation inside each edit. **Deferred** records the local value
and resolves every changed subtree once before drawing. **Flat** writes precomputed
world transforms straight to a `RenderList` with no tree. It shows the list work that
any hierarchy on this list must cause. World updates count node visits per frame.

| 100,000 leaves | World updates, eager | World updates, deferred | Edit, eager | Edit, deferred | Edit, flat | Frame, eager | Frame, deferred | Frame, flat |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 10,000 ships of 10 parts, every ship moves | 110,000 | 110,000 | 1.21 | 1.28 | 0.82 | 4.02 | 4.23 | 3.60 |
| Ships under a camera, only the camera moves | 110,001 | 110,001 | 1.85 | 1.69 | 0.84 | 5.15 | 4.68 | 3.63 |
| Ships under a camera, both move | 220,001 | 110,001 | 2.81 | 1.61 | 0.81 | 5.84 | 4.71 | 3.51 |
| 10,000 chains of 10 bones, every bone turns | 1,100,000 | 200,000 | 8.25 | 2.63 | 0.95 | 11.27 | 5.77 | 3.66 |
| 5,000 chains of 20 bones, every bone turns | 2,100,000 | 200,000 | 15.39 | 2.85 | 1.04 | 18.43 | 6.20 | 3.94 |

| 10,000 leaves | Edit, eager | Edit, deferred | Edit, flat | Frame, eager | Frame, deferred | Frame, flat |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1,000 ships of 10 parts, every ship moves | 0.12 | 0.12 | 0.07 | 0.34 | 0.34 | 0.31 |
| Ships under a camera, only the camera moves | 0.13 | 0.13 | 0.07 | 0.36 | 0.37 | 0.31 |
| Ships under a camera, both move | 0.24 | 0.12 | 0.06 | 0.45 | 0.35 | 0.30 |
| 1,000 chains of 10 bones, every bone turns | 0.82 | 0.19 | 0.06 | 1.04 | 0.42 | 0.30 |
| 500 chains of 20 bones, every bone turns | 1.52 | 0.19 | 0.07 | 1.76 | 0.42 | 0.32 |

A ship is a group of ten leaves. A chain nests each bone in the previous one, and every
bone holds one leaf. Each frame sets every listed group to one of two poses, so every
edit changes a world transform.

The two methods are equal when each leaf has one moving ancestor. Eager work grows with
the number of moving ancestors, because each edit visits its whole subtree again. At
10,000 leaves the 10-bone case costs 0.82 ms against 0.19 ms, which most applications
can afford.

#### Method and limits

- **Harness.** The program builds a copy of `src` whose only change selects an
  unthrottled present mode, so `display()` does not wait for the refresh. The run
  reported immediate presentation. Measured on December 22, 2026.
- **Prototype.** The propagation runs use a small tree written for this measurement. It
  stages a subtree, checks every world matrix and then commits. It has no ID
  validation, visibility, reordering or removal. Treat its edit times as a lower bound
  for the proposed `Scene`. Eager and deferred results were compared and matched
  exactly before timing.
- **Geometry.** Every shape uses the compact two-triangle capture. Sprites, text and
  outlined shapes take the general capture path and were not measured. List costs scale
  with visible triangles.
- **Noise.** Frame totals at 100,000 leaves varied by 15–30% between runs, mostly in
  `display()`. Edit times and the ratios between methods were stable. Differences under
  10% between two cells are not meaningful.

### Draw-time transforms

All tables below use SDL 3.5.3 and Direct3D 12. Completed times include the GPU drain
amortized across a block and exclude desktop presentation. Each percentage or delta is
a median of matched differences, so subtracting independent medians can give a
different answer. The controls differ across tables. Their percentages cannot be
combined into a production speedup.

#### Camera placement

The first shared GPU prototype against the production control, six pairs, 100,000
rectangles, milliseconds per completed frame. The control applies camera motion by
editing each ID. These runs used a flat list. The scene tree was absent. Each run warms
up 16 frames per case and measures seven blocks of 24 frames.

| Workload | Production control | Prototype | Paired change | Prototype faster |
| --- | ---: | ---: | ---: | ---: |
| Retained, no edits | 0.240 | 0.242 | −0.3% | 3/6 |
| Retained, pan | 3.838 | 0.242 | −93.7% | 6/6 |
| Retained, affine view | 3.850 | 0.219 | −94.2% | 6/6 |
| Retained, 64 alternating views | 3.822 | 0.204 | −94.7% | 6/6 |
| Retained, independent edits | 3.483 | 3.815 | +3.9% | 1/6 |
| Mixed pan and fixed overlay | 2.930 | 1.525 | −48.2% | 6/6 |
| Immediate, omitted state | 3.173 | 3.712 | +16.7% | 0/6 |
| Immediate, explicit identity | 3.337 | 3.591 | +13.3% | 1/6 |
| Immediate, pan | 3.476 | 3.859 | +13.5% | 0/6 |
| Immediate, affine view | 2.811 | 3.370 | +22.3% | 0/6 |
| Immediate, individual transforms | 2.885 | 3.496 | +25.2% | 1/6 |
| Immediate, one affine composite | 2.291 | 2.250 | +3.8% | 1/6 |

- **Retained camera motion.** Once resident, retained camera motion reduced vertex
  uploads from 19.2 MB per frame to zero. Moving every object independently still
  uploaded 19.2 MB. At 10,000 rectangles the pan improvement was 80.4%.
- **Mixed frame.** A quarter of the rectangles are immediate and pan, half are retained
  and pan, and the last quarter are immediate and fixed. Uploads fell from 19.2 to
  9.6 MB. At 10,000 rectangles the frame saved 37.0%.
- **Many views.** The 64-view row alternates two matrices over 64 independent list
  sources. It issued 64 uniform pushes.
- **Immediate drawing.** These rows describe the first prototype, before the work in
  the next section. Its omitted-state regression was concentrated in CPU recording,
  2.181 to 2.659 ms. Distinct immediate transforms could still batch 100,000 rectangles
  into one draw and one uniform push, with a full vertex upload.
- **CPU variant.** An exploratory series of four pairs transformed immediate triangles
  on the CPU as they were emitted. Immediate pan cost 21.7% more and affine 35.4% more
  than their baselines. One seed included a large stall and remains in the data.

#### Immediate recording and completed frames

Two intermediate experiments explain why the ordinary overload matters. For 100,000
rectangles, direct dispatch brought recording from 2.009 to 1.846 ms, within 0.7% of
production in that experiment. A separate comparison of borrowing for built-ins reduced
ordinary recording from 1.866 to 1.206 ms. That intermediate build still allowed an
explicit draw to lose its surface during growth. Treat it as historical evidence only.

The next 12 pairs compare two **safe immediate prototypes** at 100,000 rectangles. The
reference is `capacity/fixed`, the candidate `ownership/optimized`. Changes are
relative to that reference. Both predate the retained fixes.

| State | Recording with reused storage | Completed frame | Paired frame difference | Candidate faster, completed |
| --- | ---: | ---: | ---: | ---: |
| Omitted | −0.04% | +3.1% | +0.064 ms | 3/12 |
| Identity | −2.6% | −6.6% | −0.153 ms | 11/12 |
| Shared affine | −4.7% | +3.5% | +0.082 ms | 3/12 |
| Individual | −1.0% | −2.3% | −0.053 ms | 9/12 |

The candidate improved identity consistently. Omitted and shared affine completed
frames were slower in nine pairs each. Shared affine recording fell in all 12 pairs,
yet its draw phase inside the frame benchmark rose 6.7%. With fresh storage, all three
explicit cases improved by only 0.8–1.4% at the median, with runs in both directions.
The end-to-end effect of the final implementation against production remains open.

#### Retained ownership and rollback

Twelve matched groups compared the preceding prototype, the same code with only the
retained owner, and the full fix. A second recording run used 12 fresh seeds. Entries
are nanoseconds per cached draw in batches of 64.

| State | Previous | Guard only | Both fixes | Paired increase | Repeat increase |
| --- | ---: | ---: | ---: | ---: | ---: |
| Omitted | 29.33 | 36.86 | 36.95 | 7.81 | 7.80 |
| Identity | 29.80 | 37.57 | 37.60 | 7.81 | 7.90 |
| Affine | 29.91 | 37.51 | 37.58 | 7.74 | 7.78 |

- Batches of 4,096 showed a similar increase. The owner explains essentially all of the
  roughly 26% submission cost increase. Adding rollback moved valid cached medians by
  at most 0.13 ns. One list takes the guard once regardless of its entry count.
- With 64 distinct lists, clear and draw increased by 0.32–0.49 µs per frame. At
  100,000 rectangles completed frame changes ranged from −0.47% to +1.04% across the
  four 64-list cases. All 120,960 timed frames passed the work checks. Adjacent equal
  views took one uniform push, alternating views took 64.
- First snapshot creation for 10,000 rectangles varied from +2.0% to +4.8% initially
  and −3.5% to −0.6% on repetition. The sign reversal leaves its effect inconclusive.
- Forced valid snapshot and layer failures cost an extra 0.16–0.17 µs per exception. A
  rejected transform followed by failed growth took 1.923 µs previously, 1.955 µs with
  the guard and 4.247 µs with both fixes. The paired cost of rollback alone was
  2.28 µs, or 2.27 µs including clear. Ordinary rejection with spare capacity stayed
  around 82 ns.

#### Correctness checks reported by the prototypes

- **Retained lifetime.** A test rescue reference prevented destruction while detecting
  lost ownership in 120/120 valid close or replacement cases in the previous prototype.
  The fixed build needed zero rescues.
- **Retained recovery.** The prototype recovered from 400 snapshot faults and 65 layer
  faults per build across direct and source paths. Preserved error cases improved from
  4/5 to 5/5. All 32 offscreen recovery images matched manual geometry across the two
  builds.
- **Immediate.** The combined prototype passed 81 display-free tests and 8,666
  immediate checks, including 8,482 boundary cases with 5,858 forced growth failures.
  Of those failures, 5,722 left partial appends.
- **Not run.** Eight additional native-window checks from the initial prototype
  compiled but were never counted as passes.

#### Limits of the original prototype runs

- Timings cover rectangles only. Sprites, text, outlined shapes and overlays with
  textures were pixel-tested in places and never timed.
- One backend. Metal, Vulkan and WebGPU were not tested, including the per-frame
  uniform budget on WebGPU.
- No table compares the latest combined prototype with production. Each table has its
  own control.
- The scene tree was absent from every run in this campaign.

### Integrated implementation

The follow-up used four matched pairs per workload, Windows x64 MSVC Release
and Direct3D 12 on a Radeon RX 9070 XT. The 1280 × 720 offscreen measurements
include amortized GPU completion. At 100,000 objects the integrated core and
baseline `69b9c98` gave the following results.

| Workload | Baseline | Integrated | Median paired change |
| --- | ---: | ---: | ---: |
| Ordinary immediate rectangles | 3.127 ms | 2.285 ms | −25.5% |
| Explicit identity vs ordinary | 3.051 ms | 2.385 ms | −22.6% |
| Shared immediate affine | 2.930 ms | 2.506 ms | −14.3% |
| Retained pan | 3.923 ms | 0.378 ms | −89.7% |
| Panning sprites with a fixed bar and text | 4.943 ms | 1.863 ms | −56.7% |

All five rows improved in four of four pairs. The 15-workload comparison
checked 14,400 timed frames. Independent retained edits and static mixed
sprites varied across pairs. These are short comparisons on one configuration.

The separate scene comparison checked 7,680 frames at 10,000 and 100,000
leaves. At 100,000 leaves a changing view took 0.381 ms on a flat list and
0.380 ms on the scene, each with zero vertex uploads after warm-up. Moving
the root took 6.957 ms and uploaded 19.2 MB per frame. The camera belongs
on the submission even when all objects share one parent.

On both Direct3D 12 and Vulkan, 33 offscreen frames matched their respective
references exactly. Thirteen exercise the integrated scene against manually
ordered and placed flat geometry, including sprites, text, two views, two
windows and recovery. The WebGPU test exercises a scene with a translated view
and recovery after rejecting a frame with 3,970 alternating views.

The local reports are in `build/scene-implementation/compare/`, `cost/` and
`images/` under the same parent. The benchmark and image runs used static
libraries. The Windows shared build separately exercises the public API.

#### Constructing sibling groups

The following measurements use the integrated implementation in a Windows x64
MSVC Release build. Each run creates sibling groups under the root and adds one triangle
to each group, in sibling order. Times are medians of three runs and include both
group and leaf creation. They exclude window creation, drawing and destruction.

| Groups | Create all groups, then fill them | Fill each group as it is created |
| ---: | ---: | ---: |
| 2,500 | 7.6 ms | 1.1 ms |
| 5,000 | 22.9 ms | 2.7 ms |
| 10,000 | 89.8 ms | 5.4 ms |
| 20,000 | 340.0 ms | 9.3 ms |

After inserting a leaf, [the scene](../src/scene/Scene.cpp) searches for the
next leaf in painter order. If all later groups are still empty, the search
visits each of them. Filling N pre-created groups left to right visits
N × (N − 1) / 2 empty groups. Interleaving creation and insertion avoids these
scans and produces the same final order. This cost applies during construction.
Drawing an unchanged scene still uses the existing list. Further indexing is
deferred until an application needs it.

## Open questions

These questions came from the original prototype review.

1. **Comparison with production.** The `+16.7%` omitted-state row describes the
   first prototype. The [integrated measurements](#integrated-implementation)
   cover the current implementation and the original production baseline.
2. **Order of delivery.** The scene uses the retained overloads. Immediate
   borrowing is independent of `RenderState` and applies to ordinary draws too.
3. **A shared GPU transform for immediate segments.** In the safe prototypes, shared
   affine and individual transforms were level. The first uses the shared GPU transform
   and the second projects each object on the CPU. The shared transform needs pending
   state in the public `DrawList` that an observation or a different view must resolve.
   The implementation shares a view until it encounters such a boundary.
4. **Where triangle bounds live.** The implementation keeps each built-in shape's
   triangle bound in `Window`. A stale bound brings back the lifetime failure the
   guard fixes. The [capacity tests](../test/WindowAllocation.test.cpp) cover
   exact fit and one slot short for both state paths. The bounds could move to
   the shapes if their tessellation changes frequently.
5. **Sealing a segment for a rejected retained draw.** `display()` discards the whole
   frame once any error is recorded. If a rejected draw recorded the error and appended
   nothing, the rollback branch and its row in the failure table would not be needed.
   The implementation preserves the visible segment boundary and rolls back on failure.
6. **Behavior at the WebGPU uniform limit.** [Frame validation](../src/Frame.cpp)
   counts vertex and fragment uniform changes. If grouping would exceed the
   fragment budget, it tries painter order before rejecting the frame.
   Recheck the 1 MiB buffer, 32 KiB binding and 256-byte alignment on SDL
   backend changes.
7. **Two views of one list.** Submissions of the same snapshot now
   [share a vertex buffer](multi-view-scene-benchmark.md#shared-vertex-uploads)
   on each target. The [per-view culling experiment](multi-view-scene-benchmark.md#per-view-culling)
   keeps that shared upload and tests visibility separately for each camera.
8. **Pointer mapping.** Call `window.viewMapping()` while the scene's scope is
   active and check the result. The returned [`ViewMapping`](../src/ViewMapping.ixx)
   provides `toLocal(point, currentWindowSize)`, which accounts for the window fit,
   viewport, camera and scoped transforms. It excludes any state passed only
   to `draw`. To reach a leaf's coordinates from world space, apply the inverse
   of its `NodeInfo::worldTransform`. A singular matrix has no inverse.

## Implementation sequence and verification

Three groups of regression tests need private access or control of allocations.
They run through the ordinary CTest presets in native static builds.

- [Window allocation tests](../test/WindowAllocation.test.cpp) interrupt draw
  and display operations, grow the same stack inside a nested scope, check
  replacement windows and exercise 11 built-in shape variants at the capacity boundary.
- [Shader allocation tests](../test/ShaderAllocation.test.cpp) replace the shader
  during binding and check that the binding keeps the original program.
- [Scene allocation tests](../test/SceneAllocation.test.cpp) fail each observed
  allocation during a first insertion and a 100-leaf reparent, check the tree
  and list, then retry. They also interrupt view cache creation to attach a camera
  or clear a plain list. MSVC Debug builds skip the insertion case and the check
  that a camera edit reuses its storage, because checked containers allocate in
  `noexcept` constructors.
- [Scene rendering tests](../test/SceneRendering.test.cpp) compare offscreen
  pixels with a hand-placed flat list on the same backend. They check painter
  order, retained revisions, multiple views and redraw after a rejected frame.
  They also count binds before and after grouping, check that empty clips skip
  fragment updates and exercise the uniform budget fallback with a small test limit.

### Core

1. **Fix retained ownership first.** The existing one-argument retained overload
   already crosses both allocation sites. Reproduce the lifetime failure on it. Its
   guard and regression tests can land independently before adding public API. Test
   throwing and resumed allocations and check the replacement stays usable.
2. **Add the public state, retained storage and projection.** Test two views of one
   snapshot, edits between draws, empty lists, two windows, replay, ordering, invalid
   input and stale-error rollback.
3. **Implement immediate state and protect the fast path.** Port the boundary, nesting,
   lifetime, signed-zero and partial-append cases. Verify clean redraw after clear,
   exact capacity, one slot short, nested throws and independently rejected views. Run
   the native GPU suite during integration.
4. **Check the integrated build.** Compare production and candidate on matched frames
   including sprites, text, overlays and an additional backend. Record edits,
   recording, completed time, uploads, draws and uniform pushes. Check that view-only
   motion on a resident list causes no vertex uploads.

### Scene

Tree edits can be developed against today's list API. Drawing the same scene through
different views needs the core work. Keep the scene implementation independent of
renderer internals.

1. **Tree and identity.** Start with `test/Scene.test.cpp` and display-free `UNIT_TEST`
   cases on native and Node builds. Exercise ordered children, empty groups, deep
   trees, slot reuse, moves, invalid targets, cycles and subtree removal. Check root
   identity across reset and moves, forbidden root edits, and that list size always
   equals the leaf count.
2. **Propagation and capture.** Test the numeric example above, rotation with
   translation, hidden edits and overflow deep in a reparented subtree. Check that
   rejected edits leave every affected node unchanged. Count captures and exercise
   nested removal, growth, clear, moves, exceptions and failed text updates. Check that
   failed additions leave no orphan render entries.
3. **Submission.** Compare `GPU_TEST` output against a hand-built flat list with
   overlapping translucent leaves, sprites and text. Include the ordering table, two
   views of one revision, two revisions separated by an immediate draw, two windows,
   removal after submission and recovery from a hidden text error.
4. **Cost and isolation.** Build a core-only app and a scene consumer in static and
   shared configurations. Compare a scene with an equivalent flat list at 10,000 and
   100,000 leaves. Time edits, draw and display separately for a stationary scene,
   sparse leaf edits, moving groups, repeated edits to the same group, hiding and
   reordering.
5. **Scoped updates.** Compare direct and scoped additions,
   leaf changes and transforms. Check value, `void` and checked results,
   including `std::expected<void, Error>`. Fail a scoped edit, verify its
   code, file and line, and return a different error from the callback.
   The first error wins. Check `failed()`, skipped captures, invalid IDs,
   preserved earlier edits and an invalid atomic pose. Run direct calls
   and a nested update on the same scene after failure. Check their
   independent results and propagation via the callback's return. Exercise
   capture edits, a throwing drawable, cleanup and retry.
6. **Module boundaries.** Compile the ship example alone
   and again with `fungl.ui` imported on MSVC, GCC, Clang and Emscripten.
   Use generic lambdas with all three overloads. Check that reference
   results and foreign error types are rejected. Link a Windows DLL
   consumer. Exercise [combined updates](ui-controls.md#new-behavior-to-verify)
   in shared and separate scenes, including invalid foreign nodes,
   control removal with content and an overlay.

## Local experiment map

These files are in the ignored build tree and may disappear on a clean checkout. The
decisions and figures above are intended to stand on their own.

| Need | Local path |
| --- | --- |
| Scene and list edit benchmark, with its three result files | `build/scene-profile/` |
| Earlier scene module and linking probe. It uses the old implicit root and only implements the empty scene and list getter. | `build/scene-design/` |
| Draw-time transform experiments | `build/renderstate-profile/` |

The remaining paths are relative to `build/renderstate-profile/`.

| Need | Local path |
| --- | --- |
| Latest combined implementation to inspect | `retained/fixed/src/` |
| Exact retained guard and rollback changes | `retained-cost/results/guard-only.diff`, `retained-cost/results/rollback.diff` |
| Initial production comparison | `results/paired/summary.md`, `results/report.html` |
| Dispatch, borrowing and failure investigations | `fastpath/README.md`, `nostate/README.md`, `capacity/README.md` |
| Safe immediate comparison and tests | `ownership/results/timings.md`, `ownership/tests/README.md`, `ownership/recovery/README.md` |
| Combined prototype, immediate regression results | `retained/immediate/results/summary.json` |
| Native checks and retained correctness | `checks/RenderState.test.cpp`, `retained/README.md`, `retained/results/summary.json` |
| Guard timings, paired ranges and source checks | `retained-cost/README.md`, `retained-cost/results/timings.md`, `retained-cost/results/audit.log` |

From the repository root, inspect the combined prototype with
`git diff --no-index -- src build/renderstate-profile/retained/fixed/src`. Exit code 1
indicates differences. The `out/` trees add test accessors, instrumentation or
offscreen targets. The local timing and correctness READMEs describe reruns and
prerequisites. Rerunning benchmarks replaces local results. The clean source copy in
`retained/fixed/src/` adds
`RenderState.ixx` and changes `CMakeLists.txt`, `Module.ixx`, `Window.ixx`,
`Window.cpp`, `DrawList.ixx`, `Frame.cpp`, `Triangle.slang`, `TriangleRenderer.cpp`,
`Graphics.ixx`, `Ellipse.ixx` and `Rectangle.ixx`. The public list API and its snapshot
implementation are unchanged.
