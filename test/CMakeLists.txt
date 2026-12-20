find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(fungl-tests Triangle.test.cpp)
target_link_libraries(fungl-tests PRIVATE fungl GTest::gtest_main)

if(EMSCRIPTEN)
    # The WebGPU test runs in a webview. Discover the unit tests separately in Node.js.
    add_subdirectory(vscode)
    add_executable(fungl-unit-tests)
    target_link_libraries(fungl-unit-tests PRIVATE fungl GTest::gtest_main)
    target_link_options(fungl-unit-tests PRIVATE -sENVIRONMENT=node -sEXIT_RUNTIME=1)
    set(discovery_target fungl-unit-tests)
else()
    # The native event tests create multiple windows and inject SDL events.
    target_sources(fungl-tests PRIVATE Window.test.cpp)
    target_link_libraries(fungl-tests PRIVATE SDL3::SDL3)
    set(discovery_target fungl-tests)
endif()

target_sources(${discovery_target} PRIVATE
    Circle.test.cpp
    DrawList.test.cpp
    Ellipse.test.cpp
    Line.test.cpp
    Outline.test.cpp
    Overloaded.test.cpp
    Rectangle.test.cpp
)
gtest_discover_tests(${discovery_target} DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 30)
