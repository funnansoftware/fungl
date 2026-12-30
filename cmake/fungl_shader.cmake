function(fungl_shader name format)
    cmake_parse_arguments(PARSE_ARGV 2 shader "" "TARGET;SOURCE" "")
    if(NOT shader_TARGET)
        set(shader_TARGET fungl)
    endif()
    if(NOT shader_SOURCE)
        set(shader_SOURCE Triangle.slang)
    endif()
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/${shader_SOURCE}")
    set(header "${CMAKE_CURRENT_BINARY_DIR}/shaders/${name}.h")
    add_custom_command(
        OUTPUT "${header}"
        COMMAND "${SLANGC_EXECUTABLE}" "${source}" -target ${format} ${shader_UNPARSED_ARGUMENTS}
                -source-embed-style u8 -source-embed-name ${name} -depfile "${header}.d" -o "${header}"
        DEPENDS "${source}" "${SLANGC_EXECUTABLE}"
        DEPFILE "${header}.d"
        VERBATIM
    )
    target_sources(${shader_TARGET} PRIVATE "${header}")
endfunction()
