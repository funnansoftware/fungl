# Retained rendering alongside immediate drawing

Use a `fungl::RenderList` to keep a flat, ordered collection of geometry across frames.
You can edit individual entries and submit the list between [immediate draws](../README.md#drawing-shapes).
Both modes use the same shapes, textures, text and custom drawables. The core library has
no dependency on a scene graph.

## A mixed frame

Construct `Level` once. Each frame moves the player without asking the circle to tessellate
again. The sky and score still use the existing immediate path. Their positions in the call
sequence put the sky behind the level and the score in front of it.
Pass a window or a [render texture](../README.md#render-targets) to `render`.

```cpp
import std;
import fungl;

struct Level
{
    fungl::RenderList items;
    fungl::RenderId floor = items.add(fungl::Rectangle{.position = {0, 400}, .size = {800, 40}, .color = {0, 0.5F, 0}});
    fungl::RenderId player = items.add(fungl::Circle{.radius = 12, .color = {1, 1, 0}});
};

[[nodiscard]] auto render(fungl::RenderTarget& target, Level& level, fungl::Point position,
                          const fungl::Sprite& sky, const fungl::Text& score) -> std::expected<void, fungl::Error>
{
    if (auto result = level.items.setTransform(level.player, {.tx = position.x, .ty = position.y}); !result)
    {
        return result;
    }

    target.clear();
    target.draw(sky);
    target.draw(level.items);
    target.draw(score);
    return target.display();
}
```

The application chooses which lists to draw each frame. Skipping a list omits it from the
frame and preserves its contents. Calling `target.clear()` discards pending submissions.
Calling `level.items.clear()` removes retained entries.

## Core API

Import `fungl` for [`RenderList`](../src/RenderList.ixx), [`RenderId`](../src/RenderId.ixx)
and [`Transform2D`](../src/Transform2D.ixx). Lists are move-only. Keep the ID returned by
`add` to address the entry. The other editing commands return `std::expected<void, fungl::Error>`.

### Entry semantics

| Operation | Contract |
| --- | --- |
| `add(object)` | Append one visible entry with an identity transform. Return a stable, copyable ID. A drawable emitting zero triangles still owns an entry. |
| `update(id, object)` | Replace all geometry and texture bindings for the entry. Preserve its ID, position in draw order, visibility and transform. The type and triangle count may change. |
| `remove(id)` | Invalidate the ID. Preserve the relative order and IDs of the other entries. |
| `moveBefore(id, before)` | Move an entry immediately before another entry. Use `std::nullopt` to move it to the end. Moving before itself succeeds without a change. |
| `setTransform(id, matrix)` | Replace the entry's placement before the draw-time view. Passing `{}` restores identity. |
| `setVisible(id, visible)` | Hide or reveal the entry in place. Edits to a hidden entry take effect when revealed. |
| `contains`, `size`, `empty` | Inspect membership, including hidden and zero-triangle entries. |
| `clear()` | Remove all entries and invalidate their IDs. The list can be reused. |

**Capture.** `add` and `update` capture the existing [`Drawable`](../src/Drawable.ixx) once,
as if drawing into an empty, private [`DrawList`](../src/DrawList.ixx). A composite drawable
can emit any number of shapes, sprites and text runs in one entry. The list owns the resulting
geometry and retains the texture and text-mask resources. It never keeps a reference to the
source object or calls it during presentation. A caller can pass a temporary or a noncopyable
drawable. Subsequent source changes require an explicit `update`.

Pass a [vector stroke](../README.md#reusable-stroked-paths) directly to
`add` or `update` to share its prepared segments across entries. Each
entry captures its own color and can move independently with `setTransform`.

**Placement.** For local coordinates `(x, y)`, the entry's position before the view is
`(xx*x + xy*y + tx, yx*x + yy*y + ty)`. Apply the matrix to the originally
captured positions each time. UVs and colors stay intact. Scaling affects the entire tessellated
shape, including local stroke widths. Strokes with `StrokeUnits::Pixels` keep their
physical width. To change tessellation quality or outline geometry, use `update`.
A scene graph can supply one composed world transform per entry, even for custom drawables
and textured quads.

**Identity and errors.** A default ID is invalid. IDs belong to a logical list and survive
reordering, storage growth and moves. Moving a list transfers its IDs and leaves the source
empty and reusable. Move assignment invalidates the destination's previous IDs. Recycling
storage must never make an old ID valid again.

- `contains` returns false for default, stale or foreign IDs. Commands validate all IDs first
  and return `ErrorCode::InvalidRenderId` on failure, including a bad ordering target.
  `setTransform` rejects nonfinite coefficients with `ErrorCode::InvalidTransform`.
- Failed edits leave the entry unchanged. The list checks the ID before and after invoking
  a custom drawable. If the drawable throws, the list discards that capture and propagates
  the exception. Independent edits made by user code stand.
- If text preparation fails during `add`, the returned ID identifies an entry carrying
  the error. A frame containing the visible entry reports it through `display()`.
  Update, hide or remove the entry to recover. A failed `update` returns the error
  immediately and keeps the previous capture. Editing a source string alone never
  changes a retained entry or a previously submitted revision.
- Construction and `add` require no GPU. Allocation can throw as in the existing
  drawing API. Use the main thread for submission, edits and
  release of texture-bearing lists, following the [texture lifetime rules](../README.md#images-textures-and-sprites).

## Frame composition

[`RenderTarget::draw`](../src/RenderTarget.ixx) accepts a `Drawable`, a `RenderList` or a
[`RenderListSource`](../src/RenderListSource.ixx). Each accepts an optional second
argument, a [`RenderState`](../src/RenderState.ixx) passed by value. Its transform
maps placed geometry to target coordinates. Omitting it gives identity.

```cpp
const fungl::RenderState view{.transform = fungl::Transform2D::translation({-64, 0})};
window.clear();
window.draw(sky, view);
window.draw(level.items, view);
window.draw(score);
return window.display();
```

The view belongs to that submission. Drawing the same revision twice with
different views preserves both. Panning leaves the list's revision unchanged.
Nonfinite coefficients reject the draw before a callback or getter runs.
`display()` reports `InvalidTransform` in submission order. See the
[view and recovery rules](scene-graph.md#the-draw-time-view) for nested draws,
triangle inspection and allocation failures.

1. **Drawing takes a snapshot.** `window.draw(items)` records the current list revision at that
   point in painter's order. Editing, moving, clearing or destroying the list afterwards cannot
   alter the pending frame. Drawing the list twice submits it twice.
2. **Order is observable.** If a red entry is drawn, changed to blue and drawn again after a
   translucent immediate shape, the frame contains red, the translucent shape, then blue.
   The renderer preserves this order across texture and buffer changes. To place an immediate draw between
   two retained groups, submit two lists.
3. **Immediate draws keep their current interface.** A retained submission ends the current
   immediate segment. This holds even for an empty or fully hidden list, which emits no GPU
   draw. A custom drawable sees only its segment through `DrawList::triangles()` and can clear
   only that segment with `DrawList::clear()`. Consecutive immediate draws share the same
   segment, and `triangles()` still returns one contiguous view. Built-in shapes drawn without
   a view append directly to the segment when it has room. A segment drawn with a view can keep
   its transform pending, in which case `triangles()` first projects the stored vertices in place.
4. **Presentation consumes the pending sequence.** A deferred error in any visible
   capture or immediate segment rejects the frame before upload. `display()` returns
   the first error in draw order and preserves the last successfully submitted frame.
   A [synchronous redraw](../README.md#rendering) reuses the last submitted frame unless the
   handler submits a new one. Pending work stays separate. A closed window ignores draws, including
   calls to a list source. GPU errors propagate through `display()` or, for synchronous redraws,
   `processEvents()`.

Submit a `RenderList` directly to a `RenderTarget`. Lists fall outside the `Drawable`
concept to keep retained references out of the contiguous triangle view and prevent
nested lists or cycles. Each target observes the revision it captured.

Snapshots share texture handles. A [full or partial texture update](../README.md#updating-a-texture)
changes the pixels a retained sprite draws without a list edit. If the sprite
uses a render texture, call `display()` on that texture before displaying the
receiving target. To keep a copy of the displayed pixels across later edits,
call [`RenderTexture::capture()`](../README.md#capturing-a-render-texture).
The returned image owns its pixels.

## Drawing a collection owned by another library

A layer, tile map or scene graph can own a list and expose it by const reference. For
example, this type works with `window.draw(layer)` and needs only the core library.

```cpp
struct Layer
{
    fungl::RenderList items;

    [[nodiscard]] auto renderList() const noexcept -> const fungl::RenderList&
    {
        return items;
    }
};

static_assert(fungl::RenderListSource<Layer>);
```

Complete fallible edits before submission. The window calls the getter once and immediately
captures the list. The source must keep the reference valid until `window.draw(layer)`
returns. The snapshot then owns everything required for presentation. Returning a list by
value fails the concept. A type that already satisfies `Drawable` keeps its immediate behavior.
Pass `layer.renderList()` explicitly to choose its retained path.

An external scene graph can map nodes to render IDs and compute hierarchy, inherited
visibility and world transforms itself. Apply the resulting values with `setVisible` and
`setTransform`, and change painter order with `moveBefore`. A group with no geometry needs
no render ID.

### Optional scene module

The [optional scene graph](scene-graph.md#the-optional-scene-module) builds
hierarchy on this interface. Link `fungl::scene` and import `fungl.scene` for
`fungl::scene::Scene`. Use `window.draw(scene, view)` to pan the whole scene.
Use `scene.setTransform(id, local)` to move an object relative to its parent.

## How reuse works

The [hybrid renderer](hybrid-retained-renderer.md) can store plain filled rectangles as
corners and hard-edged circles as tessellated contours. Smooth circles, smooth
ellipses and arcs use quads. Custom drawables still run once per capture with
a private draw list. All representations produce the same triangle format at
submission.

- The list keeps local geometry for each entry and combines repeated edits before the next
  draw. Transform changes always start from the captured local geometry, avoiding cumulative
  rounding errors.
- When the layout stays the same, the list updates its snapshot in place. If a queued frame
  still needs that snapshot, the list first copies the page table. Only pages that are both
  shared and about to change need a copy.
- Adding, removing, reordering or changing visibility invalidates the layout. Changing a
  triangle count, material run or inherited circle or ellipse edge mode can
  also cause a rebuild. The next draw repacks visible
  entries in painter order. It reuses the previous pages, except those that a queued frame
  still needs.
- Each target keeps a GPU buffer for each distinct snapshot it draws. Views of the same
  snapshot [share one vertex upload](multi-view-scene-benchmark.md#shared-vertex-uploads),
  even with other layers between them. Each view keeps its own draw state and painter
  position. Editing the geometry between draws creates a different snapshot, so both
  revisions can appear in the same frame. Different targets keep independent buffers.
- Across frames the renderer matches buffers by layout. Each page records its most recent
  change, so a target that skips several revisions can upload all the changes it missed.
  The renderer combines nearby changed pages or uploads the whole buffer for dense updates.
  Leaving a list out of a frame releases its cached layout.
- After a successful submission to a drawable target, the renderer keeps the layout and
  revision with the GPU buffer and releases its reference to the CPU snapshot. It can redraw
  from that buffer or retry a skipped or failed upload from a pending snapshot. Drawing the
  same revision again skips the vertex upload but still draws every visible triangle.
