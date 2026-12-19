---
name: fungl-style-guide
description: Apply fungl's conventions for STL free functions, C++ test filenames, and CMake function definitions when writing or reviewing C++ or CMake code.
---

# fungl style guide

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

- [ ] Prefer equivalent standard free functions for STL operations.
