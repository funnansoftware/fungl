# Emscripten needs a WebGPU-capable host instead of CTest's default Node emulator.
if(CMAKE_HOST_APPLE)
    # The macOS CLI can return before the extension tests finish. Launch
    # the app directly and match the 640 x 400 pixel checks on Retina displays.
    find_program(FUNGL_VSCODE_EXECUTABLE NAMES Code
        PATHS "/Applications/Visual Studio Code.app/Contents/MacOS"
              "$ENV{HOME}/Applications/Visual Studio Code.app/Contents/MacOS"
        NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    set(webgpu_display_scale --force-device-scale-factor=1)
endif()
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
    --new-window --skip-welcome --skip-release-notes --disable-extensions ${webgpu_display_scale}
    "--user-data-dir=${CMAKE_CURRENT_BINARY_DIR}/profile"
    "--extensions-dir=${CMAKE_CURRENT_BINARY_DIR}/extensions"
    "--extensionDevelopmentPath=${CMAKE_CURRENT_BINARY_DIR}"
    "--extensionTestsPath=${CMAKE_CURRENT_BINARY_DIR}/run.js"
)
set_tests_properties(GPU_Triangle.WebGPU PROPERTIES TIMEOUT 60)
