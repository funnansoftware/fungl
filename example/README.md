# fungl examples

Each example has its own `CMakeLists.txt` and a `main.cpp` that imports
`std` and `fungl`. They run from any directory without external assets.

## [Bouncing Ball](bouncingball/main.cpp)

Resize the window to change the playing field. The ball changes color each
time it hits an edge.

## [Fireworks](fireworks/main.cpp)

Click or tap to set off a burst at that point. Leave the window idle to
watch the automatic show.

## [Falling Sand](fallingsand/main.cpp)

Hold the left mouse button or touch the playfield to pour sand. Drag to
move the stream. Grains fall straight down, slide around obstacles and
stack into piles. Right-drag to dig a hole, or press **C** to clear the
field. The counter in the upper right shows frames per second (FPS),
averaged over half a second.

## [Pixel Painter](pixelpainter/main.cpp)

Edit the starter rocket or choose **Clear** for a blank 16×16 canvas. The
checkerboard marks transparent pixels. The live preview shows one image
without the grid. Switch to a 3 × 3 preview to see how the edges meet when
the image repeats. Painting along an edge updates all nine tiles.

| Action | Controls |
| --- | --- |
| Paint | Select a swatch, then click, tap or drag on the grid. Press **P** to return to the pencil. |
| Erase | Choose **Eraser** or press **E**. Right-drag to erase temporarily. |
| Open a PNG | Choose **Open** or press **O**, **Ctrl+O** or **Cmd+O**. Pick a 16×16 PNG. |
| Save as | Choose **Save** or press **Shift+S**, **Ctrl+S** or **Cmd+S** to choose a destination. Browsers without a save picker start a download. |
| Undo | Choose **Undo** or press **Z**. A stroke, Clear or opening different artwork counts as one step. The editor keeps up to 32 steps. |
| Toggle tiled preview | Press **T**, choose **Tile**, or click or tap the preview. |
| Export artwork | Choose **Export PNG** or press **S** for the original 16×16 image, even in tiled mode. |
| Export preview | Choose **PNG [V]** above the preview or press **V** for a 192×192 image of the single tile or the 3 × 3 pattern. |
| Take a screenshot | Press **W** to save the last displayed frame at the window's pixel resolution, including the grid and controls. |

Press **Tab** or **Shift+Tab** to move between commands, the palette and
the tools. Use the arrow keys to select a color or switch tools. Press
**Enter** or **Space** to activate the focused control. Selecting the current
color again also returns to Pencil.

On macOS and in the browser, the [accessibility adapters](../docs/ui-controls.md#platform-integration)
expose the toolbar controls. Each swatch has a color name. **Undo** keeps
its name when the button shows **Z**. Export results are announced without
moving focus. The drawing grid itself has no screen reader controls.
Tab wraps on desktop. In the browser, Tab past the last control or
Shift+Tab before the first moves to a page link. Reverse direction to return.

Buttons activate on release. Move off a button before releasing to cancel.
Painting starts on press and keeps the same mouse button or finger until
release. Crossing the toolbar during a stroke leaves its settings alone.

Artwork and preview PNGs keep transparency and omit the grid and controls.
Canceling a picker leaves the canvas and files unchanged. A failed open
keeps the last artwork available. Use **S** for a quick export without a picker.
On desktop, exports go to the working directory as `pixel-painter.png`,
`pixel-painter-preview.png` or `pixel-painter-window.png`. Subsequent exports
add a number to the filename. The terminal shows the path. In a browser,
export starts a PNG download.

## [Instrument Panel](instrumentpanel/main.cpp)

Track simulated aircraft on a north-up radar and steer the horizon on a
primary flight display. Each instrument occupies a **portal** with its
own camera and controls. On first launch the two portals sit side by side
in a wide window and stack in a tall one.

### Arrange the portals

Drag **Traffic Radar** by its title with the left mouse button or one
finger. The radar shrinks to give you room to move it. Release it over
the flight display to leave it floating, or move the pointer to the
right edge. The preview shows both portals trading places. Release to
keep the new arrangement or press **Esc** to cancel.

| Action | Controls |
| --- | --- |
| Move | Drag the title bar and release away from a docking edge. |
| Dock | Drag the title to the left or right edge, or to the top or bottom in portrait. An instrument already docked there moves to the other slot. |
| Resize | Drag the diagonal grip in the lower-right corner. The top-left corner stays fixed. A floating portal can be 60–100% of its docked size, subject to the available space. |
| Bring to front | Click or tap a visible part of a portal, or press **P** to raise the other portal. A bright line marks the front portal's title bar. |
| Restore the layout | Choose **Tile** or press **Home**. This keeps the current flight, selected track, range and pause state. |

The pointer that starts a drag keeps control even when it crosses the
other portal. Resizing the window or losing focus cancels an unfinished
layout change.

### Keyboard focus and buttons

Press **Tab** twice to focus **Pause**. A white outline marks the focused
button. Press **Enter** to pause, then **Enter** again to resume. Moving
the pointer over a different button highlights it without moving the outline.

| Action | Controls |
| --- | --- |
| Move keyboard focus | **Tab** moves forward and **Shift+Tab** moves backward. Both wrap on desktop. In the browser they move to page links at either end. Reverse direction to return. |
| Activate a focused button | Press and release **Enter**, keypad **Enter** or **Space**. Holding the key down won't repeat the action. |
| Cancel and clear focus | Press **Esc**. With no button focused, **Space** pauses or resumes the simulation. |
| Click or tap | Press a button and release on the same button. Release elsewhere to cancel. A pointer press clears keyboard focus. |

The order is **Tile**, **Pause** or **Resume**, **Reset**, the four radar
ranges from **10** to **80**, then **Auto** or **Manual**. Tabbing leaves
both portals in place and skips a button if another portal covers its center.
Press **P** to uncover it. After clicking a button, **Tab** continues from
that button. If a portal covers the focused button, its outline disappears
and traversal continues from its place in the order. For example, if all
four ranges are covered while **80** has focus, **Shift+Tab** moves to
**Reset**. A resize keeps focus on an eligible button. Switching away
from the window cancels any press and returning restores eligible focus.

### Row and column layout

Resize the window from wide to tall. The two dock slots change from a row
to a column. The header drops the clock and drag hint to make room for the
title. Floating portals keep their relative positions in the workspace.

The example's [LinearLayout](instrumentpanel/LinearLayout.h) works in local
coordinates. Each child supplies a [minimum, preferred and maximum size](instrumentpanel/LayoutSize.h).
`measure` combines those sizes with padding and spacing, so a parent can treat
a whole row as one child. For example, the [header](instrumentpanel/PanelLayout.cpp)
measures **Pause** and **Reset** together, gives the caption the remaining
width, then arranges the two buttons inside their assigned space.

`arrange` returns one rectangle per child in order. Children share extra
space or a shortage in proportion to how far they can grow or shrink.
Once every child reaches its maximum, alignment positions the group.
Below the combined minimum, the children and gaps shrink together inside
the padding. The [layout tests](../test/LinearLayout.test.cpp) exercise
these rules without a window or GPU.

The panel computes these rectangles once for each design. Resizing within
the same design scales the scene, including the button hit areas. The
radar range row stays in the portal's local coordinates as the portal moves.

### Reopen a saved layout

Move and resize the radar, then close the example or reload the page.
The panel automatically saves completed changes, even while paused.
It remembers each portal's dock or floating position and size, along
with which portal was in front. The flight, selected track, radar range,
pause state and keyboard focus start fresh. **Tile** saves the original
arrangement and preserves the current simulation and portal order. **Reset** also restarts
the simulation and brings the flight display to the front.

Try reopening in portrait. A portal docked on the right moves to the
bottom. A floating portal keeps its relative position within the space
it can travel, so its title and resize grip stay inside the window.

The [example](instrumentpanel/LayoutStorage.cpp) writes `layout.txt` in
the per-user directory returned by
`SDL_GetPrefPath("funnansoftware", "instrumentpanel")`. On macOS this is
`~/Library/Application Support/funnansoftware/instrumentpanel/`. The web
build uses the `fungl.instrumentpanel.layout` key in `localStorage`.
Reopen it with the same browser profile, protocol, host and port.
If the layout is missing or invalid, the panel starts tiled. If storage
is blocked, the panel still works for the session and reports the error
in the console.

### Use the instruments

| Action | Controls |
| --- | --- |
| Select a track | Click or tap its marker to see the call sign, bearing and distance below the radar. Select empty space inside the circle to clear it. |
| Change range | Choose **10**, **20**, **40** or **80** nautical miles (NM), scroll over the radar or press **+** or **−**. |
| Adjust pitch and bank | Drag on the flight display or use the arrow keys. Up and down change pitch. Left and right change bank. |
| Switch between manual and automatic attitude | Choose **Auto** or **Manual**, or press **A**. Airspeed, altitude and heading continue to animate in either mode. |
| Pause or resume | Choose **Pause** or **Resume**, or press **Space** with no button focused. You can still select tracks, change range and steer while paused. |
| Restart | Choose **Reset** or press **R** to restore the default layout, initial tracks, 40 NM range and automatic flight. |

Pause at the start and switch from 40 to 80 NM. The amber diamond for
**FL271** moves halfway toward the center. Its size, stroke width and
call sign stay the same. At 10 NM the track is outside the circle, but
the readout still shows its bearing and distance.

The example uses the built-in bitmap font by default. On desktop, pass
`--font path/to/font.ttf` to the executable to draw the call signs with
a [font at display scale](../README.md#text-at-display-scale). Try moving
the window between displays while paused to compare the same labels.

## [Scene Editor](sceneeditor/main.cpp)

Arrange two landscape postcards and a round sticker. The mint frame
shows the selected sprite's visible bounds in window units. Try clicking
inside the frame just outside the sticker. If a postcard lies underneath,
you'll select it through the transparent corner.

| Control | Action |
| --- | --- |
| Drag with one finger or the left mouse button | Select the top item and move it from the point you grabbed |
| Add a second finger anywhere on the board | Move both fingers to pan the item, pinch to resize it or twist to rotate it |
| Tap or click empty space | Clear the selection |
| **R** | Rotate the selection clockwise by 15 degrees |
| **F** | Bring the selection to the front |
| **H** | Hide the selection |
| **A** | Show all items |

Try holding one corner of a postcard still while moving your second
finger in an arc. The postcard turns around the held corner. You can
scale it from ¼ to 4 times its original size. Lift either finger to
continue dragging with the other. If a third finger is already on the
board, it takes over without moving the card.

Drag a card to the edge of the board to see the frame stop at the clip.
Resizing the window, switching away or canceling an active touch ends
the gesture. The example draws its own [artwork](sceneeditor/Artwork.cpp)
and keeps edits in memory.

## [Meteor Courier](meteorcourier/main.cpp)

Collect five blue crystals, then steer into the green docking gate near the
top of the screen. A meteor costs one of your three hearts. A gold shield
briefly protects you after a hit. Try to beat your delivery time on the
next flight.

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Steer | WASD or arrow keys | Left stick or D-pad |
| Launch, resume or fly again | Space or Enter | Bottom face button (`South`) |
| Load a ship on the launch screen | L | — |
| Pause or resume | P or Escape | Start |
| Cycle music volume with a track loaded | M | Left shoulder (LB) |
| Cycle sound effects volume | F | Right shoulder (RB) |

The game pauses when the window loses focus. To try
[held controls](../README.md#held-controls-after-focus-changes), hold the
D-pad to the right, switch away and return. The flight stays paused.
Press **Space** while still holding right and the ship should move right.
Restoring a held launch or pause button leaves the game paused.
Some platforms clear held keys and require a fresh key press.
The [macOS and Chrome checks](../docs/roadmap.md#repeat-the-game-checks)
required a fresh keyboard direction. A held virtual D-pad kept steering
after a fresh resume command.

On systems that report background transitions, the game pauses the
flight and its audio and waits without drawing. On return, the first
frame skips the time spent away. Resume the flight with a fresh command.

Listen for a rising chirp when you collect a crystal and a low thud when a
meteor takes a heart. The game [generates both sounds](meteorcourier/Effects.cpp)
when you launch. Effects can overlap and stop when you pause or restart.
If audio is unavailable, the game continues silently.

When a meteor costs you a heart, the steering gamepad gives one short
[rumble](../README.md#gamepad-rumble) if it supports feedback. The pulse
lasts 120 ms and works with audio off. Collecting a crystal or touching a
meteor while invulnerable gives no pulse.

### Action bindings

Meteor Courier is a single-player game. The last gamepad to press a
steering button or move a bound stick beyond its dead zone steers the
ship and receives collision feedback. A second pad can pause or change
volume without taking over or receiving the pulse.
When focus returns, the previous steering pad keeps control if it still
reports a direction. Otherwise the game picks the first connected pad
with a held direction or a bound stick beyond its dead zone.
Disconnecting or remapping the steering pad clears its selection.
Move a stick or press a direction to take over again.

When a gamepad connects or its mapping changes, the terminal or browser
console shows its name, device ID and how many buttons and axes it supports.
Meteor Courier [checks the current bindings](meteorcourier/main.cpp)
against the controller's supported controls. The report shows whether
both stick axes, all four direction buttons, launch, pause and rumble are
available. Unplugging the controller prints its device ID.

You can combine the keyboard and D-pad. Holding **A** and **Left** moves
at the same speed as holding either alone. Opposite directions cancel.
Digital directions take priority over the stick until you release them.
The [steering code](meteorcourier/Controls.cpp) uses
[`fungl::ClampLength`](../README.md#vector-math) to limit the movement
vector to length 1. Diagonal input stays within the ship's top speed.
With the game's 20% dead zone, pushing the stick 60% of the way along
one axis gives half speed.

To change the layout in code, copy the [bindings](meteorcourier/Bindings.h)
and replace them before polling. For example, add **Z** for launch and
steer with the right stick.

```cpp
Controls controls;
auto bindings = controls.getBindings();
bindings.start.keys.push_back(Bindings::Key::Z);
bindings.horizontal = Bindings::Axis::RightX;
bindings.vertical = Bindings::Axis::RightY;
controls.setBindings(std::move(bindings));
```

Each digital action accepts a list of keys and a list of buttons. Empty
a list to unbind that input type. [Controls](meteorcourier/Controls.cpp)
reads held directions and per-frame command presses after the window
processes events. Pressing two controls for one command in the same poll
fires it once. Focus loss clears active input and keeps the layout.
Bindings live in memory for the session. The on-screen hints describe
the defaults.

### Stream a local WAV

Pass `--music` with a WAV file to add a looping soundtrack. You can
also pass a custom ship PNG in the same command.

```powershell
.\build\windows-debug\example\meteorcourier.exe --music ".\flight.wav"
```

```sh
./build/linux-gcc-debug/example/meteorcourier "./ship.png" --music "./flight.wav"
```

In a browser, press **B** on the launch screen to choose a WAV. The page
copies the file into its local virtual filesystem and shows **WAV SELECTED**.
If you launch while the browser is reading a WAV or ship PNG, the game
remembers the command until the read finishes. Switching away cancels
the pending launch. No file is uploaded.

Launch to start the track. Use **M** or **LB** for music and **F** or **RB**
for effects. Each press lowers the corresponding volume in 25% steps
from full to silent and back to full. The flight display shows
both levels. Pausing keeps the music position and stops the effects.
Resuming continues from that position. Each new flight restarts the track
and keeps your volume settings. A **WAV ERROR** leaves effects available.

### Fly your Pixel Painter ship

1. In [Pixel Painter](#pixel-painter), draw your ship facing up with its
   cockpit near the center. Erase the background to keep it transparent.
2. Choose **Export PNG**. The game accepts a 16×16 image with at least one
   visible pixel. Every design uses the same collision radius.
3. On the launch screen, press **L**. The desktop game reads
   `pixel-painter.png` from the working directory in the background. In a
   browser, choose a local PNG and wait for **CUSTOM SHIP**.

You can also drop a PNG on the launch screen on desktop or in a browser.
The game tries the first PNG in a completed drop. The ship needs at
least one visible pixel. On desktop, **L** reloads the dropped path.

On desktop, press **L** again during **READING PNG** to cancel. Launching
before the read completes cancels it and flies the current ship. If the file
is missing or invalid, the built-in rocket or your last good ship stays
available. Fix the file and press **L** to retry.

For a numbered export or a file in another directory, pass its path when
starting the desktop game. The game starts the read automatically. Press
**L** on the launch screen to reload that path. Each reload reads the
file again, so you can edit the PNG between flights without restarting.

```powershell
.\build\windows-debug\example\meteorcourier.exe ".\pixel-painter-1.png"
```

```sh
./build/linux-gcc-debug/example/meteorcourier "./pixel-painter-1.png"
```

## [Push to Talk](pushtotalk/main.cpp)

Hold **Space** to record a message through the default microphone. The
first press may prompt for permission. Watch the input meter as you speak.
Release **Space** to close the microphone and hear your message. After
five seconds recording stops automatically and waits for you to release
the key. Messages stay in memory and never leave the device.

Press **T** for a short test tone, even during recording. Try headphones
to keep the tone out of the recording. **Escape**, losing focus or closing
the window cancels recording and stops playback. If a permission prompt
takes focus, return to the window and press **Space** again.

## [Text Editor](texteditor/main.cpp)

Start with a generated 100,000-line log or open a UTF-8 text file.
On desktop you can also pass a path at launch. Use **Cmd** in place of
**Ctrl** on macOS. Opening another document or closing the editor with
unsaved changes asks for confirmation. Cancel to keep editing.

Each editor column holds one **grapheme cluster**, a group of Unicode code
points that a reader usually sees as one character. For example, paste
`Aé👩🏽‍💻B` and press Left twice. The caret lands between the accented
letter and the emoji. Backspace removes the letter with its accent, and
Delete removes the whole emoji. The built-in bitmap font shows one `?`
per non-ASCII cluster. The document keeps each cluster's original UTF-8 bytes.
With `--font`, the document and the filename in the header use the same
font. Long names clip at the edge of the available header space.

| Action | Controls |
| --- | --- |
| Place the caret | Click a line or use the arrow keys. Home and End jump within the line. |
| Select | Drag across text, hold Shift while navigating, or press Ctrl+A for the entire document. |
| Undo and redo | Ctrl+Z undoes an edit. Ctrl+Shift+Z or Ctrl+Y redoes it. |
| Open and save | F3 or Ctrl+O opens a file. F4 or Ctrl+S saves it. Ctrl+Shift+S chooses a new destination on desktop. |
| Edit | Type, press Enter to split a line, or press Backspace or Delete to remove text and join lines. Tab inserts four spaces. |
| Copy and cut | Ctrl+C copies the selection. Ctrl+X cuts it on desktop. |
| Paste | Press Ctrl+V or Cmd+V for clipboard text. F2 inserts 1,000 generated lines at the caret. |
| Scroll | Drag the scrollbar thumb, click the track, use the wheel, or press Page Up or Page Down. Ctrl+Home and Ctrl+End jump to the first and last lines. |

On desktop the first save of the generated log prompts for a path. The
editor preserves the UTF-8 byte order mark and existing line endings.
In a browser, use F3 and F4 if the browser claims a shortcut. Saving
downloads a copy. The editor keeps the unsaved marker because the page
cannot confirm whether the download finished.

The editor waits for events between caret blinks, 550 ms apart. Scroll
the caret offscreen or switch windows and the blink timer stops. The
caret stays steady during composition. A browser paste wakes the editor
even when the browser handles the keyboard shortcut itself.

The header shows the presentation rate sampled over at least half a second.
This rate drops when idle. The footer shows timings
for the last frame with input. **CPU** covers applying the edits, updating the
visible text and recording draw commands. **Incl. display** also includes
`window.display()`, which can wait for the display refresh. Both exclude
file loading, polling events and reading the clipboard.

### IME composition

On desktop, use `texteditor [--benchmark] [--font font.ttf] [file.txt]`.
Choose a font with glyphs for your input language. For example, on a
Windows system with MS Gothic installed, run

```powershell
.\build\windows-release\example\texteditor.exe --font "$env:WINDIR\Fonts\msgothic.ttc"
```

1. Select a Japanese input method and click in the middle of a line. Type
   a reading and start conversion. The underlined preview pushes the rest
   of the line to the right. The highlight follows the IME selection.
2. Change candidates and check that the system list appears near the
   preview caret. Cancel conversion and composition. The original line
   should reappear unchanged. Repeat and accept a candidate. Its text
   should appear once, without an extra newline.
3. Repeat after scrolling, resizing and changing display scale. The editor
   clears the preview on focus loss and stops reporting the caret while
   it is offscreen.

On macOS, try the Japanese – Romaji input source and Hiragino Sans.
Type `kanji` before the final period on a line and use Space to cycle
through candidates. Press Escape to cancel or Return to confirm the
selection and finish conversion.

On macOS, zoom the window while the candidate list is open, cycle to
another candidate and restore the window. The [list should follow the caret](../docs/roadmap.md#text-composition-and-caret-placement)
and the preview should stay underlined until you cancel or finish conversion.

```sh
./build/arm64-macos-clang-debug/example/texteditor --font "/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc"
```

The [example](texteditor/main.cpp) sets `SDL_HINT_IME_IMPLEMENTED_UI` to
`"composition"` before creating the window. The OS handles the candidate
list. The input rectangle starts at the caret so systems that ignore
the cursor offset still place candidates near the preview. Preview
events and placement support depend on the platform and input method.
With `--font`, the editor measures complete lines using that font's glyph
advances. Clicks, selection, composition and the caret use the same layout.
Text that requires shaping, a second font or right-to-left layout can
still appear incorrectly.

The [editor view](texteditor/View.cpp) maps the IME's code-point offsets to
grapheme boundaries. A cursor inside a cluster moves to its end, and a
selection expands to cover every cluster it touches. The view uses the
visible line's [text layout](../README.md#text-layout-and-hit-testing)
to place both ends of the underline and highlight the selected text.

### Repeatable benchmark

Use a Release build for measurements. For example, in a Visual Studio
Developer PowerShell, run any of the following after building the target.

```powershell
cmake --preset windows-release
cmake --build --preset windows-release --target texteditor
.\build\windows-release\example\texteditor.exe
.\build\windows-release\example\texteditor.exe ".\large-file.txt"
.\build\windows-release\example\texteditor.exe --benchmark
.\build\windows-release\example\texteditor.exe --benchmark ".\large-file.txt"
```

`--benchmark` polls continuously without waiting for the caret. It
starts halfway through the document, warms up for ten frames,
then runs 40 frames each of typing one character, Backspace, Delete, pasting
1,000 lines and scrolling up three lines. The benchmark alternates two paste
samples so the visible rows change. All operations run in sequence on the
same in-memory document. The window closes automatically and the terminal
reports the median and 95th percentile for each operation. Keep the window
size the same when comparing runs.

#### Large-document baseline

At revision `0d235a3`, pasting 1,000 lines took the most CPU time on both
backends. With VSync, median times including display stayed near 4.16 ms
for every operation. Use CPU time to compare editing costs across revisions.

These Windows Release runs used a Ryzen 9 9950X3D and Radeon RX 9070 XT.
To repeat them, run `texteditor.exe --benchmark` without a file in the
default 1280 × 720 window. Alternate `$env:SDL_GPU_DRIVER` between
`'direct3d12'` and `'vulkan'` for three runs each. Each run starts with
100,000 generated lines. The table shows **median / p95 in ms per frame**,
taking the median of each reported statistic across the three runs.

| Operation | D3D12 CPU | D3D12 incl. display | Vulkan CPU | Vulkan incl. display |
| --- | ---: | ---: | ---: | ---: |
| Type | 0.045 / 0.068 | 4.158 / 4.293 | 0.062 / 0.067 | 4.168 / 4.299 |
| Backspace | 0.062 / 0.067 | 4.160 / 4.292 | 0.062 / 0.067 | 4.162 / 4.308 |
| Delete | 0.053 / 0.060 | 4.152 / 4.289 | 0.059 / 0.063 | 4.152 / 4.335 |
| Paste 1,000 lines | 0.340 / 0.569 | 4.160 / 4.320 | 0.470 / 0.579 | 4.146 / 4.330 |
| Scroll up three lines | 0.083 / 0.112 | 4.153 / 4.317 | 0.106 / 0.112 | 4.155 / 4.305 |

#### Windows editing costs

The [Windows baseline](#large-document-baseline) was repeated at `56ad18c`
with the built-in bitmap font and Arial on a Ryzen 9 9950X3D and
Radeon RX 9070 XT. The static Release build used MSVC 19.51.36257.
These measurements come from the unlocked desktop at 1280 × 720.
Each round ran the bitmap font on Direct3D 12 and Vulkan, then Arial on
the same two drivers. To select Arial, add `--font "$env:WINDIR\Fonts\arial.ttf"`
after `--benchmark`.

Each cell shows **median / p95 in milliseconds per frame** for 40 samples
per operation, taking the median of each statistic across three runs.

| Driver | Operation | Bitmap CPU | Bitmap incl. display | Arial CPU | Arial incl. display |
| --- | --- | ---: | ---: | ---: | ---: |
| D3D12 | Type | 0.057 / 0.107 | 4.154 / 4.332 | 0.067 / 0.120 | 4.141 / 4.906 |
| D3D12 | Backspace | 0.053 / 0.105 | 4.157 / 4.295 | 0.061 / 0.093 | 4.154 / 4.343 |
| D3D12 | Delete | 0.032 / 0.062 | 4.157 / 4.497 | 0.036 / 0.062 | 4.153 / 4.490 |
| D3D12 | Paste 1,000 lines | 0.258 / 0.417 | 4.164 / 4.308 | 0.507 / 0.721 | 4.154 / 4.341 |
| D3D12 | Scroll up three lines | 0.067 / 0.129 | 4.165 / 4.321 | 0.332 / 0.501 | 4.151 / 4.515 |
| Vulkan | Type | 0.055 / 0.105 | 4.145 / 4.413 | 0.072 / 0.129 | 4.156 / 4.557 |
| Vulkan | Backspace | 0.064 / 0.117 | 4.144 / 4.470 | 0.065 / 0.125 | 4.151 / 4.400 |
| Vulkan | Delete | 0.039 / 0.067 | 4.149 / 4.442 | 0.039 / 0.073 | 4.135 / 4.481 |
| Vulkan | Paste 1,000 lines | 0.316 / 0.493 | 4.177 / 4.395 | 0.573 / 0.895 | 4.164 / 4.504 |
| Vulkan | Scroll up three lines | 0.079 / 0.134 | 4.160 / 4.405 | 0.365 / 0.652 | 4.160 / 4.464 |

Pasting 1,000 lines still took the most CPU time on both drivers. With
Arial, scrolling took about five times as much median CPU time as with
the bitmap font. Median frame times including display stayed between
4.135 and 4.177 ms across all operations.

After the [filename header](texteditor/View.cpp) started using the loaded
font at `f2e0f94`, the same three rounds gave median frame times including
display of 4.141 to 4.174 ms. With Arial, median CPU time for typing was
0.063 ms on Direct3D 12 and 0.084 ms on Vulkan. Pasting 1,000 lines
remained the most expensive operation at 0.524 and 0.564 ms respectively.

#### macOS editing costs

On an Apple M4 with Metal, alternate the following commands three times
in the same 1280 × 720 window. Each run opens the generated 100,000-line
log and records 40 frames per operation. The table shows the median of
the three reported medians and p95s, in milliseconds.

```sh
./build/arm64-macos-clang-release/example/texteditor --benchmark
./build/arm64-macos-clang-release/example/texteditor --benchmark --font /System/Library/Fonts/Supplemental/Arial.ttf
```

| Operation | Bitmap CPU | Bitmap incl. display | Arial CPU | Arial incl. display |
| --- | ---: | ---: | ---: | ---: |
| Type | 0.066 / 0.102 | 16.532 / 16.950 | 0.065 / 0.190 | 16.571 / 17.105 |
| Backspace | 0.096 / 0.112 | 16.592 / 16.945 | 0.155 / 0.183 | 16.577 / 16.871 |
| Delete | 0.096 / 0.107 | 16.560 / 16.900 | 0.072 / 0.157 | 16.595 / 16.901 |
| Paste 1,000 lines | 0.740 / 0.847 | 16.545 / 16.847 | 1.123 / 1.433 | 16.587 / 17.001 |
| Scroll up three lines | 0.142 / 0.155 | 16.519 / 16.827 | 0.748 / 0.814 | 16.542 / 16.861 |

As in the Windows baseline, pasting 1,000 lines took the most CPU time.
An earlier single bitmap run on the same Mac at `1c95fe5` measured 0.727 ms
for paste and 0.146 ms for scrolling. At `8d8f3ef`, bitmap paste and
scrolling stayed within 0.02 ms of those measurements.
Proportional layout added 0.61 ms to the median scroll. All five operations
stayed near 16.6 ms including display. Compare CPU times on the same host
because hardware and refresh rates differ.

## Build and run

Set up the [build tools](../README.md#building) for your platform, then run
the commands below from the repository root. CMake builds all examples
by default. To build only Pixel Painter, for example, add `--target pixelpainter`
to the build command.

If you previously disabled examples in this build directory, reconfigure
once with `-DBUILD_ENABLE_EXAMPLES=ON`. To skip the test dependencies, add
`-DBUILD_ENABLE_TESTS=OFF` to the configure command.

### Windows

Use an x64 Visual Studio Developer PowerShell. Run one example at a time.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
.\build\windows-debug\example\bouncingball.exe
.\build\windows-debug\example\fireworks.exe
.\build\windows-debug\example\fallingsand.exe
.\build\windows-debug\example\pixelpainter.exe
.\build\windows-debug\example\instrumentpanel.exe
.\build\windows-debug\example\sceneeditor.exe
.\build\windows-debug\example\meteorcourier.exe
.\build\windows-debug\example\pushtotalk.exe
.\build\windows-debug\example\texteditor.exe
```

### Linux and macOS

The commands below use the Linux GCC preset. On Apple Silicon, substitute
`arm64-macos-clang-debug` for `linux-gcc-debug` throughout.

```sh
cmake --preset linux-gcc-debug
cmake --build --preset linux-gcc-debug
./build/linux-gcc-debug/example/bouncingball
./build/linux-gcc-debug/example/fireworks
./build/linux-gcc-debug/example/fallingsand
./build/linux-gcc-debug/example/pixelpainter
./build/linux-gcc-debug/example/instrumentpanel
./build/linux-gcc-debug/example/sceneeditor
./build/linux-gcc-debug/example/meteorcourier
./build/linux-gcc-debug/example/pushtotalk
./build/linux-gcc-debug/example/texteditor
```

### WebAssembly

After [setting up Emscripten](../README.md#webassembly), build the HTML
pages and serve them locally. This example uses Python 3 on Windows.

```powershell
cmake --preset windows-emcc-debug
cmake --build --preset windows-emcc-debug
python -m http.server 8136 --bind 127.0.0.1 --directory build/windows-emcc-debug/example
```

Open [Bouncing Ball](http://127.0.0.1:8136/bouncingball.html),
[Fireworks](http://127.0.0.1:8136/fireworks.html),
[Falling Sand](http://127.0.0.1:8136/fallingsand.html),
[Pixel Painter](http://127.0.0.1:8136/pixelpainter.html),
[Instrument Panel](http://127.0.0.1:8136/instrumentpanel.html),
[Scene Editor](http://127.0.0.1:8136/sceneeditor.html),
[Meteor Courier](http://127.0.0.1:8136/meteorcourier.html),
[Push to Talk](http://127.0.0.1:8136/pushtotalk.html) or
[Text Editor](http://127.0.0.1:8136/texteditor.html) in a WebGPU-capable browser.
Press Ctrl+C in the terminal to stop the server.

## What to look for

- **Bouncing Ball** shows the event and drawing loop in [one file](bouncingball/main.cpp).
  It uses elapsed seconds to move the ball, checks the window size each frame
  and draws smaller, more transparent copies at earlier positions.
- **Fireworks** passes [mouse and touch callbacks](fireworks/main.cpp) to a single `handleEvent()` call.
  [`Fireworks::update`](fireworks/Fireworks.cpp) advances the sparks and launches
  new bursts. `window->draw(fireworks)` draws the stars and each [`Spark`](fireworks/Spark.cpp).
  Each spark draws its trail with short lines and layers translucent circles
  around the tip.
- **Falling Sand** uses a [pixel grid](fallingsand/Sand.cpp) as both the
  simulation state and the image for a single sprite. The [main loop](fallingsand/main.cpp)
  runs gravity at 144 Hz with up to eight [fixed steps](../README.md#fixed-step-simulation)
  per frame. The [brush](fallingsand/Brush.cpp) saves taps between steps
  and repeats a held pour or erase on every step. The loop uploads the
  changed pixels once after all steps. The FPS counter measures completed
  frames over real time and uses the built-in font. Assigning the new reading to
  `labels.counter.text` updates its measured width and the next draw.
- **Pixel Painter** [edits the pixels](pixelpainter/Painter.cpp) of a `fungl::Image`.
  The [toolbar](pixelpainter/Toolbar.cpp) fits a single board to the window.
  Nested rows, columns and a six-column ink grid in `fungl.ui` place the
  controls. The [artwork layout](pixelpainter/Layout.cpp) uses the resolved
  canvas and preview slots for drawing and [hit tests](../README.md#bounds-and-hit-tests).
  A click on a grid line
  selects the tile to its right or below. The right and bottom edges of the
  canvas fall outside the grid. Swatches and tools use their full rectangular
  bounds, including rounded corners. The [input handler](pixelpainter/ToolbarInput.cpp)
  applies actions immediately and suspends control routing during a stroke.
  The painter tracks the smallest rectangle covering the cells changed by
  pencil, eraser, clear and undo. Before drawing or exporting a preview, it
  [uploads that region](../README.md#updating-a-texture) once, even when a
  stroke spans several events. Painting a cell its current color skips the upload.
  Between frames it waits for events, with a timeout while the export message is visible.
  The [view](pixelpainter/View.cpp) shares one [repeating texture](../README.md#filtering-and-wrapping)
  between the canvas and preview. The canvas shares its transform with a retained
  checkerboard. The preview draws one sprite with a 16 × 16 or 48 × 48 source
  rectangle. Switching views requires no texture upload.
  **V** draws the same source rectangle onto a transparent render texture
  and [captures the displayed frame](../README.md#capturing-a-render-texture).
  **S** reads the original image directly. **W** calls `window.capture()` before
  drawing the save confirmation. Edits waiting for the next display stay out
  of the screenshot. All three use [the same PNG writer](pixelpainter/exportPng.cpp).
- **Instrument Panel** keeps the header and both portals in one
  [scene](../docs/scene-graph.md#the-optional-scene-module). The
  [dashboard](instrumentpanel/Dashboard.cpp) groups each portal's frame,
  controls and clipped instrument. Raising a group changes both the draw
  order and which control receives a click, even before the next frame.
  The header buttons, range selector and flight mode use
  [`fungl.ui`](../docs/ui-controls.md) with a [custom painter](instrumentpanel/PanelButton.cpp)
  that keeps the focus ring inside each button. The control tree sets the Tab
  order. A single hit test lets the solid portal frames block covered buttons
  while their shadows let input through. Each instrument uses the
  same [viewport and camera](instrumentpanel/PanelLayout.cpp) for drawing and
  [pointer input](instrumentpanel/InstrumentPanel.cpp).
  [Dragging](instrumentpanel/PortalDrag.cpp) previews both placements until
  release. Only the [committed layout](instrumentpanel/LayoutSettings.cpp)
  is saved. The [input handler](instrumentpanel/PanelInput.cpp) suspends
  control input while the initiating mouse or touch contact drags or steers.
  The dashboard draws temporary docking
  guides over the scene during a move.
  The [radar](instrumentpanel/Radar.cpp) positions tracks in nautical miles
  and cancels the range zoom when drawing markers and labels. Its
  [circular mask](../README.md#circular-viewport-masks) also limits picking
  and wheel zoom. The [flight display](instrumentpanel/FlightDisplay.cpp) moves
  the horizon and pitch ladder behind a fixed aircraft symbol.
- **Scene Editor** [picks sprites](sceneeditor/SceneEditor.cpp) in reverse
  painter order. A custom circle test lets clicks pass through the sticker's
  corners. The editor tracks contacts by device and finger ID and reads
  [touch snapshots](../README.md#querying-input-state) when the pair changes.
  The [board](sceneeditor/main.cpp) uses the same viewport and
  camera for drawing and pointer mapping. The frame uses
  [scene bounds](../README.md#scene-picking-and-bounds) after clipping.
- **Meteor Courier** [maps keyboard and gamepad input](meteorcourier/Controls.cpp)
  to [actions](meteorcourier/Actions.h) once per poll. The [simulation](meteorcourier/Simulation.cpp)
  runs at 120 Hz with up to six steps per frame. Launch and pause commands
  wait for the next step. Resume works immediately while the clock is stopped.
  Steering applies on every step. The drawing interpolates the ship, bank
  angle and falling objects between steps. The [game](meteorcourier/Game.cpp)
  scales the direction by speed and the fixed step duration, then adds it to the ship's position.
  It uses [`fungl::Distance`](../README.md#vector-math) to check for overlapping
  bodies, detect arrival at the gate and leave room around new meteors.
  The [ship](meteorcourier/Ship.cpp) groups its hull and exhaust under one
  scene root so they bank together. [`fungl::SpriteAnimation`](../README.md#sprite-animation)
  switches the exhaust between two 8 × 8 regions every 80 ms of simulation
  time. Pausing holds the current frame and preserves the time left on it.
  The ship updates the flame node's sprite only when the region changes.
  [`fungl::AssetLoader`](../README.md#background-asset-loading) delivers file
  bytes to the main loop. The ship decodes and checks the image before
  [`Cache::replaceTexture`](../README.md#asset-caching-and-reload) uploads
  it and caches both the pixels and texture. The ship replaces only the
  hull, keeping the exhaust animation in phase.
  The [window](meteorcourier/main.cpp) uses
  `Game::Playfield` as its logical size so the 1280 × 720 game and HUD
  scale together on resize. The [renderer](meteorcourier/View.cpp) gives each
  of three retained star layers its own camera with `fungl::RenderScope`.
  Both copies of each layer scroll together. The scope ends before the
  renderer draws the ship. The game combines pickups and damage from all
  steps so a hit early in the frame still triggers sound and rumble.
  [Effects](meteorcourier/Effects.cpp) calls
  `AudioDevice::updateMusic()` each frame to refill the stream while
  crystal and impact sounds play independently.
- **Push to Talk** [handles key presses and releases](pushtotalk/PushToTalk.cpp)
  in event order. It reads mono samples into a bounded buffer, calculates
  the peak level and plays the finished message through `fungl::audio::AudioDevice`.
  The [window](pushtotalk/main.cpp) waits for events while idle.
- **Text Editor** stores the [document](texteditor/Document.cpp) as a vector
  of lines. It uses [utf8proc](texteditor/Grapheme.cpp) to find character
  boundaries and caches byte offsets for the active non-ASCII line.
  The [view](texteditor/View.cpp) reuses one `fungl::Text` per visible row
  and gives each visible grapheme one cell in the bitmap layout.
  Inserting or removing lines can shift the rest of the vector. The
  [input adapter](texteditor/Input.cpp) collects composition updates,
  committed text and editing commands in arrival order, with a browser handler
  for paste. During a live resize, `EventWindow::Type::RedrawRequested` lets
  the view update the visible rows and columns and redraw immediately.
  Queued edits and benchmark steps wait for the main loop to resume.
