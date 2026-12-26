---
name: fungl-cmake-style
description: Apply fungl's target and file conventions when writing or reviewing CMakeLists.txt and .cmake files, especially example executables, source lists, dependencies, and platform options.
---

# fungl CMake style

## Example executables

Follow [experiment](../../../example/experiment/CMakeLists.txt). Give each
example a local `project()` with the lowercase folder name. Use
`${PROJECT_NAME}` for the target throughout that directory.

```cmake
project(bouncingball)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl
)
```

- Keep these blocks separate even for one source. List `main.cpp` first,
  then each remaining source on its own line with four spaces of indentation.
  List each linked target on its own line and keep dependencies specific to
  the example. For instance, Text Editor also uses `SDL3::SDL3`.
- Register the folder once in `example_targets` in
  [example/CMakeLists.txt](../../../example/CMakeLists.txt). Its loop sets up
  the `examples` target and separate `targets/<name>` build directories.
  Keep the common output directory and single `fungl_stage_runtime` call there.
- Keep example-specific options on the target. For a custom Emscripten
  shell, pair `--shell-file` with `LINK_DEPENDS` so editing the HTML relinks
  the example. See [Meteor Courier](../../../example/meteorcourier/CMakeLists.txt).

## Other targets and helpers

Declare targets before adding sources and usage requirements. Choose
`PRIVATE`, `PUBLIC` or `INTERFACE` based on what consumers need. Preserve the
library module file sets and public links such as `fungl::scene`'s dependency
on `fungl`. Keep the local `project()` pattern scoped to example directories.

Define each project function in its own file under `cmake/`, named after
the function. For example, define `fungl_shader` in `cmake/fungl_shader.cmake`.
Include the file before calling the function from `CMakeLists.txt`.

## Verification

Use a configured preset with examples enabled. Build the changed target or
run `cmake --build --preset <preset> --target examples` for changes across
examples. Check that executable names and output paths stay the same.
