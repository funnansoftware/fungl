# fungl examples

Each example is a standalone program that imports `std` and `fungl`.
All four run from any directory without external assets.

## [Bouncing Ball](BouncingBall/main.cpp)

Resize the window to change the playing field. The ball changes color each
time it hits an edge.

## [Fireworks](Fireworks/main.cpp)

Click or tap to set off a burst at that point. Leave the window idle to
watch the automatic show.

## [Pixel Painter](PixelPainter/main.cpp)

Edit the starter rocket or choose **Clear** for a blank 16×16 canvas. The
checkerboard marks transparent pixels. The live preview shows the artwork
without the grid.

| Action | Controls |
| --- | --- |
| Paint | Select a swatch, then click, tap or drag on the grid. Press **P** to return to the pencil. |
| Erase | Choose **Eraser** or press **E**. Right-drag to erase temporarily. |
| Undo | Choose **Undo** or press **Z**. A stroke or Clear counts as one step. The editor keeps up to 32 steps. |
| Save | Choose **Export PNG** or press **S** to export the 16×16 image with transparency. |

On desktop, exports go to the working directory as `pixel-painter.png`,
`pixel-painter-1.png` and so on. The terminal shows the filename. In a
browser, export starts a PNG download.

## [Meteor Courier](MeteorCourier/main.cpp)

Collect five blue crystals, then steer into the green docking gate near the
top of the screen. A meteor costs one of your three hearts. A gold shield
briefly protects you after a hit. Try to beat your delivery time on the
next flight.

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Steer | WASD or arrow keys | Left stick or D-pad |
| Launch, resume or fly again | Space or Enter | Bottom face button (`South`) |
| Pause or resume | P or Escape | Start |

The game pauses when the window loses focus. Stick movement is proportional
to how far you push it beyond the dead zone.

### Fly your Pixel Painter ship

1. In [Pixel Painter](#pixel-painter), draw your ship facing up with its
   cockpit near the center. Erase the background to keep it transparent.
2. Choose **Export PNG**. The game accepts a 16×16 image with at least one
   visible pixel. Every design uses the same collision radius.
3. On the launch screen, press **L**. The desktop game loads
   `pixel-painter.png` from the working directory. The browser opens a
   file picker and reads the selected PNG locally.

For a numbered export or a file in another directory, pass its path when
starting the desktop game. Press **L** on the launch screen to reload that path.

```powershell
.\build\windows-debug\example\MeteorCourier.exe ".\pixel-painter-1.png"
```

```sh
./build/linux-gcc-debug/example/MeteorCourier "./pixel-painter-1.png"
```

## Build and run

Set up the [build tools](../README.md#building) for your platform, then run
the commands below from the repository root. You can build any target on
its own. To skip the test dependencies, add `-DBUILD_ENABLE_TESTS=OFF` to the
configure command.

### Windows

Use an x64 Visual Studio Developer PowerShell. Run one example at a time.

```powershell
cmake --preset windows-debug -DBUILD_ENABLE_EXAMPLES=ON
cmake --build --preset windows-debug --target BouncingBall Fireworks PixelPainter MeteorCourier
.\build\windows-debug\example\BouncingBall.exe
.\build\windows-debug\example\Fireworks.exe
.\build\windows-debug\example\PixelPainter.exe
.\build\windows-debug\example\MeteorCourier.exe
```

### Linux and macOS

The commands below use the Linux GCC preset. On Apple Silicon, substitute
`arm64-macos-clang-debug` for `linux-gcc-debug` throughout.

```sh
cmake --preset linux-gcc-debug -DBUILD_ENABLE_EXAMPLES=ON
cmake --build --preset linux-gcc-debug --target BouncingBall Fireworks PixelPainter MeteorCourier
./build/linux-gcc-debug/example/BouncingBall
./build/linux-gcc-debug/example/Fireworks
./build/linux-gcc-debug/example/PixelPainter
./build/linux-gcc-debug/example/MeteorCourier
```

### WebAssembly

After [setting up Emscripten](../README.md#webassembly), build the HTML
pages and serve them locally. This example uses Python 3 on Windows.

```powershell
cmake --preset windows-emcc-debug -DBUILD_ENABLE_EXAMPLES=ON
cmake --build --preset windows-emcc-debug --target BouncingBall Fireworks PixelPainter MeteorCourier
python -m http.server 8136 --bind 127.0.0.1 --directory build/windows-emcc-debug/example
```

Open [Bouncing Ball](http://127.0.0.1:8136/BouncingBall.html),
[Fireworks](http://127.0.0.1:8136/Fireworks.html),
[Pixel Painter](http://127.0.0.1:8136/PixelPainter.html) or
[Meteor Courier](http://127.0.0.1:8136/MeteorCourier.html) in a WebGPU-capable browser.
Press Ctrl+C in the terminal to stop the server.

## What to look for

- **Bouncing Ball** shows the event and drawing loop in [one file](BouncingBall/main.cpp).
  It uses elapsed seconds to move the ball, checks the window size each frame
  and draws smaller, more transparent copies at earlier positions.
- **Fireworks** combines mouse and touch handlers with [`fungl::Overloaded`](Fireworks/main.cpp).
  Each [`Spark`](Fireworks/Spark.h) is a custom drawable. Its `draw` method
  traces the last part of the spark's flight with short lines and layers
  translucent circles around the tip.
- **Pixel Painter** [edits the pixels](PixelPainter/Painter.h) of a `fungl::Image`.
  After an edit, [the main loop](PixelPainter/main.cpp) uploads one new texture
  that [both sprites](PixelPainter/draw.h) share. [PNG export](PixelPainter/exportPng.h)
  reads the original image using `savePng` on desktop or `encodePng` in the browser.
- **Meteor Courier** converts [keyboard and controller events](MeteorCourier/Controls.h)
  into one steering direction. The [game loop](MeteorCourier/Game.h) handles
  collisions in fixed coordinates. The [renderer](MeteorCourier/View.h) scales
  the playfield to the window, rotates the [ship](MeteorCourier/Ship.h) around
  its center and animates the exhaust from a [sprite sheet](MeteorCourier/Artwork.h).
