project(fungl)

add_library(${PROJECT_NAME})
target_sources(${PROJECT_NAME}
    PRIVATE Font.cpp Outline.cpp Window.cpp
    PRIVATE FILE_SET private_modules TYPE CXX_MODULES FILES
        Context.cpp
        GPUDeleter.cpp
        ReleaseWindow.cpp
        SDLError.cpp
        Surface.cpp
        TextTextures.cpp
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
else()
    # Slang loads the DXC shared library, which can live outside the tool directory.
    find_package(directx-dxc CONFIG REQUIRED)
    set(dxc_dir "$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>")
    foreach(stage IN ITEMS vertex fragment text)
        fungl_shader(${stage}Spirv spirv -entry ${stage}Main -profile spirv_1_3
            -fvk-use-entrypoint-name)
        fungl_shader(${stage}Dxil dxil -entry ${stage}Main -profile sm_6_0 -dxc-path "${dxc_dir}")
    endforeach()
endif()

target_sources(${PROJECT_NAME} PUBLIC
    FILE_SET cxx_modules TYPE CXX_MODULES FILES
        Circle.ixx
        Color.ixx
        Drawable.ixx
        DrawList.ixx
        Ellipse.ixx
        Error.ixx
        Events.ixx
        EventWindow.ixx
        Font.ixx
        Graphics.ixx
        Line.ixx
        Module.ixx
        Outline.ixx
        Overloaded.ixx
        Point.ixx
        Rectangle.ixx
        Size.ixx
        Text.ixx
        TextMask.ixx
        TextRun.ixx
        Triangle.ixx
        Vertex.ixx
        Window.ixx
)

find_package(SDL3_ttf CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE SDL3::SDL3 SDL3_ttf::SDL3_ttf)
