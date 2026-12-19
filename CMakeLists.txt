cmake_minimum_required(VERSION 3.31)

option(BUILD_ENABLE_TESTS "Build fungl tests" OFF)
if(BUILD_ENABLE_TESTS)
    list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()

project(fungl LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_MODULE_STD ON)

find_package(SDL3 3.4 CONFIG REQUIRED)

add_subdirectory(src)

if(BUILD_ENABLE_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()
