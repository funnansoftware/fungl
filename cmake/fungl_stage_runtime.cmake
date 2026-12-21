# Call once per output directory, with all executables that share it.
function(fungl_stage_runtime first)
    if(NOT WIN32 OR NOT BUILD_SHARED_LIBS)
        return()
    endif()

    # Stage the local DLL before vcpkg scans each executable's dependencies.
    # A DLL-only rebuild need not relink the executables.
    add_custom_target(${first}-runtime
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${first}>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<TARGET_FILE:fungl>" "$<TARGET_FILE_DIR:${first}>"
        DEPENDS fungl
        VERBATIM
    )
    foreach(target IN LISTS ARGV)
        add_dependencies(${target} ${first}-runtime)
    endforeach()
endfunction()
