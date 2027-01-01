if(NOT BUILD_ENABLE_TESTS)
    message(FATAL_ERROR "LLVM coverage requires BUILD_ENABLE_TESTS=ON.")
endif()

find_program(LLVM_PROFDATA_EXECUTABLE NAMES "llvm-profdata-${compiler_major}" llvm-profdata
    NAMES_PER_DIR HINTS "${compiler_dir}" REQUIRED)
find_program(LLVM_COV_EXECUTABLE NAMES "llvm-cov-${compiler_major}" llvm-cov
    NAMES_PER_DIR HINTS "${compiler_dir}" REQUIRED)

# The tests instantiate inline and template code from the module interfaces.
foreach(target IN ITEMS fungl fungl_assets fungl_audio fungl_scene fungl_ui fungl_vector fungl-tests)
    target_compile_options(${target} PRIVATE -fprofile-instr-generate -fcoverage-mapping)
endforeach()

target_link_options(fungl-tests PRIVATE -fprofile-instr-generate)

if(TARGET fungl-scene-benchmark)
    target_link_options(fungl-scene-benchmark PRIVATE -fprofile-instr-generate)
endif()

set(coverage_dependencies fungl-tests)
foreach(target IN ITEMS fungl-allocation-tests fungl-metal-allocation-tests)
    if(TARGET ${target})
        target_link_options(${target} PRIVATE -fprofile-instr-generate)
        list(APPEND coverage_dependencies ${target})
    endif()
endforeach()

set(coverage_dir "${PROJECT_BINARY_DIR}/coverage")
add_custom_target(llvm-coverage
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${coverage_dir}/raw" "${coverage_dir}/html"
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${coverage_dir}/fungl.profdata" "${coverage_dir}/coverage.lcov"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${coverage_dir}/raw"
    COMMAND "${CMAKE_COMMAND}" -E env "LLVM_PROFILE_FILE=${coverage_dir}/raw/%p.profraw"
        "${CMAKE_CTEST_COMMAND}" --output-on-failure --no-tests=error
    COMMAND "${LLVM_PROFDATA_EXECUTABLE}" merge -sparse "${coverage_dir}/raw" -o "${coverage_dir}/fungl.profdata"
    COMMAND "${CMAKE_COMMAND}"
        "-DLLVM_COV=${LLVM_COV_EXECUTABLE}"
        "-DTEST_BINARY=$<TARGET_FILE:fungl-tests>"
        "-DSOURCES=${PROJECT_SOURCE_DIR}/src"
        "-DCOVERAGE_DIR=${coverage_dir}"
        -P "${CMAKE_CURRENT_LIST_DIR}/report-coverage.cmake"
    DEPENDS ${coverage_dependencies}
    WORKING_DIRECTORY "${PROJECT_BINARY_DIR}"
    USES_TERMINAL
    VERBATIM
)
