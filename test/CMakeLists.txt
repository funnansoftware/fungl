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
# they arrive through an INTERFACE library. Linking through the optional targets
# exercises transitive DLL staging on every Windows shared test build.
add_executable(fungl-tests
    Event.test.cpp
    FillRendering.test.cpp
    GradientRendering.test.cpp
    TextScaleRendering.test.cpp
    support/TriangleWithBase.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/TestFont.cpp"
)
target_link_libraries(fungl-tests PRIVATE fungl::ui GTest::gtest_main fungl-test-effect)
target_include_directories(fungl-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
fungl_stage_runtime(fungl-tests)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_sources(fungl-tests PRIVATE
        CocoaTextInput.test.mm
        EventKeyboardMac.test.mm
    )
    target_compile_options(fungl-tests PRIVATE "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
    target_link_libraries(fungl-tests PRIVATE "-framework AppKit")
    if(TARGET example_accessibility)
        target_sources(fungl-tests PRIVATE accessibility/Mac.test.mm)
        target_link_libraries(fungl-tests PRIVATE example_accessibility)
    endif()
endif()

# Share one compiled application shader between rendering and allocation tests.
include(fungl_shader)
add_library(fungl-test-effect OBJECT support/Effect.cpp)
target_link_libraries(fungl-test-effect PRIVATE fungl)
target_include_directories(fungl-test-effect PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(effect TARGET fungl-test-effect SOURCE support/Effect.slang)
if(EMSCRIPTEN)
    fungl_shader(effectWgsl wgsl ${effect})
else()
    if(NOT APPLE AND NOT ANDROID)
        find_package(directx-dxc CONFIG REQUIRED)
        target_compile_definitions(fungl-test-effect PRIVATE FUNGL_HAS_DXIL)
    endif()
    foreach(stage IN ITEMS fragment textured mirror mask)
        if(APPLE)
            fungl_shader(${stage}EffectMsl metal ${effect} -entry ${stage}Main)
        else()
            fungl_shader(${stage}EffectSpirv spirv ${effect} -entry ${stage}Main -profile spirv_1_3 -fvk-use-entrypoint-name)
            if(NOT ANDROID)
                fungl_shader(${stage}EffectDxil dxil ${effect} -entry ${stage}Main -profile sm_6_0
                    -DSEPARATE_SAMPLER -dxc-path "$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>")
            endif()
        endif()
    endforeach()
endif()

if(EMSCRIPTEN)
    # The WebGPU tests run in a webview. Discover the unit tests separately in Node.js.
    target_sources(fungl-tests PRIVATE ui/ControlsRendering.test.cpp)
    target_link_libraries(fungl-tests PRIVATE fungl::vector)
    add_subdirectory(vscode)
    add_executable(fungl-unit-tests "${CMAKE_CURRENT_BINARY_DIR}/TestFont.cpp")
    target_compile_definitions(fungl-unit-tests PRIVATE FUNGL_NODE_TESTS)
    target_link_libraries(fungl-unit-tests PRIVATE fungl::assets fungl::ui fungl::audio fungl::vector GTest::gtest_main)
    target_include_directories(fungl-unit-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_options(fungl-unit-tests PRIVATE -sENVIRONMENT=node -sEXIT_RUNTIME=1)
    set(discovery_target fungl-unit-tests)
    # A cold Node.js process can take over 30 seconds to load WebAssembly on CI.
    set(discovery_timeout 120)
else()
    # The native event tests create multiple windows and inject SDL events.
    target_sources(fungl-tests PRIVATE
        AudioDevice.test.cpp
        Cursor.test.cpp
        CurveRendering.test.cpp
        Display.test.cpp
        EventDrop.test.cpp
        EventGamepad.test.cpp
        EventKeyboard.test.cpp
        EventMouse.test.cpp
        EventText.test.cpp
        EventTouch.test.cpp
        EventWindow.test.cpp
        LineRendering.test.cpp
        Microphone.test.cpp
        RenderScope.test.cpp
        RenderState.test.cpp
        Shader.test.cpp
        Sprite.test.cpp
        StrokeRendering.test.cpp
        Window.test.cpp
        WindowManagement.test.cpp
        support/CopyOnlyHandler.cpp
        support/InputWindow.cpp
        support/RecordCount.cpp
    )
    target_link_libraries(fungl-tests PRIVATE fungl::assets fungl::audio fungl::vector)
    if(APPLE AND BUILD_SHARED_LIBS)
        # Resolve SDL calls in the core dylib before searching the static SDL
        # archive. A second copy would isolate driver hints from both devices.
        target_link_libraries(fungl-tests PRIVATE fungl::scene fungl)
    endif()
    target_link_libraries(fungl-tests PRIVATE SDL3::SDL3)

    if(NOT ANDROID)
        target_sources(fungl-tests PRIVATE PackagedAssets.test.cpp)
        set(packaged_assets "${test_font}" "${CMAKE_CURRENT_SOURCE_DIR}/assets/FourPixels.png")
        set(asset_dir "$<TARGET_FILE_DIR:fungl-tests>/fungl-test-assets")
        set_property(TARGET fungl-tests APPEND PROPERTY LINK_DEPENDS ${packaged_assets})
        add_custom_command(TARGET fungl-tests POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${asset_dir}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${packaged_assets} "${asset_dir}"
            VERBATIM
        )
    endif()

    set(discovery_target fungl-tests)
    set(discovery_timeout 30)

    if(NOT BUILD_SHARED_LIBS)
        # Feed synthetic samples into a paused dummy stream with no public SDL types.
        target_compile_definitions(fungl_audio PRIVATE FUNGL_CAPTURE_TESTS)
        target_include_directories(fungl_audio PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/support")
        target_sources(fungl-tests PRIVATE MicrophoneStream.test.cpp)

        # Frame readback uses a private test bridge, never exported from the DLL.
        target_sources(fungl PRIVATE support/WindowTestAccess.cpp)
        target_sources(fungl-tests PRIVATE BlendModeRendering.test.cpp RenderTextureRendering.test.cpp SceneRendering.test.cpp
            ui/ControlsRendering.test.cpp
            ShaderRendering.test.cpp TextRendering.test.cpp TextureRendering.test.cpp ViewMapping.test.cpp CursorCapture.test.cpp WindowPresentation.test.cpp)

        # Collect timings on demand, outside the pass/fail test suite.
        if(NOT CMAKE_CROSSCOMPILING)
            add_executable(fungl-scene-benchmark benchmark/main.cpp benchmark/SceneWorkload.cpp)
            target_link_libraries(fungl-scene-benchmark PRIVATE fungl::scene)
            target_include_directories(fungl-scene-benchmark PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
            target_sources(fungl-tests PRIVATE SceneWorkload.test.cpp benchmark/SceneWorkload.cpp)
        endif()

        # Replacing operator new in an executable does not intercept allocations
        # in a DLL. Keep the one-shot allocator out of the ordinary test process.
        add_executable(fungl-allocation-tests
            InputStateAllocation.test.cpp
            SceneAllocation.test.cpp
            ShaderAllocation.test.cpp
            StrokeAllocation.test.cpp
            WindowAllocation.test.cpp
            ui/ControlsAllocation.test.cpp
        )
        target_link_libraries(fungl-allocation-tests PRIVATE fungl::ui fungl::vector fungl-test-effect)
        set(allocation_targets fungl-allocation-tests)

        if(APPLE)
            # Throwing inside Metal's shader compiler can hang the next display().
            # Keep operator new private here. The window tests need it visible to libc++.
            add_executable(fungl-metal-allocation-tests RenderTextureAllocation.test.cpp)
            target_link_libraries(fungl-metal-allocation-tests PRIVATE fungl)
            target_link_options(fungl-metal-allocation-tests PRIVATE "LINKER:-no_exported_symbols")
            list(APPEND allocation_targets fungl-metal-allocation-tests)
            add_dependencies(fungl-allocation-tests fungl-metal-allocation-tests)
        else()
            target_sources(fungl-allocation-tests PRIVATE RenderTextureAllocation.test.cpp)
        endif()

        foreach(target IN LISTS allocation_targets)
            target_sources(${target} PRIVATE support/AllocationFailure.cpp)
            target_link_libraries(${target} PRIVATE GTest::gtest_main)
            target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
            gtest_discover_tests(${target}
                DISCOVERY_MODE PRE_TEST
                DISCOVERY_TIMEOUT ${discovery_timeout}
                PROPERTIES TIMEOUT 30
            )
        endforeach()
    endif()
endif()

# Both offscreen benchmarks use the same workloads on native GPUs and WebGPU.
if(NOT BUILD_SHARED_LIBS AND (EMSCRIPTEN OR NOT CMAKE_CROSSCOMPILING))
    add_library(fungl-aa-workload OBJECT
        benchmark/aa/Instrument.cpp
        benchmark/aa/Quality.cpp
        benchmark/aa/Renderer.cpp
    )
    target_link_libraries(fungl-aa-workload PRIVATE fungl)
    target_include_directories(fungl-aa-workload PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")
    set(coverage_shader TARGET fungl-aa-workload SOURCE benchmark/aa/Coverage.slang -entry fragmentMain)
    if(EMSCRIPTEN)
        fungl_shader(coverageWgsl wgsl ${coverage_shader})
    elseif(APPLE)
        fungl_shader(coverageMsl metal ${coverage_shader})
    else()
        fungl_shader(coverageSpirv spirv ${coverage_shader} -profile spirv_1_3 -fvk-use-entrypoint-name)
        fungl_shader(coverageDxil dxil ${coverage_shader} -profile sm_6_0
            -dxc-path "$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>")
    endif()

    add_executable(fungl-aa-benchmark benchmark/aa/main.cpp)
    target_link_libraries(fungl-aa-benchmark PRIVATE fungl fungl-aa-workload)

    add_library(fungl-path-workload OBJECT
        benchmark/paths/Geometry.cpp
        benchmark/paths/Workload.cpp
    )
    target_link_libraries(fungl-path-workload PRIVATE fungl::vector)
    add_executable(fungl-path-benchmark benchmark/paths/main.cpp)
    target_link_libraries(fungl-path-benchmark PRIVATE fungl::vector fungl-path-workload fungl-aa-workload)

    if(EMSCRIPTEN)
        foreach(target IN ITEMS fungl-aa-benchmark fungl-path-benchmark)
            target_link_options(${target} PRIVATE
                -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1048576 -sDYNAMIC_EXECUTION=0
                -sENVIRONMENT=web -sEXIT_RUNTIME=1 -sEXPORTED_RUNTIME_METHODS=FS,ENV
            )
        endforeach()
    endif()

    target_sources(fungl-tests PRIVATE Antialiasing.test.cpp PathBenchmark.test.cpp)
    target_link_libraries(fungl-tests PRIVATE fungl-aa-workload fungl-path-workload)
endif()

# Leave the final window frame available for the WebGPU runner's canvas checks.
target_sources(fungl-tests PRIVATE Triangle.test.cpp)
target_sources(${discovery_target} PRIVATE
    Arc.test.cpp
    AssetLoader.test.cpp
    Bounds.test.cpp
    Cache.test.cpp
    Circle.test.cpp
    DrawList.test.cpp
    Ellipse.test.cpp
    EnumFlags.test.cpp
    FixedStepClock.test.cpp
    Fill.test.cpp
    Font.test.cpp
    Gradient.test.cpp
    Image.test.cpp
    InputState.test.cpp
    Line.test.cpp
    Mixer.test.cpp
    Music.test.cpp
    Outline.test.cpp
    Overloaded.test.cpp
    Point.test.cpp
    Rectangle.test.cpp
    RenderList.test.cpp
    RenderTexture.test.cpp
    Scene.test.cpp
    ShortcutLabel.test.cpp
    Sound.test.cpp
    SpriteAnimation.test.cpp
    Stroke.test.cpp
    Text.test.cpp
    TextLayout.test.cpp
    Texture.test.cpp
    Transform2D.test.cpp
    Update.test.cpp
    ui/Accessibility.test.cpp
    ui/ControlLayout.test.cpp
    ui/Controls.test.cpp
    ui/ControlsInput.test.cpp
    ui/PaintContext.test.cpp
    WindowFlags.test.cpp
    support/ExpectVertex.cpp
    support/House.cpp
)

if(TARGET fallingsand)
    target_sources(${discovery_target} PRIVATE
        Brush.test.cpp
        ../example/fallingsand/Brush.cpp
        ../example/fallingsand/Sand.cpp
    )
endif()

if(TARGET instrumentpanel)
    set(panel_model
        ../example/instrumentpanel/Dashboard.cpp
        ../example/instrumentpanel/Drawing.cpp
        ../example/instrumentpanel/FlightDisplay.cpp
        ../example/instrumentpanel/InstrumentPanel.cpp
        ../example/instrumentpanel/LayoutSettings.cpp
        ../example/instrumentpanel/LinearLayout.cpp
        ../example/instrumentpanel/PanelButton.cpp
        ../example/instrumentpanel/PanelInput.cpp
        ../example/instrumentpanel/PanelLayout.cpp
        ../example/instrumentpanel/PortalDrag.cpp
        ../example/instrumentpanel/Radar.cpp
        ../example/instrumentpanel/Track.cpp
    )
    target_sources(${discovery_target} PRIVATE
        InstrumentPanel.test.cpp
        LayoutSettings.test.cpp
        LinearLayout.test.cpp
        PanelButton.test.cpp
        PanelInput.test.cpp
        PanelLayout.test.cpp
        ${panel_model}
    )
    if(EMSCRIPTEN)
        target_sources(fungl-tests PRIVATE ${panel_model})
    else()
        target_sources(fungl-tests PRIVATE
            LayoutStorage.test.cpp
            ../example/instrumentpanel/LayoutStorage.cpp
        )
    endif()
    target_sources(fungl-tests PRIVATE InstrumentPanelRendering.test.cpp)
endif()

if(TARGET meteorcourier)
    target_sources(${discovery_target} PRIVATE
        Controls.test.cpp
        Game.test.cpp
        Simulation.test.cpp
        ../example/meteorcourier/Controls.cpp
        ../example/meteorcourier/Game.cpp
        ../example/meteorcourier/Simulation.cpp
    )

    target_sources(fungl-tests PRIVATE
        Ship.test.cpp
        ../example/meteorcourier/Artwork.cpp
        ../example/meteorcourier/Ship.cpp
    )
    if(EMSCRIPTEN)
        target_link_libraries(fungl-tests PRIVATE fungl::assets)
    else()
        target_sources(fungl-tests PRIVATE
            Effects.test.cpp
            ../example/meteorcourier/Effects.cpp
        )
    endif()
endif()

if(TARGET sceneeditor)
    target_sources(${discovery_target} PRIVATE
        SceneEditor.test.cpp
        ../example/sceneeditor/SceneEditor.cpp
    )
endif()

if(TARGET pixelpainter OR TARGET texteditor)
    target_link_libraries(${discovery_target} PRIVATE SDL3::SDL3)
    target_sources(${discovery_target} PRIVATE
        FileDialog.test.cpp
        ../example/common/FileDialog.cpp
    )
endif()

if(TARGET pixelpainter)
    set(painter_model
        Painter.test.cpp
        ../example/pixelpainter/Artwork.cpp
        ../example/pixelpainter/Layout.cpp
        ../example/pixelpainter/Painter.cpp
        ../example/pixelpainter/Toolbar.cpp
        ../example/pixelpainter/ToolbarInput.cpp
        ../example/pixelpainter/exportPng.cpp
    )
    target_sources(${discovery_target} PRIVATE
        Layout.test.cpp
        PngDialog.test.cpp
        ../example/pixelpainter/PngDialog.cpp
        ${painter_model}
    )
    if(EMSCRIPTEN)
        target_sources(fungl-tests PRIVATE ${painter_model})
    endif()
endif()

if(TARGET pushtotalk AND NOT EMSCRIPTEN)
    target_sources(fungl-tests PRIVATE
        PushToTalk.test.cpp
        ../example/pushtotalk/PushToTalk.cpp
    )
endif()

if(TARGET texteditor)
    target_link_libraries(${discovery_target} PRIVATE utf8proc::utf8proc)
    target_sources(${discovery_target} PRIVATE
        Document.test.cpp
        View.test.cpp
        ../example/texteditor/Document.cpp
        ../example/texteditor/Grapheme.cpp
        ../example/texteditor/View.cpp
    )

    if(NOT EMSCRIPTEN)
        target_sources(fungl-tests PRIVATE
            EditorFile.test.cpp
            ../example/texteditor/EditorFile.cpp
            ../example/texteditor/EditorSession.cpp
            Input.test.cpp
            ../example/texteditor/Input.cpp
        )
    endif()
endif()

gtest_discover_tests(${discovery_target}
    DISCOVERY_MODE PRE_TEST
    DISCOVERY_TIMEOUT ${discovery_timeout}
    PROPERTIES TIMEOUT 30
)

# Editing a file that a shader includes must compile the shader again.
add_test(NAME UNIT_Shader.RebuildsWhenAnIncludedFileChanges
    COMMAND "${CMAKE_COMMAND}" "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/shader-rebuild" "-DMODULE_DIR=${PROJECT_SOURCE_DIR}/cmake"
            "-DSLANGC_EXECUTABLE=${SLANGC_EXECUTABLE}" "-DGENERATOR=${CMAKE_GENERATOR}" "-DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/fungl_shader.test.cmake"
)
set_tests_properties(UNIT_Shader.RebuildsWhenAnIncludedFileChanges PROPERTIES TIMEOUT 30)
