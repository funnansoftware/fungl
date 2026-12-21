cmake_minimum_required(VERSION 3.31)

# Resolve the base first so a missing revision cannot look like an empty diff.
execute_process(
    COMMAND "${GIT}" rev-parse --verify --end-of-options "${BASE}^{commit}"
    OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

# Use the same enabled source directories as the full clang-tidy target.
string(REPLACE "|" ";" directories "${SOURCE_PATTERN}")

if(TIDY_DIFF)
    message(STATUS "Checking changed lines against ${BASE} (${commit})")
    execute_process(
        COMMAND "${GIT}" diff --no-color --no-ext-diff --no-textconv --unified=0 --inter-hunk-context=0
            --src-prefix=a/ --dst-prefix=b/ "${commit}" -- ${directories}
        COMMAND "${TIDY_DIFF}" "-clang-tidy-binary=${TIDY}" -path "${BUILD_DIR}" -p1 -j 4 -quiet
            "-regex=(${SOURCE_PATTERN})/.*[.](cpp|ixx|h|hpp)"
        COMMAND_ERROR_IS_FATAL ANY
    )
else()
    message(STATUS "Checking whole files changed against ${BASE} (${commit})")
    # Treat renames as additions and skip deleted paths. Pass headers directly
    # to clang-tidy because they have no entries in the compilation database.
    set(patterns)
    foreach(directory IN LISTS directories)
        list(APPEND patterns "${directory}/*.cpp" "${directory}/*.ixx" "${directory}/*.h" "${directory}/*.hpp")
    endforeach()

    execute_process(
        COMMAND "${GIT}" diff --no-ext-diff --no-textconv --no-renames --name-only -z
            --diff-filter=AMT "${commit}" -- ${patterns}
        COMMAND "${XARGS}" -0 -r -n 1 -P 4 "${TIDY}" -p "${BUILD_DIR}" -quiet -use-color=false
        COMMAND_ERROR_IS_FATAL ANY
    )
endif()
