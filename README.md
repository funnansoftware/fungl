# fungl

## Building

Use CMake 4.5, Ninja and a C++23 compiler with `import std` support. The presets use
the vcpkg submodule to install SDL3 from `vcpkg.json` during configuration.

### Windows

Run from an x64 Visual Studio Developer PowerShell at the repository root.

```powershell
git submodule update --init vcpkg
.\vcpkg\bootstrap-vcpkg.bat
cmake --preset windows-debug
cmake --build --preset windows-debug
```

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
