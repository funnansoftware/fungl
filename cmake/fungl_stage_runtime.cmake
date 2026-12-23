# Call once per output directory, with all executables that share it.
function(fungl_stage_runtime first)
    if(NOT WIN32 OR NOT BUILD_SHARED_LIBS)
        return()
    endif()

    # Let CMake resolve the link graph, including interface targets and
    # configuration-specific links. Core-only consumers leave scene unbuilt.
    set(files)
    foreach(target IN LISTS ARGV)
        list(APPEND files "$<TARGET_RUNTIME_DLLS:${target}>")
    endforeach()

    # Stage the DLLs before vcpkg scans each executable's dependencies.
    # A DLL-only rebuild need not relink the executables.
    add_custom_target(${first}-runtime
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${first}>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<REMOVE_DUPLICATES:${files}>" "$<TARGET_FILE_DIR:${first}>"
        DEPENDS ${files}
        COMMAND_EXPAND_LISTS
        VERBATIM
    )
    foreach(target IN LISTS ARGV)
        add_dependencies(${target} ${first}-runtime)
    endforeach()
endfunction()
