# Build a shader, edit the file that it includes and check that the next build notices.
cmake_minimum_required(VERSION 3.31)

file(REMOVE_RECURSE "${WORK_DIR}")
file(WRITE "${WORK_DIR}/CMakeLists.txt" [[
cmake_minimum_required(VERSION 3.31)
project(shader LANGUAGES NONE)
include(fungl_shader)
add_custom_target(app ALL)
fungl_shader(fillWgsl wgsl TARGET app SOURCE fill.slang)
]])
file(WRITE "${WORK_DIR}/fill.slang" [[
#include "color.slangh"

[shader("fragment")]
float4 fragmentMain() : SV_Target0
{
    return Color;
}
]])
set(included "${WORK_DIR}/color.slangh")
set(header "${WORK_DIR}/build/shaders/fillWgsl.h")

function(build)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${WORK_DIR}/build" OUTPUT_VARIABLE log ERROR_VARIABLE log RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "The shader does not build:\n${log}")
    endif()
endfunction()

file(WRITE "${included}" "static const float4 Color = float4(1.0, 0.0, 0.0, 1.0);\n")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${WORK_DIR}" -B "${WORK_DIR}/build" -G "${GENERATOR}" "-DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}"
            "-DCMAKE_MODULE_PATH=${MODULE_DIR}" "-DSLANGC_EXECUTABLE=${SLANGC_EXECUTABLE}"
    OUTPUT_QUIET
    COMMAND_ERROR_IS_FATAL ANY
)
build()
file(SHA256 "${header}" before)

# File times can be coarse. Repeat the edit until it is newer than the header.
while("${header}" IS_NEWER_THAN "${included}")
    file(WRITE "${included}" "static const float4 Color = float4(0.0, 1.0, 0.0, 1.0);\n")
endwhile()

build()
file(SHA256 "${header}" after)

if(before STREQUAL after)
    message(FATAL_ERROR "The build did not compile the shader again after an edit to the file that it includes")
endif()
