---
name: fungl-style-guide
description: Apply fungl's conventions for error handling, STL free functions, C++ test filenames, and CMake function definitions when writing or reviewing C++ or CMake code.
---

# fungl style guide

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

## STL free functions

Prefer a standard free function when it preserves the member function's behavior
and complexity. Use `std::begin`, `std::end`, `std::size`, `std::empty`, and
`std::data` for container access. Apply the same preference to const and reverse
iterators, including `std::cbegin` and `std::rend`.

Use `std::empty(queue_)` in a wait predicate. Keep container-specific operations
such as key lookup in `windows.find(id) != std::end(windows)`.

## C++ test files

Name each test source `test/<Class>.test.cpp`. Use the unqualified name of the
class or type under test and preserve its capitalization.

- `fungl::Window` → `test/Window.test.cpp`
- `fungl::Triangle` → `test/Triangle.test.cpp`

Include `"Test.h"` and use `UNIT_TEST(Suite, Name)` for display-free tests or
`GPU_TEST(Suite, Name)` for tests that need a window or GPU. For fixtures, use
`UNIT_TEST_F(Fixture, Name)` or `GPU_TEST_F(Fixture, Name)`. Pass the suite or
fixture class name without a prefix. The wrappers add `UNIT_` and `GPU_` for the `-unit` and `-gpu`
CTest presets. Apply those prefixes directly to manually registered CTest names.

When renaming a test file, update its CMake source entries and documentation links.

## CMake functions

Define each project function in its own file under `cmake/`, named after the
function. For example, define `fungl_shader` in `cmake/fungl_shader.cmake`.
Include the file before calling the function from `CMakeLists.txt`.

## Review checklist

- [ ] Use a single-step factory for fallible construction and test ownership transfers.
- [ ] Prefer equivalent standard free functions for STL operations.
