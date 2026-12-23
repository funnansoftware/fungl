project(fungl)

add_library(${PROJECT_NAME})
set_target_properties(${PROJECT_NAME} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_sources(${PROJECT_NAME}
    PRIVATE EventPump.cpp Font.cpp Image.cpp Outline.cpp RenderGeometry.cpp RenderList.cpp Text.cpp TextRasterization.cpp Texture.cpp Window.cpp
    PRIVATE FILE_SET private_modules TYPE CXX_MODULES FILES
        BitmapFont.cpp
        Context.cpp
        Face.cpp
        File.cpp
        Frame.cpp
        GamepadEvent.cpp
        GPUDeleter.cpp
        KeyboardEvent.cpp
        PointerEvents.cpp
        ReleaseWindow.cpp
        RenderSlots.cpp
        RenderSnapshot.cpp
        SDLDeleter.cpp
        SDLError.cpp
        Surface.cpp
        TextLayout.cpp
        TextLines.cpp
        TextureBindings.cpp
        TextureResource.cpp
        TextureUpload.cpp
        TriangleRenderer.cpp
        VertexBuffer.cpp
        Video.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")

find_program(SLANGC_EXECUTABLE NAMES slangc REQUIRED)
include(fungl_shader)

if(EMSCRIPTEN)
    fungl_shader(triangleWgsl wgsl)
    target_link_options(fungl INTERFACE -sASYNCIFY -sASYNCIFY_STACK_SIZE=131072)
elseif(APPLE)
    # Compile each entry separately so its Metal resource slots start at 0.
    foreach(stage IN ITEMS vertex fragment textured mask)
        fungl_shader(${stage}Msl metal -entry ${stage}Main)
    endforeach()
else()
    foreach(stage IN ITEMS vertex fragment textured mask)
        fungl_shader(${stage}Spirv spirv -entry ${stage}Main -profile spirv_1_3
            -fvk-use-entrypoint-name)
    endforeach()

    if(NOT ANDROID)
        # Slang loads the DXC shared library, which can live outside the tool directory.
        find_package(directx-dxc CONFIG REQUIRED)
        set(dxc_dir "$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>")
        target_compile_definitions(fungl PRIVATE FUNGL_HAS_DXIL)
        foreach(stage IN ITEMS vertex fragment textured mask)
            fungl_shader(${stage}Dxil dxil -entry ${stage}Main -profile sm_6_0 -DSEPARATE_SAMPLER -dxc-path "${dxc_dir}")
        endforeach()
    endif()
endif()

target_sources(${PROJECT_NAME} PUBLIC
    FILE_SET cxx_modules TYPE CXX_MODULES FILES
        Circle.ixx
        Color.ixx
        Drawable.ixx
        DrawList.ixx
        Ellipse.ixx
        Error.ixx
        EventGamepad.ixx
        EventHandler.ixx
        EventKeyboard.ixx
        EventMouse.ixx
        Events.ixx
        EventTouch.ixx
        EventWindow.ixx
        Font.ixx
        Graphics.ixx
        Image.ixx
        Line.ixx
        Module.ixx
        Outline.ixx
        OutlinePoint.ixx
        Overloaded.ixx
        Pixel.ixx
        Point.ixx
        Rectangle.ixx
        RenderGeometry.ixx
        RenderId.ixx
        RenderList.ixx
        RenderListSource.ixx
        RenderState.ixx
        Size.ixx
        Sprite.ixx
        Text.ixx
        TextMask.ixx
        Texture.ixx
        TextureRect.ixx
        TextureRun.ixx
        Transform2D.ixx
        Triangle.ixx
        Vertex.ixx
        Window.ixx
)

find_package(SDL3_image CONFIG REQUIRED)
find_package(SDL3_ttf CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE SDL3::SDL3 SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf)
