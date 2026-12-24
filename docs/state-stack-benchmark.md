# Manual render state, RenderScope and explicit draws

**Use one `RenderScope` per shared viewport, camera or effect. Keep `window.draw(object, state)`
for isolated draws.** Manual `statePush()` and `statePop()` suit a traversal that already
manages balanced entry and exit. The measurements support keeping all three APIs.

The important choice is **how often state is resolved**. With one rotated camera shared by
16,384 rectangles, both stack APIs reduced completed frame time by 36–38% relative to passing
the full state on every draw. With a different camera for every rectangle, explicit draws
were fastest. Manual calls took 2.6% longer on D3D12 and 5.0% longer on Vulkan. A scope per
rectangle took about 29% longer on both. These differences held with identical GPU work.

A separate test using the same compiled draw loop found less than 0.2% difference in CPU
recording between manual and scoped code for one or 64 groups. The extra cost of the wrapper
was about 13–15 ns per pair in tests that repeatedly entered and left a scope.

## Choosing where to push

| Workload | Recommendation | Evidence |
| --- | --- | --- |
| One scene in two panes | One scope around each scene draw | Two GPU draws, no geometry reupload. Both guards together added about 27 ns of recording over manual calls. |
| Shared camera | Push outside the loop | Reapplying even the **same** camera per object increased scoped recording from about 0.45 ms to 1.08–1.09 ms for identical pixels. |
| A different camera on every draw | Pass the value directly | Explicit draws won even when all camera matrices were computed ahead of time. |
| Inherited scene state | Push at groups that introduce overrides | A 4 × 4 × 4 traversal used 21 pushes for 64 retained leaves. Scoped recording took 3.21 µs on both backends, versus 2.84–2.86 µs manual and 3.95–3.97 µs explicit. |
| Frequent shader changes | Share a binding across adjacent compatible objects when order allows | For 2,048 rectangles, scope took 96–99 µs per completed frame in 64 shader groups and 497–538 µs with a switch on each draw. |

The retained hierarchy uses one world state, four branch overrides and sixteen group
overrides. Leaves inherit the group state. A scene traversal can carry that resolved value
to each leaf without constructing a public guard per drawable. The test preserves submission
order throughout.

## What the comparison measures

All three paths use one Release executable and the same transform, scissor, shader and
pipeline binding code. The mode is chosen before recording starts. These are experimental
extensions to the [window API](../src/Window.ixx) from the [state stack plan](push-state-plan.md).
The earlier [mutable guard experiment](state-pipeline-benchmark.md) varied the binding cache
and used a different state representation.

| Path | Application code | When the camera and viewport are resolved |
| --- | --- | --- |
| Explicit | `window.draw(object, state)` | On each call, from the complete value passed by the caller |
| Manual | `window.statePush(state)`, draw, `window.statePop()` | Once per push |
| Scope | `const RenderScope scope{window, state}`, draw | Same push, automatic pop at scope exit |

The explicit path receives a prepared **input** value. A rotated camera still needs conversion
to a matrix. The matrix controls move that conversion outside the timer for all three paths.
Explicit draws still resolve the viewport, clip and transform on every call. The prototype
has no cache of the last explicit value. The stack paths read a resolved snapshot for each draw.

On this build, `RenderState` is 80 bytes, a resolved stack entry is 116 bytes and `RenderScope`
is 16 bytes. The wrapper holds a weak reference to the original surface and locks it on
destruction, so it can pop the correct stack even if the window moves. This cost depends on
the lifetime implementation. Manual calls and scopes share the same pop operation.

## Isolating the cost of RenderScope

In the main benchmark, each API has its own compiled workload. A single guard sometimes
appeared to save several microseconds over manual calls in a long loop. To check that result,
a second executable sent both stack paths through one non-inlined draw function. It alternated
which path ran first over 24 pairs of 24-frame blocks per case and verified both poses against
the explicit images. Positive values mean extra CPU recording time for the scope.

| Groups across 16,384 rectangles | D3D12 paired difference | Vulkan paired difference |
| --- | ---: | ---: |
| 1 shared camera | +0.53 µs (+0.12%) | +0.22 µs (+0.05%) |
| 64 camera groups | +0.82 µs (+0.17%) | +0.57 µs (+0.11%) |
| 16,384 camera changes | +242.43 µs (+28.43%) | +236.38 µs (+26.44%) |

The apparent speed advantage of a single scope disappeared. The per-object cost persisted in
all 24 pairs on both backends, about 14.4–14.8 ns extra per object. For one retained scene,
the main benchmark measured 19 ns extra on D3D12 and 14 ns on Vulkan.

### Stack growth and reuse

The empty-child case draws one scene after 2,048 empty child states. The explicit control
draws just the scene. Subtracting a matching scene-only recording gives about 7.4–7.5 ns per
manual pair and 20.7–20.8 ns per scoped pair. The paired scope premium was 13.3 ns on D3D12
and 13.2 ns on Vulkan. No child produced a GPU command.

A separate CPU test descended 64 levels with a shader override and popped back to the root.
Each fresh stack grew 12 times. Warm timings use the median of seven blocks of 256 descents.
The first descent includes cold code and allocator effects, so it cannot isolate allocation cost.

| CPU time for 64 pushes and pops | D3D12 manual | D3D12 scope | Vulkan manual | Vulkan scope |
| --- | ---: | ---: | ---: | ---: |
| First descent (µs) | 10.95 | 9.30 | 18.20 | 16.30 |
| Reused capacity (µs) | 0.682 | 1.519 | 0.677 | 1.523 |

## Frame timings

The following figures are microseconds per frame. Lower values are faster. The 16,384-object
cases use the same permuted grid of rectangles. The retained scene and the 64 layers cover
that same geometry. The plain control calls `window.draw(rect)` without state for every API.
The camera changes between frames even when all objects in one frame share it.

### CPU recording

| Workload | D3D12 explicit | Manual | Scope | Vulkan explicit | Manual | Scope |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| One retained scene | 0.124 | 0.123 | 0.147 | 0.097 | 0.096 | 0.111 |
| Same scene in two panes | 0.196 | 0.194 | 0.228 | 0.154 | 0.157 | 0.185 |
| Scene, nested effect and HUD | 0.272 | 0.257 | 0.309 | 0.234 | 0.216 | 0.259 |
| 64 retained layers | 3.936 | 2.674 | 2.665 | 3.929 | 2.663 | 2.667 |
| 64 layers, alternating shaders | 3.950 | 3.274 | 4.254 | 3.930 | 3.263 | 4.220 |
| 64 leaves, inherited effects | 3.973 | 2.863 | 3.206 | 3.951 | 2.839 | 3.208 |
| Scene and 2,048 empty children | 0.125 | 15.3 | 42.6 | 0.096 | 15.5 | 42.6 |
| 16,384 plain draws | 205.0 | 204.7 | 205.1 | 204.3 | 206.5 | 204.0 |
| Shared unrotated camera | 740.2 | 461.3 | 448.1 | 737.9 | 459.2 | 449.5 |
| Shared rotated camera | 805.6 | 461.4 | 447.4 | 791.9 | 458.9 | 449.2 |
| Shared prepared matrix | 756.7 | 459.8 | 447.1 | 750.8 | 459.8 | 449.2 |
| 64 camera groups | 843.5 | 502.8 | 505.6 | 842.4 | 504.0 | 505.4 |
| Same camera reapplied per draw | 794.5 | 824.2 | 1088.1 | 795.6 | 828.3 | 1080.9 |
| Changing camera per draw | 849.9 | 870.3 | 1129.6 | 846.7 | 876.4 | 1125.8 |
| Changing matrix per draw | 806.6 | 834.9 | 1091.5 | 801.8 | 840.2 | 1089.5 |
| 64 shader groups | 98.9 | 58.3 | 58.6 | 100.7 | 58.0 | 57.8 |
| Shader per draw | 108.0 | 85.0 | 114.4 | 107.8 | 85.2 | 113.9 |
| Intensity per draw | 107.5 | 85.0 | 114.4 | 108.4 | 85.6 | 114.5 |

### Completed frame

| Workload | D3D12 explicit | Manual | Scope | Vulkan explicit | Manual | Scope |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| One retained scene | 75.6 | 75.8 | 91.4 | 48.7 | 48.6 | 49.1 |
| Same scene in two panes | 96.0 | 99.3 | 100.4 | 66.0 | 66.4 | 66.4 |
| Scene, nested effect and HUD | 49.4 | 50.4 | 50.0 | 52.9 | 52.4 | 52.2 |
| 64 retained layers | 35.6 | 37.2 | 39.8 | 43.0 | 36.4 | 36.2 |
| 64 layers, alternating shaders | 37.1 | 36.9 | 37.3 | 49.9 | 48.8 | 49.3 |
| 64 leaves, inherited effects | 36.7 | 36.5 | 36.5 | 42.7 | 40.3 | 40.4 |
| Scene and 2,048 empty children | 90.6 | 71.1 | 53.3 | 49.4 | 48.8 | 63.3 |
| 16,384 plain draws | 331.2 | 330.6 | 331.9 | 342.6 | 347.0 | 339.3 |
| Shared unrotated camera | 867.6 | 588.0 | 575.2 | 881.1 | 600.0 | 584.8 |
| Shared rotated camera | 933.6 | 587.7 | 574.0 | 939.0 | 603.2 | 585.8 |
| Shared prepared matrix | 883.5 | 586.3 | 573.9 | 893.0 | 599.2 | 584.1 |
| 64 camera groups | 971.2 | 629.1 | 632.2 | 984.6 | 640.0 | 642.5 |
| Same camera reapplied per draw | 922.8 | 951.5 | 1216.4 | 936.8 | 972.2 | 1221.2 |
| Changing camera per draw | 979.5 | 998.5 | 1259.1 | 987.4 | 1024.2 | 1269.8 |
| Changing matrix per draw | 935.7 | 967.0 | 1220.4 | 940.1 | 979.2 | 1232.3 |
| 64 shader groups | 137.5 | 96.0 | 96.1 | 142.6 | 98.0 | 99.2 |
| Shader per draw | 492.4 | 474.0 | 497.4 | 529.9 | 511.0 | 538.1 |
| Intensity per draw | 218.5 | 212.8 | 223.4 | 230.1 | 208.3 | 235.8 |

Small retained workloads showed substantial variation on D3D12. For the same one-scene
manual path, individual run medians ranged from 58.8 to 157.8 µs on D3D12 and 47.9 to 52.4 µs
on Vulkan. That spread dwarfs the recording cost of a single guard. Use the recording tests
to estimate wrapper overhead. Completed frame time also includes driver stalls and overlap,
which can even make a frame with empty pushes appear faster than the scene-only control.

For the shared rotated camera, both stack variants beat explicit draws in all 12 paired runs
on each backend. Precomputing the matrix narrowed the gap but left the per-draw cost of
resolving the full value. With 64 groups of 256 objects, both stack variants still reduced
completed time by 34–36% relative to explicit draws.

## What reached the GPU

For a given workload, all three APIs had identical uploads, draw counts, pipeline binds,
uniform updates and scissor changes. Every timed frame used one render pass, created zero
pipelines and had no stack growth.

| Work per frame | GPU draws | Pipeline binds | Fragment uniform updates | Vertex upload |
| --- | ---: | ---: | ---: | ---: |
| Retained scene | 1 | 1 | 1 | 0 |
| Two panes, same retained scene | 2 | 2 | 1 | 0 |
| Scene, effect, restored draw and HUD | 4 | 4 | 1 | 192 B |
| 16,384 immediate rectangles, shared or varying camera | 1 | 1 | 1 | 3 MiB |
| 64 layers, constant or alternating shaders | 64 | 64 | 1 | 0 |
| Inherited effects over 64 leaves | 64 | 64 | 16 | 0 |
| 2,048 rectangles, 64 shader groups | 64 | 64 | 1 | 384 KiB |
| 2,048 rectangles, shader per draw | 2,048 | 2,048 | 1 | 384 KiB |
| 2,048 rectangles, intensity per draw | 2,048 | 1 | 2,048 | 384 KiB |

The renderer keeps pipeline binding information within each batch. Separate retained lists
therefore rebind even when their shaders agree. The split view reuses resident geometry
and sets two transforms and two scissors. For immediate geometry, the renderer can bake
different transforms into vertices and keep a single draw while clip and shader agree.
The CPU still has to resolve and apply those transforms.

Shader A multiplies RGB by a uniform intensity. B also swaps red and blue. The shader tests
use 2,048 rectangles. One case alternates every 32 rectangles and another alternates on
every rectangle. They assign colors differently. These are workload comparisons and
do not establish that reordering blended draws is safe. In the intensity test the pipeline
stays fixed. The stack variants inherit one camera and push only the shader override in
these tests. Explicit draws carry the complete camera and shader value.

## Method and limits

- Windows x64, Ryzen 9 9950X3D, Radeon RX 9070 XT, MSVC 19.51 Release, SDL 3005003.
  SDL reported D3D12 driver 32.0.32031.5009 and Vulkan driver 2.0.424. The prototype is
  based on fungl `156cd1d` with a fixed 1280 × 720 logical root and a BGRA8 offscreen target.
- For each backend, 12 matched sets of three processes covered all six API orders twice.
  A seed shuffled the 18 cases identically within each set. Each case warmed for 32 frames,
  then ran five blocks of 32–192 frames with two alternating poses. Table entries are
  medians of the 12 process medians. Differences and percentages use within-seed pairs.
- Recording measures `clear()` and application drawing. Submission measures `display()`,
  including command encoding and possible driver stalls. Completed time divides wall time
  through the final GPU idle wait by the frames in that block. It measures throughput with
  CPU and GPU overlap. There is no swapchain presentation, vsync or GPU timestamp query.
  Readback ran outside the timers.
- Each backend produced 37 nonblank images per API, one fixture and two frames for each
  workload. All 148 comparisons against explicit draws matched byte for byte. The two
  backends also agreed on every image. Separate pixel checks covered clipping, state
  restoration, mutation after push, mixed nesting, empty and root pops, early return,
  exceptions, a moved window and state across frames.
- The benchmark covers solid rectangles, two real compiled fragment shaders and one
  intensity uniform on one Windows machine. The scene hierarchy test is an application
  traversal over retained lists. Scene sorting, resize replay, texture changes, invalid
  inputs and a production shader API remain outside the experiment.
