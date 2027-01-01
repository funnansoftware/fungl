project(fungl)

add_library(${PROJECT_NAME})
set_target_properties(${PROJECT_NAME} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_sources(${PROJECT_NAME}
    PRIVATE AssetLoader.cpp Cursor.cpp Display.cpp EventPump.cpp Font.cpp Image.cpp InputState.cpp Outline.cpp Point.cpp
        RenderGeometry.cpp RenderList.cpp Shader.cpp ShortcutLabel.cpp SpriteAnimation.cpp WindowManagement.cpp
        Text.cpp TextLayout.cpp TextLayoutQueries.cpp TextRasterization.cpp Texture.cpp
        RenderTarget.cpp RenderTexture.cpp RenderWindow.cpp Transform2D.cpp ResolvedState.cpp ViewMapping.cpp
    PRIVATE FILE_SET private_modules TYPE CXX_MODULES FILES
        BitmapFont.cpp
        Context.cpp
        Face.cpp
        File.cpp
        Frame.cpp
        GamepadEvent.cpp
        GPUDeleter.cpp
        KeyboardEvent.cpp
        PathBindings.cpp
        PointerEvents.cpp
        PreparedText.cpp
        ReleaseWindow.cpp
        RenderOrdering.cpp
        RenderSlots.cpp
        RenderSnapshot.cpp
        RenderSurface.cpp
        SDLDeleter.cpp
        SDLError.cpp
        ShaderProgram.cpp
        StagingBuffers.cpp
        Surface.cpp
        TextLines.cpp
        TextureBindings.cpp
        TextureDownload.cpp
        TextureResource.cpp
        TextureUpload.cpp
        TriangleRenderer.cpp
        VertexBuffer.cpp
        Video.cpp
        ViewSchedule.cpp
        WindowFrames.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_sources(fungl PRIVATE CocoaTextInput.mm)
    target_link_libraries(fungl PRIVATE "-framework AppKit")
endif()

if(BUILD_ENABLE_TESTS AND NOT BUILD_SHARED_LIBS)
    target_compile_definitions(fungl PRIVATE FUNGL_RENDER_STATS)
endif()

if(BUILD_ENABLE_PAGE_CULLING)
    target_sources(fungl PRIVATE FILE_SET private_modules TYPE CXX_MODULES FILES PageCulling.cpp)
    set_property(SOURCE TriangleRenderer.cpp APPEND PROPERTY COMPILE_DEFINITIONS FUNGL_PAGE_CULLING)
endif()

find_program(SLANGC_EXECUTABLE NAMES slangc REQUIRED)
include(fungl_shader)

set(shader_stages vertex fragment textured premultiplied mask smoothVertex hardVertex smooth hard)

if(EMSCRIPTEN)
    fungl_shader(triangleWgsl wgsl)
    # Slang needs a vertex output to assign WGSL locations to the flat
    # AnalyticInputs fields that the path fragment passes to helpers.
    fungl_shader(pathWgsl wgsl -DPATH_WGSL -entry smoothVertexMain -entry pathMain)
    target_link_options(fungl INTERFACE -sASYNCIFY -sASYNCIFY_STACK_SIZE=131072)
elseif(APPLE)
    # Compile each entry separately so its Metal resource slots start at 0.
    fungl_shader(pathMsl metal SOURCE Path.slang -entry pathMain)
    foreach(stage IN LISTS shader_stages)
        fungl_shader(${stage}Msl metal -entry ${stage}Main)
    endforeach()
else()
    fungl_shader(pathSpirv spirv SOURCE Path.slang -entry pathMain -profile spirv_1_3 -fvk-use-entrypoint-name)
    foreach(stage IN LISTS shader_stages)
        fungl_shader(${stage}Spirv spirv -entry ${stage}Main -profile spirv_1_3
            -fvk-use-entrypoint-name)
    endforeach()

    if(NOT ANDROID)
        # Slang loads the DXC shared library, which can live outside the tool directory.
        find_package(directx-dxc CONFIG REQUIRED)
        set(dxc_dir "$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>")
        target_compile_definitions(fungl PRIVATE FUNGL_HAS_DXIL)
        fungl_shader(pathDxil dxil SOURCE Path.slang -entry pathMain -profile sm_6_0
            -DRAW_PATH_BUFFER -dxc-path "${dxc_dir}")
        foreach(stage IN LISTS shader_stages)
            fungl_shader(${stage}Dxil dxil -entry ${stage}Main -profile sm_6_0 -DSEPARATE_SAMPLER -dxc-path "${dxc_dir}")
        endforeach()
    endif()
endif()

target_sources(${PROJECT_NAME} PUBLIC
    FILE_SET cxx_modules TYPE CXX_MODULES FILES
        AnimationMode.ixx
        Arc.ixx
        AssetLoader.ixx
        BlendMode.ixx
        Bounds.ixx
        Camera.ixx
        Circle.ixx
        CircleMask.ixx
        ClipRect.ixx
        ClipRun.ixx
        Color.ixx
        CursorShape.ixx
        Display.ixx
        DisplayMode.ixx
        Drawable.ixx
        DrawList.ixx
        EdgeMode.ixx
        Ellipse.ixx
        EnumFlags.ixx
        Error.ixx
        EventDrop.ixx
        EventGamepad.ixx
        EventHandler.ixx
        EventKeyboard.ixx
        EventMouse.ixx
        Events.ixx
        EventText.ixx
        EventTextEditing.ixx
        EventTouch.ixx
        EventWindow.ixx
        FixedStepClock.ixx
        FixedStepFrame.ixx
        Font.ixx
        GamepadAxisState.ixx
        GamepadDeadZones.ixx
        GamepadInfo.ixx
        GamepadRumble.ixx
        Graphics.ixx
        Image.ixx
        InputState.ixx
        Line.ixx
        LineCap.ixx
        MaterialRun.ixx
        Module.ixx
        NativeEvent.ixx
        Outline.ixx
        OutlinePoint.ixx
        Overloaded.ixx
        Pixel.ixx
        Point.ixx
        PreparedPath.ixx
        PresentMode.ixx
        Rectangle.ixx
        RenderGeometry.ixx
        RenderId.ixx
        RenderList.ixx
        RenderListSource.ixx
        RenderScope.ixx
        RenderState.ixx
        RenderTarget.ixx
        RenderTexture.ixx
        RenderWindow.ixx
        ResolvedState.ixx
        SceneViews.ixx
        Shader.ixx
        ShaderBinding.ixx
        ShaderCode.ixx
        Size.ixx
        Sprite.ixx
        SpriteAnimation.ixx
        SpriteFrame.ixx
        StrokeUnits.ixx
        Text.ixx
        TextAlignment.ixx
        TextLayout.ixx
        TextLayoutOptions.ixx
        TextLine.ixx
        TextMask.ixx
        TextPosition.ixx
        TextWrap.ixx
        Texture.ixx
        TextureFilter.ixx
        TextureOptions.ixx
        TextureRect.ixx
        TextureWrap.ixx
        TouchState.ixx
        Transform2D.ixx
        Triangle.ixx
        UpdateScope.ixx
        Vertex.ixx
        ViewMapping.ixx
        Viewport.ixx
        Window.ixx
        WindowFlags.ixx
        WindowOptions.ixx
)

find_package(SDL3_image CONFIG REQUIRED)
find_package(SDL3_ttf CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE SDL3::SDL3 SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf)
