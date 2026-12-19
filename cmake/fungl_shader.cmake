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
