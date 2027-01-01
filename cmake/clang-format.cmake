find_program(CLANG_FORMAT_EXECUTABLE NAMES clang-format-22 clang-format
    NAMES_PER_DIR HINTS "${compiler_dir}")

if(NOT CLANG_FORMAT_EXECUTABLE)
    message(STATUS "Install clang-format to enable the formatting targets.")
    return()
endif()

set(format_sources)

foreach(directory IN ITEMS src test example)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS RELATIVE "${PROJECT_SOURCE_DIR}"
        "${directory}/*.cpp" "${directory}/*.ixx" "${directory}/*.h" "${directory}/*.hpp" "${directory}/*.mm")
    list(APPEND format_sources ${sources})
endforeach()

add_custom_target(clang-format-check
    COMMAND "${CLANG_FORMAT_EXECUTABLE}" --dry-run --Werror ${format_sources}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    VERBATIM
)

add_custom_target(clang-format
    COMMAND "${CLANG_FORMAT_EXECUTABLE}" -i ${format_sources}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    VERBATIM
)
