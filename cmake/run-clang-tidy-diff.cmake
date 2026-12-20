cmake_minimum_required(VERSION 3.31)

# Resolve the base first so a missing revision cannot look like an empty diff.
execute_process(
    COMMAND "${GIT}" rev-parse --verify --end-of-options "${BASE}^{commit}"
    OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

message(STATUS "Checking changed lines against ${BASE} (${commit})")
execute_process(
    COMMAND "${GIT}" diff --no-color --no-ext-diff --no-textconv --unified=0 --inter-hunk-context=0
        --src-prefix=a/ --dst-prefix=b/ "${commit}" -- src test
    COMMAND "${TIDY_DIFF}" "-clang-tidy-binary=${TIDY}" -path "${BUILD_DIR}" -p1 -j 4 -quiet
        "-regex=(src|test)/.*[.](cpp|ixx|h|hpp)"
    COMMAND_ERROR_IS_FATAL ANY
)
