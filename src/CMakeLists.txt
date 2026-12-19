project(fungl)

add_library(${PROJECT_NAME})
target_sources(${PROJECT_NAME}
    PRIVATE Window.cpp
    PRIVATE FILE_SET private_modules TYPE CXX_MODULES FILES TriangleRenderer.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")

find_program(SLANGC_EXECUTABLE NAMES slangc REQUIRED)

function(fungl_shader name format)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/Triangle.slang")
    set(header "${CMAKE_CURRENT_BINARY_DIR}/shaders/${name}.h")
    add_custom_command(
        OUTPUT "${header}"
        COMMAND "${SLANGC_EXECUTABLE}" "${source}" -target ${format} ${ARGN}
                -source-embed-style u8 -source-embed-name ${name} -o "${header}"
        DEPENDS "${source}" "${SLANGC_EXECUTABLE}"
        VERBATIM
    )
    target_sources(fungl PRIVATE "${header}")
endfunction()

if(EMSCRIPTEN)
    fungl_shader(triangleWgsl wgsl)
    target_link_options(fungl INTERFACE -sASYNCIFY -sASYNCIFY_STACK_SIZE=131072)
else()
    # Slang loads the DXC shared library, which can live outside the tool directory.
    find_package(directx-dxc CONFIG REQUIRED)
    set(dxc_dir "$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>")
    foreach(stage IN ITEMS vertex fragment)
        fungl_shader(${stage}Spirv spirv -entry ${stage}Main -profile spirv_1_3
            -fvk-use-entrypoint-name -DFUNGL_VULKAN)
        fungl_shader(${stage}Dxil dxil -entry ${stage}Main -profile sm_6_0 -dxc-path "${dxc_dir}")
    endforeach()
endif()

target_sources(${PROJECT_NAME} PUBLIC
    FILE_SET cxx_modules TYPE CXX_MODULES FILES
        Events.ixx
        Graphics.ixx
        Module.ixx
        Overloaded.ixx
        Window.ixx
)

target_link_libraries(${PROJECT_NAME} PRIVATE SDL3::SDL3)
