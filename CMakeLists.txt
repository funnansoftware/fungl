cmake_minimum_required(VERSION 3.31)

option(FUNGL_BUILD_GPU_TESTS "Build GoogleTest integration tests (requires a display and GPU)" OFF)
if(FUNGL_BUILD_GPU_TESTS)
    list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()

project(fungl LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_MODULE_STD ON)

find_package(SDL3 3.4 CONFIG REQUIRED)

add_subdirectory(src)

if(FUNGL_BUILD_GPU_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()
