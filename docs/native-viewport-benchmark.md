# Native GPU viewport or a transform and scissor?

**Keep the transform and scissor implementation for now.**
On this Radeon RX 9070 XT, switching to a native
viewport did not consistently improve the fitted playfield or split screen.
The short Direct3D 12 split-screen test suggested a 10.2% saving. With
longer blocks the native version took 1.6% longer. The draw counts and
vertex uploads were identical in every paired block.

## What changed

All three paths use the same prototype API. See the
[current API](push-state-plan.md#one-scene-two-cameras) for scoped
views. The benchmark draws a retained scene twice, with a zoomed camera
in the right pane. The third argument places a fit within the window.

```cpp
constexpr fungl::Size pane{640, 720};
const auto left = fungl::RenderState::fitViewport(pane, pane);
const auto right = fungl::RenderState::fitViewport(pane, pane, {640, 0});
window.draw(scene, left * pan);
window.draw(scene, right * zoom * pan);
```

| Path | Vertex mapping | GPU state |
| --- | --- | --- |
| Transform | Apply fit × camera, then normalize to the whole target | Full viewport and a scissor at the fitted bounds |
| Native | Apply camera, then normalize to the logical playfield | `SDL_SetGPUViewport` at the fitted bounds. Use a scissor for an extra inner clip |
| Both | Same as native | Set both the native viewport and the effective scissor |

The shader, scene data, geometry, draw order and buffer reuse policy were
common to all three. In the native path, the destination rectangle and
logical size travel with each retained layer or immediate triangle range.
The renderer restores the full viewport before the window overlay. It tracks
projection size as well as camera changes when deciding to push uniforms.

This compares the **whole rendering paths**. The control still folds the fit
into the transform before recording, including when mixed immediate draws
bake positions into vertices on the CPU. The native path stores the fit
separately. Either representation is chosen once during setup.

## Completed frames under sustained load

These six cases used 128 warmup frames and seven blocks of 512 frames per
case, with six paired runs per backend. Times are microseconds per frame,
including a GPU drain at the end of each block. A positive change means the
candidate took longer. The last column counts runs where native beat the
transform control.

| Backend | Workload | Transform µs | Native µs | Both µs | Native Δ | Both Δ | Native faster |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| D3D12 | Fitted scene | 53.3 | 54.5 | 51.8 | -0.6% | -0.8% | 3/6 |
| D3D12 | Playfield, HUD and overlay | 54.4 | 54.7 | 55.0 | +0.5% | +0.7% | 2/6 |
| D3D12 | Same scene twice, at 1× and 2× | 60.2 | 60.3 | 61.4 | +1.6% | +0.3% | 2/6 |
| D3D12 | 64 retained layers alternating panes | 37.8 | 37.5 | 40.4 | -0.7% | +7.9% | 4/6 |
| D3D12 | 160 × 90 inset with heavy overflow | 36.1 | 36.7 | 38.3 | +0.2% | -0.6% | 3/6 |
| D3D12 | Pan only, retained control | 52.6 | 52.9 | 52.4 | +0.1% | -0.3% | 3/6 |
| Vulkan | Fitted scene | 50.7 | 51.3 | 50.5 | +1.3% | -0.1% | 3/6 |
| Vulkan | Playfield, HUD and overlay | 57.9 | 58.4 | 58.0 | +1.1% | +0.5% | 2/6 |
| Vulkan | Same scene twice, at 1× and 2× | 58.5 | 58.8 | 58.6 | +1.1% | +0.7% | 2/6 |
| Vulkan | 64 retained layers alternating panes | 47.9 | 46.8 | 49.5 | -3.2% | +4.5% | 4/6 |
| Vulkan | 160 × 90 inset with heavy overflow | 34.7 | 32.8 | 32.4 | -5.2% | -6.3% | 4/6 |
| Vulkan | Pan only, retained control | 51.2 | 52.9 | 51.5 | +3.9% | +0.6% | 2/6 |

For the ordinary playfield, HUD and two-pane cases the native changes were
within 1.6% on each backend. The unchanged pan control varied by 3.9% on
Vulkan. The small Vulkan inset is worth revisiting for an application with
heavy overflow. Native saved about 1.8 µs per frame there, with a smaller
time in four of six pairs. That saving persisted with the scissor enabled.
On D3D12, setting both states on the alternating 64-layer case cost an extra
2.9 µs per frame, with a higher time in all six pairs.

## Full sweep

The initial sweep used 12 paired runs, 12 warmup frames and seven blocks
of 24 to 64 frames per case. The µs columns give the transform control.
Percentages compare the two native modes with that control. The three
control workloads never set a viewport or scissor in any mode. Their
variation gives a sense of the noise in short blocks.

| Workload | D3D12 µs | Native | Native + scissor | Vulkan µs | Native | Native + scissor |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Fitted scene | 130.6 | -4.1% | -0.2% | 57.0 | -0.7% | -1.1% |
| Playfield, HUD and overlay | 151.4 | -0.1% | +2.6% | 64.7 | +0.5% | -1.5% |
| Same scene twice, at 1× and 2× | 161.0 | -10.2% | -4.5% | 63.6 | +0.6% | +1.8% |
| 64 retained layers alternating panes | 82.7 | +0.8% | -4.5% | 49.1 | -5.0% | +2.8% |
| 160 × 90 inset with heavy overflow | 105.7 | -7.6% | -11.8% | 34.9 | -6.0% | -3.9% |
| Pan only, retained control | 122.3 | +1.7% | +0.9% | 54.6 | +0.8% | +0.8% |
| Fractional fit | 123.0 | -5.4% | +1.0% | 53.7 | -1.6% | +1.6% |
| Additional inner clip | 113.7 | -7.8% | -4.1% | 39.3 | -4.9% | +2.2% |
| 16 tiles | 80.8 | +6.5% | +0.4% | 41.5 | +4.5% | -0.3% |
| 64 retained layers in one pane | 105.7 | -1.7% | +8.1% | 48.3 | -1.2% | -0.8% |
| Immediate, one camera | 676.8 | +0.2% | +2.4% | 594.6 | +2.0% | +1.8% |
| Immediate, 64 camera groups | 733.8 | +1.9% | +1.8% | 638.3 | +1.3% | +2.0% |
| Immediate, 1,024 camera groups | 723.8 | +1.3% | +0.2% | 646.2 | +1.2% | +2.7% |
| Immediate, 1,024 groups alternating panes | 844.5 | +1.0% | +7.3% | 714.0 | +2.1% | +4.5% |
| Plain immediate control | 414.3 | -1.5% | +0.9% | 350.5 | -0.1% | -0.1% |
| Pan only, immediate control | 480.7 | +0.4% | -1.6% | 407.3 | -1.5% | -0.1% |

The scene has 16,384 rectangles. The 64-layer cases submit one 256-object
list 64 times. The grid reuses a 1,024-object list across 16 tiles. The
overflow case draws a 4,096 × 4,096 rectangle and the whole scene through
a small inset. The mixed workload adds a 256-object background, 128 bullets,
32 HUD rectangles and one unclipped window overlay to the scene.

## What explains the costs

- **Two panes** took two GPU draws, two uniform pushes and zero vertex
  uploads after warmup. The transform version set two scissors. Native
  set two viewports. The third mode set both twice. The retained scene
  still used one cached buffer per submission slot.
- **A HUD and window overlay** took four draws and uploaded 30,912 bytes.
  The transform control pushed three uniforms. Native pushed four because
  the window overlay restored the full projection.
- **1,024 camera groups in one viewport** still shared one draw. Alternating
  between panes required 1,024 draws for all three paths. Both workloads
  uploaded 3,145,728 bytes. For alternating panes the native path added
  a paired 8.6 µs on D3D12 and 10.0 µs on Vulkan inside `display()`. Setting
  both states increased completed time by 7.3% and 4.5% respectively.
- **Recording a retained scene** took about 0.1 µs in the short sweep.
  The paired difference between native and transform was under 0.003 µs
  on each backend. In the mixed frame native recording added 0.22 µs on
  D3D12 and 0.05 µs on Vulkan.

## Pixel checks

The two camera positions of each of the 16 workloads matched byte for
byte across all three paths on each backend. So did a separate fixture
with 12 explicit pixel samples, text and two clips on one texture. The
checker verified untouched margins, full coverage of the inset, inner
and fractional clipping, and the visible window overlay. All matching
images had zero maximum channel error, mean absolute error and RMS error.

A separate, untimed lighthouse illustration had **one different pixel**
out of 921,600 in both native modes on both backends. At (1084, 640),
inside the zoomed pane, RGB changed from (182, 110, 126) to (153, 95, 115).
The maximum channel error was 29, mean absolute error 0.0000149 and RMS
error 0.01794 on the 0–255 BGRA scale. The two native images were identical.
The discrepancy is consistent with edge rounding from the two coordinate
mappings. Keeping the scissor did not remove it. The exact image check
flags this demo separately.

## Scope and reproduction

- Windows x64, Ryzen 9 9950X3D, Radeon RX 9070 XT, MSVC 19.51 Release.
  SDL reported Direct3D 12 driver 32.0.32031.5009 and Vulkan driver 2.0.424.
  Both used one 1280 × 720 BGRA8 offscreen target at 1× scale, no refresh
  wait and no multisampling.
- Each sweep used a single executable for all three modes. Every mode order
  occurred twice in the full sweep and once in the sustained sweep. A seed
  shuffled workload order identically within each triplet. Each run contributes
  the median of seven blocks. Changes are medians of within-seed differences
  or percentages. They can differ from the ratios of the displayed medians.
- Recording includes clearing and submitting draws. `display()` includes
  uploads, command recording, submission and any driver stalls. Completed
  time measures wall-clock throughput including recording and the amortized
  GPU wait. No hardware GPU timestamps were collected.
- The library is unchanged. Both candidates use the same 72-byte experimental
  `RenderState` on x64. The [earlier composable prototype](viewport-benchmark.md)
  used 44 bytes. These measurements do not isolate the cost of increasing
  its size. Callers can keep the same draw expressions, but in native mode
  reading `field.transform` alone loses the fit. A production design would
  need to preserve coordinate conversion and `DrawList::triangles()` semantics.
  Only one outer fit followed by camera and local transforms was tested.
  High-density displays, nested fits, WebGPU and other GPU families remain
  untested.
- See `build/native-viewport/README.md` in the local benchmark bundle for
  commands. Each backend's `results` directory has per-block CSV files,
  raw captures, masks, driver logs and reports for both candidates. Use
  `python -X utf8 -B tables.py` to regenerate these tables.
