cmake_minimum_required(VERSION 3.31)

set(args "${TEST_BINARY}" "-instr-profile=${COVERAGE_DIR}/fungl.profdata" -sources "${SOURCES}")
execute_process(COMMAND "${LLVM_COV}" report ${args} COMMAND_ERROR_IS_FATAL ANY)
execute_process(
    COMMAND "${LLVM_COV}" show -format=html "-output-dir=${COVERAGE_DIR}/html" ${args}
    COMMAND_ERROR_IS_FATAL ANY
)
execute_process(
    COMMAND "${LLVM_COV}" export -format=lcov ${args}
    OUTPUT_FILE "${COVERAGE_DIR}/coverage.lcov"
    COMMAND_ERROR_IS_FATAL ANY
)
