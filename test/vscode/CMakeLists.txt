# Emscripten needs a WebGPU-capable host instead of CTest's default Node emulator.
find_program(FUNGL_VSCODE_EXECUTABLE NAMES Code.exe code
    PATH_SUFFIXES .. NO_CMAKE_FIND_ROOT_PATH)
if(NOT FUNGL_VSCODE_EXECUTABLE)
    # Allow unit-only hosts to configure. CTest will look for Code when running the GPU test.
    set(FUNGL_VSCODE_EXECUTABLE code)
endif()

set_target_properties(fungl-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/media")
target_link_options(fungl-tests PRIVATE
    -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1048576 -sDYNAMIC_EXECUTION=0
    -sENVIRONMENT=web -sEXIT_RUNTIME=1
)
foreach(file IN ITEMS package.json run.js media/boot.js)
    configure_file("${file}" "${file}" COPYONLY)
endforeach()

add_test(NAME GPU_Triangle.WebGPU COMMAND "${FUNGL_VSCODE_EXECUTABLE}"
    --new-window --skip-welcome --skip-release-notes --disable-extensions
    "--user-data-dir=${CMAKE_CURRENT_BINARY_DIR}/profile"
    "--extensions-dir=${CMAKE_CURRENT_BINARY_DIR}/extensions"
    "--extensionDevelopmentPath=${CMAKE_CURRENT_BINARY_DIR}"
    "--extensionTestsPath=${CMAKE_CURRENT_BINARY_DIR}/run.js"
)
set_tests_properties(GPU_Triangle.WebGPU PROPERTIES TIMEOUT 60)
