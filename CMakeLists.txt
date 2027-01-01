cmake_minimum_required(VERSION 3.31)

option(BUILD_SHARED_LIBS "Build shared libraries instead of static libraries" OFF)
option(BUILD_ENABLE_EXAMPLES "Build fungl examples" ON)
option(BUILD_ENABLE_TESTS "Build fungl tests" OFF)
option(BUILD_ENABLE_COVERAGE "Instrument fungl and its tests for LLVM coverage" OFF)
option(BUILD_ENABLE_PAGE_CULLING "Enable experimental per-view culling of retained geometry" OFF)

if(BUILD_ENABLE_EXAMPLES)
    list(APPEND VCPKG_MANIFEST_FEATURES examples)
endif()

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
add_subdirectory(src/assets EXCLUDE_FROM_ALL)
add_subdirectory(src/audio EXCLUDE_FROM_ALL)
add_subdirectory(src/scene EXCLUDE_FROM_ALL)
add_subdirectory(src/ui EXCLUDE_FROM_ALL)
add_subdirectory(src/vector EXCLUDE_FROM_ALL)

include(fungl_stage_runtime)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND (BUILD_ENABLE_EXAMPLES OR BUILD_ENABLE_TESTS))
    enable_language(OBJCXX)
endif()

if(BUILD_ENABLE_EXAMPLES)
    find_package(utf8proc CONFIG REQUIRED)
    add_subdirectory(example)
endif()

if(BUILD_ENABLE_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()

get_filename_component(compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
string(REGEX MATCH "^[0-9]+" compiler_major "${CMAKE_CXX_COMPILER_VERSION}")
include(clang-format)

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND NOT CMAKE_CROSSCOMPILING)
    include(clang-tidy)

    if(BUILD_ENABLE_COVERAGE)
        include(llvm-coverage)
    endif()
elseif(BUILD_ENABLE_COVERAGE)
    message(FATAL_ERROR "LLVM coverage requires a native Clang preset.")
endif()
