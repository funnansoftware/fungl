project(fungl)

find_package(directx-dxc CONFIG REQUIRED)

add_library(${PROJECT_NAME})
target_sources(${PROJECT_NAME}
    PRIVATE Window.cpp
    PRIVATE FILE_SET private_modules TYPE CXX_MODULES FILES TriangleRenderer.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

function(fungl_shader name entry profile)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/Triangle.hlsl")
    set(header "${CMAKE_CURRENT_BINARY_DIR}/${name}.h")
    add_custom_command(
        OUTPUT "${header}"
        COMMAND "${DIRECTX_DXC_TOOL}" -T ${profile} -E ${entry} ${ARGN}
                -Fh "${header}" -Vn ${name} "${source}"
        DEPENDS "${source}" "${DIRECTX_DXC_TOOL}"
        VERBATIM
    )
    target_sources(fungl PRIVATE "${header}")
endfunction()

fungl_shader(vertexSpirv vertexMain vs_6_0 -spirv)
fungl_shader(fragmentSpirv fragmentMain ps_6_0 -spirv)
fungl_shader(vertexDxil vertexMain vs_6_0)
fungl_shader(fragmentDxil fragmentMain ps_6_0)

target_sources(${PROJECT_NAME} PUBLIC
    FILE_SET cxx_modules TYPE CXX_MODULES FILES
        Events.ixx
        Graphics.ixx
        Module.ixx
        Overloaded.ixx
        Window.ixx
)

target_link_libraries(${PROJECT_NAME} PRIVATE SDL3::SDL3)
