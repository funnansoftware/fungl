# Hybrid retained renderer

[RenderList](../src/RenderList.ixx) keeps the same [public contract](retained-rendering.md)
for every drawable. Its private storage depends on the geometry. Captures, snapshot
generation and GPU submission all run on the calling thread. The renderer has no scene
graph dependency.

## Capture local geometry once

| Input | Owned data | Snapshot generation |
| --- | --- | --- |
| Plain filled rectangle | Four corners and color | Emit two triangles across the same diagonal as immediate drawing. |
| Hard-edged filled circle | Center, closed contour and color | Emit a triangle fan from the saved edges. |
| Smooth circle or ellipse, any arc | Two triangles with shape parameters | Transform the quad and preserve the parameters. |
| [Vector stroke](../src/vector/Stroke.ixx) | Shared segment quads and one color per capture | Write two triangles per segment with the captured tint and transformed positions. |
| [Vector fill](../src/vector/Fill.ixx) | Shared boundary curves, one bounding quad and one color per capture | Transform the quad and keep its reference to the local curves. |
| Other drawables | Local triangles and material runs | Copy the triangles, transforming positions if needed. |

The private overloads in [RenderList.cpp](../src/RenderList.cpp) select compact capture
only for the exact built-in types. The corner and contour math is shared with
[Rectangle](../src/Rectangle.ixx) and [Ellipse](../src/Ellipse.ixx). Visible outlines,
rounded corners and subnormal circle radii use ordinary capture. For subnormal radii,
a skipped edge can connect coordinates with different signs of zero. Storing the original
triangles preserves both endpoints.

Plain circle captures reuse unit-circle directions by segment count. Each calling
thread builds a table on first use and shares it across its render lists. Every
capture applies the current center and radius, skips collapsed edges and closes
the contour with the exact starting point. Immediate drawing computes the same
directions directly. Transform edits reuse the captured contour.

Circles and ellipses that inherit their edge mode keep the hard mesh and
record enough information to replace it with a quad. The first smooth
draw builds and caches that alternative, including any surrounding geometry
from a composite drawable. Changing modes rebuilds the snapshot layout for
lists with these curves. Earlier queued draws keep their own snapshots.
When all views use smooth edges, set `edges` on the shape to capture only
the quad.

Direct captures of a vector stroke share its [prepared geometry](../src/PreparedPath.ixx)
even across lists. Each segment carries its endpoints, two opposite bounding
corners and the neighboring directions. The [shader](../src/Stroke.slang)
uses those directions to split a join between adjacent segments. Pixel
widths use the projected directions, so a stretched view can change which
corners exceed the miter limit. Both edge modes use the same geometry.

For [Bézier paths](../README.md#bezier-curves), [stroke preparation](../src/vector/Stroke.cpp)
converts quadratics to equivalent cubics and splits each curve into short
cubic spans using de Casteljau subdivision. Each span stores both control
offsets in the last vertex of the quad. Its local bounds include the
control points, stroke width and join extensions. A depth limit bounds
the work near cusps, where a remaining irregular span uses its chord.

[Dashed strokes](../README.md#dashed-strokes) measure distance along the
local centerline during preparation. For each cubic span, five-point
Gauss–Legendre integration estimates arc length. Up to four Newton steps
locate each cut, then de Casteljau subdivision preserves the painted
section as a cubic. Gaps separate capped ends. Painted spans that meet
at a corner or across a closed contour's seam share a join. Each view
reuses the resulting geometry and the same shader as a solid stroke.

The vertex shader transforms the controls and endpoint tangents for each
view. The fragment shader starts from a projection onto the chord and
refines the curve parameter with four Newton steps. The resulting normal
gives the distance and pixel gradient for the same coverage calculation
as a straight stroke. Neither camera zoom nor display scaling requires
recapturing the path.

[Fill preparation](../src/vector/Fill.cpp) splits curves at extrema in
both axes and normalizes them to the bounding quad. The [target](../src/PathBindings.cpp)
shares each path's fill edges and gradient stops across instances and
views. Metal, WebGPU and Vulkan bind one buffer per live path with these
records. Direct3D 12 [packs small paths into shared buffers](path-benchmark.md#why-rebuilding-fills-was-slow).
Gradient records follow any fill edges. Solid strokes need no storage buffer.

For [gradients](../README.md#gradients), the vertex shader recovers the
mapping from pixels to local path coordinates before adjusting the stroke
width. The [path shader](../src/Path.slang) projects the local point onto
the gradient axis or measures its distance from the center. A binary search
selects the surrounding stops. It interpolates premultiplied colors, converts
to straight alpha and applies the instance tint and edge coverage. Changing
the tint on a copy leaves the buffer intact.

The [fill shader](../src/PathFill.slang) counts signed ray crossings
in local coordinates. It tests the pixel center for hard edges and for
smooth pixels away from the boundary. Where the boundary can cross a
pixel, smooth mode evaluates the winding rule at 64 positions across
the physical pixel and blends once. The work grows with the projected
area of the quad and the number of edges. A single path with widely
separated contours can cover a large empty area between them.

A derived type or wrapper always receives an empty, private `DrawList`. It can draw
nested shapes, inspect the contiguous triangle view, clear it, edit the retained list
or throw. No capture target is installed on the immediate draw list. No user code
runs during snapshot generation or presentation.

An update validates the ID before capture, detaches reusable storage and looks up the
ID again after capture. No entry address or index survives a callback. A failed capture
leaves the previous geometry intact, and any independent edits made by the callback
stand. Successful updates preserve the current visibility, transform and painter
position. The list reuses the old triangle or contour allocation for a later capture.

## Dense storage and stable IDs

Live entries occupy a dense vector. [RenderSlots](../src/RenderSlots.cpp) maps a stable
slot to its current dense position. It also links occupied slots in painter order.
Removing an entry unlinks the slot and moves the last entry into the hole. Reordering
only changes links. Vacant slots form a free list.

The existing opaque 64-bit `RenderId` normally packs a slot number and a nonzero
process-wide token. Fresh slots can share a token. Removing a slot forces a new
token before reuse. Lookups check the full ID, so a stale ID cannot identify its
replacement or an entry in another list. If either packed field is exhausted, a
disjoint range of IDs uses an auxiliary table. Neither field wraps.

For a stable layout, each edited visible entry contributes its dense position to the
dirty list at most once. Changing a visible entry's triangle count or ordered texture
runs invalidates the layout. Structural edits discard the dirty positions before they
can become stale. Hidden edits stay local until the entry is shown.

## Prepare, generate and publish

1. **Prepare.** A clean submission returns the existing snapshot. A rebuild walks
   the painter links, assigns visible entries disjoint triangle intervals, merges
   adjacent texture runs and prepares pages. It reuses the previous pages unless a
   queued frame still shares them. An incremental edit copies the page table only if
   it is shared, advances the revision, detaches shared pages before writes and stamps
   each touched page. All allocation finishes before generation.
2. **Generate.** `State::generate` reads a span of dense positions and the prepared
   page table. It splits each interval at 128-triangle page boundaries and passes
   bounded destination spans to [RenderGeometry::write](../src/RenderGeometry.cpp).
   A split can occur between the two triangles of a quad or anywhere in a fan.
   Transforms always start from the captured local positions. Colors and UVs survive
   unchanged. Transform edits never tessellate the circle again.
3. **Publish.** After the writes complete, the list clears dirty flags and returns
   the snapshot to the [frame](../src/Frame.cpp). Queued revisions retain their
   original pages and resources. The [renderer](../src/TriangleRenderer.cpp) and
   [upload planner](../src/VertexBuffer.cpp) track revisions by window and match
   each GPU buffer to its layout.

The current implementation makes one serial generation call. A future scheduler
can divide the position span into independent subspans. Each entry has a unique
destination interval even when neighboring entries share a page. Workers would
only write their assigned triangles. Page allocation, revision changes, callback
execution, publication and GPU operations stay outside that work. All writers must
finish before publication. This separation does not permit concurrent public edits.

Consumers should rebuild against the updated module and library because the exported
`add` and `update` templates call different private helpers. The public signatures and
the layouts of `RenderList` and `RenderId` are unchanged. `DrawList` has since gained
private members that track a pending [draw-time view](scene-graph.md#the-draw-time-view),
so its layout differs from earlier versions.
