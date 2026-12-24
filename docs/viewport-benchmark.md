# Composing a viewport and camera

This experiment compares two ways to submit the same fitted playfield.
Both prototypes use the same transform composition, clipping and GPU batching.
The control used the renderer at `156cd1d`. Both prototypes were built
separately from the public library.

The examples below use the original prototype APIs. The
[current plan](push-state-plan.md) draws on a
[later benchmark of mutable scopes](state-pipeline-benchmark.md).

**Original recommendation.** Start with composable values. A fitted viewport and a
camera need no changes to scene traversal or existing draw signatures. The
case for adding `pushState` is convenience when many existing drawing helpers
share a view. Two scopes around a scene cost about 22 ns extra to record
in this experiment, but creating a guard for every object costs about a
quarter of a millisecond per 16,384 objects.

## Calls under test

In both versions, `field` is a fitted viewport, `camera` is a translation
and `world` is a retained scene. The HUD moves with the playfield and stays
fixed when the camera moves. The overlay uses window coordinates.

**Explicit composition** lets the caller reuse a computed value.

```cpp
const auto view = field * camera;
window.draw(background, field);
window.draw(world, view);

for (const auto& bullet : bullets)
{
    window.draw(bullet, view);
}

window.draw(hud, field);
window.draw(overlay);
```

**Scoped state** lets helpers taking `Window&` inherit a view without a new
argument. The prototype saves the previous value in each guard. Its shared
pointer keeps the original window surface alive across a move or close.

```cpp
{
    const auto viewport = window.pushState(field);
    window.draw(background);

    {
        const auto pan = window.pushState(camera);
        window.draw(world);

        for (const auto& bullet : bullets)
        {
            window.draw(bullet);
        }
    }

    window.draw(hud);
}

window.draw(overlay);
```

There is a third usage of the scoped API. Push the field once, then call
`window.draw(layer, camera)` for each layer. This uses one guard for the
entire sequence. Each submission still captures its own effective state.

## Measurements

These tables use the second set of 12 runs, with the private helper taking
a reference to the captured state. Times are microseconds per frame. Positive
changes mean `pushState` took longer. Each change is the median of the
within-pair changes. This can differ in sign from comparing the two column
medians, especially on short GPU workloads.

### Recording the playfield

| CPU work | Compose (µs) | Push (µs) | Paired change (µs) | Push slower |
| --- | ---: | ---: | ---: | ---: |
| One retained scene, field and camera | 0.085 | 0.108 | +0.022 | 12/12 |
| Background, scene, bullets, HUD and overlay | 5.216 | 5.392 | +0.107 | 10/12 |
| 64 retained layers, separate camera per layer | 4.610 | 5.575 | +0.971 | 12/12 |
| Same 64 layers, one field scope and local draw states | 4.650 | 4.699 | +0.054 | 9/12 |

The scene contains 16,384 leaves under one group. The mixed frame adds a
256-rectangle retained background, 128 immediate bullets, 32 immediate HUD
rectangles and one unclipped overlay. Both versions submit four GPU draws
and upload 30,912 bytes for the immediate geometry. The resident scene alone
needs one GPU draw and zero vertex uploads. The 64 layers submit one resident
256-rectangle list 64 times, with 64 transforms and one scissor. Each
submission has its own GPU buffer after warmup. Using a
local draw state in the loop avoids 64 guard constructions and destructions.

### Completed frames

| Work | Compose (µs) | Push (µs) | Paired change | Push slower |
| --- | ---: | ---: | ---: | ---: |
| One retained scene | 145.2 | 142.5 | +1.5% | 7/12 |
| Mixed playfield | 110.7 | 109.8 | −6.6% | 4/12 |
| Immediate rectangles, one camera, transform only | 406.4 | 411.1 | +2.3% | 10/12 |
| Immediate rectangles, one camera, clipped | 605.2 | 622.1 | +2.5% | 8/12 |
| 64 groups of 256, clipped | 680.2 | 675.2 | +0.1% | 6/12 |
| 1,024 groups of 16, clipped | 683.4 | 688.7 | +1.0% | 8/12 |
| One camera per object, clipped | 724.7 | 980.6 | +36.8% | 12/12 |
| Same objects, one field scope and local draw states | 716.2 | 798.1 | +10.3% | 11/12 |

The grouped rows keep 16,384 immediate rectangles, one GPU draw and
3,145,728 vertex bytes per frame. Composition computes `field * pose` once per
group. The scoped version pushes the field once and a pose per group. Moving
from 64 camera guards to 16,384 changes the amount of CPU work even though the GPU
batch counts match. With a distinct pose per object the paired recording
penalty was 258 µs, about 16 ns per object, and the completed penalty was
266 µs. The completed times for the scene and mixed workloads varied in direction
between runs. Their recording times are the clearer comparison.

### Cost to existing callers

Neither candidate uses a guard in these cases. Times measure CPU recording.

| Existing call pattern | Current (µs) | Compose (µs) | Push enabled (µs) |
| --- | ---: | ---: | ---: |
| 16,384 plain rectangle draws | 201.58 | 207.53 | 214.52 |
| 16,384 rectangle draws with explicit pan | 255.73 | 265.46 | 272.61 |
| One retained scene with explicit pan | 0.069 | 0.081 | 0.081 |

The scoped build checks for an active state on every immediate draw. Its
plain recording time rose by a paired 6.7% versus the control, compared with
2.2% for explicit composition. Both prototypes also record clip ranges.
Clipped rectangles in these prototypes use the general submission path.
They bypass the existing shortcut for repeated built-in shapes. The extra
time in the clipped rows includes this implementation choice.

### Sensitivity to internal copies

The first 12-run comparison passed the captured `RenderState` by value to a
second, private helper. The public `draw` parameter was already a value.
For the second 12-run comparison the helper took a const reference instead,
while the scoped path still copied its active state before calling user code.
The public signatures were identical.

| Paired completed change for push vs compose | First pass | Second pass |
| --- | ---: | ---: |
| Explicit pan with no guard | +24.1% | +0.7% |
| One clipped group | −7.0% | +2.5% |
| 64 clipped groups | −6.6% | +0.1% |
| Guard per object | +34.4% | +36.8% |

The apparent advantage of push for large groups disappeared when we changed
the private helper. The cost of frequent guard changes was clear in both
passes. The results are specific to these implementations and this toolchain.

## Public API impact

| Question | Explicit composition | Scoped state |
| --- | --- | --- |
| What does transform composition alone require? | Nothing new. The existing `Transform2D` already multiplies. A `RenderState` operator makes the syntax shorter. | One `[[nodiscard]] Window::pushState(RenderState)` method and a `RenderScope` guard. Composition can be private. |
| What does fitting with clipping add? | `ClipRect`, a trailing optional `RenderState::clip`, `RenderState::fitViewport` and an operator that composes transforms and intersects clips. | Same implementation in this experiment. |
| Which callers change? | Helpers that need to share the view pass it explicitly. | Existing helpers using the window pick up the active state, including callbacks that draw on that window. |
| What must callers remember? | Pass the composed value to each affected draw. | Keep the guard alive and unwind guards inside out. Passing an already composed view inside a matching scope would apply the parent twice. |

All six existing `Window::draw` overloads remain available. Both builds
compiled and linked **all six examples unchanged**. Neither design requires
public changes to `Drawable`, `RenderList`, `RenderListSource` or `Scene`.
The scene still submits its list once. A group-specific clip within that
list would need separate work.

**Rebuild consumers.** On MSVC x64, `RenderState` grew from 24 to 44 bytes
and `DrawList` from 120 to 160 for both prototypes. The latter stores sparse
clip ranges. `Window` and `Scene` stayed at 16 bytes each. The guard occupies
64 bytes and uses an optional state on the private surface. Existing
`.transform` and positional aggregate initialization compile. External code
that decomposes a `RenderState` into one structured binding would need an edit.

## Method and checks

- Windows x64, MSVC 19.51.36257 Release, static libraries, Ryzen 9 9950X3D,
  Radeon RX 9070 XT, Direct3D 12, driver 32.0.32031.5009. The three builds
  render into an offscreen 1280 × 720 BGRA8 target without a refresh wait.
  A 1024 × 768 playfield scales by 0.9375 and clips to x in [160, 1120).
- Twelve runs per build. All six build orders occur twice. Each seed shuffles
  the cases, with identical order in both candidates. Each case warms up for
  12 frames and then runs seven blocks. The reported time is the median of
  the 12 run medians. Percentages are medians of within-seed changes, so they
  can differ from ratios of the displayed times.
- Recording includes clearing the pending frame, composing states, acquiring
  and releasing guards, and submitting draws. It excludes scene setup and
  the fit calculation, which is constant until resize. The CPU-only cases
  batch 384 to 25,000 recordings per block. Completed time includes recording,
  `display()`, uploads, submission and one GPU drain amortized over 12 to 48
  frames. It measures steady-state throughput.
- Both candidates produced identical pixels for both camera positions in all
  18 cases. The four common cases also matched the original renderer. A
  separate fixture checked 12 pixel samples and 12,608 nonblack pixels across
  a clipped scene, a throw inside a nested scope, an immediate shape, text
  and two clips on one texture. Across 12 paired fixture captures, maximum
  channel error, mean absolute error and RMS error were zero. Upload bytes,
  draw counts, uniform pushes and scissor changes matched in paired blocks.
- Separate builds without timing hooks passed 109 existing tests covering
  the unit suites, GPU render state and GPU scenes, plus all 10 allocation
  tests per candidate. These are targeted checks. Production validation of
  invalid clips, reentrant scopes, high-density scaling and other GPU
  backends remains outside the benchmark.

## Reproduction

The local experiment is in `build/viewport-profile`, outside the library
build. See its `README.md` for setup. Run these commands there in PowerShell
with the existing Windows Release packages installed.

```powershell
./build.ps1
./run.ps1 -Smoke
./run.ps1
./build.ps1 -Borrow
./run.ps1 -Smoke -Label borrow
./run.ps1 -Label borrow
./build.ps1 -Variant compose -Target compat -Borrow
./build.ps1 -Variant push -Target compat -Borrow
./verify.ps1
```

`results/paired` and `results/borrow` each contain a summary, per-block CSV,
device logs and executable hashes. `results/smoke` and `results/smoke-borrow`
contain the per-workload pixel captures. Both passes also matched each other
byte for byte for all 82 smoke captures, including control frames.
