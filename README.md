# fungl

The [hello-triangle sample](app/hello-triangle/main.cpp) draws a resizable,
colored triangle using only `import fungl` and the C++ standard library.
Create and use windows on the main thread. Call `processEvents()` on each
open window. A close request closes the window by default. If you register
a handler with `handleEvent`, call `close()` there to accept the request.

Use `clear(color)` to start a frame, `draw(triangle)` to queue each triangle,
and `display()` to present the frame. Vertex positions use the same units as
`getSize()`, with the origin at the top left. RGBA values range from 0 to 1.

## Building

Use CMake 4.5, Ninja and a C++23 compiler with `import std` support. The presets use
the vcpkg submodule to install SDL3 and the DXC shader compiler. CMake compiles
the HLSL shaders into SPIR-V and DXIL and embeds them in the library.

### Windows

Run from an x64 Visual Studio Developer PowerShell at the repository root.

```powershell
git submodule update --init vcpkg
.\vcpkg\bootstrap-vcpkg.bat
cmake --preset windows-debug
cmake --build --preset windows-debug
.\build\windows-debug\app\hello-triangle\hello-triangle.exe
```

SDL selects the GPU driver automatically. To try a specific driver on Windows,
set `$env:SDL_GPU_DRIVER` to `"vulkan"` or `"direct3d12"` before launching.

### Linux

The dev container includes the native X11 and Wayland development packages.

```sh
git submodule update --init vcpkg
./vcpkg/bootstrap-vcpkg.sh
cmake --preset x64-linux-gcc-debug
cmake --build --preset x64-linux-gcc-debug
```

If a build directory predates vcpkg integration, configure once with
`cmake --fresh --preset <preset>` to load the toolchain.
When updating vcpkg, keep the submodule commit and `builtin-baseline` in sync.

## Window integration test

The optional test opens real windows and requires a display and a supported GPU.
It checks event routing, drawing after another window closes, and reopening.

```powershell
cmake --preset windows-debug -DFUNGL_BUILD_GPU_TESTS=ON
cmake --build --preset windows-debug
ctest --preset windows-debug
```
