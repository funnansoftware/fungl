---
name: fungl-style-guide
description: Apply fungl's conventions for C++ file organization, error handling, ignored return values, filesystem paths, STL free functions, element access and loops, test filenames, example names, and CMake function definitions when writing or reviewing C++ or CMake code.
---

# fungl style guide

## C++ file organization

Prefer a separate file for each class, struct, and concept. Name the file
after the unqualified name, preserving capitalization. For module interfaces,
use `src/<Name>.ixx`.

- Class `fungl::DrawList` → `src/DrawList.ixx`
- Struct `fungl::Rectangle` → `src/Rectangle.ixx`
- Concept `fungl::Drawable` → `src/Drawable.ixx`

Register new partitions in `src/CMakeLists.txt` and re-export public ones
through `src/Module.ixx` so callers can continue to use `import fungl;`.

Start every header with `#pragma once` followed by a blank line. Do not
wrap the file in a macro include guard.

Keep headers focused on declarations and type definitions, including in
`example/` and `test/`. Put function bodies, private helpers, and data tables
in the corresponding `.cpp` file. Keep definitions in headers when callers
need them, such as templates and shared compile-time constants.

## Blank lines around scopes

Leave one blank line before a block such as `if`, `for`, `while`, `switch`,
or `try` when it follows a statement or declaration. If a comment introduces
the block, put the blank line before the comment. Keep the opening brace on
the line immediately after the block header.

Leave one blank line after a closing scope brace when another statement,
declaration, or comment follows. Keep consecutive closing braces together.
Do not add blank lines just inside a scope or before a matching `else`,
`catch`, or the `while` of a `do` loop.

```cpp
auto size = window.size();

if (!size)
{
    return std::unexpected{std::move(size.error())};
}

// Start the next frame.
window.clear();
```

Add this spacing when writing code. The project's clang-format configuration
preserves these blank lines but does not insert them around control flow blocks.

## Error handling

Use C++23 `std::expected<T, fungl::Error>` for operations that can fail and
`std::expected<void, fungl::Error>` for fallible commands. Spell the type out
directly without a `Result` alias. Mark these functions `[[nodiscard]]`.
This project convention takes precedence over the upstream recommendation to
throw for operational failures (E.2).

- Return `std::unexpected` with a meaningful `ErrorCode` and an owned message.
  Capture backend diagnostics before cleanup and keep backend types private.
- Check the result before dereferencing it or accessing `.error()`. Propagate
  the original error when forwarding a failure. Avoid throwing `.value()` calls.
- For fallible resource construction, prefer a `[[nodiscard]]` static
  `create()` factory returning `std::expected<T, fungl::Error>` by value.
  Keep construction private so callers receive a fully initialized RAII
  object in one step. Clean up partial acquisitions on failure and allow
  callers to retry by calling `create()` again.
- Make exclusive resource owners such as `Window` move-only. Preserve callback
  and event routing across moves, release any resource replaced by move
  assignment, and leave the source safe to destroy or assign to.
- Keep compiler exception support enabled. Contain exceptions at external
  callback boundaries and report failures through the owning operation.
  A result type alone does not justify marking a function `noexcept`.
- Test returned error codes, cleanup and recovery, including deferred errors.

## Ignored return values

Use `std::ignore` to explicitly discard an unneeded return value. Avoid
`static_cast<void>(...)` for this purpose. For example, a fixed drawing can
discard the ID returned by `RenderList::add`.

```cpp
std::ignore = stars.add(star);
```

Keep checking fallible operations such as `Scene::add` and propagate errors.

## Accessor names

Prefer a noun for a read-only accessor, such as `Texture::size()`. Reserve
the `get` prefix for accessors with a matching setter, such as
`Image::getPixel()` and `Image::setPixel()`.

## Filesystem paths

Use `std::filesystem::path` for filesystem paths in C++ APIs, stored values,
and tests. Pass read-only path arguments by `const std::filesystem::path&`.
Convert to a string only where an external API requires a specific encoding.

If another overload takes an aggregate that callers write in braces, constrain the
path overload with `std::convertible_to<std::filesystem::path>` and forward to a
function that takes `const std::filesystem::path&`. MSVC can otherwise build a path
from two braced values, which makes calls such as `Image::create({64, 64})` ambiguous.

## STL free functions

Prefer a standard free function when it preserves the member function's behavior
and complexity. Use `std::begin`, `std::end`, `std::size`, `std::empty`, and
`std::data` for container access. Apply the same preference to const and reverse
iterators, including `std::cbegin` and `std::rend`.

Use `std::empty(queue_)` in a wait predicate. Keep container-specific operations
such as key lookup in `windows.find(id) != std::end(windows)`.

## Element access and loops

Use `operator[]` when the index is already known to be in range, such as a remainder
of the size or an index the code has just compared with it. If nothing bounds the index
yet, check the size or emptiness explicitly, then use `operator[]`. Keep `.at()` for
an index that nearby code cannot guarantee.

Visit elements with a range-based `for` instead of an index. Take a subspan to visit
part of a container. If the loop also needs the position or walks several containers
in step, use `std::views::zip`.

```cpp
for (const auto& layer : std::span{layers}.first(layerCount))

for (auto&& [i, buffer] : std::views::zip(std::views::iota(0UZ), buffers))

for (auto&& [layer, buffer] : std::views::zip(layers, buffers))
```

`zip` stops at the end of the shortest range, so make sure containers visited in step
have the same size. Do not use `std::views::enumerate` yet. As of version 22, libc++ does
not provide it, which rules out the Emscripten, Android and macOS builds.

`zip` can be measurably slower in a loop that runs for every triangle or retained edit.
There, take the position from `std::views::iota` and index each container:

```cpp
for (const auto i : std::views::iota(first, last))
```

A plain counter is fine when the loop does not use it to visit a container, such as a
loop over pixel rows.

## C++ test files

Name each test source `test/<Class>.test.cpp`. Use the unqualified name of the
class or type under test and preserve its capitalization.

- `fungl::Window` → `test/Window.test.cpp`
- `fungl::Triangle` → `test/Triangle.test.cpp`

Add a suffix for the subject, as in `test/<Class><Subject>.test.cpp`, only when some
of a class's tests need a separate executable or build condition.

- Injected allocation failures → `test/SceneAllocation.test.cpp`, `test/WindowAllocation.test.cpp`
- Frame readback in static builds → `test/SceneRendering.test.cpp`

Include `"Test.h"` and use `UNIT_TEST(Suite, Name)` for display-free tests or
`GPU_TEST(Suite, Name)` for tests that need a window or GPU. For fixtures, use
`UNIT_TEST_F(Fixture, Name)` or `GPU_TEST_F(Fixture, Name)`. Pass the suite or
fixture class name without a prefix. The wrappers add `UNIT_` and `GPU_` for the `-unit` and `-gpu`
CTest presets. Apply those prefixes directly to manually registered CTest names.

When renaming a test file, update its CMake source entries and documentation links.

## Example names

Use the same lowercase name for an example's folder, CMake target, and
executable. For example, define `add_executable(pixelpainter main.cpp)` in
`example/pixelpainter/CMakeLists.txt`. Use `pixelpainter`, `pixelpainter.exe`,
or `pixelpainter.html` in commands and links for the corresponding platform.
Keep the display name **Pixel Painter** in headings and the UI.

## CMake functions

Define each project function in its own file under `cmake/`, named after the
function. For example, define `fungl_shader` in `cmake/fungl_shader.cmake`.
Include the file before calling the function from `CMakeLists.txt`.

## Review checklist

- [ ] Check that each class, struct, and concept has its own matching file.
- [ ] Check that each header starts with `#pragma once`.
- [ ] Move implementation details out of headers wherever possible.
- [ ] Separate scopes from surrounding statements and declarations with one blank line.
- [ ] Use a single-step factory for fallible construction and test ownership transfers.
- [ ] Use `std::ignore` for intentionally discarded return values.
- [ ] Use `std::filesystem::path` for C++ filesystem paths.
- [ ] Prefer equivalent standard free functions for STL operations.
- [ ] Use `operator[]` for indices already known to be in range.
- [ ] Use a range-based `for` to visit elements, with `std::views::zip` for positions or parallel containers.
- [ ] Match each example's lowercase folder, CMake target, and executable name.
