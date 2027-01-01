# fungl development roadmap

**Current priority** — Verify [UI and layout](#2-ui-and-layout) on desktop
and in the browser. [Instrument Panel](../example/README.md#instrument-panel)
and [Pixel Painter](../example/README.md#pixel-painter) now use
[`fungl.ui`](ui-controls.md). Native and browser accessibility bridges
and screen reader walkthroughs are still pending.

**Hardware checks** — Move the paused panel between displays with different
pixel densities. Check the [restored layout](../example/README.md#reopen-a-saved-layout)
and [text at display scale](../README.md#text-at-display-scale). Try portal
dragging and [Scene Editor gestures](#controls-and-animation) on a physical
touchscreen. Check gamepad and audio behavior in [Meteor Courier](../example/README.md#meteor-courier)
and [IME candidate placement](#text-composition-and-caret-placement) across displays.

| Milestone | What remains | Example to use |
| --- | --- | --- |
| [1. Core completeness](#1-core-completeness) | Complete | Pixel Painter, Falling Sand and Meteor Courier |
| [2. UI and layout](#2-ui-and-layout) | Platform accessibility and input verification | Instrument Panel and Pixel Painter |
| [3. Game readiness](#3-game-readiness) | Rendering, hardware and browser checks | Instrument Panel, Push to Talk, Meteor Courier, Pixel Painter and Scene Editor |
| [4. Application readiness](#4-application-readiness) | Text editing, files, storage, window controls and lifecycle | Text Editor and Pixel Painter |
| [5. Ecosystem and release](#5-ecosystem-and-release) | Integration, packaging, API docs and platform validation | Standalone consumers |

**Application readiness** — The [Windows checks](#windows-application-checks)
covered the editors, file pickers, UTF-8 filenames and window placement
at 100% and 150% scaling. The [remaining checks](#4-application-readiness)
include IME candidate placement across pixel densities, display removal
and device suspension. The [game readiness PR](https://github.com/funnansoftware/fungl/pull/82)
tracks the desktop and browser accessibility checks separately.

These are proposed milestones. They can proceed independently. As work
lands, check off the item, link the merged PR and update the starting point.
The public modules are `fungl`, `fungl.assets`, `fungl.audio`, `fungl.scene`, `fungl.ui`
and `fungl.vector`. Other module names below are suggestions.

## Resume on another machine

Use a fresh checkout with Git, CMake 4.5, Ninja and a C++23 toolchain with
`import std` support. Read [AGENTS.md](../AGENTS.md) and the repository's
[coding conventions](../.agents/skills/fungl-style-guide/SKILL.md) before editing.

```sh
git clone https://github.com/funnansoftware/fungl.git
cd fungl
git submodule update --init vcpkg
```

For an existing checkout, switch to `main`, run `git pull --ff-only` and
update the submodules. Keep the pinned revisions. Configure a fresh build
directory on each machine. The [presets](../CMakePresets.json) enable tests
and the [manifest](../vcpkg.json) supplies the dependencies.

On Windows, use an x64 Visual Studio Developer PowerShell at the repository
root. Check `cmake --version` if Visual Studio's bundled CMake comes first
on your path.

```powershell
.\vcpkg\bootstrap-vcpkg.bat
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug-unit --output-on-failure
ctest --preset windows-debug-gpu --output-on-failure
```

The unit suite runs without a display. The GPU suite opens windows and
includes native event tests. Run the [examples](../example/README.md#build-and-run)
from the same build. For other hosts, follow the [Linux](../README.md#linux),
[Apple Silicon](../README.md#macos-on-apple-silicon),
[Android ARM64](../README.md#android-arm64) or
[WebAssembly](../README.md#webassembly) instructions. WebAssembly also needs
the pinned `emsdk` submodule.

## What already works

| Area | Current behavior and starting files |
| --- | --- |
| Windows | [`RenderWindow`](../src/RenderWindow.ixx), also called `Window`, supports multiple windows, [placement and size limits](../README.md#window-options), icons, visibility, fullscreen, display snapshots, logical sizing, presentation modes, scale and safe-area queries, state notifications and live redraws. |
| Events | [Polling, timed or indefinite waits and thread-safe wakeups](../README.md#waiting-for-events) share one pump. [`NativeEvent`](../src/NativeEvent.ixx) lets a library inspect otherwise unrecognized events inside a fallback callback. |
| Assets | [`AssetLoader`](../README.md#background-asset-loading) reads one file at a time. The optional [asset cache](../README.md#asset-caching-and-reload) shares images, textures and fonts and supports explicit reload. |
| Input | [`InputState`](../src/InputState.ixx) reports held, pressed and released controls, mouse position, motion and wheel deltas, active touches and per-frame contact snapshots. Applications can choose cursors, capture drags, label shortcuts and handle [file and text drops](../src/EventDrop.ixx). |
| Gamepads | Device IDs, [names and capabilities](../src/GamepadInfo.ixx), [timed rumble](../README.md#gamepad-rumble), connection and remapping events, button state, individual axes, active and changed axis lists, radial stick and linear trigger [dead zones](../src/GamepadDeadZones.ixx) with window defaults and per-device overrides. |
| Audio | Optional [sound effects](../README.md#sound-effects), [WAV streaming](../README.md#streaming-music), independent playback controls, offline stereo mixing and concurrent [microphone capture](../README.md#microphone-capture). |
| Text and clipboard | Committed UTF-8 [text events](../src/EventText.ixx), [IME composition](../src/EventTextEditing.ixx), caret placement, text input toggling, clipboard text, built-in bitmap text, loadable fonts, editable multiline [labels](../src/Text.ixx) and [layout queries](../README.md#text-layout-and-hit-testing). |
| Geometry | [Vector math](../README.md#vector-math) on [Point](../src/Point.ixx), [bounds and hit tests](../README.md#bounds-and-hit-tests) and [2D transforms](../src/Transform2D.ixx) with checked inversion. |
| Timing | [FixedStepClock](../src/FixedStepClock.ixx) turns elapsed time into a bounded step count and an interpolation fraction. [SpriteAnimation](../README.md#sprite-animation) plays timed sprite frames independently of presentation. |
| Drawing | [Window and texture targets](../README.md#render-targets), [render texture capture](../README.md#capturing-a-render-texture), shapes, outlines, [reusable stroked paths](../README.md#reusable-stroked-paths), custom geometry, images, PNG export, sprites, [full and partial texture updates](../README.md#updating-a-texture), sampling options, blend modes and [fragment shaders](shaders.md). |
| Scene composition | Immediate drawing, [retained lists](retained-rendering.md), scoped transforms, cameras, viewports, clipping, [pointer mapping](../src/ViewMapping.ixx) and the optional [`fungl.scene` module](../src/scene/Scene.ixx). |

### Contracts to preserve

- Keep SDL types out of fungl's public API. The shared [fallback](../README.md#handling-unrecognized-events)
  borrows the native event and its pointer payloads for the callback only.
  Copy data that must survive the callback. An owning `std::any` copy of
  the event would still leave its pointer payloads borrowed.
- Create and use windows on the main thread. Workers can publish results
  under their own synchronization and call `RenderWindow::wakeEventLoop()`.
  A wake carries no data. Wait on one window and poll the others to drain
  their routed events.
- Each window starts an input frame at its own poll or wait, even on timeout.
  State updates before the handler runs. A tap can be both pressed and
  released in one frame. Keep `touchesPressed()`, `touchesReleased()` and
  `touchesCanceled()` snapshots distinct, even when a finger ID is reused.
  Copy data needed past the next update.
- Gamepad axis events retain their original normalized values. Queries use
  filtered values. Changing thresholds recalculates held axes immediately.
  A device override replaces all four thresholds. Clearing it follows the
  current window defaults. Disconnect removes it. Focus loss and remapping
  clear live readings and preserve the override.

## 1. Core completeness

- [x] Event waiting, timeout, worker wakeup and backend-neutral event forwarding.
- [x] Per-window and standalone [input state queries](../README.md#querying-input-state),
  including same-frame transitions and configurable gamepad dead zones.
- [x] **[Vector math](https://github.com/funnansoftware/fungl/pull/31).** [Point](../src/Point.ixx) supports arithmetic, dot and
  cross products, length, distance, normalization, length limits and interpolation.
  Meteor Courier uses `ClampLength` for [steering](../example/meteorcourier/Controls.cpp)
  and `Distance` for [collision checks](../example/meteorcourier/Game.cpp).
  [Vector tests](../test/Point.test.cpp) cover zero and extreme lengths,
  diagonals and interpolation endpoints.
- [x] **[Bounds and hit tests](https://github.com/funnansoftware/fungl/pull/32).** [Bounds](../src/Bounds.ixx) supports point
  containment, enclosure and intersection. [Pixel Painter](../example/pixelpainter/Layout.cpp)
  uses `Rectangle::bounds()` with inclusive left and top edges and exclusive
  right and bottom edges. Tests cover [empty and touching boxes](../test/Bounds.test.cpp),
  [adjacent tiles](../test/Layout.test.cpp) and [camera-mapped pointers](../test/ViewMapping.test.cpp).
- [x] **[Simulation timing](https://github.com/funnansoftware/fungl/pull/33).** [FixedStepClock](../src/FixedStepClock.ixx)
  reports frame delta, bounded catch-up and interpolation. Pause and resume
  preserve partial steps. Frame pacing stays separate. [Falling Sand](../example/fallingsand/main.cpp)
  runs at 144 Hz and [Meteor Courier](../example/meteorcourier/Simulation.cpp)
  at 120 Hz. Simulated time tests cover [the clock](../test/FixedStepClock.test.cpp),
  [taps and held input](../test/Brush.test.cpp), [queued commands, pauses
  and collision feedback](../test/Simulation.test.cpp).

## 2. UI and layout

Share layout and interaction between examples through the optional `fungl.ui` module.
Use `fungl.scene` for retained drawing, transforms, clipping and
[picking](scene-graph.md#picking-and-bounds). Keep the flight simulation,
radar data and saved layout format in the example.

1. [x] **[Retain the panel in a scene](https://github.com/funnansoftware/fungl/pull/76).**
   The [dashboard](../example/instrumentpanel/Dashboard.cpp)
   groups each portal's frame, controls and clipped content. A [button](../test/PanelButton.test.cpp)
   keeps its node when its label, size or position changes. [Input tests](../test/InstrumentPanel.test.cpp)
   check which overlapping control receives a click after a focus change,
   even before the next draw. [Rendering tests](../test/InstrumentPanelRendering.test.cpp)
   compare frames after reset and [layout restore](../example/README.md#reopen-a-saved-layout).
2. [x] **[Measure and arrange](https://github.com/funnansoftware/fungl/pull/77).**
   The example's [linear layout](../example/instrumentpanel/LinearLayout.cpp)
   measures minimum, preferred and maximum sizes and arranges children with
   padding, spacing and alignment. The [panel](../example/instrumentpanel/PanelLayout.cpp)
   uses nested rows for the header, a row for radar ranges and a row or
   column for the two dock slots. Headless tests cover [limited space](../test/LinearLayout.test.cpp)
   and [picking after a resize](../test/PanelLayout.test.cpp).
   [Rendering tests](../test/InstrumentPanelRendering.test.cpp) compare the
   resized scene with a fresh scene at each size.
3. [x] **[Route input](https://github.com/funnansoftware/fungl/pull/78).**
   The [dashboard](../example/instrumentpanel/Dashboard.cpp)
   maps scene picks to [controls](../example/instrumentpanel/PanelControl.h).
   Hover, pressed state and keyboard focus are independent of portal order.
   The [input handler](../example/instrumentpanel/PanelInput.cpp) keeps each
   press with its initiating mouse, finger or key until release or cancellation.
   Tests cover [overlap and focus loss](../test/PanelInput.test.cpp),
   [clipped scene picks](../test/Scene.test.cpp) and
   [focus and press feedback](../test/InstrumentPanelRendering.test.cpp).
4. [ ] **Verify shared controls.** The [public API](ui-controls.md#public-api)
   supports [scoped scene and UI updates](scene-graph.md#scoped-updates),
   layout, styling, input routing and accessibility snapshots.
   [Instrument Panel](../example/instrumentpanel/Dashboard.cpp) and
   [Pixel Painter](../example/pixelpainter/Toolbar.cpp) use these controls.
   Finish the [prototype checks](ui-controls.md#prototype-checks), including
   API review, native and browser focus transfer, accessibility adapters
   and a screen reader walkthrough.

Add scrolling, text fields, menus and dialogs as examples need them.
Use the [existing rendering and input checks](#instrument-rendering-and-layout)
to catch changes in the panel's appearance or behavior.

## 3. Game readiness

### Instrument rendering and layout

Each **portal** in the Instrument Panel has its own view, input mapping and
instrument. The radar and flight display already exercise the rendering
features needed for [UI and layout](#2-ui-and-layout).

1. [x] **Compare anti-aliasing techniques.** [Benchmark](instrument-antialiasing.md)
   the current renderer, 4× hardware multisampling, coverage fringes, analytic
   shader coverage and 2×2 supersampling on Direct3D 12, Vulkan, Metal and
   WebGPU. Measure completed frame time, edge error and error in the change
   between frames at 1080p, 1440p and 4K. Keep image readback outside the timing loop.
2. [x] **Smooth instrument primitives.**
   - [x] Implement [analytic lines](../README.md#line-edges-widths-and-caps)
     with inherited edge settings, local and physical pixel widths, and flat,
     square and round caps. [Test](../test/LineRendering.test.cpp) zoom,
     clipping and translucent overlaps. [Measure moving lines](instrument-antialiasing.md#smooth-lines)
     on Direct3D 12, Vulkan, Metal and WebGPU.
   - [x] Extend coverage to [circles, ellipses and arcs](../README.md#smooth-circles-ellipses-and-arcs).
     [Test](../test/CurveRendering.test.cpp) fractional positions, slow
     rotations, thin strokes and translucent overlaps on Direct3D 12 and Vulkan.
   - [x] Compare the [panel and smooth lines](instrument-antialiasing.md) on
     [Metal and WebGPU](https://github.com/funnansoftware/fungl/pull/62)
     with the Direct3D 12 and Vulkan results.
   - [x] Keep `EdgeMode::Hard` as the default on all four backends. Use
     `EdgeMode::Smooth` for [instrument panels](instrument-antialiasing.md).
3. [x] **Vector paths.**
   - [x] Add [reusable stroked paths](../README.md#reusable-stroked-paths)
     in the optional `fungl.vector` module. Share symbol geometry across tracks.
     [Test](../test/StrokeRendering.test.cpp) caps, joins, translucent seams,
     smooth edges and pixel widths under zoom on Direct3D 12 and Vulkan.
   - [x] Add [quadratic and cubic Bézier curves](../README.md#bezier-curves).
     [Check](../test/StrokeRendering.test.cpp) the centerline and coverage of
     one-pixel strokes at 1×, 8×, 32× and 128× zoom on Direct3D 12 and Vulkan.
   - [x] Add [solid path fills](../README.md#path-fills) with nonzero and
     even-odd winding. [Test](../test/FillRendering.test.cpp) holes,
     translucent overlaps, self-intersections and smooth Bézier edges at
     1×, 4× and 16× zoom on Direct3D 12, Vulkan, Metal and WebGPU.
   - [x] Add [dashed strokes](../README.md#dashed-strokes) with signed
     offsets. [Test](../test/StrokeRendering.test.cpp) cap placement on
     Bézier curves, closed joins and zoom on Direct3D 12 and Vulkan.
   - [x] Add [linear and radial gradients](../README.md#gradients) to fills
     and strokes. [Test](../test/GradientRendering.test.cpp) color stops,
     transparency, transformed dashes and retained edits on Direct3D 12,
     Vulkan, Metal and WebGPU.
   - [x] [Measure path updates](path-benchmark.md) for retained, prebuilt
     and rebuilt geometry. Compare analytic primitives with tessellated
     paths in the same frame on Direct3D 12, Vulkan, Metal and WebGPU.
4. [x] **Clipping and masks.** Use a [circular viewport mask](../README.md#circular-viewport-masks)
   for the sweep, range rings and moving tracks. [Compare rendered pixels
   with pointer hits](../test/SceneRendering.test.cpp) across nested clips,
   partially visible symbols and changes in display scale.
5. [ ] **Text at display scale.** Keep flight numbers, bearings and labels
   sharp at fractional desktop scales and across mixed-density displays.
   - [x] Set [mask resolution](../README.md#text-at-display-scale) independently
     of [text layout](#text-layout-and-editing). Compare [rendered labels](../test/TextScaleRendering.test.cpp)
     with fonts drawn directly at 1.25×, 1.5×, 2× and back at 1× on Metal
     and WebGPU. Move retained text across a circular radar mask.
   - [ ] Move a window between displays, refresh retained labels after a
     density change and check small digits, bearings and the degree symbol
     during resizing. Check Direct3D 12 and Vulkan as well.
   - [ ] If labels need continuous zoom or rotation, compare multi-channel
     signed distance fields (MSDF) with coverage masks. Check sharp corners,
     small numerals, atlas memory and the cost of changing labels.
6. [x] **[Instrument Panel example](../example/README.md#instrument-panel).**
   The radar and primary flight display sit side by side or stack vertically.
   Each has a [viewport, camera and smooth edges](../example/instrumentpanel/PanelLayout.cpp).
   [Input tests](../test/InstrumentPanel.test.cpp) cover selection, range
   changes and manual steering across layouts. [Rendering tests](../test/InstrumentPanelRendering.test.cpp)
   on Metal and WebGPU check that zoom moves a track without resizing its
   marker or label at 1×, 1.5× and 2× panel scales. Steering the horizon
   leaves the radar unchanged. A separate Metal check compared a loaded
   font's call sign at simulated pixel densities of 1.25×, 1.5×, 2× and
   back at 1× with a fresh render at each resolution.
7. [x] **[Portal layout](../example/README.md#arrange-the-portals).** Drag a
   title to float or dock a portal and its corner to resize it. [Placement
   previews](../example/instrumentpanel/PortalDrag.cpp) use the same layout
   as drawing and picking. [Input tests](../test/PanelInput.test.cpp) check
   mouse and touch ownership, cancellation and release within the window.
   [Layout tests](../test/InstrumentPanel.test.cpp) cover focus, overlapping
   frames and changes in orientation. [Metal and WebGPU tests](../test/InstrumentPanelRendering.test.cpp)
   compare the pixels restored when a covered portal returns to the front.
   Applications can now request [capture beyond the window](#desktop-windows-and-application-input)
   for a drag.
8. [x] **[Save portal layouts](https://github.com/funnansoftware/fungl/pull/75).**
   Restore dock assignments, relative positions, sizes and stacking order
   from [per-user storage](#files-and-storage). [Layout tests](../test/InstrumentPanel.test.cpp)
   cover canceled changes and reopening in portrait. [Metal and WebGPU](../test/InstrumentPanelRendering.test.cpp)
   compare the restored dashboard with the original frame pixel for pixel.

### Audio

- [x] Load [short effects](https://github.com/funnansoftware/fungl/pull/25) from WAV bytes, a file or mono samples in the
  optional [`fungl.audio` module](../src/audio/Module.ixx). Play overlapping
  copies with independent volume and stop controls. Keep windows independent
  of the output device. Test [mixing and completion](../test/Mixer.test.cpp)
  without audio hardware.
- [x] Play [Meteor Courier's effects](../example/meteorcourier/Effects.cpp)
  once per pickup or damaging collision. Stop them on pause and restart.
- [ ] Check two rapid pickups, pause, focus loss and restart on speakers
  or headphones. Check browser playback after the first user interaction.
- [x] [Stream](https://github.com/funnansoftware/fungl/pull/27) longer [WAV tracks](../README.md#streaming-music) with bounded
  buffering, looping, pause, resume and separate music and effects volume.
  [Test](../test/Music.test.cpp) loop boundaries, resampling, recovery after
  a missed refill, end of stream, replacement and shutdown.
- [x] Start music on launch in [Meteor Courier](../example/meteorcourier/Effects.cpp).
  Pause on focus loss, resume from the same position and restart on a new flight.
- [ ] Switch the default output while streaming and check continuity on
  speakers and headphones. In a browser, select a WAV with **B**, launch,
  then check looping, pause, resume and independent **M** and **F** levels.

#### Microphone capture

- [x] [Open the default microphone](https://github.com/funnansoftware/fungl/pull/26) or a selected [recording device](../src/audio/RecordingDevice.ixx)
  on user request. Read bounded blocks of 48 kHz mono samples and report
  overflow while effects play.
- [x] Show a live meter in [Push to Talk](../example/pushtotalk/PushToTalk.cpp).
  Hold **Space** to record, press **T** to test simultaneous playback and
  release **Space** to replay. Cancel on **Escape**, focus loss or shutdown.
- [x] Test [capture and playback](../test/Microphone.test.cpp),
  [sample order, overflow, disconnect and reopening](../test/MicrophoneStream.test.cpp)
  and [cancellation](../test/PushToTalk.test.cpp) with synthetic input.
- [x] Document [sample ownership and voice chat integration](../README.md#microphone-capture).
  Keep encoding, transport and echo cancellation in the communications library.
- [ ] Check permission prompts, refusal, latency and device changes with a
  real microphone on desktop, Android and in a browser. Verify that playback
  continues after denial or unplugging. In a browser, release **Space**
  before granting access and confirm the microphone indicator turns off.

### Controls and animation

- [x] **[Action bindings](https://github.com/funnansoftware/fungl/pull/28).** Map keyboard and gamepad input to movement, start,
  pause and volume commands in [Meteor Courier](../example/meteorcourier/Controls.cpp).
  One player shares the keyboard and pads. The last pad used for steering
  supplies the filtered stick axes and directional buttons. Replace the
  [layout](../example/meteorcourier/Bindings.h) in memory between polls.
  Keep persistence and player assignment in the application.
  [Tests](../test/Controls.test.cpp) cover simultaneous inputs, opposite
  directions, quick taps, drift, handoffs, remapping, focus and disconnects.
- [ ] Check flight controls and volume with physical gamepads on desktop
  and in a browser. Verify that a second pad can pause without taking over
  steering, then unplug the steering pad while moving.
- [x] **[Controller information](https://github.com/funnansoftware/fungl/pull/29).** Query [names, mapped buttons and axes](../README.md#gamepad-information)
  and support for rumble and trigger rumble by device ID. [Virtual controller
  tests](../test/EventGamepad.test.cpp) cover remapping, stale IDs, delayed
  input and windows that process a disconnect at different times.
- [ ] Check names and available controls against physical controllers on
  desktop and in a browser. Confirm that the example reports an unplug.
- [x] **[Controller feedback](https://github.com/funnansoftware/fungl/pull/30).** [Check live rumble support](../src/GamepadEvent.cpp)
  on the shared device and send one pulse to [the steering pad](../example/meteorcourier/Controls.cpp)
  on a damaging collision. [Virtual gamepad tests](../test/EventGamepad.test.cpp)
  cover replacement, stopping, invalid requests, unsupported feedback, retry,
  stale IDs and unplugging during an effect.
- [ ] Check physical controllers on desktop and in a browser. Where the
  connection report shows rumble support, turn off audio and verify one
  pulse per lost heart on the steering pad. Pickups and shielded collisions
  should give no pulse. Unplug the pad during a hit and keep flying with
  the keyboard. Check that play continues when rumble is unavailable.
- [x] **[Held controls after focus changes](https://github.com/funnansoftware/fungl/pull/40).**
  Opt in with `WindowOptions::restoreHeldInput` to restore reported keys,
  mouse buttons and filtered gamepad readings before the focus callback.
  [Meteor Courier](../example/meteorcourier/Controls.cpp) restores steering
  and waits for a fresh resume command. [State tests](../test/InputState.test.cpp)
  and [virtual controllers](../test/EventGamepad.test.cpp) cover transitions,
  device overrides, remapping and windows that poll at different times.
  The focus tests passed on Direct3D 12 and Vulkan. Meteor Courier also
  built for WebAssembly and the unit tests passed in Node.js.
- [ ] Try the [focus switch](../example/README.md#meteor-courier) with a
  physical gamepad and keyboard on desktop and in a browser. Check a
  direction held throughout, a release while away and a held launch button.
  Record which platforms require a fresh key press.
- [x] **[Touch gestures](../example/README.md#scene-editor).**
  [Scene Editor](../example/sceneeditor/SceneEditor.cpp) uses contact IDs
  and snapshots to pan, pinch and rotate a sprite. [Editor tests](../test/SceneEditor.test.cpp)
  cover finger replacement, cancellation, scale limits and duplicate
  emulated mouse input. With simulated touches, a 1.5× pinch and a 90°
  turn matched the reference frame pixel for pixel on Direct3D 12 and
  Vulkan. On WebGPU, the board stayed unchanged when a finger took over
  or the gesture was canceled.
- [ ] Try the gestures on a physical touchscreen. Check that lifting one
  finger lets the other keep dragging and that switching away ends the gesture.
- [x] **[Sprite animation](https://github.com/funnansoftware/fungl/pull/34).** [SpriteAnimation](../src/SpriteAnimation.ixx)
  plays [source rectangles with individual durations](../src/SpriteFrame.ixx)
  in the core `fungl` module. [Simulated time tests](../test/SpriteAnimation.test.cpp)
  cover speed changes, large steps, looping, pause, completion and restart.
  [Meteor Courier](../example/meteorcourier/Ship.cpp) switches exhaust frames
  every 80 ms of simulation time. A [GPU test](../test/Ship.test.cpp) checks
  the flame colors at the switch, at a repeated timestamp and at the loop boundary.

### Asset loading

- [x] **[Background loading](https://github.com/funnansoftware/fungl/pull/38).** [`AssetLoader`](../src/AssetLoader.ixx) publishes
  bytes or a read error before [waking the event loop](../test/Window.test.cpp).
  [Loader tests](../test/AssetLoader.test.cpp) cover retry, cancellation,
  moves and shutdown with pending work. [Meteor Courier](../example/meteorcourier/main.cpp)
  reads on a worker on native platforms. In a browser, the file picker
  stages the file asynchronously before the loader reads it from memory.
  The main thread [replaces the hull](../example/meteorcourier/Ship.cpp)
  only after decoding, validation and upload succeed. [Rendering tests](../test/Ship.test.cpp)
  check that the previous hull and exhaust survive a failed replacement.
- [x] **[Caching and reload](https://github.com/funnansoftware/fungl/pull/45).**
  [`fungl.assets`](../src/assets/Cache.ixx) shares images by path,
  textures by sampling options and fonts by point size. [Cache tests](../test/Cache.test.cpp)
  cover explicit reload, failed uploads, invalidation and retained handles.
  [Meteor Courier](../example/meteorcourier/Ship.cpp) replaces the cached hull
  from validated loader bytes and [keeps the last good ship](../test/Ship.test.cpp)
  on failure. Applications choose [asset locations](#files-and-storage).

### Rendering and scene tools

- [x] **[Partial texture updates](https://github.com/funnansoftware/fungl/pull/35).** [Texture::update](../src/Texture.ixx)
  accepts a rectangle in a same-sized image. [Uploads](../src/TextureUpload.cpp)
  preserve surrounding texels.
  [Pixel Painter](../example/pixelpainter/Painter.cpp) combines edits across
  events. Tests cover [strokes, clear and undo](../test/Painter.test.cpp),
  [invalid regions](../test/Texture.test.cpp), [shared sprites, odd row widths
  and filtering](../test/TextureRendering.test.cpp) and [WebGPU](../test/Triangle.test.cpp).
- [x] **[Repeating tiles](https://github.com/funnansoftware/fungl/pull/36).** [Uploaded images](../src/TextureUpload.cpp) and render
  textures [repeat](../README.md#filtering-and-wrapping) at any supported width.
  [Pixel Painter](../example/pixelpainter/View.cpp) switches between one image
  and nine tiles without changing the artwork. [Rendering tests](../test/TextureRendering.test.cpp)
  check negative source coordinates and nearest and linear filtering across
  16-, 32- and 65-pixel tile boundaries after a right-edge update.
- [x] **[Capture to an image](https://github.com/funnansoftware/fungl/pull/37).** [RenderTexture::capture()](../src/RenderTexture.ixx)
  waits for a copy of the last displayed frame and returns a top-down,
  straight-alpha image at the original size. [Tests](../test/RenderTexture.test.cpp)
  cover pending draws, row alignment, transparency, additive colors and PNG
  round trips. [Pixel Painter](../example/pixelpainter/Painter.cpp) renders the
  current preview only on export, including edits since the last window draw.
- [x] **[Window screenshots](https://github.com/funnansoftware/fungl/pull/46).** Opt in with
  `WindowOptions::enableScreenshots`. `RenderWindow::capture()` copies the last
  presented frame at its original pixel size, including the fitted layout and
  bars. [Window tests](../test/Window.test.cpp) check resizing, pending draws
  and texture changes. [Pixel Painter](../example/pixelpainter/main.cpp)
  exports the full frame with **W**.
- [x] **[Picking and bounds](scene-graph.md#picking-and-bounds).**
  `fungl.scene` picks the frontmost matching leaf and reports local and
  clipped window bounds. [Scene Editor](../example/sceneeditor/main.cpp)
  uses a custom circular hit test, drags from the grabbed point and
  tracks rotation, visibility and layer order. [Scene tests](../test/Scene.test.cpp)
  cover inverse placement, hidden groups, clipping and singular transforms.
  [Editor tests](../test/SceneEditor.test.cpp) exercise selection and drag.
  A [pixel comparison](../test/SceneRendering.test.cpp) checks picks
  against overlapping sprites rendered through nested views. It passed
  on Direct3D 12 and Vulkan. Scene Editor built with static and shared
  Windows libraries and for WebAssembly. Check pointer interaction in
  a WebGPU browser alongside the [other examples](../example/README.md#webassembly).
- [x] **[Multi-view scene benchmark](multi-view-scene-benchmark.md).**
  Metal, Direct3D 12 and Vulkan reused geometry on unchanged frames and
  camera moves. The original renderer uploaded changed vertices twice for
  two views. Four nested edits per tile cost more than applying the same
  motion once in every paired block. The [pixel tests](../test/SceneRendering.test.cpp)
  check painter order and the [workload tests](../test/SceneWorkload.test.cpp)
  check sparse updates and equivalent motion. Add shader inputs only
  for a demonstrated effect beyond the [current shader API](shaders.md).
- [x] **[Batched transforms](multi-view-scene-benchmark.md#batched-transforms).**
  [`Scene::setTransforms`](scene-graph.md#batched-transforms) applies all
  1,024 nested edits in one call. [Scene tests](../test/Scene.test.cpp) check
  validation and rollback. [Allocation tests](../test/SceneAllocation.test.cpp)
  check retries. The two-view workload compares moved and restored pixels
  with individual edits.
- [x] **[Sparse and independent branches](multi-view-scene-benchmark.md#sparse-and-independent-branches).**
  Individual calls had lower median edit time for independent branches on
  Direct3D 12 and Vulkan. Batching saved CPU time for two moving levels on
  two or more tiles and for four moving levels on even one tile. Sparse
  edits showed no consistent improvement in completed frame time.
- [x] **[Shared vertex uploads](multi-view-scene-benchmark.md#shared-vertex-uploads).**
  Two views of the same snapshot kept both draws and halved vertex transfers
  on Direct3D 12 and Vulkan. The [pixel tests](../test/SceneWorkload.test.cpp)
  check separate revisions, interleaved layers and changes in view count.
- [x] **[Offscreen geometry](multi-view-scene-benchmark.md#offscreen-geometry).**
  With eight times as much geometry and the same visible pixels, a hidden
  edit added 139.9 µs per completed frame on Direct3D 12 and 120.8 µs on
  Vulkan. Both backends preserved painter order and showed the edited
  tile on the first frame back.
- [x] **[Per-view culling](multi-view-scene-benchmark.md#per-view-culling).**
  On the large scene the opt-in prototype saved 136.4 µs per completed
  frame on Direct3D 12 and 93.7 µs on Vulkan for a visible tile edit.
  The first frame took about 3 ms longer. Both backends passed pixel
  checks for painter order and pages moving between cameras.

## 4. Application readiness

[Text Editor](../example/README.md#text-editor) now uses a
[single proportional layout](text-layout-plan.md#1-give-proportional-text-one-layout)
with a loaded font. The [Windows checks](#windows-application-checks)
covered native pickers and moves across four displays.

### Windows application checks

The January 1, 2027 retest at `f2e0f94` ran on an unlocked Windows 11
Pro 26H2 desktop (build 26300.10251) with MSVC 19.51.36257 and SDL 3.5.3.
Both Release builds passed the [packaged asset check](asset-locations.md#verify-from-another-directory)
from empty working directories.

| CTest suite | Passed | Skipped | Failed |
| --- | ---: | ---: | ---: |
| `windows-release-unit` | 551 | 0 | 0 |
| `windows-shared-release-unit` | 513 | 0 | 0 |
| `windows-debug-unit` | 546 | 5 | 0 |
| `windows-release-gpu` on Direct3D 12 | 348 | 0 | 0 |
| `windows-release-gpu` on Vulkan | 348 | 0 | 0 |

Five allocation tests skipped in Debug because the standard library
allocated memory in `noexcept` container constructors. All five passed
in the static Release build.

With `SDL_GPU_DRIVER` set to `direct3d12` and then `vulkan`, SDL reported
the Radeon RX 9070 XT with drivers 32.0.32031.5009 and AMD 26.12.1 (LLPC)
respectively. Both full runs passed the
[`GPU_Window.RoundTripsClipboardText` test](../test/Window.test.cpp).
The new [filename](../test/Input.test.cpp) and [window placement](../test/WindowManagement.test.cpp)
tests also passed on both drivers in shared Release and Debug.

The earlier run at `56ad18c` (`4b14171` plus the [MSVC test fix](../test/Update.test.cpp))
passed 345 of 346 GPU tests per driver with the desktop locked. SDL
could not open the clipboard for the first write. After unlocking, the
clipboard test passed three times in a row on each driver, and both
drivers passed all 42 desktop tests.

During that run, the Windows picker in [Text Editor](../example/README.md#text-editor)
on Direct3D 12 reopened `東京 sample.txt` after an edit, undo, redo and
save. All 49 bytes matched. MS Gothic displayed Japanese text in the
document, but the bitmap header showed `??` for `東京`. The desktop had
only US English input, so live Japanese candidate placement remains
unverified on Windows.

[Pixel Painter](../example/README.md#pixel-painter) on Vulkan saved
`船.png` and reopened it through the Windows pickers at `56ad18c`. All
256 pixels matched, including transparency. Canceling Open kept a
one-pixel edit. Undo after opening the original restored that same edit.

- [x] Reopen `東京 sample.txt` with [MS Gothic](../example/README.md#ime-composition)
  on Windows. With `f2e0f94`, the [header](../example/texteditor/View.cpp)
  showed `東京 sample.txt` on open, `* 東京 sample.txt` after typing and
  `東京 sample.txt` again after saving on Direct3D 12 and Vulkan.
  Both saved files matched all 49 expected bytes, including the UTF-8
  byte order mark and mixed CRLF and LF endings.
  The [GPU_EditorHeader test](../test/Input.test.cpp) passed
  on both drivers for multibyte names, clipping and the bitmap fallback.
  Hiragino Sans also showed the filename correctly on macOS.

### Text composition and caret placement

**First use case** — type with an input method editor (IME) in
[Text Editor](../example/texteditor/Input.cpp). Show the provisional string
at the caret, update it while choosing a candidate, and insert the committed
text exactly once. Canceling leaves the document unchanged.

- [x] Define an owned UTF-8 [composition event](../src/EventTextEditing.ixx) with a selection range.
  Document the index units, the absence of a selection and how composition
  ends. Keep [`EventText`](../src/EventText.ixx) for commits.
- [x] Add the event to [`Event`](../src/Events.ixx) and route updates to the
  owning window in [EventPump.cpp](../src/EventPump.cpp). Copy transient data
  before the next native poll. Check handlers that visit every event type.
- [x] Let the application report the caret or editing rectangle in window
  units through [RenderWindow](../src/RenderWindow.ixx). Update placement
  after scrolling, resizing and scale changes. Define what happens on focus
  loss, text input shutdown and window close.
- [x] Show [provisional text](../example/texteditor/View.cpp) separately from
  [document edits](../example/texteditor/Document.cpp). Support `--font`
  for input languages beyond the built-in bitmap font.
- [x] Extend [EventText tests](../test/EventText.test.cpp) with multibyte
  text, repeated updates, cancellation, interleaved keys and two windows.
  Check [inline rendering and candidate placement](../test/Input.test.cpp)
  with injected events.
- [x] Verify the system candidate list with the [Text Editor walkthrough](../example/README.md#ime-composition).
  On macOS with Japanese Romaji input and Hiragino Sans at 2× display
  density, the candidate list opened four points to the right and seven
  points below the caret's lower edge on lines 1 and 30. Changing and
  canceling candidates left the document intact. After paging down,
  accepting `漢字` committed it once without adding a newline.
- [x] Keep an open candidate list near the caret when zooming the macOS
  window. With Japanese Romaji input and Hiragino Sans at 2×, the caret
  moved from (664, 204) to (569, 177) in screen points. The open list
  followed from (666, 211) to (571, 184) and back. Cycling and canceling
  preserved the document. A second conversion committed `かんじ` once
  after zoom. The [Cocoa workaround](../src/CocoaTextInput.mm) only moves
  a single matching panel beside the old caret. [Tests](../test/CocoaTextInput.test.mm)
  cover ambiguous matches, animated moves and panels AppKit already moved.
- [ ] Repeat the live candidate check after moving between displays with
  different densities. The automated placement checks cover scale
  notifications without a physical display change.

### Text layout and editing

- [x] Expose line metrics, wrapping and alignment on top of
  [font measurement](../src/Font.ixx) and [text layout](../src/TextLayout.ixx).
  Use the same layout for measuring, drawing, hit testing, caret positions
  and selection rectangles. [Test](../test/TextLayout.test.cpp) empty lines,
  trailing spaces, CRLF and scaling, and [compare rendered rows](../test/TextRendering.test.cpp).
- [x] Move and delete by [extended grapheme cluster](../example/texteditor/Grapheme.cpp)
  in Text Editor. [Test](../test/Document.test.cpp) combining marks, Indic
  conjuncts, flags and joined emoji. Keep [clicks and IME selections](../test/View.test.cpp)
  aligned with the editor grid.
- [x] [Plan fallback fonts, shaping and bidirectional editing](text-layout-plan.md)
  with sample fonts and checks for Latin, Japanese, Devanagari, Arabic
  and Hebrew. Implementation remains future work. See the
  [current text limitations](../README.md#measurement-and-errors).
- [x] Use a proportional font for [selection and composition](../test/Input.test.cpp).
  With Helvetica on macOS, the widths of W and i were 16 and 3 pixels.
  Clicking and dragging respected those advances and whole graphemes.
  [Document](../test/Document.test.cpp) owns history and the saved revision.
  [File tests](../test/EditorFile.test.cpp) cover save failures, lines wider
  than the GPU texture limit, control bytes, queued edits and close
  confirmation. In Chrome, open, select, paste, undo, redo and
  both discard choices worked. The downloaded bytes preserved the UTF-8
  byte order mark and mixed line endings.
- [x] Rerun the [100,000-line benchmark](../example/README.md#large-document-baseline)
  with the bitmap font and Arial on [Metal](../example/README.md#macos-editing-costs)
  and [Direct3D 12 and Vulkan](../example/README.md#windows-editing-costs).
- [x] Let [Text Editor](../example/texteditor/main.cpp) sleep between
  [caret blinks](../test/View.test.cpp). [Input tests](../test/Input.test.cpp)
  cover queued edits, redraw and close. On Chrome with WebGPU, the editor
  drew no new frames for 1.3 seconds with the caret offscreen. A DOM paste
  woke it without a keystroke. The [Release benchmark](../example/README.md#repeatable-benchmark)
  ran all five groups of 40 samples on Metal without waiting for blinks.

### Files and storage

- [x] **Per-user layout.** [Instrument Panel](../example/instrumentpanel/LayoutStorage.cpp)
  uses SDL's preferences directory on desktop and browser storage on the web.
  [File tests](../test/LayoutStorage.test.cpp) cover replacement and failed
  writes. [Format tests](../test/LayoutSettings.test.cpp) reject invalid
  placements and unknown versions. Verified restart from a different working
  directory on macOS and page reloads in landscape and portrait on WebGPU.
- [x] **Asset and save locations.** Follow the [packaging recipe](asset-locations.md).
  The [desktop test](../test/PackagedAssets.test.cpp) loaded a staged PNG
  and font by bytes from an unrelated working directory and checked a
  missing asset.
- [x] **Open, save and paste.** Keep [desktop dialogs](../example/common/FileDialog.cpp)
  and browser adapters in the examples. [Tests](../test/FileDialog.test.cpp)
  cover cancellation, failure, retry and late callbacks after close.
  [Pixel Painter](../test/PngDialog.test.cpp) saved and reopened a 16×16 PNG
  using the macOS pickers. Canceling returned to the canvas. In Chrome,
  simulated picker results exercised the WebGPU app, including cancellation,
  retry and all 256 pixels. Text Editor queues browser paste with edits.
  When integrating [PR #82](https://github.com/funnansoftware/fungl/pull/82),
  update its browser test to tab through **Open PNG** and **Save PNG as**
  before **Clear**. The 260 × 180 view now has 26 enabled buttons.

### Desktop windows and application input

- [x] **Window management.** [Window options](../src/WindowOptions.ixx) and
  [runtime controls](../src/WindowManagement.cpp) cover icons, placement,
  size limits, visibility, focus, fullscreen and window state changes.
  [Tests](../test/WindowManagement.test.cpp) query the observed state after
  requests and include invalid requests and closed windows.
- [x] **Display enumeration and placement.** [Snapshot](../src/Display.ixx)
  display bounds, work areas, scales and modes. Receive move and display
  [notifications](../test/EventWindow.test.cpp). [Placement tests](../test/Display.test.cpp)
  fit an oversized saved rectangle even with a negative desktop origin.
- [x] Move between displays with different Windows scaling. On Direct3D 12
  and Vulkan, a temporary test moved a 640 × 360 window across four
  displays and back to the primary, first hidden and then visible.
  The client area stayed inside each work area. `DisplayChanged` followed
  each crossing. `ScaleChanged` tracked 1× → 1.5× → 1× while pixel density
  stayed at 1. The display IDs changed between the initial query and
  window creation. A fresh snapshot matched the window's display IDs.
  At `56ad18c`, the first move to 1.5× landed 3 units right and
  14 down from the request. The move back to 1× had the opposite offset.
  Repeating `setPosition()` on the destination display matched the request.
- [x] Verify the [first move across Windows display scales](../test/WindowManagement.test.cpp)
  on Direct3D 12 and Vulkan. At `f2e0f94`,
  `GPU_WindowOptions.PlacesTheClientOriginOnTheFirstMoveAcrossWindowsDisplayScales`
  passed on both drivers with a resizable window. In the four-display
  check with a fixed-size window, all 10 placement requests per driver
  had zero offset after one `setPosition()` call. Hidden and visible
  windows crossed between 1× and 1.5× in both directions. Pixel density
  stayed at 1. [Window positioning](../src/WindowManagement.cpp) retries
  internally once when the change in frame borders explains the entire offset.
- [ ] Repeat with a change in pixel density. Unplug a display and reopen
  a window on a remaining display. Check the client area fits and both
  the scale and the display list update.
- [x] **Pointer control.** [Cursor tests](../test/Cursor.test.cpp) cover
  standard and custom cursors, hotspots, focus requirements and shared
  state. [Capture tests](../test/CursorCapture.test.cpp) inject outside
  releases, delayed focus loss, relative mode and close across windows.
- [x] **File and text drops.** [Drop tests](../test/EventDrop.test.cpp) cover
  payload ownership, multiple files, UTF-8 paths, cancellation and close.
  Dropping `船.PnG` on [Meteor Courier](../example/meteorcourier/main.cpp)
  in Chrome changed the rendered ship to the supplied color.
- [x] **Keyboard shortcuts.** [Label tests](../test/ShortcutLabel.test.cpp)
  use the character and modifiers captured at the time of the event,
  including layout changes and repeats. [Composition](../test/Input.test.cpp)
  keeps IME navigation separate from editor commands.
- [x] **Application lifecycle.** [Window tests](../test/EventWindow.test.cpp)
  inject ordered transitions across two windows and check held input and
  rendering after resume. [Meteor Courier](../test/Simulation.test.cpp)
  skips an hour of simulated suspension and [stops effects](../test/Effects.test.cpp)
  using dummy audio. [Text Editor](../test/EditorFile.test.cpp) finishes a
  pending save while drawing is paused. [Pixel Painter](../test/Painter.test.cpp)
  keeps its dialog pending until the foreground returns.
- [ ] Repeat the lifecycle checks on a device that suspends the process.
  Start a save, hold input and background the app during playback. After
  a long pause check the saved bytes, input, audio, first frame and clock.
  A queued lifecycle callback may run only after the process wakes.

## 5. Ecosystem and release

### Distribution

- [ ] Turn the working `add_subdirectory` integration into minimal standalone
  game and application templates. Link `fungl` and optionally `fungl::scene`.
  Start from a clean checkout, load packaged assets and save a custom layout.
  Document module imports, shared libraries, assets and the shader toolchain.
- [ ] Add CMake install rules and package exports for
  `find_package(fungl CONFIG REQUIRED)`. Build an external consumer from
  a clean install with both static and shared libraries. Check that it
  needs no paths into the original build tree.
- [ ] Publish an API reference, supported compiler and platform matrix,
  versioning policy, compatibility guarantees and upgrade notes. Document
  ownership, thread restrictions and error behavior for each subsystem.

### Platform verification

- [x] Confirm the [Apple Silicon build and unit tests](https://github.com/funnansoftware/fungl/actions/runs/52456442761/job/162274719078)
  after the roadmap merge. The debug unit and Metal GPU suites also passed
  locally with the sound effects changes.
- [x] Run the Windows GPU suite on Direct3D 12 and Vulkan. The Release unit
  and Vulkan suites passed with controller feedback. The [virtual gamepad
  tests](../test/EventGamepad.test.cpp) also passed on Direct3D 12 in Debug and Release.
  The Release unit and Direct3D 12 suites passed with vector math, bounds,
  the fixed-step clock and sprite animation. The [exhaust test](../test/Ship.test.cpp)
  also passed on Vulkan. Pixel Painter and Falling Sand linked against
  `fungl.dll`, and the sprite animation unit tests passed against the DLL.
- [x] Verify partial texture updates on Windows. The Release unit and
  Direct3D 12 suites passed, as did the texture tests on Vulkan. A temporary
  512 × 512 Pixel Painter build reproduced a 256 × 128 crop pixel for pixel
  on both backends after a corner edit, a stroke and both undo operations.
  The shipped canvas stays 16 × 16 for Meteor Courier. Pixel Painter also
  linked against `fungl.dll`.
- [x] Verify repeating tiles on Windows and WebGPU. The Release unit and
  Direct3D 12 suites passed, along with the Vulkan texture tests. A temporary
  [Pixel Painter](../example/pixelpainter/View.cpp) capture on both native
  backends showed identical tiles after a corner edit and the original frame
  after undo. Pixel Painter linked against `fungl.dll` and built for WebAssembly.
  The Node.js unit suite and [WebGPU wrap test](../test/Triangle.test.cpp)
  passed. Check the preview on Metal and Android when devices are available.
- [x] Verify [render texture capture](../README.md#capturing-a-render-texture).
  The Windows Release unit and Direct3D 12 suites passed. On Direct3D 12 and
  Vulkan, a temporary Pixel Painter test reopened the artwork and both
  preview PNGs and compared every pixel, including a pending corner edit.
  Pixel Painter linked against `fungl.dll` and built for WebAssembly. The Node.js
  unit suite and WebGPU tests passed. An isolated webview checked the PNG
  data and filenames generated by **S** and **V** in both preview modes.
- [x] Verify [window screenshots](../README.md#window-screenshots). The Windows
  Release unit and Direct3D 12 suites passed. The focused tests also passed
  on Vulkan, including screenshot capture through the Windows DLL. Temporary
  Pixel Painter checks reopened the PNGs from **W** on both backends. Every
  pixel matched at 1280 × 720. The Node.js and WebGPU suites passed. In an
  isolated webview the screenshot PNG matched the 640 × 400 canvas exactly.
  Check live resizing across mixed-density displays, Metal and Android on
  their target devices.
- [x] Verify [background asset loading](../README.md#background-asset-loading).
  Windows Release unit and Direct3D 12 tests passed. Direct3D 12 and Vulkan
  both passed the wake and ship tests. A temporary desktop run exercised a
  missing startup file, a valid ship, failed replacements and a retry.
  A blocked read confirmed that cancellation allows an immediate retry
  and shutdown waits for the current I/O operation. The Node.js and WebGPU
  suites passed. In a WebGPU webview, simulated file selections changed the
  hull, preserved it after a wrong-sized PNG and changed it again on retry.
  Check the real browser picker, Metal and Android on their target devices.
- [x] Fix [Windows audio DLL exports](https://github.com/funnansoftware/fungl/pull/39). The public
  [audio declarations](../src/audio/Module.ixx) and definitions use `extern "C++"` to keep the dotted
  module name out of MSVC symbols. Meteor Courier now imports all 15 audio
  functions from `fungl_audio.dll`. [Windows CI](../.github/workflows/windows.yml)
  builds the game with [`BUILD_SHARED_LIBS=ON`](../cmake/platform/windows.json)
  and runs [playback](../test/Effects.test.cpp) and [ship PNG loading](../test/AssetLoader.test.cpp)
  tests. The [ship rendering checks](../test/Ship.test.cpp) also passed
  locally on Direct3D 12 and Vulkan with the DLLs.
- [x] Fix the [camera submission allocation check](../test/SceneAllocation.test.cpp)
  on MSVC Debug. The six allocations that it counted belong to MSVC's debug
  iterators, so it now counts only where a new vector allocates nothing.
- [ ] Manually check Windows live resize, two windows, a physical gamepad, touch and IME.
  Linux CI already runs window and rendering tests under Xvfb with software Vulkan.
- [x] Build Pixel Painter for WebAssembly and run the Release unit suite in
  Node.js. The [WebGPU test](../README.md#tests) passed in the VS Code webview
  after a one-column update. A temporary 8,192-row case also verified the
  two rows where the upload splits.
- [ ] Run the examples in a browser.
  Check idle waits, clipboard, file selection, touch and controller behavior.
  Confirm that Pixel Painter's artwork and preview downloads reach disk.
  Falling Sand and Meteor Courier built for WebAssembly with the fixed-step
  clock. Meteor Courier also built with sprite animation and the Release unit
  suite passed in Node.js. Check that the exhaust freezes and resumes in
  phase after switching tabs, including a launch while a local file is loading.
- [ ] Package an Android sample and run it on a device. Check startup,
  rotation, safe areas, touch, the software keyboard and background/resume.
  [Android CI](../.github/workflows/android.yml) cross-compiles and checks
  the ARM64 executable. Device execution is a separate step.

## Finishing a feature

1. Start a branch from current `main`. Prefer a small, testable change.
   Follow the existing `std::expected<T, fungl::Error>` convention for failures.
2. Register new public partitions in [src/CMakeLists.txt](../src/CMakeLists.txt)
   and [Module.ixx](../src/Module.ixx). Register tests in
   [test/CMakeLists.txt](../test/CMakeLists.txt). Use `UNIT_TEST` for display-free
   behavior and `GPU_TEST` for native windows or graphics.
3. Update a working example and the [README](../README.md). Run matching
   unit and GPU presets. For input changes, include [input state](../test/InputState.test.cpp),
   [window routing](../test/Window.test.cpp) and the relevant event tests.
4. Follow [code analysis](../README.md#code-analysis) and check [CI](../README.md#continuous-integration).
   Record untested platforms or hardware here so the next checkout starts
   with a clear verification task.

Keep physics engines, networking, entity-component systems, scripting,
pathfinding and level editors outside the initial library scope. Applications
can choose their own solutions for these.
