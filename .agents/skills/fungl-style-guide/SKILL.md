---
name: fungl-style-guide
description: Apply fungl's STL free function preferences and test file naming conventions when writing, reviewing, or refactoring C++ and updating test references in CMake.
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

When renaming a test file, update its CMake source entries and documentation links.

## Review checklist

- [ ] Prefer equivalent standard free functions for STL operations.
