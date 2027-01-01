# fungl

fungl is a C++23 window and drawing library. Use `import fungl` to access its
public API. Explore the [working examples](example/README.md) to animate
a bouncing ball, launch fireworks, [pour sand](example/README.md#falling-sand),
[track aircraft on radar](example/README.md#instrument-panel),
[arrange postcards](example/README.md#scene-editor),
[edit a large document](example/README.md#text-editor) or paint a spaceship and fly it in
[Meteor Courier](example/README.md#meteor-courier) with optional
[sound effects](#sound-effects) and [streaming music](#streaming-music).
Try [Push to Talk](example/README.md#push-to-talk)
to record a short message while playing a test tone. The
[triangle test](test/Triangle.test.cpp) draws shapes, sprites and multiline
text in one frame.

See the [development roadmap](docs/roadmap.md) for the current feature set,
suggested next work and instructions for resuming on another machine.
The optional [UI controls module](#ui-controls) adds buttons, toggles,
selectors and automatic layout to a scene.

Create and use windows on the main thread. `fungl::RenderWindow::create()`
returns `std::expected<fungl::RenderWindow, fungl::Error>`. A successful result
contains an open window ready for drawing. The name `fungl::Window` remains
an alias for `fungl::RenderWindow`.

```cpp
import std;
import fungl;

auto main() -> int
{
    auto window = fungl::RenderWindow::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    constexpr fungl::Rectangle panel{
        .position = {100, 100},
        .size = {200, 150},
        .color = {0.25f, 0.5f, 1.0f},
    };

    while (window->isOpen())
    {
        if (auto processed = window->processEvents(); !processed)
        {
            std::cerr << processed.error().message << '\n';
            return 1;
        }

        if (!window->isOpen())
        {
            break;
        }

        window->clear({0.035f, 0.05f, 0.105f});
        window->draw(panel);

        if (auto presented = window->display(); !presented)
        {
            std::cerr << presented.error().message << '\n';
            return 1;
        }
    }

    return 0;
}
```

Call `processEvents()` on each open window. For an idle application,
[wait for events](#waiting-for-events) instead. A close request closes the window
by default. If your handler accepts `EventWindow`, call `close()` to accept
`EventWindow::Type::Closed`. An input-only handler keeps the default behavior.
Call `RenderWindow::create()` again to create a new window after closing one or to
retry a failed creation.

`RenderWindow` is move-only. Moving a window transfers its handler, queued events,
input state and drawing state. The source behaves like a closed window. Move assignment
releases the destination's previous window. If a handler captures a window by
reference, register it after moving the window into its final location.

## Render targets

Use `RenderWindow` to draw to the screen or `RenderTexture` to draw into a
GPU texture. Both derive from [`RenderTarget`](src/RenderTarget.ixx). A function
that takes `fungl::RenderTarget&` can call `size()`, `clear()`, `draw()` and
`display()` on either one. Each target has its own pending frame and
[view stack](#moving-the-view), including `RenderScope`, `statePush()`,
`statePop()` and `viewMapping()`.

For example, draw a badge once and reuse it as a [sprite](#drawing-a-sprite).
The transparent clear leaves the background visible around the circle.

```cpp
[[nodiscard]] auto makeBadge() -> std::expected<fungl::Sprite, fungl::Error>
{
    auto badge = fungl::RenderTexture::create({64, 64});

    if (!badge)
    {
        return std::unexpected{std::move(badge.error())};
    }

    badge->clear({0, 0, 0, 0});
    badge->draw(fungl::Circle{.center = {32, 32}, .radius = 30, .color = {1, 0.5f, 0}});

    if (auto rendered = badge->display(); !rendered)
    {
        return std::unexpected{std::move(rendered.error())};
    }

    return fungl::Sprite{.texture = badge->texture(), .position = {16, 16}};
}
```

Use `auto sprite = makeBadge();` before the loop. After checking the result,
call `window->draw(*sprite)` each frame. `texture()` returns a `const Texture&`.
The sprite copies the handle and keeps the pixels alive after the target is
destroyed. A new render texture starts opaque black. Each successful
`display()` clears and renders a new frame into the same texture without
waiting for a screen refresh. Existing sprites see the new pixels, including
sprites in retained lists.

Create, use and destroy render textures on the main thread. Each one is
move-only, shares the GPU device and needs no open window. Use positive dimensions
within the [texture limits](#drawing-a-sprite). Coordinates start at the top
left and one unit is one pixel. Pass optional [`TextureOptions`](#filtering-and-wrapping)
as the second argument to `create()`.

Use a second target for effects that read the previous frame. Drawing a target's
own texture into it reports `InvalidOperation` at `display()`. Calling
`Texture::update()` on a copy of the output also returns `InvalidOperation`.

### Multisampled render textures

The [instrument benchmark](docs/instrument-antialiasing.md) prototypes
`RenderTexture::createMultisampled(size, options)`. It allocates a 4×
multisampled color attachment. Each `display()` resolves it to a regular
texture that sprites and `capture()` can use. Creation returns
`MultisamplingUnsupported` if the device cannot provide four samples for
this format. Ordinary `create()` and windows keep their single sample.
Create [custom shaders](docs/shaders.md) for a matching sample count.

For throughput measurements, `RenderTexture::waitIdle()` waits for previously
submitted work on the shared GPU device, including work from other targets.
It leaves queued draws pending. Waiting once per block of frames lets CPU
and GPU work overlap during the block.

### Capturing a render texture

Call [`RenderTexture::capture()`](src/RenderTexture.ixx) on the main thread
to copy the last displayed frame into an independent [`Image`](src/Image.ixx).
Before the first `display()`, the image is opaque black. Queued clears and
draws stay pending. Call `display()` first to include them. Changing a sprite's
source texture after display leaves the captured frame unchanged.

```cpp
[[nodiscard]] auto SaveFrame(const fungl::RenderTexture& target, const std::filesystem::path& path)
    -> std::expected<void, fungl::Error>
{
    auto image = target.capture();

    if (!image)
    {
        return std::unexpected{std::move(image.error())};
    }

    return image->savePng(path);
}
```

The image has the target's exact dimensions, with the first row at the top.
Capture converts premultiplied RGBA8 to straight alpha, rounding to the
nearest byte. A zero-alpha pixel becomes transparent black. Additive colors
that exceed what the alpha can represent clamp to 255. Very low alpha can
lose color precision.

Capture blocks until the GPU finishes copying the pixels. Use it for an
occasional export, such as [Pixel Painter's preview PNG](example/README.md#pixel-painter).
For drawing the result every frame, use `texture()` directly. Capturing a
moved-from target returns `InvalidOperation`. GPU readback failures return
`TextureCaptureFailed`.

### Window screenshots

Create the window with `fungl::RenderWindow::create({.enableScreenshots = true})`. After
`display()`, call [`RenderWindow::capture()`](src/RenderWindow.ixx) on the main
thread to get an independent image. [Pixel Painter](example/README.md#pixel-painter)
uses **W** to save the whole window, including the grid and controls.

```cpp
[[nodiscard]] auto SaveScreenshot(const fungl::RenderWindow& window, const std::filesystem::path& path)
    -> std::expected<void, fungl::Error>
{
    return window.capture().and_then([&](const fungl::Image& image) { return image.savePng(path); });
}
```

The image contains the last frame submitted for presentation, in top-down
RGBA8 with opaque alpha. Its dimensions are the drawable's **pixel size**
at presentation time. A fitted logical layout includes its surrounding bars.
The image excludes window borders, the system cursor and other windows,
even if they cover part of the drawing.

Capture leaves pending draws alone. Editing a texture, resizing the window
or changing display scale leaves the screenshot unchanged until another
frame is presented. During a [live resize](#rendering), fungl presents
after the redraw handler returns. A capture inside that handler still sees
the previous frame. When the window system supplies no drawable, for
example while minimized, the previous screenshot stays available.

Screenshots are off by default. Enabling them requires an RGBA8 or BGRA8
swapchain and uses up to two reusable GPU textures and one full-size blit per
presented frame. Only `capture()` waits for a readback. It returns
`InvalidOperation` if screenshots are disabled, the window is closed or
moved from, or the window has yet to present a frame. GPU readback failures
return `WindowCaptureFailed`.

## Window options

Pass `WindowOptions` to choose the window's title and initial state. Unset
fields keep their defaults.

```cpp
auto window = fungl::RenderWindow::create({
    .title = "Meteor Courier",
    .size = {960, 540},
    .flags = fungl::WindowFlags::None,
});
```

- `title` is UTF-8 and defaults to `"fungl"`.
- `size` is the initial size in window units and defaults to 1280 × 720.
- `position` sets the initial desktop coordinates. Omit it for system placement.
- `minimumSize` and `maximumSize` constrain resizing. Zero removes a limit
  on that axis. Negative or contradictory limits fail window creation.
- `icon` supplies an optional [image](src/Image.ixx) on supported platforms.
- `logicalSize` fits a [fixed layout](#moving-the-view).
- `enableScreenshots` keeps the last presented frame for [window screenshots](#window-screenshots).
- `flags` defaults to `WindowFlags::Resizable`.
  `WindowFlags::None` gives a fixed-size window and `WindowFlags::Fullscreen`
  opens a borderless desktop fullscreen window. Use `WindowFlags::Hidden`
  to keep the window hidden until `show()`. Setting `flags` replaces the
  default. To keep both flags, use
  `.flags = {WindowFlags::Resizable, WindowFlags::Fullscreen}` or call
  `options.flags.set(WindowFlags::Fullscreen)` on the default options.

Window options and keyboard modifiers use [`EnumFlags<T>`](src/EnumFlags.ixx).
You can use it with any scoped enum whose individual flags each occupy one
bit. Pass a single flag or a braced list to `set()`, `reset()` or `test()`.
Calling `reset()` without arguments clears every flag.
By default, `test()` requires all the requested flags (`fungl::FlagMatch::All`).
Pass `fungl::FlagMatch::Any` as the second argument to match at least one.
An empty query always returns false. Use `empty()` to check for no flags.

A nonpositive `size` or `logicalSize`, or a title containing a null byte,
fails with `WindowCreationFailed`.

Change an open window with `setTitle()`, `setFullscreen()`,
`setCursor()`, `setCursorVisible()`, `setMouseCaptured()`,
`setRelativeMouse()`, `setTextInput()`, `setTextInputArea()` and
`setClipboardText()`. Each returns `std::expected<void, fungl::Error>`.

```cpp
if (auto changed = window->setFullscreen(true); !changed)
{
    std::cerr << changed.error().message << '\n';
}
```

Use `setPosition()`, `setSize()`, `setMinimumSize()`, `setMaximumSize()` and
`setIcon()` to change the corresponding options. Use `show()`, `hide()`,
`raise()`, `minimize()`, `maximize()` and `restore()` to request state changes.
These return the same result type. The window system can delay or deny
requests, including fullscreen. Check [window events](#window-events) and
query `position()`, `size()`, `minimumSize()`, `maximumSize()`, `hasFocus()`,
`isVisible()`, `isMinimized()`, `isMaximized()` or `isFullscreen()` for the
actual state. Hidden and minimized windows both report invisible.

`Window::displays()` returns a snapshot in
`std::expected<std::vector<fungl::Display>, fungl::Error>`, primary first.
Each [display](src/Display.ixx) includes its name, desktop bounds, usable
work area, content scale, desktop mode, current mode and available modes.
Check the result of `window->displayId()` before matching its value
against the current IDs. IDs can change across
sessions. To recover from a disconnected screen, pass a saved client
rectangle to the primary display's `fit()` and use the resulting position
and size when reopening the window.

Cursor shape and visibility are shared across windows. Pass a
[shape](src/CursorShape.ixx) such as `fungl::CursorShape::Text` or
`fungl::CursorShape::Default` to `setCursor()`, or pass an image and a
hotspot in whole pixels inside that image. During a drag, a window with
both mouse and keyboard focus can request mouse events beyond its edges
with `setMouseCaptured(true)` in absolute mode.
`isMouseCaptured()` tracks explicit capture. The platform can also capture
ordinary drags automatically. Release with `setMouseCaptured(false)`.
Releasing the last button, losing focus, hiding, minimizing, going into
the background, enabling relative mode or closing also ends capture.
Relative mode hides the cursor and reports unbounded motion through
`EventMouse::delta`.

`setTextInput(true)` starts delivering [text events](#input-events) and shows
the on-screen keyboard on touch devices. `setTextInput(false)` stops both
and clears the text input area.

Use `setTextInputArea(area, cursor)` to suggest where the input method
should show candidates. Pass a `Viewport` in window units and the horizontal
offset of the caret from its left edge. The offset defaults to zero, so a
caret rectangle alone works too. Positions round to the nearest unit, with
ties away from zero. The rectangle needs positive dimensions and edges
that fit in an `int`. The offset must be between zero and the width,
inclusive. Invalid geometry returns `InvalidOperation`.

Refresh the area when scrolling, resizing or a display scale change moves
the caret. [Text Editor](example/README.md#ime-composition) passes
`std::nullopt` to clear the area when the caret leaves the view or the
window loses focus, then restores it when the caret is visible again.

`getClipboardText()` returns the clipboard as UTF-8 in
`std::expected<std::string, fungl::Error>`, or an empty string when it holds no
text. `setClipboardText()` replaces it and rejects a null byte.

A closed window ignores these calls and returns success. Its clipboard text is
empty.

`setPresentMode()` chooses how `display()` hands a frame to the screen.
Ask `supportsPresentMode()` first, or keep the current mode when the call fails.

```cpp
if (auto changed = window->setPresentMode(fungl::PresentMode::Mailbox); !changed)
{
    // The window keeps VSync.
    std::cerr << changed.error().message << '\n';
}
```

- `PresentMode::VSync` waits for the display refresh. It is the default and always supported.
- `PresentMode::Immediate` presents at once. It has the lowest latency and can tear.
- `PresentMode::Mailbox` waits for the refresh and replaces a pending frame with the newest one.

In a browser, `RenderWindow::display()` waits for the next animation frame in every mode.
A closed window supports no present mode. You can run the simulation at a
[fixed rate](#fixed-step-simulation) with any presentation mode.

## Input events

You can [query input state](#querying-input-state) each frame, handle
individual events as they arrive, or use both approaches together.

Pass one or more lambdas to `window.handleEvent()`. Each lambda declares
the event type it handles. This example moves a rectangle with the mouse
and closes the window on Escape. Keep the rectangle alive while the
callbacks are installed.

```cpp
auto attachInput(fungl::RenderWindow& window, fungl::Rectangle& panel) -> void
{
    window.handleEvent(
        [&panel](const fungl::EventMouse& mouse)
        {
            if (mouse.type == fungl::EventMouse::Type::Moved && !mouse.synthetic)
            {
                panel.position = mouse.position;
            }
        },
        [&window](const fungl::EventKeyboard& key)
        {
            using Keyboard = fungl::EventKeyboard;

            if (key.type == Keyboard::Type::Pressed && !key.repeat && key.key == Keyboard::Key::Escape)
            {
                window.close();
            }
        });
}
```

Each call replaces the window's entire registration. Pass `nullptr` to
clear it. An empty callback such as an empty `std::function` also clears
the registration. Callbacks can capture move-only state and return either
`void` or `std::expected<void, fungl::Error>`.

The compiler selects one callback per event using C++ overload resolution.
Ambiguous matches are rejected at compile time. A callback taking
`const fungl::Event&` receives every event as a variant when used alone,
or acts as a fallback alongside typed handlers. Unhandled events keep
their default behavior. If a callback handles window events, including
through a fallback, call `window.close()` to accept a close request.

You can still pass a reusable `fungl::Overloaded` visitor as a single
argument. The multi-argument form uses the same inheritance-based
overload set. Wrap free functions or `final` functors in typed lambdas
when combining them with other handlers.

Use `sendEvent(event)` on the main thread to queue an event directly on a
particular window. Events queued by a typed handler wait until the next
`processEvents()` or `waitEvents()` call.

- [EventMouse](src/EventMouse.ixx) reports movement, button presses and
  releases with click counts, wheel scrolling, and window entry and exit.
  Movement uses window coordinates. For wheel events, positive `delta.x`
  scrolls right and positive `delta.y` scrolls up.
- [EventKeyboard](src/EventKeyboard.ixx) reports physical key positions
  named for a US keyboard, with `Pressed` and `Released` events. Repeated
  presses have `repeat` set. Each event captures the active modifiers and
  locks in `modifiers`, an `EnumFlags<EventKeyboard::Modifiers>`. With
  `using enum fungl::EventKeyboard::Modifiers;`, the check
  `key.modifiers.test({Control, Super}, fungl::FlagMatch::Any)` matches
  either key, even when other modifiers are active. Left and right keys
  share a flag.
  `character` holds the key's unshifted character under the active layout,
  or zero if it produces none. Use it for shortcuts and key labels.
  Non-Latin layouts report Latin letters, a French number row reports
  digits, and browsers report the modified character.
  `key.shortcutLabel()` formats a UTF-8 label using that character or the
  physical key name when unavailable. It includes modifiers such as Ctrl,
  Shift and Cmd (Super outside Apple platforms) and omits locks. Use
  `EventText` for insertion.
- [EventDrop](src/EventDrop.ixx) reports a drag to its target window.
  Between `Began` and `Completed`, handle `Moved`, `File` and `Text` in
  delivery order. `position` uses window units. Files carry an owned
  filesystem `path` and text carries an owned UTF-8 `text`. A drag that
  ends without either payload reports `Cancelled`. Browser files may
  arrive asynchronously. Include `EventDrop` in exhaustive event visitors.
- [EventText](src/EventText.ixx) carries committed UTF-8 `text` with the
  keyboard layout and any input method applied. It is off by default. Call
  `setTextInput(true)` to receive it, which shows the on-screen keyboard on
  touch devices.
- [EventTextEditing](src/EventTextEditing.ixx) replaces the current IME
  preview with an owned UTF-8 string. `start` is the zero-based cursor
  position or selection start, or `std::nullopt` if unknown. `length` is
  zero when there is no selection. Both count Unicode code points.
  Empty `text` clears the preview. On `EventText`, clear any preview and
  insert only the committed text. Process updates, keys and commits in
  arrival order for each window. Some input methods handle the preview
  themselves and deliver only commits.
- [EventGamepad](src/EventGamepad.ixx) identifies a controller by `device`.
  Every open window receives connections, disconnections and remappings.
  New windows also receive a connection for each already open controller.
  Only the focused window receives button and axis events. A window can
  [restore held controls](#held-controls-after-focus-changes) when it gains
  focus. Stick values range from −1 to 1 and triggers from 0 to 1.
- [EventTouch](src/EventTouch.ixx) reports presses, motion, releases and
  cancellations. Track contacts by `device` and `finger`. Each event includes
  `pressure`, `position` and `delta`. Coordinates use window units and can
  extend outside the window.

When handling both mouse and touch, ignore events marked `synthetic` to
avoid acting twice on one gesture. If a pen generates both streams, fungl
keeps the mouse events and marks the touch events as duplicates.

### Gamepad information

Use `window->gamepadInfo(device)` to check which controls a player can use
before they press a button or move a stick. Pass the ID from a `Connected`
or `Remapped` event, or from `window->input().gamepads()`.

```cpp
using Pad = fungl::EventGamepad;

for (const auto device : window->input().gamepads())
{
    if (const auto info = window->gamepadInfo(device))
    {
        const bool stick = info->hasAxis(Pad::Axis::LeftX) && info->hasAxis(Pad::Axis::LeftY);
        const bool launch = info->hasButton(Pad::Button::South);
        std::cout << std::format("{} ({}) | left stick {} | launch {}\n", info->name, device, stick, launch);
    }
    else if (info.error().code != fungl::ErrorCode::GamepadNotConnected)
    {
        std::cerr << info.error().message << '\n';
    }
}
```

[GamepadInfo](src/GamepadInfo.ixx) owns its name and the lists of mapped
`buttons` and `axes`. The name is empty if the system supplies none.
`rumble` and `triggerRumble` report support for each kind of feedback.
Query again after a remap to get the new layout. Earlier snapshots remain
valid even after unplugging.

Windows share live devices but dispatch events separately. A controller
can disappear while its ID is still in a window's input state.
`ErrorCode::GamepadNotConnected` covers unknown or disconnected IDs and
closed windows. A failure reading device properties returns
`ErrorCode::GamepadQueryFailed`. For an example, see how
[Meteor Courier](example/meteorcourier/main.cpp) checks its bindings.

### Gamepad rumble

Call `window->gamepadRumble(device, effect)` once per impact. Use the ID
of the controller that should vibrate. The call checks the live device's
`rumble` capability before starting the motors. A pad with only
`triggerRumble` support cannot play this effect.

```cpp
using namespace std::chrono_literals;

constexpr fungl::GamepadRumble hit{.lowFrequency = 0.7F, .highFrequency = 0.3F, .duration = 120ms};
const auto result = window->gamepadRumble(device, hit);

if (!result && result.error().code != fungl::ErrorCode::GamepadRumbleUnsupported
    && result.error().code != fungl::ErrorCode::GamepadNotConnected)
{
    std::cerr << result.error().message << '\n';
}
```

[GamepadRumble](src/GamepadRumble.ixx) takes two independent motor strengths
from 0 to 1 and a duration from 0 to 65,535 milliseconds. A new effect
replaces the previous one on that controller, even across windows. Call
`window->gamepadRumble(device, {})` to stop early. A zero duration or two
zero strengths also stop the motors. Keep processing events while the
effect plays so the motors stop on time.

Nonfinite strengths and out-of-range values return `InvalidOperation`
and leave the active effect alone. The same connection and query errors
as [gamepad information](#gamepad-information) apply. An unsupported
controller returns `GamepadRumbleUnsupported`. A controller that reports
support can still reject a command with `GamepadRumbleFailed`.
[Meteor Courier](example/README.md#action-bindings) keeps playing even
if a controller disconnects or cannot rumble.

### Querying input state

After `processEvents()` or `waitEvents()`, read the window's
[InputState](src/InputState.ixx). No event handler is required.

```cpp
using Key = fungl::EventKeyboard::Key;
using Mouse = fungl::EventMouse::Button;
using Pad = fungl::EventGamepad;

const auto& input = window->input();
const bool running = input.held(Key::LeftShift);
bool jump = input.pressed(Key::Space);
const bool finishDrag = input.released(Mouse::Left);
const auto cursor = input.mousePosition();
const auto motion = input.mouseDelta();
const auto scroll = input.wheelDelta();

for (const auto device : input.gamepads())
{
    jump = jump || input.pressed(device, Pad::Button::South);
    const float steering = input.axis(device, Pad::Axis::LeftX);
    // Apply steering to the player using this controller.
}
```

`held()` reports whether a key or button is down. `pressed()` and
`released()` report transitions during the current poll or wait. Reading
them leaves them set. A quick tap can set both while leaving `held()`
false. Key repeats do not count as new presses. The next poll or wait
on that window clears both transitions, even if it times out. If you run
[fixed simulation steps](#fixed-step-simulation), save commands across
polls until an update can consume them.

To inspect all matching controls, use these read-only spans. Each one
contains the same enum values you pass to the single-control queries.

| Controls | Currently held | Pressed this frame | Released this frame |
| --- | --- | --- | --- |
| Keyboard | `keysHeld()` | `keysPressed()` | `keysReleased()` |
| Mouse | `mouseButtonsHeld()` | `mouseButtonsPressed()` | `mouseButtonsReleased()` |
| Gamepad | `gamepadButtonsHeld(device)` | `gamepadButtonsPressed(device)` | `gamepadButtonsReleased(device)` |

Each control appears once per list. Pressed and released lists follow the
order of the first matching transition this frame. Held controls follow
press order, with a released and re-pressed control moving to the end.
Controls restored together on focus gain have no implied press order.
Loop over `input.gamepads()` to check every controller. An unknown device
returns empty spans.

The mouse queries return `fungl::Point` values. `mousePosition()` keeps
the latest position from motion, button or wheel events in window units
from the top left. It starts at `{0, 0}`. `mouseDelta()` sums reported
motion, including relative motion, and `wheelDelta()` sums scrolling
with positive values to the right and up. Both include fractional amounts
and emulated events. Each poll or wait resets both deltas, as does losing
focus. The last position persists.

Keyboards share one set of keys and mice share one set of buttons,
including emulated mouse buttons. A control stays held until every device
has released it. SDL can report a release under another ID than its press,
for example when relative mouse mode changes, so a release that matches no
press ends another device's hold. Gamepad queries take a device ID from
`gamepads()` or `EventGamepad::device`. Each axis keeps its last reported
value. Unknown controls and missing devices return false or zero.

For each controller, `gamepadAxesActive(device)` and
`gamepadAxesChanged(device)` return read-only spans of
[`GamepadAxisState`](src/GamepadAxisState.ixx). Each entry pairs an
`EventGamepad::Axis` with its latest `float` value.

- `gamepadAxesActive(device)` lists nonzero axes in activation order.
  A held stick stays active across frames.
- `gamepadAxesChanged(device)` lists each axis once, in order of its
  first change during the current poll or wait. Repeated identical
  readings do not count. A stick that moves and returns to center in
  one poll appears here with value zero.

```cpp
for (const auto device : input.gamepads())
{
    for (const auto& [axis, value] : input.gamepadAxesChanged(device))
    {
        std::cout << device << " axis " << static_cast<int>(axis) << " = " << value << '\n';
    }
}
```

To suppress drift, set [gamepad dead zones](src/GamepadDeadZones.ixx)
when creating a window. Each threshold defaults to zero, which leaves
the original readings unchanged.

```cpp
auto window = fungl::Window::create({
    .gamepadDeadZones = {
        .leftStick = 0.2F,
        .rightStick = 0.15F,
        .leftTrigger = 0.05F,
        .rightTrigger = 0.05F,
    },
});
```

Each stick uses the distance from its center, preserving direction.
Each trigger uses its own travel. Values at or below the threshold
become zero. The remaining travel scales linearly to full strength.
For example, with a threshold of 0.2, a stick tilted 0.6 of the way
reports a magnitude of 0.5. [Meteor Courier](example/meteorcourier/main.cpp)
uses this for steering.

`axis()`, `gamepadAxesActive()` and `gamepadAxesChanged()` use the filtered values.
Drift inside the dead zone produces no changes. Moving one stick axis can
change both filtered components. `EventGamepad::value` still reports the
original normalized reading.

Each gamepad follows the window defaults until you override them for
its device ID. Read the defaults with `window->input().getGamepadDeadZones()`
and change them with `window->setGamepadDeadZones(zones)`. To adjust one
stick, copy the device's effective settings first. An override sets all
four thresholds for that device in this window.

```cpp
auto zones = window->input().getGamepadDeadZones(device);
zones.leftStick = 0.25F;

if (auto result = window->setGamepadDeadZones(device, zones); !result)
{
    std::cerr << result.error().message << '\n';
}
```

Use `window->input().hasGamepadDeadZoneOverride(device)` to check for
an override. Passing `{}` as the device settings disables filtering.
Call `window->clearGamepadDeadZones(device)` to follow the current window
defaults again. You can set an override before the first event. It survives
focus changes and remapping and expires when the device disconnects.

A standalone `InputState` supports the same operations. Thresholds must
be finite, at least zero and less than one. An invalid update leaves
settings and readings intact. Setting or clearing dead zones immediately
recalculates affected axes from their last readings and records any
changes this frame.

For an example of [keyboard and gamepad action bindings](example/README.md#action-bindings),
see [Meteor Courier's controls](example/meteorcourier/Controls.cpp).
The game reads one [action snapshot](example/meteorcourier/Actions.h)
after polling. Held keys, D-pad buttons and filtered stick axes steer the
ship. Presses from the keyboard or any connected pad can launch or pause
a flight. A quick tap still counts if the control is released before the
poll finishes. The example keeps its [bindings](example/meteorcourier/Bindings.h)
and choice of steering gamepad outside the window's event pump.

`input.touches()` returns a read-only span of active fingers. Each
[TouchState](src/TouchState.ixx) holds the latest `position` and
`pressure`, the accumulated movement `delta` and the `synthetic` flag.
Position and movement use window units. Each poll or wait resets the
deltas to zero while keeping stationary fingers active.

For example, draw a circle under each finger and vary its radius with
pressure. Skip emulated touches if you already handle the mouse.

```cpp
for (const auto& contact : input.touches())
{
    if (!contact.synthetic)
    {
        window->draw(fungl::Circle{.center = contact.position, .radius = 4.0F + 12.0F * contact.pressure});
    }
}
```

To follow a finger across frames, keep its `device` and `finger` IDs.
`input.touch(device, finger)` returns a copy of that contact or
`std::nullopt` if it is inactive. Use `input.pressed(device, finger)`,
`input.released(device, finger)` and `input.canceled(device, finger)`
to check which transitions occurred during this poll or wait.

[Scene Editor](example/sceneeditor/SceneEditor.cpp) tracks the first two
fingers on the same device to move, resize and rotate a sprite. When a
finger lifts, it reads the remaining contacts with `input.touch()` and
maps them back to the sprite's local coordinates. This lets another
finger take over without a jump.

`touchesPressed()`, `touchesReleased()` and `touchesCanceled()` return
read-only spans of `TouchState` snapshots. A quick tap appears in both
the press and release lists even after it has left `touches()`. Each
list keeps every occurrence in order, including repeated taps with the
same IDs. A cancellation counts separately from a release.

```cpp
// Draw one marker per press, including taps that already ended.
for (const auto& press : input.touchesPressed())
{
    window->draw(fungl::Circle{.center = press.position, .radius = 6.0F});
}
```

Snapshots keep the position and pressure reported at the transition.
A press starts with zero delta. A release or cancellation keeps the
motion accumulated for that finger during the frame. The next poll or
wait clears the lists. Losing focus clears active touches and all three
lists without generating cancellations.

Events update state just before their callbacks run, including events
queued with `sendEvent()`. Losing focus clears keys, buttons and axes
without generating releases. Disconnecting or remapping a gamepad clears its
controls. A closed window returns neutral input. The reference from
`input()` is valid while the window stays open. Copy the state to keep a
snapshot. Finish iterating input spans and `gamepads()` before processing more events.

### Held controls after focus changes

By default, controls stay neutral after focus loss until new input arrives.
To pick up held directions when the player returns, opt in at window creation.

```cpp
auto window = fungl::Window::create({.restoreHeldInput = true});
```

When focus returns, the window restores the keys, mouse buttons and
gamepad controls reported by SDL. It applies its own gamepad dead zones
before calling your `Focused` handler. You can read `held()`, `axis()` and
the active lists there. Restoration generates no input callbacks, presses,
releases or changed axes. Later events still count, even in the same poll.
Use `held()` for movement and `pressed()` for commands, as in
[Meteor Courier](example/meteorcourier/Controls.cpp).

Some systems clear keyboard or mouse state when you switch away. You may
need to press those controls again. On macOS and in the browser, the
[SDL overlay](cmake/ports/sdl3/fix-key-repeat-after-focus.patch) ignores an
automatic repeat if SDL cleared the key on focus loss and text input is
inactive. This keeps a held launch key from resuming a paused game.
SDL reports keys and mouse buttons
without device IDs at focus gain, so the next matching release clears a
restored control unless another known device holds it. Mouse buttons
require mouse focus. Restoration leaves touch contacts, motion and
scrolling alone.

For a custom event stream, create a `fungl::InputState`, call `beginFrame()`
once per update and pass each event to `handleEvent()` in order. A
`Focused` event supplied by the app, including through `sendEvent()`,
doesn't sample hardware. Use `input.restoreHeld(snapshot)` on a standalone
state to replace held keys, mouse buttons and connected gamepad readings
and clear their transitions. It keeps the destination's device list and
filters raw axes using the destination's dead zones.

### Waiting for events

Use `processEvents()` for continuous animation. For a tool that only redraws
when something changes, present the first frame and then call `waitEvents()`.
It waits for activity, drains the shared queue and dispatches the calling
window's events just like `processEvents()`. Both run on the main thread.

Omit the timeout to wait indefinitely. Pass a `std::chrono::milliseconds`
duration to limit the wait. Zero and negative durations poll immediately.
[Pixel Painter](example/pixelpainter/main.cpp) waits until input arrives or its
export message expires. [Text Editor](example/texteditor/main.cpp) waits for
the next caret blink and drops the timer when the caret is offscreen, the
window loses focus or an input method is showing a steady caret.

```cpp
const auto ready = window->waitEvents(std::chrono::milliseconds{500});

if (!ready)
{
    std::cerr << ready.error().message << '\n';
    return 1;
}

if (!*ready && window->isOpen())
{
    // The timeout elapsed.
}
```

The result is `std::expected<bool, fungl::Error>`. A successful `true`
means there was activity, including a wake or a native event with no typed
handler. A timeout or a call on a closed window returns `false`. Check
`isOpen()` after dispatch because an event may have closed the window.

All windows share one event queue. Pending work for **any** open window
prevents sleeping. Wait on one window, then call `processEvents()` on
the others to deliver their queued events before waiting again.

To wake the main thread from a worker, publish the result using your own
synchronization, then call the static `fungl::RenderWindow::wakeEventLoop()`.
It returns `std::expected<void, fungl::Error>` and needs no window reference.
A wake stays queued until the next poll or wait, even if posted before the
wait begins. Several wakes may be drained together. Check for completed
work after each dispatch. A wake carries no data and calls no event handler.
When fungl's video subsystem is inactive the call does nothing.
For file reads, [`AssetLoader`](#background-asset-loading) handles both
synchronization and the wake.

### Handling unrecognized events

Use `setUnhandledEventHandler()` to pass events that fungl does not
translate to another library. The callback receives a borrowed
[`fungl::NativeEvent`](src/NativeEvent.ixx). Call `as<T>()` to obtain a
`const T*` when the backend supplies that exact type. It returns
`nullptr` for a different type, so an adapter can safely skip events
from a backend it does not support.

For example, an integration can supply its own event type and receiver.

```cpp
template <typename T>
auto forwardEvents(fungl::RenderWindow& window, void (*receive)(const T&)) -> void
{
    window.setUnhandledEventHandler([receive](const fungl::NativeEvent& native)
    {
        if (const auto* event = native.as<T>())
        {
            receive(*event);
        }
    });
}
```

Keep backend headers in the integration. For the current SDL3 backend,
use a receiver taking `const SDL_Event&` with the matching SDL3 headers.
The rest of the application can continue to use `import fungl;` alone.

The most recent registration applies to the shared queue, whichever window
polls or waits. Pass `nullptr` to clear it. Moving the registering window
preserves the registration and closing it removes the registration.
Recognized event types stay with fungl even when no typed handler is installed.

The fallback runs once per unrecognized event on the main thread, while
fungl drains the queue and **before** it dispatches queued typed events. The
event and its pointer payloads are borrowed. Copy any data you need later
and leave polling and waiting to the main loop. The callback can return
`void` or `std::expected<void, fungl::Error>`. Failures propagate to the
poll or wait that invoked it, and exceptions become `EventHandlerFailed`.

## Window events

`EventWindow` reports changes to a window. `processEvents()` delivers them in
arrival order with input.

- `Closed` is a close request.
- `Resized` means `size()` changed.
- `Moved` reports a position change. `DisplayChanged` identifies a move to
  another display. On `DisplaysChanged`, refresh the list and work areas
  for all windows.
- `Focused` and `LostFocus` report keyboard focus. See [held controls after focus changes](#held-controls-after-focus-changes).
- `RedrawRequested` asks for a frame during a [live resize](#rendering).
- `Minimized` and `Maximized` follow the window's state. `Restored` brings it back from either.
- `Shown` and `Hidden` report visibility.
- `EnteredFullscreen` and `LeftFullscreen` report fullscreen changes.
- `ScaleChanged` means `displayScale()` changed. `pixelDensity()` may have changed with it.
- `SafeAreaChanged` means `safeArea()` changed.
- `Backgrounding`, `Backgrounded`, `Resuming` and `Resumed` report
  application transitions to every window on platforms that send them.
  Held input is cleared. Pause audio and simulation, skip drawing in the
  background and reset elapsed time on resume. See [Meteor Courier](example/meteorcourier/main.cpp).
  Events run when the application pumps the queue. A device can suspend
  the process before then, so save important changes as you go.

The events carry no payload, so ask the window for its new state. A handler that
accepts `EventWindow` must still call `close()` on `Closed`.

`setFullscreen()` is a request. `EnteredFullscreen` and `LeftFullscreen` report
the change once the window system has made it.

```cpp
window->handleEvent(
    [&window](const fungl::EventWindow& event)
    {
        if (event.type == fungl::EventWindow::Type::Closed)
        {
            window->close();
        }
        else if (event.type == fungl::EventWindow::Type::ScaleChanged)
        {
            if (const auto scale = window->displayScale())
            {
                std::println("Display scale: {}", *scale);
            }
        }
    });
```

In a browser, `Hidden` and `Shown` report the tab's visibility. Browsers stop
animation frames for a hidden tab and `display()` waits for one, so the loop
pauses there. `Hidden` then arrives together with `Shown` when the tab returns.

### Scale and safe area

`size()` and pointer events use window units, and a high-density screen has more
than one pixel per unit.

- `pixelDensity()` is the number of pixels per window unit. Use it for
  [text at display scale](#text-at-display-scale).
- `displayScale()` is the pixel density times the user's display scaling. Use it to size content.
- `safeArea()` is the `Viewport` clear of notches, rounded corners and system bars.

Each returns `std::expected`. A closed window reports zero or an empty area.

`safeArea()` is in window units, like pointer events. With a
[`logicalSize` layout](#moving-the-view), map its corners through
`viewMapping()` before using them as layout coordinates. Without one, pass it
to a `RenderScope` as the viewport.

```cpp
if (const auto area = window->safeArea())
{
    const fungl::RenderScope safe{*window, {.viewport = *area}};
    window->draw(healthBar);
}
```

## Sound effects

Link `fungl::audio` and import `fungl.audio` for short effects. Open the
default playback device once on the main thread and keep it alive while
sounds play. A window works even if audio initialization fails.
[Meteor Courier](example/meteorcourier/main.cpp) waits until the player
launches the ship and continues silently if the device is unavailable.

```cpp
import std;
import fungl;
import fungl.audio;

// Call this once for each pickup, even if a previous sound is still playing.
auto playPickup(fungl::audio::AudioDevice& device, const fungl::audio::Sound& pickup) -> void
{
    if (auto result = device.play(pickup, 0.5F); !result)
    {
        std::cerr << result.error().message << '\n';
    }
}
```

Before the loop, call `fungl::audio::AudioDevice::create()` and
`fungl::audio::Sound::create("pickup.wav")`. Both return `std::expected`.
When both succeed, pass the values to `playPickup(*device, *pickup)`.

[`Sound::create`](src/audio/Sound.ixx) accepts a file path or a
`std::span<const std::byte>` containing a trusted WAV asset.
[`Sound::fromSamples`](example/meteorcourier/Effects.cpp) takes mono floats
in `[-1, 1]` and a sample rate in Hz. Both copy or decode the input into
shared, immutable stereo samples at 48 kHz. You can release the input
immediately and reuse the same sound across devices.

Each successful `play()` returns a [`Playback`](src/audio/Playback.ixx).
Copies control the same instance. Dropping the handle lets it finish.
The mixer keeps the samples alive even if the original `Sound` goes away.
Call `setVolume()` with a linear gain from 0 to 1, or `stop()` to end the
instance. Changes apply to future blocks. Audio already sent to the hardware
can still be audible. Use `pause()` and `resume()` to keep your position.
While paused, `paused()` is true and `playing()` is false. Both are false
after the last frame, a stop or device shutdown. An ended instance ignores
`resume()` and returns `InvalidOperation` from `setVolume()`. Moving a device
transfers its active and paused playbacks.

For offline mixing, construct a [`fungl::audio::Mixer`](src/audio/Mixer.ixx)
and call `play()` as above. Each `mix()` replaces a span of left/right
`std::array<float, 2>` frames with the next block, clamping the sum to
`[-1, 1]` and filling unused frames with silence. Use the mixer from one
thread at a time. The [mixer tests](test/Mixer.test.cpp) run without a
window or audio device.

## Streaming music

Use `playMusic()` on an [`AudioDevice`](src/audio/AudioDevice.ixx) or an
offline [`Mixer`](src/audio/Mixer.ixx) to stream a local WAV. Each has one
music track and any number of effects. A successful start replaces the
previous track. If opening or buffering the new file fails, the previous
track keeps playing. [`MusicOptions`](src/audio/MusicOptions.ixx) defaults
to one pass at full volume.

```cpp
import std;
import fungl;
import fungl.audio;

auto startMusic(fungl::audio::AudioDevice& device, const std::filesystem::path& path)
    -> std::expected<fungl::audio::Playback, fungl::Error>
{
    if (auto result = device.setMusicVolume(0.5F); !result)
    {
        return std::unexpected{std::move(result.error())};
    }

    if (auto result = device.setEffectsVolume(0.8F); !result)
    {
        return std::unexpected{std::move(result.error())};
    }

    return device.playMusic(path, {.loop = true});
}
```

Keep the returned playback handle to pause, resume or stop the track.
Call `updateMusic()` on the same device **once per frame** to read ahead.
Use a timed event wait while streaming if your application normally sleeps
until input arrives. For offline mixing, refill before each block.

```cpp
if (auto updated = device.updateMusic(); !updated)
{
    std::cerr << updated.error().message << '\n';
}
```

Keep device operations, including updates, moves and destruction, on the
main thread. File I/O and conversion run there. The device callback consumes
up to 16,384 queued stereo frames at 48 kHz (about 341 ms). If the queue
runs dry, effects continue and music resumes at the next frame after a
refill. A decoding error ends the track and returns `SoundLoadFailed` from
the update. An update with no track is safe.

Both volume controls accept linear gains from 0 to 1. Each gain multiplies
the individual playback volume before the mixer sums and clamps the samples.
The settings apply to current and future sounds. Muting leaves the cursor
running. Use `stopEffects()` to end effects while music continues, or
`stopAll()` to end both.

The [decoder](src/audio/MusicStream.cpp) accepts WAV files with 1–8 channels
at 8–384 kHz. In a browser, open audio on a user action and supply a path
in the page's virtual filesystem. The [Meteor Courier example](example/README.md#stream-a-local-wav)
uses `--music track.wav` on desktop or **B** to choose a local WAV in the
browser. The browser stores the selected file in memory separately from
the bounded playback queue.

## Microphone capture

Link `fungl::audio` and import `fungl.audio`. Opening a window or playing
a sound leaves the microphone off. After a user action, call
[`Microphone::create()`](src/audio/Microphone.ixx) to start recording from
the default input. For a device picker, call `Microphone::devices()`, show
each [device's name](src/audio/RecordingDevice.ixx) and pass the chosen
device to `create(device)`. Enumeration keeps the audio subsystem alive
without starting a recording. Both operations return `std::expected`.

Use the microphone on the main thread. Keep pumping events and call
`read()` regularly while holding the talk key. The following function
reads up to 20 ms of audio without waiting for the buffer to fill.

```cpp
import std;
import fungl;
import fungl.audio;

auto readVoice(fungl::audio::Microphone& mic, auto&& consume) -> void
{
    std::array<float, 960> buffer;
    const auto result = mic.read(buffer);

    if (!result)
    {
        std::cerr << result.error().message << '\n';
        mic.close();
        return;
    }

    if (result->count || result->dropped)
    {
        consume(std::span<const float>{buffer}.first(result->count), result->dropped);
    }
}
```

Samples are mono floats in `[-1, 1]` at 48 kHz. The caller owns the buffer.
Only the first `count` entries are written, oldest first. Zero means no
samples are ready. Drain additional blocks if a read fills the buffer.
The microphone holds at most 24,000 samples (half a second). On overflow
it keeps the newest samples and reports the number discarded in `dropped`
on the next read. Even an empty read clears that counter.

Call `close()` on release, cancellation or focus loss. Closing or destroying
the microphone ends its callback and discards unread samples. A reported
disconnect or conversion failure closes the input on the next read and
returns `AudioCaptureFailed`. Reading a closed microphone returns
`InvalidOperation`. Playback on an `AudioDevice` can continue throughout.

A microphone opened with `create()` moves to the new default input if its own
disappears, and closes once no input is left. `create()` also returns
`AudioCaptureFailed` then. Some audio drivers, such as ALSA on Linux, do not
report a new default, so a lost input stays silent while another one exists.
Choose one from `Microphone::devices()` in that case.
See [Push to Talk](example/pushtotalk/PushToTalk.cpp) for a live meter,
simultaneous test tone and replay on release.

For voice chat, have `consume` pass each block and any gap to a communications
library before the buffer goes out of scope. Copy samples if queuing them.
Leave encoding, networking, echo cancellation and continuous playout to
that library. For a complete incoming voice message, pass the decoded mono
samples and their rate to `Sound::fromSamples` and play the result as a
[sound effect](#sound-effects).

### Microphone permissions

- On macOS, include [`NSMicrophoneUsageDescription`](https://developer.apple.com/documentation/bundleresources/information-property-list/nsmicrophoneusagedescription)
  in the app's property list. The standalone example embeds its
  [usage description](example/pushtotalk/Info.plist) in the executable.
- On Android, declare [`RECORD_AUDIO`](https://developer.android.com/media/platform/mediarecorder#permission)
  in the host application's manifest and obtain runtime permission.
- In a browser, serve over HTTPS or localhost. Permission can resolve
  after `create()` succeeds. While waiting, reads return no samples.
  A refusal surfaces on `read()`. Close the microphone even if the prompt
  is still open. If the prompt takes focus, press the talk key again after
  returning to the page.

## Fixed-step simulation

Use [`fungl::FixedStepClock`](src/FixedStepClock.ixx) to run simulation
updates at a steady rate while drawing once per frame. Construct it with
the number of updates per second and the most updates to run in one frame.
The defaults are 60 and 8. Both settings have a minimum of one.

For example, at 100 Hz each update covers 10 ms. After 25 ms, the clock
returns two steps and an interpolation fraction of 0.5.

```cpp
using namespace std::chrono_literals;
fungl::FixedStepClock simulation{100, 4};
fungl::Point previous{};
fungl::Point current{};
constexpr fungl::Point velocity{.x = 100}; // units per second

// Once per frame, after polling input
const auto frame = simulation.advance(25ms);
const auto seconds = static_cast<float>(simulation.step().count());

for (int i = 0; i < frame.steps; ++i)
{
    previous = current;
    current += velocity * seconds;
}

const auto position = fungl::Lerp(previous, current, static_cast<float>(frame.interpolation));
// Draw at x = 1.5. The next simulation step starts at x = 2.
```

In a live loop, keep the clock and both positions across frames. Sample
`std::chrono::steady_clock::now()` once per frame and pass the difference
from the previous sample to `advance()`. It accepts `std::chrono::nanoseconds`
and returns a [`FixedStepFrame`](src/FixedStepFrame.ixx).

- `delta` is the elapsed duration before limiting catch-up. Negative input
  counts as zero. Use `step()`, a `std::chrono::duration<double>`, for each update.
- `steps` can be zero. After a stall the clock discards whole steps beyond
  the limit. It keeps the fraction left over, so the stall creates no backlog.
- `interpolation` ranges from zero up to, but excluding, one. Blend the last
  two simulation states for drawing. Keep collision checks on the current state.

Call `pause()` to freeze the fraction. While `paused()` is true, `advance()`
returns zero elapsed time and no steps. Keep sampling while paused, or
take a fresh time sample when you `resume()` so the next interval excludes
the pause. Use `reset()` to clear the fraction without changing the pause state.
The clock never sleeps. Keep any frame limit in the presentation loop.

Poll once per frame. Queue one-shot commands until the first update, then
consume them once. Use the latest held state for every step. [Falling Sand](example/fallingsand/Brush.cpp)
keeps quick taps in order. [Meteor Courier](example/meteorcourier/Simulation.cpp)
collects pickups and impacts across all steps before playing feedback.

## Vector math

Use [`fungl::Point`](src/Point.ixx) for both positions and 2D vectors.
Subtract two positions to get a displacement. Add a displacement to move
a position. For example, this step moves at most 2.5 units toward a target
and stops at the target if it is closer.

```cpp
fungl::Point position{.x = 10, .y = 10};
constexpr fungl::Point target{.x = 13, .y = 14};
const auto offset = target - position;          // (3, 4)
position += fungl::ClampLength(offset, 2.5F);   // (11.5, 12)
```

Here `fungl::Length(offset)` is 5 and `fungl::Normalize(offset)` gives
the direction (0.6, 0.8). You can add, subtract and negate vectors,
multiply by a scalar on either side, or divide by a nonzero scalar.
The compound forms are `+=`, `-=`, `*=` and `/=`. Both coordinates default to zero.

| Operation | Result |
| --- | --- |
| `fungl::Length(v)`, `fungl::Distance(a, b)` | The length of a vector or the straight-line distance between two positions. |
| `fungl::LengthSquared(v)`, `fungl::DistanceSquared(a, b)` | The corresponding squared values. Compare with a squared radius to skip the square root. |
| `fungl::Normalize(v)` | A unit vector in the same direction. A zero vector stays zero. |
| `fungl::ClampLength(v, limit)` | Shortens vectors longer than the limit, preserving direction. A nonpositive limit returns zero. |
| `fungl::Dot(a, b)` | The scalar product `a.x * b.x + a.y * b.y`. Perpendicular vectors give zero. |
| `fungl::Cross(a, b)` | The signed value `a.x * b.y - a.y * b.x`. Turning from right to down is positive in window coordinates. |
| `fungl::Lerp(a, b, t)` | Interpolates each coordinate. Values of 0 and 1 give the endpoints. Values outside that range extrapolate. |

The squared measurements use `float` arithmetic. Use `Length` and `Distance`
when squaring a component could overflow or underflow. [Meteor Courier](example/README.md#action-bindings)
uses `ClampLength` to cap diagonal speed while preserving a partial stick tilt.

## Bounds and hit tests

[`fungl::Bounds`](src/Bounds.ixx) stores the four floating-point edges of an
axis-aligned box. The left and top edges are inside. The right and bottom
edges are outside. A point on the vertical edge between two tiles belongs
to the tile on the right.

```cpp
constexpr fungl::Rectangle tile{.position = {8, 0}, .size = {8, 8}};
constexpr auto first = tile.bounds();
constexpr fungl::Bounds second{.left = 16, .top = 0, .right = 24, .bottom = 8};

static_assert(!first.contains({16, 4}));
static_assert(second.contains({16, 4}));
static_assert(!first.intersects(second));
```

Use `rectangle.bounds()` to get the outer box before drawing transforms.
It includes the corners even if a radius rounds them off. An inward outline
leaves the box unchanged. [Pixel Painter](example/pixelpainter/Painter.cpp)
uses these boxes for the canvas, swatches and buttons.

| Query | Result |
| --- | --- |
| `a.empty()` | True for zero or reversed spans on either axis, or any nonfinite edge. |
| `a.contains(point)` | True for points inside the box, including the left and top edges only. |
| `a.encloses(b)` | True when all of `b` fits inside `a`. Matching edges are allowed. |
| `a.intersects(b)` | True when the boxes share positive area. Touching edges and corners give false. |
| `a.intersection(b)` | The shared box, or `fungl::Bounds{}` if there is no overlap. |

Empty boxes contain no points and never count as enclosed or intersecting.
Keep both sides of a hit test in the same coordinate space. For a
[camera or viewport](#moving-the-view), first use `ViewMapping::toLocal`.
Pass the returned point to `contains`. If the mapping returns no point, the hit test fails.

## Drawing shapes

Use `clear(color)` to start a frame, `draw(shape)` to record each shape in
order, and `display()` to present the frame. Drawing captures the geometry
immediately, so you can reuse or change a shape before presenting it.

- [`Point{x, y}`](#vector-math) uses floating-point coordinates measured from the top left
  in the same units as `RenderTarget::size()` by default. A [fixed logical size](#moving-the-view)
  lets a drawing keep its own coordinates across resizes.
- `Color` uses RGBA components from 0 to 1, with alpha defaulting to 1.
- [`Line`](#line-edges-widths-and-caps) runs from `start` to `end` with
  flat ends by default. Its `thickness` defaults to 1 and is centered on the segment.
- `Circle` fills the area around `center` up to `radius`.
- `Ellipse` uses `center` and separate horizontal and vertical radii
  (`radiusX` and `radiusY`). With hard edges, both shapes use more segments
  as the radius grows, up to 1,024 around the perimeter.
- [`Arc`](#smooth-circles-ellipses-and-arcs) draws a circular stroke from
  `startAngle` through a signed `sweepAngle` in degrees.
- `Rectangle` takes a top-left position, an integer `Size` and a fill color.
  Set `radius` in window units to round all four corners. The radius
  defaults to zero and is capped at half the shorter side. Negative and
  nonfinite values keep the corners square. Use [`bounds()`](#bounds-and-hit-tests)
  for a rectangular hit test.
- `Triangle` takes three points and a fill color, or three `Vertex` objects
  for interpolated colors. To edit a vertex, use `triangle.vertices[i]`.

Shapes default to opaque white. Lines need positive length and thickness,
circles and ellipses need positive radii, and rectangles need positive
width and height. You can combine shapes in a single frame, for example
to draw a track with a circular handle.

```cpp
window->draw(fungl::Line{.start = {60, 80}, .end = {260, 80}, .thickness = 4});
window->draw(fungl::Ellipse{.center = {180, 96}, .radiusX = 18, .radiusY = 5, .color = {0, 0, 0, 0.4f}});
window->draw(fungl::Circle{.center = {180, 80}, .radius = 16, .color = {0.2f, 0.8f, 1}});
```

### Line edges, widths and caps

fungl defaults to `EdgeMode::Hard` on every backend. For an
[instrument panel](docs/instrument-antialiasing.md), set `EdgeMode::Smooth`
once on the panel's `RenderScope`. This reduces shimmer on moving tracks and
rotating indicators. You can still set `EdgeMode::Hard` on a pixel-aligned
line inside the panel.

```cpp
const fungl::RenderScope smooth{*window, {.edges = fungl::EdgeMode::Smooth}};
window->draw(fungl::Line{
    .start = {100, 100}, .end = {300, 250},
    .thickness = 1.5f, .color = {0, 1, 1, 0.8f},
    .cap = fungl::LineCap::Round,
    .units = fungl::StrokeUnits::Pixels,
});
window->draw(fungl::Line{
    .start = {80, 48}, .end = {240, 48},
    .edges = fungl::EdgeMode::Hard,
});
```

For lines, circles, ellipses, arcs, path strokes and path fills, the renderer
checks `edges` on the shape or path style first, then the draw state, then the
nearest enclosing scope with an explicit setting. For a single draw, use
`window->draw(line, {.edges = fungl::EdgeMode::Smooth})`. A `RenderList` or
scene resolves inherited edges on each draw, so two views can render the
same capture differently.

For smooth lines, the renderer scales the line's alpha by the fraction of
each pixel the stroke covers. This works on windows and render textures
without a multisampled target.

- `StrokeUnits::Local` scales the stroke and caps with the geometry.
  `StrokeUnits::Pixels` measures thickness in physical target pixels after
  model transforms, camera zoom, logical sizing and display scaling.
  The endpoints still follow the geometry.
- `LineCap::Flat` stops at each endpoint. `Square` and `Round` extend each
  end by half the thickness. A zero-length line draws nothing with any cap.
- `DrawList::triangles()` and scene bounds describe the local quad.
  They include cap extensions and use the numeric thickness in local units.
  A round corner or a fixed pixel width can give different visible bounds.
- Smooth edges, round caps and pixel widths use the built-in shape shader.
  See [custom shader compatibility](docs/shaders.md#fragment-shaders) and
  the [line benchmark](docs/instrument-antialiasing.md#smooth-lines).

### Reusable stroked paths

Link `fungl::vector` and import `fungl.vector` alongside `fungl`. Define a
symbol in local coordinates around its rotation point. Prepare the
[`Stroke`](src/vector/Stroke.ixx) once before the frame loop.

```cpp
import std;
import fungl;
import fungl.vector;

namespace fv = fungl::vector;

auto MakeTrackSymbol() -> std::expected<fv::Stroke, fungl::Error>
{
    fv::Path path;
    path.moveTo({0, -16}).lineTo({11, 10}).lineTo({0, 5}).lineTo({-11, 10}).close();
    return fv::Stroke::create(path, {
        .thickness = 2.0F,
        .color = {0, 1, 1},
        .join = fv::LineJoin::Round,
        .units = fungl::StrokeUnits::Pixels,
        .edges = fungl::EdgeMode::Smooth,
    });
}
```

After checking the result, draw it once per track. Here the symbol points
up at zero degrees. Each transform rotates it clockwise around the origin,
then places it on the scope.

```cpp
using Transform = fungl::Transform2D;
auto symbol = MakeTrackSymbol();

if (!symbol)
{
    std::cerr << symbol.error().message << '\n';
    return 1;
}

auto selected = *symbol;
selected.color = {1, 0.7F, 0.2F};

// Inside the frame loop
window->draw(*symbol, {.transform = Transform::translation({120, 80}) * Transform::rotation(35)});
window->draw(selected, {.transform = Transform::translation({240, 180}) * Transform::rotation(210)});
```

Copies and direct captures in a `RenderList` or [scene](docs/scene-graph.md)
share immutable local geometry. Each capture keeps its own color. Edit the
transform to move a retained symbol. Use `update` to change its color.
Call `Stroke::create` again to change the path or stroke style.

- [`Path::moveTo`](src/vector/Path.ixx) starts a separate contour.
  `lineTo` adds a straight segment. Use `quadraticTo` or `cubicTo` for
  [Bézier curves](#bezier-curves). Without an open contour, all three
  start one at the supplied endpoint. `close()` joins the last point to the
  first. Zero-length lines are ignored. Closing a two-point polyline
  draws the segment once.
- [`StrokeStyle`](src/vector/StrokeStyle.ixx) defaults to a white, one-unit
  stroke with flat caps, miter joins and inherited edges. Open ends accept
  the same [caps as lines](#line-edges-widths-and-caps). Choose `LineJoin::Round`
  for a curved corner or `Bevel` for a flat cut. `Miter` falls back to a
  bevel if the tip extends beyond `miterLimit` half-widths (default 4).
- Local widths transform with the path. Pixel widths and join angles
  are evaluated after projection with `StrokeUnits::Pixels`. Scene bounds
  enclose the nominal local stroke, so picking can include empty space.
- Adjacent segments share a join without blending twice. Separate contours
  and self-intersections blend in path order. All stroked paths use the
  [built-in analytic shader](docs/shaders.md#fragment-shaders).
- `Stroke::create` returns `ErrorCode::InvalidStroke` for a path with no
  usable segments, unrepresentable geometry or invalid style values.
  Use finite coordinates and colors, positive thickness and a finite
  miter limit of at least one.

### Bezier curves

Use one control point to bend a quadratic Bézier or two to steer a cubic
at both ends. For example, this path draws a turn followed by an S bend.
The last control of the quadratic, the shared endpoint and the first
control of the cubic lie on the same line, so the direction is continuous.

```cpp
fv::Path route;
route.moveTo({-80, 30})
     .quadraticTo({-60, -30}, {-20, -30})
     .cubicTo({20, -30}, {30, 30}, {70, 30});

auto trail = fv::Stroke::create(route, {
    .thickness = 1.5F,
    .color = {0, 1, 1},
    .cap = fungl::LineCap::Round,
    .units = fungl::StrokeUnits::Pixels,
    .edges = fungl::EdgeMode::Smooth,
});
```

Prepare the stroke once and draw it through different cameras. The
[renderer](docs/hybrid-retained-renderer.md#capture-local-geometry-once)
evaluates the curve at the target resolution. Changing zoom keeps the
trail 1.5 physical pixels wide. Use `StrokeUnits::Local` to scale its
width along with the path.

Caps and joins follow the curve tangents. A curve can return to its
start and still draw a loop. Call `close()` to join the ends. A curve
whose controls and endpoints all coincide contributes no geometry.

### Dashed strokes

Give the [route above](#bezier-curves) a repeating dash-dot pattern.
Each pair in `dashes` specifies a painted length followed by a gap.

```cpp
auto prediction = fv::Stroke::create(route, {
    .thickness = 2.0F,
    .color = {1, 0.7F, 0.2F},
    .cap = fungl::LineCap::Round,
    .units = fungl::StrokeUnits::Pixels,
    .edges = fungl::EdgeMode::Smooth,
    .dashes = {16, 9, 1, 9},
    .dashOffset = 4,
});
```

The first dash starts four units into its 16-unit length, leaving 12
units to draw. A negative offset moves backward through the pattern.
Spacing follows the centerline through corners and Bézier curves and
restarts at each `moveTo`. On a closed contour, a dash that crosses the
closing point uses the selected join there.

- Dash lengths and offsets use local path units. At 2× zoom the spacing
  doubles, while `StrokeUnits::Pixels` keeps the line above two pixels
  wide. Round and square caps extend half the width into each
  gap, so they can overlap at small scales.
- An empty pattern gives a solid stroke. An odd number of lengths repeats
  twice per cycle, so `{6}` is equivalent to `{6, 6}`. The
  [pattern](src/vector/DashPattern.ixx) owns its lengths. You can also
  construct it from an array or span of floats. Prepare a new stroke to
  change the pattern or offset.
- Use positive finite lengths and a finite offset. `Stroke::create` returns
  `ErrorCode::InvalidStroke` for invalid values or if splitting the path
  would exceed 1,048,576 intervals, including gaps and subdivisions at
  span boundaries. A valid path entirely inside a gap draws nothing.

### Path fills

Use [`Fill::create`](src/vector/Fill.ixx) to prepare an interior
from the same `fv::Path` you use for a [stroke](#reusable-stroked-paths).
For example, a second contour can cut a window in a track symbol.

```cpp
fv::Path track;
track.moveTo({0, -16}).lineTo({11, 10}).lineTo({0, 5}).lineTo({-11, 10}).close();
track.moveTo({0, -7}).lineTo({4, 2}).lineTo({-4, 2}).close();

auto symbol = fv::Fill::create(track, {
    .color = {0, 1, 1},
    .rule = fv::FillRule::EvenOdd,
    .edges = fungl::EdgeMode::Smooth,
});

if (!symbol)
{
    std::cerr << symbol.error().message << '\n';
    return 1;
}

window->draw(*symbol, {.transform = fungl::Transform2D::translation({120, 80})});
```

[`FillStyle`](src/vector/FillStyle.ixx) defaults to white and inherits
the edge mode from the draw or scope. Choose `EdgeMode::Smooth` for
anti-aliasing. The [fill rule](src/vector/FillRule.ixx) applies to all
contours together, including overlaps and self-intersections.

- `NonZero` (default) counts crossings in opposite directions with
  opposite signs. Reverse an inner contour to make a hole.
- `EvenOdd` fills regions with an odd number of crossings. A nested
  contour makes a hole in either direction.

Fills close each open contour without changing the path. A stroke of
that path still has open ends. A translucent fill blends once across
the whole region. Draw the stroke afterward for a visible border.

Copies, render lists and scenes share the prepared shape. Change
`color` on a copy to highlight one track. Scene bounds include holes
and empty corners. Both edge modes use a [built-in shader](docs/shaders.md#fragment-shaders).
Prefer compact symbols for [paths with many edges](docs/hybrid-retained-renderer.md#capture-local-geometry-once).
`ErrorCode::InvalidFill` reports nonfinite coordinates or colors,
unrepresentable bounds, invalid style values, excessive edge counts or a path with no
non-collinear contour.

### Gradients

Set `gradient` on a [fill](#path-fills) or [stroke](#reusable-stroked-paths).
For example, light the nose of the track symbol above and fade the
[route](#bezier-curves) as it leaves the radar center.

```cpp
auto light = fv::Gradient::linear({0, -16}, {0, 10}, {
    {0, {0.8F, 1, 1}},
    {0.4F, {0, 0.9F, 1}},
    {1, {0.1F, 0.2F, 1}},
});
auto contact = fv::Fill::create(track, {
    .rule = fv::FillRule::EvenOdd,
    .edges = fungl::EdgeMode::Smooth,
    .gradient = light,
});

auto trailFade = fv::Stroke::create(route, {
    .thickness = 2,
    .cap = fungl::LineCap::Round,
    .units = fungl::StrokeUnits::Pixels,
    .edges = fungl::EdgeMode::Smooth,
    .dashes = {8, 5},
    .gradient = fv::Gradient::radial({0, 0}, 90, {
        {0, {0, 1, 1}},
        {1, {0, 1, 1, 0}},
    }),
});
```

[`Gradient::linear`](src/vector/Gradient.ixx) takes a start and end point.
`Gradient::radial` takes a center and radius. Both use local path coordinates,
so the gradient moves, rotates and scales with the shape. One gradient
spans all contours, curves and dashes, even with a fixed pixel width.

- Each [stop](src/vector/GradientStop.ixx) pairs an offset with a color.
  Offsets 0 and 1 correspond to the two endpoints or the center and rim.
  Outside the stops the nearest color continues. Repeat an offset for a
  sharp transition. The last color at that offset wins.
- Colors interpolate with premultiplied alpha, so fading to transparent
  keeps the visible hue. The fill or stroke `color` multiplies the result.
  Change `color` on a copy to tint or dim it without rebuilding geometry.
- A gradient copies its stops from a braced list, array or span. Supply at
  least two stops with finite colors and nondecreasing offsets in [0, 1].
  Use finite coordinates and a positive, representable axis length or radius.
  Invalid styles return `InvalidFill` or `InvalidStroke` at creation.

### Measuring path updates

The [path benchmark](docs/path-benchmark.md) measures how much it costs
to move a retained contact, replace it with a prepared path or rebuild it.
It draws smooth primitives and tessellated paths side by side, then checks
both against the same reference. The [results](docs/path-benchmark.md#completed-frame-time)
cover Direct3D 12, Vulkan, Metal and WebGPU at 1080p, 1440p and 4K.
Build `fungl-path-benchmark` with a native or [WebGPU](#webgpu-benchmarks)
static test build. Pass `--check` to run just the image comparisons.

### Smooth circles, ellipses and arcs

Set `edges` on a shape, a draw or a whole instrument. A smooth circle or
ellipse uses one quad regardless of zoom. Its fill and inward outline share
the covered area of each pixel, even when both colors are translucent.

```cpp
const fungl::RenderScope smooth{*window, {.edges = fungl::EdgeMode::Smooth}};
constexpr fungl::Point center{240, 180};
window->draw(fungl::Circle{
    .center = center, .radius = 140, .color = {0, 0.1f, 0.08f},
    .outline = {.color = {0, 1, 0.6f, 0.6f}, .thickness = 0.75f},
});
window->draw(fungl::Ellipse{
    .center = {278.5f, 152}, .radiusX = 12, .radiusY = 5,
    .color = {0, 1, 0.6f, 0.4f},
});
window->draw(fungl::Arc{
    .center = center, .radius = 118, .startAngle = -120, .sweepAngle = 60,
    .thickness = 1.5f, .color = {0, 1, 0.6f},
    .cap = fungl::LineCap::Round, .units = fungl::StrokeUnits::Pixels,
});
```

Zero degrees points right. Positive sweeps turn clockwise and negative
sweeps turn counterclockwise. A sweep of at least one turn in either
direction draws one closed ring without caps. A zero sweep, nonpositive
radius or nonpositive thickness draws nothing.

An arc is centered on its radius. It uses the same thickness, cap and
unit defaults as a line. Use a full-turn arc for a ring that stays one
physical pixel wide as the camera zooms. Arc geometry and scene bounds
use the enclosing square for the whole ring, including room for the caps.
All arcs and smooth curves use the [built-in shader](docs/shaders.md#fragment-shaders).

### Outlines

`Triangle`, `Rectangle`, `Circle` and `Ellipse` have an `outline` member.
The outline extends inward from the edge, so the shape keeps its original
bounds. Thickness is measured in window units and defaults to zero.

```cpp
constexpr fungl::Outline border{.color = {1, 0.75f, 0.25f}, .thickness = 3};
window->draw(fungl::Rectangle{
    .position = {40, 40},
    .size = {160, 80},
    .color = {0.1f, 0.2f, 0.4f},
    .outline = border,
    .radius = 12,
});

window->draw(fungl::Circle{.center = {260, 80}, .radius = 40, .color = {0, 0, 0, 0}, .outline = border});
window->draw(fungl::Triangle{{320, 120}, {360, 40}, {400, 120}, {0, 0.5f, 1}, border});
```

The rectangle above has an outer radius of 12 and an inner radius of 9.
When the outline is at least as thick as the corner radius, the inner
corners are square.

For a gradient triangle, pass the `Outline` after the three vertices. The
gradient keeps its original coordinates. Use a transparent fill to draw
just the outline, as in the circle above. Translucent borders blend directly
with the background. If the outline consumes the entire interior, the shape
uses the outline color throughout.

## Images, textures and sprites

An `Image` owns editable pixels in CPU memory. `Texture::create` uploads a
snapshot of those pixels to the GPU. A `Sprite` draws all or part of that
texture. You can share one texture across sprites and windows.

```cpp
auto loadSprite(const std::filesystem::path& path) -> std::expected<fungl::Sprite, fungl::Error>
{
    auto image = fungl::Image::create(path);

    if (!image)
    {
        return std::unexpected{std::move(image.error())};
    }

    auto texture = fungl::Texture::create(*image);

    if (!texture)
    {
        return std::unexpected{std::move(texture.error())};
    }

    return fungl::Sprite{.texture = std::move(*texture), .position = {40, 60}};
}
```

Load the sprite once. After checking the result, call `window->draw(*sprite)`
in the frame loop. The sprite keeps the texture alive. Editing or destroying
the original image has no effect on the texture until you call `update`.
Create, update and release textures on the main thread, including the last
sprite or draw list that holds a copy.

### Background asset loading

For paths that work from any launch directory, see
[packaged assets and per-user settings](docs/asset-locations.md).

Use [`fungl::AssetLoader`](src/AssetLoader.ixx) to read a regular file while the
game keeps drawing. Each native loader owns one worker. It opens the file,
reads the bytes, publishes the result and calls `RenderWindow::wakeEventLoop()`.
The main thread decides when to decode the bytes and upload the texture.

For example, keep drawing an existing `fungl::Sprite ship` while its
replacement loads. In a function returning `std::expected<void, fungl::Error>`,
start the request once and call `pollShip()` after each `processEvents()` or
timed `waitEvents()`. A failed load leaves the current texture in place.

```cpp
// Run once, keeping the loader alive across frames.
auto loader = fungl::AssetLoader::create();

if (!loader)
{
    return std::unexpected{std::move(loader.error())};
}

if (auto started = loader->load("ship.png"); !started)
{
    return std::unexpected{std::move(started.error())};
}

// Call after each event dispatch on the main thread.
auto pollShip = [&]() -> std::expected<void, fungl::Error>
{
    auto bytes = loader->poll();

    if (!bytes)
    {
        return std::unexpected{std::move(bytes.error())};
    }

    if (!*bytes)
    {
        return {};
    }

    auto image = fungl::Image::create(**bytes);

    if (!image)
    {
        return std::unexpected{std::move(image.error())};
    }

    auto texture = fungl::Texture::create(*image);

    if (!texture)
    {
        return std::unexpected{std::move(texture.error())};
    }

    ship.texture = std::move(*texture);
    return {};
};
```

- `load(path)` copies the path. A second request returns `InvalidOperation`
  while `pending()` is true, including when a result is waiting for collection.
- `poll()` returns an empty optional while idle or reading. It delivers
  the owned bytes or an `AssetLoadFailed` error once. An empty file gives
  an engaged optional with an empty vector. Call `load()` again to retry.
- `cancel()` discards the request or its unread result immediately. You can
  queue a replacement while the old read finishes its current I/O operation.
  Moving a loader transfers pending work. Destruction cancels and joins the
  worker, so it can wait for an in-progress filesystem call.

A wake carries no data and can fail if the event queue is full. Use a timed
wait if the window would otherwise sleep indefinitely. The result stays
available even without a window.

The single-threaded WebAssembly build reads a **staged virtual file**
synchronously in `load()`. [Meteor Courier](example/meteorcourier/main.cpp)
first reads the selected browser file asynchronously with `File.arrayBuffer()`,
then uses the same `poll()` and [hull replacement](example/meteorcourier/Ship.cpp)
code as the desktop game.

### Asset caching and reload

Link `fungl::assets` and keep a [`fungl::assets::Cache`](src/assets/Cache.ixx)
on the main thread. Pass it to each part of the game that uses the same
assets. For example, call this function for each ship. Only the first
call reads the PNG, decodes it and uploads the texture.

```cpp
import std;
import fungl;
import fungl.assets;

[[nodiscard]] auto MakeShip(fungl::assets::Cache& cache, fungl::Point position)
    -> std::expected<fungl::Sprite, fungl::Error>
{
    auto hull = cache.texture("ship.png");

    if (!hull)
    {
        return std::unexpected{std::move(hull.error())};
    }

    return fungl::Sprite{.texture = **hull, .position = position};
}
```

Each lookup returns `std::expected<std::shared_ptr<const T>, fungl::Error>`.
The cache holds a strong reference. File reads on misses and explicit
reloads are synchronous. Hits do no file I/O, even if the file has changed.

| Lookup | What shares an entry | Explicit refresh |
| --- | --- | --- |
| `image(path)` | One decoded image per path | `reloadImage(path)` replaces the image and drops all its cached textures. |
| `texture(path, options)` | One upload per path, filter and wrap mode. All variants share the decoded image. | `reloadTexture(path, options)` replaces the image and requested texture together. Other variants rebuild on demand. |
| `font(path, size)` | One face per path and point size, with its own copy of the file bytes | `reloadFont(path, size)` refreshes only that size. |

Keys use `std::filesystem::path` comparison. Choose a consistent path for
each asset. For example, `ship.png` and `./ship.png` are separate keys.
Use absolute paths if the working directory can change. In a browser,
use paths in the staged virtual filesystem.

- A failed load can be retried. A failed reload leaves every previous
  entry available. The cache never watches files.
- `invalidate(path)` removes the image, every texture and all font sizes
  for that path. `clear()` removes all entries. Existing handles, sprites
  and text keep their resources through reload, eviction and cache destruction.
  Assign a new texture to a sprite to display a change. Treat cached
  textures as read-only because [updating a copy](#updating-a-texture)
  changes the same GPU resource.
- For a [background read](#background-asset-loading), check the result of
  `auto image = fungl::Image::create(**bytes)` and validate the pixels first.
  Call `cache.replaceTexture(path, std::move(*image), options)` to upload
  the image and cache both resources without reopening the file.
  [Meteor Courier](example/meteorcourier/Ship.cpp) does this on each explicit
  reload, including when a browser selection reuses the same filename.

### Updating a texture

`texture.update(image)` replaces all the pixels in an uploaded texture.
To copy just part of the image, pass a [`TextureRect`](src/TextureRect.ixx)
as the second argument. Both forms take an image the same size as the
texture. You can keep editing a single image without cropping it for each
upload.

```cpp
// Copy columns 4 through 8 and rows 3 through 5 to the same location.
constexpr fungl::TextureRect edited{.x = 4, .y = 3, .width = 5, .height = 3};

if (auto updated = texture.update(image, edited); !updated)
{
    std::cerr << updated.error().message << '\n';
}
```

Coordinates start at the top left. Pixels outside the rectangle keep their
previous values, even if those pixels differ in the image. The rectangle
must have positive width and height and fit entirely inside the texture,
even when sampling uses `Repeat`. An invalid rectangle or mismatched image
returns `InvalidImage` before any pixels change. Updating a moved-from
texture or a render texture's output returns `InvalidOperation`. A failed
GPU upload returns `TextureUpdateFailed`.

Every copy of the texture shares the new pixels. Frames presented afterwards
show them, including draws recorded before the update and frames redrawn
during a resize. Sprites in a `RenderList` need no new entries.
[Pixel Painter](example/pixelpainter/main.cpp) combines all edits since the
last upload into one rectangle and draws the canvas and preview from the
same texture.

### Filtering and wrapping

Pass `TextureOptions` to choose how a texture is sampled. It is fixed once the
texture exists. The default is nearest filtering with clamping, which suits
pixel art.

```cpp
auto tile = fungl::Texture::create(*image, {.filter = fungl::TextureFilter::Linear, .wrap = fungl::TextureWrap::Repeat});

if (!tile)
{
    std::cerr << tile.error().message << '\n';
    return 1;
}
```

`Linear` smooths a scaled texture. For uploaded images it blends straight-alpha
texels, so give transparent pixels their neighbours' color to avoid dark fringes.
It also blends neighbouring cells of a sprite sheet, so leave a gutter between
them. [Render textures](#render-targets) store premultiplied RGBA8 pixels.
The built-in sprite shader handles this automatically.

`TextureWrap::Repeat` tiles an uploaded image or a render texture at its
exact width and height. Any supported size works, including 16 × 16, 32 × 32
and odd widths. A sprite's `source` can start at a negative position and
extend beyond the texture. `Nearest` keeps pixels distinct. `Linear` blends
across the boundary using texels from opposite edges.

```cpp
// Show a 16 × 16 tile three times in each direction at 3× magnification.
window->draw(fungl::Sprite{.texture = *tile, .size = {144, 144}, .source = {0, 0, 48, 48}});
```

For a scrolling background, leave `size` at its default and set
`source = {scroll, 0, 1280, 720}`. Changing `scroll` by one moves the
pattern by one texel.

[Pixel Painter](example/README.md#pixel-painter) uses one repeating texture
for the canvas and the preview. Press **T** to inspect the joins between
tiles. A [partial update](#updating-a-texture) changes every visible copy
of the edited pixels. The update rectangle itself must stay inside the image.

### Working with pixels

`Image::create` accepts a `std::filesystem::path` or encoded PNG or JPEG
data as a `std::span<const std::byte>`. You can also supply a `Size` with a
fill `Pixel` (opaque black by default) or a `std::span<const Pixel>` containing
exactly one pixel per position. The image copies the supplied pixels.

```cpp
auto image = fungl::Image::create({64, 32}, fungl::Pixel{0, 0, 0, 0});

if (image)
{
    std::ranges::fill(image->pixels().first(64), fungl::Pixel{255, 128, 0});
}
```

`pixels()` exposes contiguous rows from top to bottom. Each `Pixel` stores
red, green, blue and straight alpha as bytes from 0 to 255. For checked
access, use `getPixel(x, y)` and `setPixel(x, y, pixel)`. Both return
`std::expected` and report `InvalidImage` for coordinates outside the image.

Call `image->savePng(path)` to write a PNG to a `std::filesystem::path`,
replacing any existing file. Use `image->encodePng()` for a PNG in memory.
The latter returns `std::expected<std::vector<std::byte>, fungl::Error>`.
Both preserve all four channels, including RGB values in transparent pixels.
Image loading and saving work without a window or GPU.

### Drawing a sprite

By default a sprite draws the full texture at its original size with the
top-left corner at `position`. For a sprite sheet, specify the source in
texture pixels and the destination size in window units.

```cpp
window->draw(fungl::Sprite{
    .texture = *texture,
    .position = {120, 80},
    .size = {64, 64},
    .source = {32, 0, 16, 16},
    .color = {1, 0.75f, 0.5f, 0.8f},
    .origin = {32, 32},
    .rotation = 30,
    .flipX = true,
});
```

`source` is a `TextureRect{x, y, width, height}` measured from the top left.
An all-zero source selects the full texture. An all-zero size uses the
selected region's dimensions. Other empty regions and nonpositive destination
dimensions draw nothing. So do regions outside the texture, unless it
[repeats](#filtering-and-wrapping). Scaling uses the texture's
[filter](#filtering-and-wrapping). The sprite's `color` multiplies the sampled
RGBA, with opaque white as the default.

`position` places the sprite's `origin` in the window. Measure the origin
from the top left of the scaled sprite in window units. The example above
centers the sprite at (120, 80) and rotates it 30 degrees clockwise.
`flipX` and `flipY` mirror the selected pixels horizontally and vertically
before rotation, leaving the pivot in place.

Textures are limited to 16,384 pixels per dimension
on native builds and 8,192 on WebGPU. Devices may have lower limits.

### Sprite animation

[`fungl::SpriteAnimation`](src/SpriteAnimation.ixx) selects a source rectangle
from a sprite sheet. Give each [`SpriteFrame`](src/SpriteFrame.ixx) its own
duration. For example, [Meteor Courier](example/meteorcourier/Ship.cpp) alternates
between two 8 × 8 exhaust frames on the same texture.

```cpp
using namespace std::chrono_literals;
constexpr std::array frames{
    fungl::SpriteFrame{.source = {0, 48, 8, 8}, .duration = 80ms},
    fungl::SpriteFrame{.source = {8, 48, 8, 8}, .duration = 80ms},
};
auto exhaust = fungl::SpriteAnimation::create(frames);

if (!exhaust)
{
    return std::unexpected{std::move(exhaust.error())};
}

// In the frame loop, pass the time since the previous update.
exhaust->advance(elapsed);
sprite.source = exhaust->source();
window->draw(sprite);
```

Create the animation once and keep it across frames. It copies the sequence
and starts on frame zero. `advance()` accepts `std::chrono::nanoseconds`,
ignores nonpositive intervals and skips whole cycles on long updates.
The default `AnimationMode::Loop` selects the second frame at 80 ms and
returns to the first at 160 ms. `frameIndex()` reports the zero-based index.
For a retained sprite, update its entry when the source rectangle changes.

- Pass `fungl::AnimationMode::Once` to `create()` to play once. `finished()`
  becomes true after the last frame's full duration and that frame stays visible.
- `pause()` freezes playback mid-frame. Keep sampling time while `paused()`
  so `resume()` excludes the pause. `restart()` plays from frame zero at
  the current speed, even after a pause or completion.
- `setSpeed(2.0F)` doubles playback speed for future updates. Check its
  result before continuing. `getSpeed()` starts at `1.0F`. A nonpositive
  or nonfinite speed leaves it unchanged and returns `ErrorCode::InvalidAnimation`.
  Creation returns the same error for an empty sequence, an unknown mode,
  nonpositive durations or a total duration that overflows nanoseconds.

## Fonts and text

Create a `Text` and edit its `text` string directly. Each draw records the
current string, position, scale and color. This example draws two labels
in one frame with the built-in font.

```cpp
[[nodiscard]] auto drawGreetings(fungl::RenderTarget& target) -> std::expected<void, fungl::Error>
{
    fungl::Text value;
    value.scale = 3;
    value.position = {40, 60};

    target.clear();
    value.text = "hello";
    target.draw(value);

    value.position.y += 30;
    value.text = "world";
    target.draw(value);
    return target.display();
}
```

The built-in 5×7 bitmap font covers printable ASCII. Other code points
display as `?`. The top-left corner of the text block is `position`.
`scale` is a positive integer multiplier for either font type and defaults to 1.
The bitmap font has a six-pixel advance and eight-pixel line spacing at scale 1.

Keep a label across frames and change its owning `std::string` with assignment,
`insert`, `erase` or in-place edits. The next measurement or draw prepares the
latest contents. Moving, scaling or recoloring a label reuses the same glyphs.
For a large document, put the visible text in the drawable. Loaded fonts reuse
unchanged lines across edits and scrolling.
The [Text Editor example](example/README.md#text-editor) moves and deletes
one grapheme cluster at a time. It measures editing and drawing time on a
100,000-line sample or a file of your choice.

### Loading a font

Load a font once and pass it to as many labels as needed. A label keeps its
font alive for later edits, even when the original `Font` goes out of scope.

```cpp
auto makeLabel(const std::filesystem::path& path) -> std::expected<fungl::Text, fungl::Error>
{
    auto font = fungl::Font::create(path, 24);

    if (!font)
    {
        return std::unexpected{std::move(font.error())};
    }

    fungl::Text label{*font};
    label.text = "Hello, fungl!";
    label.position = {40, 60};
    label.color = {1, 0.8f, 0.3f};
    return label;
}
```

Pass a `std::filesystem::path` or a `std::span<const std::byte>` of font data to
`Font::create`. The second argument is the point size. The memory overload
copies the bytes, so the source can be released immediately. This is useful
on WebAssembly, where paths refer to the application's virtual filesystem.
Use a loaded font and its labels on the thread where it was created.

### Text at display scale

For a flight number or bearing drawn in window units, set `rasterScale`
to the number of screen pixels per unscaled font unit. A 14-point label on
a 2× display then uses a 28-point coverage mask in the same space. Its line
breaks, baselines, caret positions and hit tests stay in the original layout.

```cpp
auto prepareLabel(fungl::RenderWindow& window, fungl::Text& label)
    -> std::expected<void, fungl::Error>
{
    auto density = window.pixelDensity();

    if (!density)
    {
        return std::unexpected{std::move(density.error())};
    }

    label.rasterScale = *density * static_cast<float>(label.scale);
    return label.prepare();
}
```

Call this on an open window when creating the label and after
[`ScaleChanged`](#scale-and-safe-area). For a retained label, call
`list.update(id, label)` to capture the new mask. Moving a track with
`list.setTransform` reuses the captured mask. If a fixed logical layout or
a draw transform magnifies the label, include that magnification in
`rasterScale`. For example, a 1.5× panel on a 2× display needs a value of
3 at `label.scale == 1`. Use `displayScale()` to choose the size of UI
elements separately.

Try the [Instrument Panel](example/README.md#instrument-panel) with
`--font path/to/font.ttf`. Its [radar](example/instrumentpanel/Radar.cpp)
multiplies the panel's scale by the window's pixel density for call signs.
Changing the radar range moves the aircraft without resizing their labels.

`rasterScale` defaults to 1 and accepts finite positive values for loaded
fonts. The built-in bitmap atlas stays fixed. Changing the value rebuilds
the label's masks on the next preparation. Doubling it uses roughly four
times as many mask texels. A line that exceeds the texture limit at the
requested resolution returns `TextRenderingFailed`.

### Measurement and errors

`label.size()` returns `std::expected<fungl::Size, fungl::Error>` in window
units, including scale. Check the result before using `size->width` or
`size->height`. To measure without rasterizing, use `font->measure(text)`
at the font's original size. Both paths preserve trailing spaces and handle
LF, CRLF and CR, including a final empty line. An empty string has zero size.

Call `label.prepare()` to check for errors or do the work before drawing.
It returns `std::expected<void, fungl::Error>`. The convenience factory
`fungl::Text::create(*font, u8"Café")` creates and prepares a label in one
step. The factory and `Font::measure` accept both UTF-8 byte strings and
`u8` literals. Preparation and measurement work without a window.

You can also draw directly. If preparation fails, for example on an embedded
null byte, `display()` returns the first recorded error and discards the
failed frame. The last successful frame stays available for redraw. Fix the
string and draw again to retry. `window.clear()` discards all pending draws
and their errors.

Text is rendered in one tint using the supplied font's glyphs. There is no
automatic font fallback or bidirectional editing.

### Text layout and hit testing

Set `label.layoutOptions` to wrap or align a label. `label.layout()` returns
an owning [TextLayout](src/TextLayout.ixx) snapshot for either font type.
For example, draw a selection from a saved anchor to the nearest caret
under the pointer.

```cpp
auto drawSelection(fungl::RenderTarget& target, fungl::Point pointer, std::size_t anchor)
    -> std::expected<void, fungl::Error>
{
    fungl::Text label;
    label.text = "Pick a word in this\nwrapped paragraph.";
    label.position = {.x = 20, .y = 40};
    label.scale = 2;
    label.layoutOptions = {.width = 84, .alignment = fungl::TextAlignment::Center};
    auto layout = label.layout();

    if (!layout)
    {
        return std::unexpected{std::move(layout.error())};
    }

    const auto hit = layout->hitTest(pointer);
    const auto end = layout->offsetAt(hit);

    for (const auto& rect : layout->selectionRects(anchor, end))
    {
        target.draw(fungl::Rectangle{.position = rect.position, .size = rect.size, .color = {.b = 0.7F}});
    }

    target.draw(label);
    target.draw(fungl::Rectangle{.position = layout->caretPosition(hit),
                                 .size = {.width = 1, .height = layout->lines()[hit.line].size.height}});
    return {};
}
```

The width is in font units before scaling. Zero uses the widest explicit
line. With a positive width, `TextWrap::Word` breaks after spaces or tabs
and splits long words at code points. `TextWrap::Character` uses any code
point boundary. `TextWrap::None` keeps only explicit breaks. The block
expands for an oversized character or unwrapped line. `TextAlignment::Left`
is the default. `Center` and `Right` align each row within the block, rounding
down before scaling. Negative widths and invalid modes fail with
`TextRenderingFailed`.

- `layout->size()` matches `label.size()`. Each entry in `lines()` has a
  top-left `position`, measured `size`, baseline y coordinate and source
  `start` and `length`. `lineAdvance()` gives the distance between row tops.
  An empty label has zero size and one empty line for the caret.
- Queries include the label position and scale. Pass a point in that same
  coordinate space, before any additional draw transforms. `hitTest()`
  clamps to the nearest insertion point on the row, choosing the right
  side of a tie. `caretPosition()` returns the top of that caret.
- A [TextPosition](src/TextPosition.ixx) holds a zero-based visual line
  and column. Columns and source offsets count Unicode code points.
  `offsetAt()` maps both sides of a soft break to the same offset.
  `positionAt()` chooses the next row there. CRLF occupies two offsets
  and a position between them maps to the end of the preceding row.
- `selectionRects()` accepts a half-open range in either direction. It
  returns one rectangle per selected row with positive width, including
  selected spaces and excluding line breaks. Bitmap carets use the full
  six-pixel advance, including the gap after the last five-pixel glyph.
  Several code points in a shaped glyph can share a caret position.

Keep the snapshot for repeated queries. Later edits, moves and scale
changes leave it unchanged. To skip rasterization, use
`font->layout(utf8, options)` at the origin and scale 1, or
`font->measure(utf8, options)` for just the size. Both accept UTF-8 byte
strings and `u8` literals.

## Custom shapes

Any C++ object with a `draw(fungl::DrawList&) const` method returning `void`
satisfies `fungl::Drawable`. For example, a house can draw its walls and roof
with the same `draw()` calls you use on a window.

```cpp
struct House
{
    fungl::Rectangle walls;
    fungl::Triangle roof;

    auto draw(fungl::DrawList& list) const -> void
    {
        list.draw(walls);
        list.draw(roof);
    }
};

static_assert(fungl::Drawable<House>);

constexpr House house{
    .walls = {.position = {100, 150}, .size = {200, 150}, .color = {1, 1, 1}},
    .roof = {{100, 150}, {200, 50}, {300, 150}, {1, 0, 0}},
};
```

Use `window->draw(house)` in the loop above. You can also create a standalone
`fungl::DrawList` to test a shape without a GPU. Its `triangles()` method
returns a read-only view of the recorded vertex arrays. Each visible bitmap glyph,
loaded-font line or sprite contributes two triangles with texture coordinates
in pixels. The view is valid until the list changes or is destroyed.
Check `list.status()` for the first deferred error. `list.clear()` resets it.

## Retained rendering

Keep a `fungl::RenderList` across frames to reuse geometry. Add any
[`Drawable`](src/Drawable.ixx) once and keep its `RenderId` to edit it later.
Move, hide or reorder entries without calling the original drawable again.

```cpp
fungl::RenderList world;
const auto player = world.add(fungl::Circle{.radius = 12, .color = {1, 1, 0}});
```

In the frame loop, submit the list between ordinary draws. This example
assumes `window` was created successfully and `x` and `y` are floats.

```cpp
if (auto moved = world.setTransform(player, {.tx = x, .ty = y}); !moved)
{
    std::cerr << moved.error().message << '\n';
    return 1;
}

window->clear();
window->draw(background);
window->draw(world);
window->draw(score);

if (auto presented = window->display(); !presented)
{
    std::cerr << presented.error().message << '\n';
    return 1;
}
```

Each draw captures the current list revision. Later edits only affect subsequent
draws. See the [retained rendering guide](docs/retained-rendering.md) for entry
lifetime, updates, transforms and integration with other libraries.

### Moving the view

`RenderWindow::create()` keeps drawing coordinates in window units as the window
resizes. To fit a fixed layout, supply a positive logical size at creation.

```cpp
auto window = fungl::RenderWindow::create({.logicalSize = fungl::Size{1280, 720}});

if (!window)
{
    std::cerr << window.error().message << '\n';
    return 1;
}
```

The window centers and scales the layout uniformly. Drawing stops at its
edges, leaving the clear color in the margins. At 1024 × 768, the playfield
is 1024 × 576 with 96 units above and below it. [Meteor Courier](example/meteorcourier/View.cpp)
uses this layout for the world and HUD.

To draw several objects in one pane, give a named `RenderScope` a viewport
and a camera. Keep using the window's normal draw calls.

```cpp
const fungl::Viewport pane{.position = {32, 16}, .size = {640, 360}};
const fungl::Camera camera{.position = fungl::Point{500, 240}, .zoom = 2};

{
    const fungl::RenderScope playfield{*window, {.viewport = pane}};

    {
        const fungl::RenderScope worldView{*window, {.camera = camera}};
        window->draw(world);
        window->draw(player);
    }

    window->draw(healthBar);
}

window->draw(score);
```

The camera puts world point (500, 240) at the pane's center. Positive rotation
turns the camera clockwise in degrees. An unset position follows the center of
the unclipped pane. The health bar keeps the pane's clip and the score uses the
outer layout. A nested viewport uses its parent's coordinates, intersects the
parent clip and starts with an identity camera and object transform. Its own
camera and transform then apply. Only the root layout scales to fit.

Use `window->statePush(state)` and `window->statePop()` for manual control.
Each push copies its overrides. Pair manual pushes and pops in reverse order
and let each scope pop its own entry. Popping at the root does nothing.
`clear()` and `display()` preserve the stack. Each draw captures the current
state, including for retained lists and scenes.

For one submission, pass `window->draw(player, {.transform = placement})`.
Object transforms compose parent × local before the camera. This overload
leaves the stack unchanged. Use `Camera{}` to reset the camera in a pane
and leave the field unset to inherit it.

Pointer events and `RenderWindow::size()` always use window units. Save the result
of `window->viewMapping()` while a view is active. After checking both that
result and `window->size()`, use `mapping->toLocal(event.position, *size)`
to get an optional local point. A point in a margin or outside the active
clip, or a singular transform, gives no point. `mapping->size()` reports the
captured logical extent. `Transform2D::apply` and `inverse` support additional
object-local [hit testing](#bounds-and-hit-tests).

For overlapping panes, draw the front pane last and test it first.
[Instrument Panel](example/README.md#arrange-the-portals) keeps each pane
in a `fungl.scene` group. Its [dashboard](example/instrumentpanel/Dashboard.cpp)
applies the current [layout](example/instrumentpanel/PanelLayout.cpp) and
stacking order before both drawing and picking. [Keyboard focus](example/README.md#keyboard-focus-and-buttons)
can move between controls without raising either pane. The [input handler](example/instrumentpanel/PanelInput.cpp)
keeps a drag with the mouse or finger that started it, even over another pane.
The example [saves the layout](example/README.md#reopen-a-saved-layout) on
release. It stores each floating pane's size and position as fractions so
the pane still fits when reopened in a window of a different size.

To move related objects together, link `fungl::scene` and use
`import fungl.scene;` alongside `import fungl;`. The
[optional scene graph](docs/scene-graph.md#the-optional-scene-module) provides
ordered groups, local transforms and inherited visibility over one retained list.
When several nested nodes move in the same frame, use
[`Scene::setTransforms`](docs/scene-graph.md#batched-transforms) to apply their
local transforms together. If any edit fails, the entire scene stays unchanged.
Use [group cameras and viewports](docs/scene-graph.md#inherited-cameras-and-viewports)
to draw a scrolling world, a clipped minimap and a fixed HUD in one scene.

### Scoped scene updates

Use [`fungl::update`](docs/scene-graph.md#scoped-updates) to check a sequence
of edits once. Each operation takes effect immediately. For example, create
a marker and keep its group ID to move the circle and label together.

```cpp
fungl::scene::Scene scene;
const auto marker = fungl::update(scene, [&](auto& nodes)
{
    const auto group = nodes.addGroup(scene.root());
    std::ignore = nodes.add(group, fungl::Circle{.radius = 6});
    fungl::Text label;
    label.text = "Base";
    label.position = {12, 0};
    std::ignore = nodes.add(group, label);
    nodes.setTransform(group, {.tx = 80, .ty = 40});
    return group;
});

if (!marker)
{
    std::cerr << marker.error().message << '\n';
    return 1;
}
```

The first failed edit records its error and call site. The callback
continues, but later operations through `nodes` skip their work. Earlier
edits stand. Check `nodes.failed()` before doing expensive work. A direct
call on `scene` or a nested update has its own result. Return a checked
result from the callback to propagate it when all scoped edits succeed.

### UI controls

Link `fungl::ui` and add `import fungl.ui;` alongside `import fungl;`
and `import fungl.scene;`. Keep the scene alive for the lifetime of the
registry. This example lays out a button at the start of a toolbar.

```cpp
namespace ui = fungl::ui;
fungl::scene::Scene scene;
ui::Controls controls{scene};
const auto save = fungl::update(controls, [&](auto& widgets)
{
    widgets.setLayout(controls.root(), ui::Row{.padding = 8, .spacing = 4, .cross = ui::Align::Start});
    const auto toolbar = widgets.add(controls.root(), ui::Panel{.layout = ui::Row{.padding = 4}});
    return widgets.add(toolbar, ui::Button{.text = "Save"});
});

if (!save)
{
    std::cerr << save.error().message << '\n';
    return 1;
}
```

Get the view with `ui::View::fromWindow(window)`. For each event, check
`controls.route(event, view)` and handle `reply->activated(*save)`
immediately. Before drawing the scene, check `controls.sync(view)` and
inspect the report for unplaced controls and paint failures. See the
[complete counter](docs/ui-controls.md#a-complete-counter), the
[control catalog](docs/ui-controls.md#control-catalog) and
[combined scene and UI updates](docs/ui-controls.md#updating-a-scene-and-controls-together).

Instrument Panel and Pixel Painter use [example accessibility adapters](docs/ui-controls.md#platform-integration)
to expose their controls to AppKit and the browser. Applications can use
`controls.accessibility(view)` to build their own adapters. On macOS,
`Window::cocoaWindow()` returns a borrowed `NSWindow*` as `void*` on the
main thread. The pointer follows the window across moves and remains
valid until close. A closed or moved-from window returns `nullptr`.

### Circular viewport masks

Set [`Viewport::mask`](src/Viewport.ixx) to clip an instrument to a circle.
The center and radius use logical units relative to the pane's top-left
corner. The mask stays in place as the camera pans, rotates or zooms.

```cpp
constexpr fungl::Viewport radar{
    .position = {32, 16},
    .size = {320, 240},
    .mask = fungl::CircleMask{.center = {160, 120}, .radius = 112},
};

{
    const fungl::RenderScope panel{*window, {.viewport = radar, .edges = fungl::EdgeMode::Smooth}};
    window->draw(rangeRings);
    window->draw(sweep);
    window->draw(tracks);
}
```

Only the part inside the viewport rectangle and every enclosing mask
is visible. A track crossing the rim stays pickable on the inside. The
mask includes pixel centers on the rim and excludes those outside it.
`EdgeMode::Smooth` smooths the shapes within the panel. The mask itself
uses a hard boundary.

Save `window->viewMapping()` inside the scope to map pointer positions
with the same clip. For a scene group, pass `radar` to
[`scene.setViewport`](docs/scene-graph.md#inherited-cameras-and-viewports).
`scene.pick()` applies the group's mask before testing its children.
Omit `mask` for a rectangular pane. A zero or negative radius clips everything.

### Scene picking and bounds

Use `Scene::pick()` to find the frontmost visible leaf under a pointer.
Pass the event position and current window size in window units, along
with the mapping used to draw the scene. The result includes the node ID
and the point in the drawable's local coordinates. Keeping that point
lets [Scene Editor](example/README.md#scene-editor) drag a rotated postcard
without snapping its center to the pointer.

```cpp
// The scene and pointer use the same responsive window and board state.
const auto view = fungl::ViewMapping{size}.nested(board);

if (const auto hit = scene.pick(pointer, size, view))
{
    selected = hit->id;
    grab = hit->local;
}
```

For a fixed logical size or a stack of scopes, get the mapping from
`window->viewMapping()` inside the active scope. For a draw with its own
`RenderState`, apply that state with `mapping->nested(state)`.

- `scene.viewMapping(id, view)` returns a checked mapping for the node's
  local coordinates, including inherited cameras, viewports and placement.
  Its `toLocal` respects clipping. Use `windowTransform(size)` for the
  unclipped transform, for example to follow a captured drag outside the
  viewport. `logicalSize()` reports the optional fixed root size even
  when it matches the window size.
- `scene.localBounds(leaf)` returns the captured geometry's box before
  node placement, even when the leaf is hidden.
- `scene.bounds(id, size, view)` returns a clipped, axis-aligned box in
  window units. A group's box encloses its visible children. Draw a
  selection frame in window coordinates after leaving the board scope.
- `scene.pick(pointer, size, view, accepts)` lets a custom test reject
  a hit and try the next leaf. The default uses the local box, including
  transparent texels. See [custom hit shapes](docs/scene-graph.md#picking-and-bounds)
  for a circular sticker.

### Applying a fragment shader

[Create a shader](docs/shaders.md) once and bind its parameters. A binding
can apply to a single draw, a scope, or any scene group or leaf. For example,
given a binding named `flash` and a ship with a label,

```cpp
{
    const fungl::RenderScope effect{window, {.shader = flash}};
    window.draw(ship);
    window.draw(label, {.shader = fungl::ShaderBinding{}});
}
```

The label uses the built-in text shader. An omitted binding inherits the
active shader, even inside a new viewport. Each submission retains its
parameter values through display and redraw.

### Blend modes

A blend mode decides how a draw combines with the pixels under it. With source
color `S`, source alpha `a` and destination color `D`, `BlendMode::Alpha`
computes `S × a + D × (1 − a)`. `BlendMode::Additive` computes `D + S × a`,
limited to 1, which suits particles and glows. It leaves the destination alpha
unchanged.

Apply a mode to a single draw, a scope, or any scene group or leaf with
[`Scene::setBlend`](docs/scene-graph.md#inherited-blend-modes).

```cpp
window.draw(spark, {.blend = fungl::BlendMode::Additive});

{
    const fungl::RenderScope glow{window, {.blend = fungl::BlendMode::Additive}};
    window.draw(sparks);
    window.draw(label, {.blend = fungl::BlendMode::Alpha});
}
```

The label blends normally. An omitted mode inherits the active one, even inside
a new viewport, and `Alpha` is the default. A retained list or scene can change
mode from one submission to the next without uploading its geometry again.

## Rendering

Each target batches its triangles in draw order by default, preserving blending.
For independent leaves such as non-overlapping stars, a scene group can
[opt into render ordering](docs/scene-graph.md#opt-in-render-ordering)
to reduce shader and texture switches without rearranging the tree.

`display()` uploads immediate geometry to a reusable vertex buffer. A shapes-only
immediate frame with a shared clip, shader binding and blend mode uses one draw.
Consecutive sprites sharing those and a texture use one draw,
even when their source rectangles or tints differ. Text uses cached masks.
A change of clip, blend mode or texture, a shape between sprites or a retained
submission starts a new batch. Each target can reuse unchanged retained geometry on the GPU.
The vertex and upload buffers grow together when the batch exceeds capacity.
A clear-only frame skips the upload and draw.

The [multi-view benchmark](docs/multi-view-scene-benchmark.md) measures one
scene drawn through one or two cameras. Build `fungl-scene-benchmark` with
a native static Release test preset to compare frame times, draw calls and
vertex uploads for camera motion and nested edits. The
[per-view culling experiment](docs/multi-view-scene-benchmark.md#per-view-culling)
uses `--offscreen` with and without `-DBUILD_ENABLE_PAGE_CULLING=ON`.

When a window is minimized or hidden, or no frame reaches the screen, `RenderWindow::display()`
waits so a render loop does not spin. It makes each `display()` of that window
last at least nine tenths of one display refresh interval, measured from the
previous one. A loop that another window's vsync already paces gets no extra
wait. A visible window's own frames are never delayed. A loop that also displays
a minimized or hidden window runs only a little faster than the display refresh,
even with `Immediate` or `Mailbox` on the visible one.

During a live resize, the OS can pause the main loop. `fungl` redraws the last
submitted frame with its recorded camera and clips. A fixed layout fits the new
window size again. Responsive layouts keep their original coordinates.
For responsive layouts, handle `EventWindow::Type::RedrawRequested` by calling
the same drawing function as the main loop, including `display()`. This event
runs synchronously during the resize. Keep the handler focused on drawing
and leave polling to the main loop.

## Error handling

`display()`, `processEvents()` and `RenderWindow::wakeEventLoop()` return
`std::expected<void, fungl::Error>`. `waitEvents()` returns
`std::expected<bool, fungl::Error>`.
`RenderTarget::size()` returns `std::expected<fungl::Size, fungl::Error>`. On failure,
check `result.error().code` for a [fungl error code](src/Error.ixx) and
`result.error().message` for diagnostic text. On a closed window, `size()`
returns a zero size and polling and presenting do nothing.

An invalid camera or nonfinite object transform produces `InvalidTransform`.
Zoom must be finite and positive. A nonfinite viewport edge, mask center
or radius produces `InvalidClip`. A blend mode outside `BlendMode` produces
`InvalidBlendMode`.
Drawing reports these errors through `display()`. An empty pane
clips all pixels and still runs drawable callbacks.

Event handlers can return `void` or `std::expected<void, fungl::Error>`.
Return a drawing failure from the handler to propagate it through
`processEvents()`. A synchronous redraw failure is reported once on the
next poll, even if the handler also requested closure. Exceptions thrown by
application handlers become `EventHandlerFailed` errors. Compiler exceptions
remain enabled, and operations such as memory allocation can still throw.

## Building

Use CMake 4.5, Ninja and a C++23 compiler with `import std` support. The presets
use vcpkg to install SDL3, SDL3_image, SDL3_ttf, FreeType and `drlibs`
(`dr_wav.h` for streaming) for the target, and the
Slang compiler (`shader-slang`) for the build host.

Debug builds turn on SDL's GPU checks, along with the graphics API's validation
layers if they are installed. SDL logs the errors they find, and some mistakes
open an SDL assertion dialog. Set the environment variable `SDL_LOGGING=gpu=warn`
to see warnings too, including one if the layers are missing. Measure performance
in a Release build.

The default build includes all [examples](example/README.md) and installs
`utf8proc` for Text Editor through vcpkg. To skip the examples and this
dependency, add `-DBUILD_ENABLE_EXAMPLES=OFF` when configuring a preset.
You can build the examples with or without tests.

The `fungl` target builds a static library by default. Set `BUILD_SHARED_LIBS=ON`
when configuring a native build to select shared libraries. Both variants
use `target_link_libraries(myapp PRIVATE fungl)` and `import fungl;`.
Windows shared builds stage `fungl.dll` beside the examples and tests.
Optional targets also need their own DLLs, including when linked through
another target. The corresponding files for `fungl::assets`, `fungl::audio`,
`fungl::scene`, `fungl::ui` and `fungl::vector` are `fungl_assets.dll`,
`fungl_audio.dll`, `fungl_scene.dll`, `fungl_ui.dll` and `fungl_vector.dll`.
Deploy the required DLLs beside your executable or
make them available on the DLL search path.
The vcpkg triplet controls linkage of third-party dependencies separately.

Edit [Triangle.slang](src/Triangle.slang) for all backends. CMake runs
`slangc` at build time and embeds the results in fungl. Windows and Linux
builds generate SPIR-V for Vulkan and DXIL for Direct3D 12 using vcpkg's DXC.
Android builds generate SPIR-V for Vulkan. macOS builds generate Metal Shading
Language source for SDL to compile at runtime. WebAssembly builds generate
WGSL for WebGPU.

### Windows

Run from an x64 Visual Studio Developer PowerShell at the repository root.

```powershell
git submodule update --init vcpkg
.\vcpkg\bootstrap-vcpkg.bat
cmake --preset windows-debug
cmake --build --preset windows-debug
```

For a separate Release build with `BUILD_SHARED_LIBS=ON`, use the
[`windows-shared-release` preset](cmake/platform/windows.json). It builds
[Meteor Courier](example/README.md#meteor-courier) and stages `fungl.dll`,
`fungl_assets.dll`, `fungl_audio.dll` and `fungl_scene.dll` beside the executable.

```powershell
cmake --preset windows-shared-release
cmake --build --preset windows-shared-release
ctest --preset windows-shared-release-unit
ctest --preset windows-shared-release-gpu -R 'GPU_(Cache|Ship)\.'
.\build\windows-shared-release\example\meteorcourier.exe ".\pixel-painter.png"
```

The unit suite checks [effect playback](test/Effects.test.cpp) with SDL's
dummy driver and [custom PNG loading](test/AssetLoader.test.cpp) without a
display. The GPU tests capture [cached textures](test/Cache.test.cpp)
and the [ship's hull and exhaust](test/Ship.test.cpp) through the public
`RenderTexture` API.

Keep using `import fungl.audio;` and link `fungl::audio` for sound. Rebuild
applications and libraries together when upgrading from a build that
predates the [audio export fix](src/audio/Module.ixx). The MSVC linker
names changed.

SDL selects the GPU driver automatically. To try a specific driver on Windows,
set `$env:SDL_GPU_DRIVER` to `"vulkan"` or `"direct3d12"` before running the tests.

The [SDL3 overlay](cmake/ports/sdl3) pins SDL's development branch at
[`767b8ce`](https://github.com/libsdl-org/SDL/commit/767b8ce006b3b5a9cd981109ae6c9aa2cbb2e667)
(3.5.3) for its experimental SDL_GPU WebGPU driver. The Windows
[live-resize patch](cmake/ports/sdl3/fix-windows-live-resize.patch) builds
on Aspire's `3e72967`. It requests redraws at the current monitor's refresh
rate, even when you hold a window edge still. The Emscripten
[microphone patch](cmake/ports/sdl3/fix-emscripten-microphone.patch)
reports denied requests and stops recording tracks on close, including
tracks granted after the application stopped waiting. The Emscripten
[WebGPU patch](cmake/ports/sdl3/fix-emscripten-webgpu-idle.patch) retires
completed submissions at idle and yields only while a wait is pending.
This keeps [offscreen benchmarks](docs/instrument-antialiasing.md#webgpu-idle-waits)
from waiting again on every earlier frame.

When you drag the left or top edge, or any corner except the bottom-right,
Direct3D 12 uses
Aspire's [DXGI stretch mode](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/ne-dxgi1_2-dxgi_scaling)
with exact-size buffers. The first sizing notification triggers a redraw
before the window changes size. This keeps right-aligned text close to
the right edge, and the status bar close to the bottom edge, while Windows
displays the previous frame. Reallocating buffers can reduce the frame rate
during fast drags. For the right edge, the bottom edge and the bottom-right
corner, Direct3D 12 reuses larger buffers without scaling so the first line
stays in place. The first frame after release restores exact-size, unscaled
buffers.

To check the patch, drag the bottom-right corner of the
[text editor](example/README.md#text-editor), then hold it still without
releasing the button. The first line should stay in place and the FPS
counter should stay near its normal rate while you hold the corner.
Drag the bottom-left corner quickly down and to the right so the window
gets taller and narrower. Check that the editor background reaches the
right edge without flashing white and watch the `FPS` label for movement.
Then drag the top edge quickly up and down. Check that the status bar stays
at the bottom edge and isn't cut off.

Direct3D 12 draws at a new size without waiting for the desktop compositor.
Other drivers, such as Vulkan, wait for it by default, which can reduce the
frame rate. To change either default, set
`$env:SDL_WINDOWS_LIVE_RESIZE_DWMFLUSH` to `"1"` to wait or `"0"` to draw
immediately before launching.

### macOS on Apple Silicon

Install Xcode, CMake 4.5, Ninja and Homebrew LLVM 22. The presets use
Homebrew's Clang and libc++ under `/opt/homebrew` for C++23 `import std`.

```sh
brew install --skip-link llvm@22
brew install ninja
git submodule update --init vcpkg
./vcpkg/bootstrap-vcpkg.sh
cmake --preset arm64-macos-clang-debug
cmake --build --preset arm64-macos-clang-debug
ctest --preset arm64-macos-clang-debug-unit
SDL_GPU_DRIVER=metal ctest --preset arm64-macos-clang-debug-gpu
```

For Release, replace `arm64-macos-clang-debug` with
`arm64-macos-clang-release` in each command. The GPU suite requires a
display and a Metal device.

### Linux

The dev container includes the native X11 and Wayland development packages
and the Autotools needed to build ALSA for playback.

```sh
git submodule update --init vcpkg
./vcpkg/bootstrap-vcpkg.sh
cmake --preset linux-gcc-debug
cmake --build --preset linux-gcc-debug
```

If a build directory predates vcpkg integration, configure once with
`cmake --fresh --preset <preset>` to load the toolchain.
When updating vcpkg, keep the submodule commit and `builtin-baseline` in sync.
When refreshing the SDL3 overlay, preserve its separate SDL source pin and
WebGPU feature, and recheck the Windows live-resize, browser microphone and
WebGPU idle-wait patches.

### Android ARM64

Cross-compile on x86-64 Linux with the [Android NDK r30](https://developer.android.com/ndk/downloads).
With the Android SDK command-line tools on `PATH` and `ANDROID_HOME` set to
the SDK directory, run the following from the repository root.

```sh
sdkmanager --install "ndk;30.0.16248370"
export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/30.0.16248370"
git submodule update --init vcpkg
./vcpkg/bootstrap-vcpkg.sh
cmake --preset linux-android-ndk-debug
cmake --build --preset linux-android-ndk-debug
cmake --preset linux-android-ndk-release
cmake --build --preset linux-android-ndk-release
```

Both presets target `arm64-v8a` at Android API level 35. They build the
library and link the GoogleTest executable for Android. The executable cannot
run directly on the Linux build host.

### WebAssembly

Set up the pinned SDK and vcpkg once from the repository root in PowerShell.

```powershell
git submodule update --init emsdk vcpkg
.\vcpkg\bootstrap-vcpkg.bat
.\emsdk\emsdk.ps1 install 6.0.9
.\emsdk\emsdk.ps1 activate 6.0.9
cmake --preset windows-emcc-debug
cmake --build --preset windows-emcc-debug
ctest --preset windows-emcc-debug-unit
cmake --preset windows-emcc-release
cmake --build --preset windows-emcc-release
ctest --preset windows-emcc-release-unit
```

The `windows-emcc-debug` and `windows-emcc-release` presets locate the activated
SDK in `emsdk/` without requiring a preconfigured shell.

For Bash, use `./emsdk/emsdk install 6.0.9`, `./emsdk/emsdk activate 6.0.9`
and `source ./emsdk/emsdk_env.sh`. The Linux host presets are
`linux-emcc-debug` and `linux-emcc-release`. On Apple Silicon use
`arm64-macos-emcc-release`.

The manifest enables SDL3's `webgpu` feature only for Emscripten.
`SDL3::SDL3` supplies Emdawnwebgpu, and fungl enables Asyncify for SDL's
WebGPU calls. After presenting a frame, `RenderWindow::display()` yields until
the next browser animation frame.

### WebGPU benchmarks

The [instrument AA](docs/instrument-antialiasing.md) and
[vector path](docs/path-benchmark.md) benchmarks use the same C++ workloads
and CSV formats as their native builds. Set up [WebAssembly](#webassembly)
first. The [runner](test/benchmark/webgpu.py) needs Python 3.10 or later
and a current Chrome or Chromium browser with hardware WebGPU support.
It uses the Python standard library and runs independently of VS Code.

Run from the repository root with other GPU work idle. On Linux, substitute
`linux-emcc-release` for the Apple Silicon preset.

```sh
preset=arm64-macos-emcc-release
cmake --preset "$preset"
cmake --build --preset "$preset" --target fungl-aa-benchmark fungl-path-benchmark
bin=build/$preset/test
out=build/webgpu
mkdir -p "$out"
python3 test/benchmark/webgpu.py "$bin/fungl-aa-benchmark.js" \
  --images "$out/panel" >"$out/panel.csv" 2>"$out/panel.log"
python3 test/benchmark/webgpu.py "$bin/fungl-aa-benchmark.js" --lines \
  --images "$out/lines" >"$out/lines.csv" 2>"$out/lines.log"
python3 test/benchmark/webgpu.py "$bin/fungl-path-benchmark.js" \
  --images "$out/paths" >"$out/paths.csv" 2>"$out/paths.log"
```

In Windows Developer PowerShell 7.4 or newer, use the same arguments
with the Windows build. This example checks path images without timing
the workload.

```powershell
cmake --preset windows-emcc-release
cmake --build --preset windows-emcc-release --target fungl-aa-benchmark fungl-path-benchmark
$bin = "build/windows-emcc-release/test"
python test/benchmark/webgpu.py "$bin/fungl-path-benchmark.js" --check --images build/webgpu/check
```

Keep each generated `.js` file beside its `.wasm` file. Pass `--browser PATH`
to select a browser executable. Each invocation starts a temporary profile
and a loopback server, sets `SDL_GPU_DRIVER=webgpu` and rejects fallback
adapters. Check the exit status and the adapter log on stderr. The runner
checks the row and image counts before writing raw CSV to stdout. Omit
`--images` to skip PNG export. Use separate output paths for repeat runs.

## Code analysis

Use the Linux dev container or Homebrew LLVM 22 on Apple Silicon. After
bootstrapping vcpkg, configure a native Clang preset. On macOS, replace
`linux-clang` with `arm64-macos-clang` in the preset names below.

```sh
cmake --preset linux-clang-debug
cmake --build --preset linux-clang-debug --target clang-format-check
cmake --build --preset linux-clang-debug --target clang-tidy-changed
cmake --build --preset linux-clang-debug --target clang-tidy-diff
cmake --build --preset linux-clang-debug --target clang-tidy
```

The checks cover `src/`, `test/` and `example/`. The clang-tidy targets skip
the test or example directory when you disable that part of the build.

- `clang-format-check` checks C++ sources, module interfaces and headers.
  Use `--target clang-format` to apply the changes in place.
- `clang-tidy-changed` checks each changed C++ source, module interface and
  header in full. It includes renamed files and files where you only removed
  lines. It requires Git and `xargs`.
- `clang-tidy-diff` uses `clang-tidy-diff.py` for local feedback on changed lines.
- `clang-tidy` checks the project's translation units in the compilation
  database and reports diagnostics in the headers they include.

Both Git targets compare tracked files in the working tree with `origin/main`
by default. Stage new files to include them. To choose another base, configure
with `-DFUNGL_CLANG_TIDY_BASE=HEAD~1`. All three targets build the required
modules and generated headers first and treat warnings as errors according
to [`.clang-tidy`](.clang-tidy).

### LLVM coverage

The coverage presets enable `BUILD_ENABLE_COVERAGE` in a separate Debug build.
The target builds the tests and runs the unit and GPU suites, so it needs a
display and a GPU driver. On macOS, use a machine with Metal. In the Linux
dev container, use Xvfb and Mesa's software Vulkan driver.

```sh
cmake --preset linux-clang-coverage
SDL_VIDEO_DRIVER=x11 SDL_GPU_DRIVER=vulkan xvfb-run -a \
    cmake --build --preset linux-clang-coverage --target llvm-coverage
```

On Apple Silicon, run the target directly.

```sh
cmake --preset arm64-macos-clang-coverage
cmake --build --preset arm64-macos-clang-coverage --target llvm-coverage
```

Each run starts with fresh profiles, prints coverage for `src/`, and writes
`html/index.html` and `coverage.lcov` under `build/<preset>/coverage/`.

## Continuous integration

The platform workflows run on pull requests targeting `main` and pushes to
`main`. You can also run each workflow separately from the Actions tab.

| Workflow | CMake presets | Checks |
| --- | --- | --- |
| [Android](.github/workflows/android.yml) | `linux-android-ndk-release` | Cross-compile and verify the linked test executable is ARM64 |
| [Linux](.github/workflows/linux.yml) | `linux-gcc-debug`, `linux-clang-release` | Unit and GPU tests |
| [Linux](.github/workflows/linux.yml) | `linux-clang-debug` | Formatting and clang-tidy |
| [Linux](.github/workflows/linux.yml) | `linux-clang-coverage` | Unit and GPU tests with HTML and LCOV reports |
| [macOS](.github/workflows/macos.yml) | `arm64-macos-clang-release` | Unit tests and GPU tests when Metal is available |
| [WebAssembly](.github/workflows/webassembly.yml) | `windows-emcc-release` | Unit tests in Node.js |
| [Windows](.github/workflows/windows.yml) | `windows-debug`, `windows-shared-release` | Build examples and run MSVC unit tests with static libraries and DLLs |

A preparation job checks GitHub Actions for a Linux image keyed by the
[dev container Dockerfile](.devcontainer/Dockerfile). On a cache miss it
builds and saves the image once. The Linux jobs load the same image and run
in parallel. Changes to source code leave the image key unchanged. If GitHub
evicts the cache or the current branch cannot access it, CI rebuilds the image.

CI checks formatting across the project. Pull requests run `clang-tidy-changed`
against the PR base, covering all commits in the PR. Pushes to `main`, manual
runs and PRs that change Clang settings, CMake, vcpkg, the dev container
or Linux CI setup run the full `clang-tidy` target. The
[Linux script](.github/scripts/linux.sh) lists the paths that trigger a full scan.

Download the `llvm-coverage` artifact to view the reports.

Linux GPU tests run with Xvfb and Mesa's software Vulkan driver. The other
platforms build independently of the Linux image. The WebAssembly job
also builds the WebGPU test executable and both offscreen benchmarks.
Run the Windows and VS Code GPU checks locally with the presets below.

The workflows cache vcpkg binaries per preset. If a job fails, check its
step output and the available configuration, dependency and test logs in
the `logs-<preset>` artifact.

## Tests

The project presets enable `BUILD_ENABLE_TESTS` and install GoogleTest through
vcpkg. Pass `-DBUILD_ENABLE_TESTS=OFF` when configuring a library-only build.
Without a preset, the option defaults to `OFF`.

Use the matching CTest preset to run everything, or append `-unit` or `-gpu`
to select a group from the same build.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
ctest --preset windows-debug-unit
ctest --preset windows-debug-gpu
```

Include [Test.h](test/Test.h) and use `UNIT_TEST(Suite, Name)` or
`GPU_TEST(Suite, Name)`. For GoogleTest fixtures, use
`UNIT_TEST_F(Fixture, Name)` or `GPU_TEST_F(Fixture, Name)` with the original
fixture class name. The macros add the suite prefixes used by the test presets.
The native executable also accepts `--gtest_filter=UNIT_*` or `--gtest_filter=GPU_*`.

Native static builds include `fungl-allocation-tests`. These tests fail one
allocation at a time to check scene rollback, window lifetime, draw-list
growth and the frame after a failed `display()`. On Apple platforms the
render texture check runs in `fungl-metal-allocation-tests` so the test
allocator cannot interrupt Metal's shader compiler. Building
`fungl-allocation-tests` builds both executables there. CTest uses the
same unit and GPU filters for all allocation tests.

The static GPU suite [compares rendered pixels](test/SceneRendering.test.cpp)
against equivalent flat geometry on the same backend. It checks fitted roots,
nested clips, texture runs and retained scenes at multiple pixel densities.
It also compares a scene drawn into a render texture with the same scene
drawn directly to a window. On a mismatch it writes the scene, reference and
difference PNGs to the test working directory. Separate [render texture tests](test/RenderTextureRendering.test.cpp)
check alpha blending, deferred updates and the lifetime of copied textures.
[Capture tests](test/RenderTexture.test.cpp) check row alignment, the last
displayed frame, transparent and additive pixels, and a PNG round trip.
[Window screenshot tests](test/Window.test.cpp) check texture edits, pending
draws, letterboxing and resizing. The static suite also compares every
pixel in a screenshot of a clipped shader scene with a flat reference.

`UNIT_` tests run without a display and cover shape geometry, image decoding,
pixel edits, PNG round trips, font loading, text measurement and composition.
The [test font](test/assets/README.md)
is embedded only in test targets.
`GPU_` tests open windows and require a display and a supported GPU driver.
The triangle test cycles through a scene with shapes, text and sprites, a 1,026-triangle
grid with overlapping colors, a clear-only frame and 5,001 texture runs, then draws the first
scene again. It presents 13 frames and closes automatically. Native GPU tests also cover
event routing, live redraws, deferred redraw errors, sprite geometry and texture lifetime
across windows.
Input tests inject mouse, keyboard and touch events and attach a [virtual
gamepad](test/EventGamepad.test.cpp) to check mappings, capabilities, focus
changes, motor strengths, rumble failures and disconnections during feedback.

For headless Linux tests, the dev container includes Xvfb and Mesa's software
Vulkan driver. Run these commands from the repository root in the container.

```sh
cmake --preset linux-gcc-debug
cmake --build --preset linux-gcc-debug
ctest --preset linux-gcc-debug-unit
SDL_VIDEO_DRIVER=x11 SDL_GPU_DRIVER=vulkan xvfb-run -a ctest --preset linux-gcc-debug-gpu
```

Emscripten runs unit tests in Node.js. The [WebGPU test runner](test/vscode)
uses an isolated desktop VS Code webview. The [input test](test/Event.test.cpp)
queues all four input types and checks that dispatch resumes in order after
a handler returns an error. The [fill](test/FillRendering.test.cpp) and
[gradient](test/GradientRendering.test.cpp) tests read back offscreen pixels
to check winding, edge coverage, color stops and retained edits.
The AA and path workload tests check the same rendering and reference
code as the [benchmarks](#webgpu-benchmarks) without timing thresholds.
The [flight readout](test/TextScaleRendering.test.cpp) and [ship](test/Ship.test.cpp)
tests check retained text across display scales, exhaust timing and hull
replacement. The [Chrome game checks](docs/roadmap.md#repeat-the-game-checks)
exercise the built pages with keyboard, pointer, simulated controller,
touch and microphone input. They use a temporary profile and muted output.

The triangle test checks blend order, clearing, triangle gradient, line thickness, rounded
rectangle corners and all four outlines, including the translucent join
at the triangle's tip. It samples the foreground, gaps and accent in multiline
UTF-8 text and checks sprite cropping, tint, alpha blending, flipping and
rotation around an off-center origin. It samples across both wrap boundaries
of a 2 × 2 repeating texture after a [right-column update](#updating-a-texture).
The test [captures](#capturing-a-render-texture) both rows of the offscreen
texture, including a half-transparent texel, before drawing it rotated.
It also checks that a frame with 5,001 texture runs reaches the screen.
At the fragment uniform limit, the runner
samples two six-box scenes. One fits only after grouping draws by color.
The other fits only when the renderer falls back to painter order.

CTest launches and closes the test host. Only the WebGPU suite requires VS Code with
WebGPU support. If CMake cannot locate it, set `FUNGL_VSCODE_EXECUTABLE`
to the path of the desktop executable. On macOS the GPU preset launches
the app directly at 1× scale for the fixed 640 × 400 canvas checks.
This setting applies only to the isolated test window.

```powershell
cmake --preset windows-emcc-debug
cmake --build --preset windows-emcc-debug
ctest --preset windows-emcc-debug-unit
ctest --preset windows-emcc-debug-gpu
```
