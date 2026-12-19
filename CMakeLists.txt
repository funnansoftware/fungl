cmake_minimum_required(VERSION 3.31)

project(fungl LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_MODULE_STD ON)

find_package(SDL3 3.4 CONFIG REQUIRED)

add_subdirectory(src)
add_subdirectory(app)

option(FUNGL_BUILD_GPU_TESTS "Build the window integration test (requires a display and GPU)" OFF)
if(FUNGL_BUILD_GPU_TESTS)
    enable_testing()
    add_executable(window-test tests/Window.cpp)
    target_link_libraries(window-test PRIVATE fungl SDL3::SDL3)
    add_test(NAME window COMMAND window-test)
    set_tests_properties(window PROPERTIES TIMEOUT 30)
endif()
