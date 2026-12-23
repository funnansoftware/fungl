find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

# Embed the same small font in native, Node and browser tests.
set(test_font "${CMAKE_CURRENT_SOURCE_DIR}/assets/FunglTest.ttf")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${test_font}")
file(SIZE "${test_font}" font_size)
file(READ "${test_font}" font_bytes HEX)
string(REGEX REPLACE "(..)" "0x\\1," font_bytes "${font_bytes}")
configure_file(support/TestFont.cpp.in TestFont.cpp @ONLY)

# Link the libraries directly to each test executable. GoogleTest adds -pthread on
# Android, and CMake 4.5 does not rebuild the module interfaces with that flag when
# they arrive through an INTERFACE library. Linking only the scene target also
# exercises transitive DLL staging on every Windows shared test build.
add_executable(fungl-tests
    Event.test.cpp
    Triangle.test.cpp
    support/TriangleWithBase.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/TestFont.cpp"
)
target_link_libraries(fungl-tests PRIVATE fungl::scene GTest::gtest_main)
target_include_directories(fungl-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
fungl_stage_runtime(fungl-tests)

if(EMSCRIPTEN)
    # The WebGPU test runs in a webview. Discover the unit tests separately in Node.js.
    add_subdirectory(vscode)
    add_executable(fungl-unit-tests "${CMAKE_CURRENT_BINARY_DIR}/TestFont.cpp")
    target_link_libraries(fungl-unit-tests PRIVATE fungl::scene GTest::gtest_main)
    target_include_directories(fungl-unit-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_options(fungl-unit-tests PRIVATE -sENVIRONMENT=node -sEXIT_RUNTIME=1)
    set(discovery_target fungl-unit-tests)
    # A cold Node.js process can take over 30 seconds to load WebAssembly on CI.
    set(discovery_timeout 120)
else()
    # The native event tests create multiple windows and inject SDL events.
    target_sources(fungl-tests PRIVATE
        EventGamepad.test.cpp
        EventKeyboard.test.cpp
        EventMouse.test.cpp
        EventTouch.test.cpp
        RenderState.test.cpp
        Sprite.test.cpp
        Window.test.cpp
        support/CopyOnlyHandler.cpp
        support/InputWindow.cpp
        support/RecordCount.cpp
    )
    target_link_libraries(fungl-tests PRIVATE SDL3::SDL3)
    set(discovery_target fungl-tests)
    set(discovery_timeout 30)

    if(NOT BUILD_SHARED_LIBS)
        # Frame readback uses a private test bridge, never exported from the DLL.
        target_sources(fungl PRIVATE support/WindowTestAccess.cpp)
        target_sources(fungl-tests PRIVATE SceneRendering.test.cpp)

        # Replacing operator new in an executable does not intercept allocations
        # in a DLL. Keep the one-shot allocator out of the ordinary test process.
        add_executable(fungl-allocation-tests
            SceneAllocation.test.cpp
            WindowAllocation.test.cpp
            support/AllocationFailure.cpp
        )
        target_link_libraries(fungl-allocation-tests PRIVATE fungl::scene GTest::gtest_main)
        target_include_directories(fungl-allocation-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        gtest_discover_tests(fungl-allocation-tests
            DISCOVERY_MODE PRE_TEST
            DISCOVERY_TIMEOUT ${discovery_timeout}
            PROPERTIES TIMEOUT 30
        )
    endif()
endif()

target_sources(${discovery_target} PRIVATE
    Circle.test.cpp
    DrawList.test.cpp
    Ellipse.test.cpp
    Font.test.cpp
    Image.test.cpp
    Line.test.cpp
    Outline.test.cpp
    Overloaded.test.cpp
    Rectangle.test.cpp
    RenderList.test.cpp
    Scene.test.cpp
    Text.test.cpp
    Texture.test.cpp
    Transform2D.test.cpp
    support/ExpectVertex.cpp
    support/House.cpp
)

if(TARGET texteditor)
    target_sources(${discovery_target} PRIVATE
        Document.test.cpp
        View.test.cpp
        ../example/texteditor/Document.cpp
        ../example/texteditor/View.cpp
    )
endif()

gtest_discover_tests(${discovery_target}
    DISCOVERY_MODE PRE_TEST
    DISCOVERY_TIMEOUT ${discovery_timeout}
    PROPERTIES TIMEOUT 30
)
