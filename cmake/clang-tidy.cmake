find_program(CLANG_TIDY_EXECUTABLE NAMES "clang-tidy-${compiler_major}" clang-tidy
    NAMES_PER_DIR HINTS "${compiler_dir}")
find_program(RUN_CLANG_TIDY_EXECUTABLE NAMES "run-clang-tidy-${compiler_major}" run-clang-tidy
    NAMES_PER_DIR HINTS "${compiler_dir}")

if(NOT CLANG_TIDY_EXECUTABLE OR NOT RUN_CLANG_TIDY_EXECUTABLE)
    message(STATUS "Install clang-tidy and run-clang-tidy alongside Clang to enable analysis.")
    return()
endif()

# Build the module maps, imported modules and generated shader headers first.
set(tidy_dependencies fungl)

if(TARGET fungl-tests)
    list(APPEND tidy_dependencies fungl-tests)
endif()

add_custom_target(clang-tidy
    COMMAND "${RUN_CLANG_TIDY_EXECUTABLE}" "-clang-tidy-binary=${CLANG_TIDY_EXECUTABLE}"
        -p "${PROJECT_BINARY_DIR}" -quiet -use-color=false -j 4
        "-source-filter=^.*/(src|test)/.*[.](cpp|ixx)$"
        "-exclude-header-filter=.*/(build|vcpkg_installed)/.*"
    DEPENDS ${tidy_dependencies}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
)

find_package(Git QUIET)
find_program(CLANG_TIDY_DIFF_EXECUTABLE
    NAMES "clang-tidy-diff-${compiler_major}.py" clang-tidy-diff.py clang-tidy-diff
    NAMES_PER_DIR HINTS "${compiler_dir}" "${compiler_dir}/../share/clang")

if(Git_FOUND AND CLANG_TIDY_DIFF_EXECUTABLE)
    set(FUNGL_CLANG_TIDY_BASE origin/main CACHE STRING "Git revision for clang-tidy-diff")
    add_custom_target(clang-tidy-diff
        COMMAND "${CMAKE_COMMAND}"
            "-DGIT=${GIT_EXECUTABLE}"
            "-DBASE=${FUNGL_CLANG_TIDY_BASE}"
            "-DTIDY=${CLANG_TIDY_EXECUTABLE}"
            "-DTIDY_DIFF=${CLANG_TIDY_DIFF_EXECUTABLE}"
            "-DBUILD_DIR=${PROJECT_BINARY_DIR}"
            -P "${CMAKE_CURRENT_LIST_DIR}/run-clang-tidy-diff.cmake"
        DEPENDS ${tidy_dependencies}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        USES_TERMINAL
        VERBATIM
    )
endif()
