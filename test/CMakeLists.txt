find_package(GTest CONFIG REQUIRED)

add_executable(fungl-tests Triangle.test.cpp)
target_link_libraries(fungl-tests PRIVATE fungl GTest::gtest_main)

if(EMSCRIPTEN)
    add_subdirectory(vscode)
else()
    # The native event tests create multiple windows and inject SDL events.
    target_sources(fungl-tests PRIVATE Window.test.cpp)
    target_link_libraries(fungl-tests PRIVATE SDL3::SDL3)

    include(GoogleTest)
    gtest_discover_tests(fungl-tests DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 30)
endif()
