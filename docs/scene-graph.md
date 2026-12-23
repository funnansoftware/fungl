# Scene graph and draw-time transforms

This page describes two additions to [retained rendering](retained-rendering.md)
and records the design measurements against baseline `69b9c98`.

- **`RenderState`** is a core addition. It gives each `Window::draw` call an optional
  view transform.
- **`fungl.scene`** is an optional module. It adds an ordered tree of groups and
  drawables over one `RenderList`.

Start with [`RenderState`](../src/RenderState.ixx), [`Window`](../src/Window.ixx)
and the [scene interface](../src/scene/Scene.ixx). Isolated prototypes and
benchmarks are in the ignored build tree, listed in the
[local experiment map](#local-experiment-map).

## Decisions

| Topic | Decision | Basis |
| --- | --- | --- |
| Camera | Pass a transform-only `RenderState` by value to each draw. A moving view leaves the scene root, the retained entries and the snapshot alone. | [Camera placement](#camera-placement): a retained pan fell from 3.838 to 0.242 ms and uploaded nothing. A [camera through the tree](#a-camera-through-the-tree) cost more than immediate drawing. |
| Scope of the state | Transform only. Custom shaders, materials, blend modes, a camera class and persistent window state stay outside the first API. | The experiments measured transforms only. |
| Ordinary drawing | Keep the one-argument overloads as separate functions so ordinary immediate drawing takes the direct path. Forward explicit immediate identity to that path. | [Immediate recording](#immediate-recording-and-completed-frames) |
| Retained safety | Hold a strong surface owner from before snapshot creation through layer append. Restore the previous deferred error when a rejected draw cannot append its layer. Stop tuning the cost until an application shows a frame-time problem. | [Retained ownership](#retained-ownership-and-rollback): about 7.8 ns per cached list submission. |
| Scene packaging | A separate optional module that uses only the public list interface. Scene types stay out of the core module, `Window`, `RenderList` and the GPU backends. | Design. The tree's own share was 0.4 to 1.0 ms of edit time per frame for 100,000 leaves when [one level of groups moves](#transform-propagation). |
| Root | Give the root a real ID. Use one explicit-parent signature for each creation operation. The root survives `clear()`, resets its placement and follows the tree on a move. `size()` excludes it. | Design |
| Node kinds | Groups and leaves are fixed kinds. Only groups have children. | Design. One ordering rule covers every case. |
| Edits | Edit by ID. Reparenting keeps local transforms. | Design. It needs no matrix inverse and stays defined under a zero scale. |
| Math | Add translation, scaling, clockwise rotation and parent-times-local composition to core. | Design. Every application would otherwise write the same helper. |
| Paint order | Keep one contiguous interval per subtree. Use a later group for overlays and separate submissions for frequently changing content. | [Edits on one list](#edits-on-one-list): one structural edit costs about one immediate frame. |
| Propagation | Resolve each edit eagerly. Defer a public batch API until an application needs it. | [Transform propagation](#transform-propagation): equal for one moving level, 15.39 against 2.85 ms for 20-deep chains. |
| Callbacks | Revalidate the same IDs after capture and preserve independent callback edits. This includes the root. | Design. It matches `RenderList`. |
| Errors | Add `InvalidNodeId` and `InvalidOperation` to core. Keep `InvalidRenderId` for public render IDs. | Design |
| Inspection | `NodeInfo` carries traversal links. Hashing of IDs and a combined reparent-and-reorder operation are deferred. | Design |
| First version | Hierarchy and retained drawing. A camera object, culling, hit testing, animation scheduling and event routing can wait. | Design |

See [open questions](#open-questions) for follow-up measurements and implementation choices.

## Recommended API

### RenderState in core

Export `RenderState` from `fungl:render_state` in `src/RenderState.ixx`, register it in
[CMake](../src/CMakeLists.txt) and re-export it through
[the core module](../src/Module.ixx). Use the existing
[affine value](../src/Transform2D.ixx). The declarations below are in `fungl`.

```cpp
struct RenderState
{
    Transform2D transform{};
};

// Public members of Window
auto draw(const Drawable auto& object) -> void;
auto draw(const Drawable auto& object, RenderState state) -> void;
auto draw(const RenderList& list) -> void;
auto draw(const RenderList& list, RenderState state) -> void;
auto draw(const RenderListSource auto& source) -> void;
auto draw(const RenderListSource auto& source, RenderState state) -> void;
```

Retained identity and omitted state have the same semantics, and both require a strong
surface owner. Keep the existing `draw(DrawList&) const` contract for drawables. Leave
`DrawList::draw`, `RenderList::add` and `update` unchanged.

```cpp
import std;
import fungl;

[[nodiscard]] auto render(fungl::Window& window, const fungl::Sprite& background,
                          const fungl::RenderList& world, const fungl::Text& score,
                          fungl::Transform2D view) -> std::expected<void, fungl::Error>
{
    const fungl::RenderState camera{.transform = view};
    window.clear();
    window.draw(background, camera);
    window.draw(world, camera);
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

Add these alongside [`Transform2D`](../src/Transform2D.ixx). Keep the aggregate
initializers. Positive angles rotate clockwise in the window's downward Y axis,
consistent with `Sprite`. The factories and product perform arithmetic only. Validate
results at the existing edit and draw boundaries.

```cpp
// Static members of Transform2D
[[nodiscard]] static constexpr auto translation(Point offset) noexcept -> Transform2D;
[[nodiscard]] static constexpr auto scaling(float x, float y) noexcept -> Transform2D;
[[nodiscard]] static auto rotation(float degrees) noexcept -> Transform2D;

// Free function in fungl
[[nodiscard]] constexpr auto operator*(const Transform2D& parent, const Transform2D& local) noexcept -> Transform2D;
```

For example, `Transform2D::translation(position) * Transform2D::rotation(bank)` rotates
a ship about its local origin and then places it in the world. These helpers serve flat
`RenderList` users too.

### Error codes in core

`InvalidNodeId` and `InvalidOperation` are additions at the end of
[`fungl::ErrorCode`](../src/Error.ixx). Keep them unconditional so all builds see the
same enum. Keep `InvalidRenderId` for operations on a public render ID. Scene callers
only see node IDs. Include the failed operation and reason in the message.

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

The module `fungl.scene` exports `Scene`, `NodeId` and `NodeInfo` in `fungl::scene`. A
scene is default constructible, move-only and usable without a window. Edits take IDs
so callers can keep a reference to a node across a scene move without storing the
address of its owner. These are the public operations on `Scene`.

```cpp
[[nodiscard]] auto root() const -> NodeId;
[[nodiscard]] auto addGroup(NodeId parent) -> std::expected<NodeId, Error>;
[[nodiscard]] auto add(NodeId parent, const Drawable auto& object) -> std::expected<NodeId, Error>;
[[nodiscard]] auto update(NodeId id, const Drawable auto& object) -> std::expected<void, Error>;

[[nodiscard]] auto setTransform(NodeId id, Transform2D local) -> std::expected<void, Error>;
[[nodiscard]] auto setVisible(NodeId id, bool visible) -> std::expected<void, Error>;
[[nodiscard]] auto moveBefore(NodeId id, std::optional<NodeId> before) -> std::expected<void, Error>;
[[nodiscard]] auto reparent(NodeId id, NodeId parent) -> std::expected<void, Error>;
[[nodiscard]] auto remove(NodeId id) -> std::expected<void, Error>;
auto clear() noexcept -> void;

[[nodiscard]] auto node(NodeId id) const -> std::expected<NodeInfo, Error>;
[[nodiscard]] auto children(NodeId parent) const -> std::expected<std::vector<NodeId>, Error>;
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
  `effectivelyVisible`. Only the root lacks a parent. Follow the links for traversal
  without allocating a vector. `children(id)` returns an independent ordered copy of
  the immediate children, empty for a leaf. `size` excludes the root.
- **Removal.** `remove` invalidates the whole subtree. Other IDs and their relative
  order survive. `clear()` removes every descendant and resets the root to visible
  with identity transform. Its ID survives the reset.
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

### Example: moving a ship

In [Meteor Courier](../example/meteorcourier/Ship.cpp), the ship has its own scene.
Its root moves and rotates the hull and flame together. The flame's local transform
places it at the tail, and adding the flame first lets the hull cover its base.
The [view](../example/meteorcourier/View.cpp) scales the scene to fit the window.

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
                          fungl::RenderState camera, const fungl::RenderList& sky, const fungl::Text& score)
    -> std::expected<void, fungl::Error>
{
    if (auto moved = world.scene.setTransform(world.ship, pose); !moved)
    {
        return moved;
    }

    window.clear();
    window.draw(sky);
    window.draw(world.scene, camera);
    window.draw(score);
    return window.display();
}
```

Call `makeWorld` once. When the flame animation changes frames, check the result of
`world.scene.update(world.flame, nextExhaust)`. Moving the ship never captures either
sprite again. The sky and score stay in window coordinates. To pan, change only
`camera.transform`. To draw a second view, submit the same scene with another state.
Each submission keeps its own transform.

## Rules

### The draw-time view

- **Order.** Apply object placement first, then the submission transform, then window
  projection. For a scene leaf this is `view × parentWorld × local × point`. The view
  maps `(x, y)` to `(xx*x + xy*y + tx, yx*x + yy*y + ty)`. Preserve colors, UVs,
  textures and painter order. Draws without a view use identity. Scaling magnifies
  captured outlines, facets and text masks.
- **Retained draws.** Capture both the current revision and a copy of the transform in
  the pending layer. Set both on layer reuse. Replay the recorded view on redraw. The
  view stays outside the snapshot, layout, revision and upload decisions. Two draws may
  share a CPU snapshot and use different views. Preserve
  [per-draw buffer reuse](retained-rendering.md#how-reuse-works). Use
  `setTransform(id, ...)` for an object that moves relative to the world.
- **Immediate draws.** A composite's `list.draw(child)` inherits its active view. A
  nested `window.draw(...)` starts its own view, including identity when omitted.
  Restore the enclosing view on return or throw. Clearing the current segment discards
  its contents and keeps the active callback scope. A retained draw still separates
  segments, even when its list is empty.
- **Observation.** `DrawList::triangles()` and copies must expose transformed positions
  exactly once. A callback's temporary transform pointer must never escape through a
  copy, move, queued frame or exceptional exit.
- **Validation.** A closed window ignores every overload, including source getters.
  Reject any nonfinite coefficient before calling a drawable or getter. Finite shear,
  reflection and singular matrices are valid. Defer `ErrorCode::InvalidTransform` to
  `display()` using the first error in draw order. A rejected retained draw still seals
  the current segment if recording succeeds. Preserve the
  [existing display and recovery contract](retained-rendering.md#frame-composition).
- **WebGPU.** A frame can use up to 3,969 vertex uniform pushes with the current
  SDL WebGPU backend. Equal adjacent views share a push. Empty segments use none.
  A frame exceeding the budget returns `PresentationFailed` from `display()`
  before upload, preserving the last submitted frame.

### Scene transforms and visibility

`setTransform` replaces the node's local [affine transform](../src/Transform2D.ixx).
The root starts visible with identity transform. Its world transform and effective
visibility equal its local values. For each child, apply its local matrix first, then
the parent's world matrix. With linear part `A` and translation `t`,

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

**Use the root for placement and a draw state for the view.** Changing the root each
frame visits the whole tree. A draw-time view leaves the tree and its snapshot alone.
Magnifying either a group or a view scales captured outlines, circle facets and text
masks. Use `update` when the capture itself must change.

`setVisible` changes only the node's own flag. Hiding the ship leaves the flame's local
flag intact. If the flame is switched off while the ship is hidden, revealing the ship
shows only the hull.

### Painter order

Read sibling lists from first to last, descending into each group before advancing to
its next sibling. The list contains the resulting sequence of leaves, including hidden
leaves. Each subtree occupies one contiguous interval, possibly empty.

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

### Scene failures

An edit returning an error makes no change of its own.

| Failure | Result |
| --- | --- |
| Default, stale or foreign node ID, including a parent or sibling target | `ErrorCode::InvalidNodeId` |
| Child of a leaf, update of a group, non-sibling ordering target, cycle or forbidden root edit | `ErrorCode::InvalidOperation` |
| Nonfinite local or composed transform | `ErrorCode::InvalidTransform` |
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
| Valid retained snapshot or layer append, either overload | Propagate the exception. Preserve earlier submissions and the immediate segment. Retry on the same surviving window without clearing. A successful snapshot can remain cached after failed growth. |
| Nonfinite view, diagnostic allocation | Keep the original surface alive and preserve earlier errors. No user draw or getter runs. |
| Retained rejection after recording a diagnostic, layer append throws | Save the previous deferred error before recording. Restore it in the catch path and rethrow. Restore a clean slot or an earlier error as appropriate. This branch requires invalid explicit state. |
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

1. **Retained.** In [Window.cpp](../src/Window.cpp), copy `surface_` into a strong
   local owner before evaluating `list.snapshot()`. Use that owner for
   [frame append](../src/Frame.cpp) until it returns or throws. Apply this to the
   existing overload and its new sibling. A new-handler can close or replace the window
   during either allocation.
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
   empty segments, preserve texture runs and restore identity for overlays. Validate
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
invalid transform through [`Window::draw`](../src/Window.ixx). Callers need no separate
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
to repack the entire list on the next draw. A clean scene contributes only a reference
lookup to submission.

Keep staging and validation together so a future batch can resolve overlapping subtrees
once. Any batch should return one fallible result and retain the old local values until
the whole batch succeeds.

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

Keep the public module partitions under `src/scene/` in `Scene.ixx`, `NodeId.ixx` and
`NodeInfo.ixx`, re-exported by that directory's `Module.ixx`. Register the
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
   counts view changes when a frame could exceed the budget. Recheck the 1 MiB
   buffer, 32 KiB binding and 256-byte alignment on SDL backend changes.
7. **Two views of one list.** Each draw of a list keeps its own GPU buffer, so a second
   view of one scene uploads and stores the geometry twice. That case is pixel-tested
   and not timed.
8. **Pointer mapping.** With the view outside the tree, an application needs an inverse
   and a point mapping on `Transform2D` to turn a pointer position into world
   coordinates.

## Implementation sequence and verification

Three groups of regression tests need private access or control of allocations.
They run through the ordinary CTest presets in native static builds.

- [Window allocation tests](../test/WindowAllocation.test.cpp) interrupt draw
  and display operations, check replacement windows and exercise 11 built-in
  shape variants at the capacity boundary.
- [Scene allocation tests](../test/SceneAllocation.test.cpp) fail each observed
  allocation during a first insertion and a 100-leaf reparent, check the tree
  and list, then retry. MSVC Debug builds skip the insertion case because checked
  containers allocate in `noexcept` constructors.
- [Scene rendering tests](../test/SceneRendering.test.cpp) compare offscreen
  pixels with a hand-placed flat list on the same backend. They check painter
  order, retained revisions, multiple views and redraw after a rejected frame.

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
