find_program(CLANG_TIDY_EXECUTABLE NAMES "clang-tidy-${compiler_major}" clang-tidy
    NAMES_PER_DIR HINTS "${compiler_dir}")
find_program(RUN_CLANG_TIDY_EXECUTABLE NAMES "run-clang-tidy-${compiler_major}" run-clang-tidy
    NAMES_PER_DIR HINTS "${compiler_dir}")

if(NOT CLANG_TIDY_EXECUTABLE OR NOT RUN_CLANG_TIDY_EXECUTABLE)
    message(STATUS "Install clang-tidy and run-clang-tidy alongside Clang to enable analysis.")
    return()
endif()

# Build the module maps, imported modules and generated shader headers first.
set(tidy_dependencies fungl fungl_assets fungl_audio fungl_scene fungl_ui fungl_vector)
set(tidy_directories src)

if(TARGET fungl-tests)
    list(APPEND tidy_dependencies fungl-tests)
    list(APPEND tidy_directories test)
endif()

if(TARGET fungl-allocation-tests)
    list(APPEND tidy_dependencies fungl-allocation-tests)
endif()

if(TARGET fungl-scene-benchmark)
    list(APPEND tidy_dependencies fungl-scene-benchmark fungl-aa-benchmark fungl-path-benchmark)
endif()

if(TARGET examples)
    list(APPEND tidy_dependencies examples)
    list(APPEND tidy_directories example)
endif()

list(JOIN tidy_directories "|" tidy_pattern)
# Match the source tree literally so generated files like build/<preset>/test/TestFont.cpp stay out.
string(REGEX REPLACE "([][+.*()^$?|{}])" [[\\\1]] tidy_root "${PROJECT_SOURCE_DIR}")

add_custom_target(clang-tidy
    COMMAND "${RUN_CLANG_TIDY_EXECUTABLE}" "-clang-tidy-binary=${CLANG_TIDY_EXECUTABLE}"
        -p "${PROJECT_BINARY_DIR}" -quiet -use-color=false -j 4
        "-source-filter=^${tidy_root}/(${tidy_pattern})/.*[.](cpp|ixx)$"
    DEPENDS ${tidy_dependencies}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
)

find_package(Git QUIET)

if(NOT Git_FOUND)
    return()
endif()

set(FUNGL_CLANG_TIDY_BASE origin/main CACHE STRING "Git base for clang-tidy-changed and clang-tidy-diff")
set(tidy_git_command "${CMAKE_COMMAND}"
    "-DGIT=${GIT_EXECUTABLE}"
    "-DBASE=${FUNGL_CLANG_TIDY_BASE}"
    "-DSOURCE_PATTERN=${tidy_pattern}"
    "-DTIDY=${CLANG_TIDY_EXECUTABLE}"
    "-DBUILD_DIR=${PROJECT_BINARY_DIR}")

find_program(XARGS_EXECUTABLE NAMES xargs)

if(XARGS_EXECUTABLE)
    add_custom_target(clang-tidy-changed
        COMMAND ${tidy_git_command} "-DXARGS=${XARGS_EXECUTABLE}"
            -P "${CMAKE_CURRENT_LIST_DIR}/run-clang-tidy-git.cmake"
        DEPENDS ${tidy_dependencies}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        USES_TERMINAL
        VERBATIM
    )
endif()

find_program(CLANG_TIDY_DIFF_EXECUTABLE
    NAMES "clang-tidy-diff-${compiler_major}.py" clang-tidy-diff.py clang-tidy-diff
    NAMES_PER_DIR HINTS "${compiler_dir}" "${compiler_dir}/../share/clang")

if(CLANG_TIDY_DIFF_EXECUTABLE)
    add_custom_target(clang-tidy-diff
        COMMAND ${tidy_git_command} "-DTIDY_DIFF=${CLANG_TIDY_DIFF_EXECUTABLE}"
            -P "${CMAKE_CURRENT_LIST_DIR}/run-clang-tidy-git.cmake"
        DEPENDS ${tidy_dependencies}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        USES_TERMINAL
        VERBATIM
    )
endif()
