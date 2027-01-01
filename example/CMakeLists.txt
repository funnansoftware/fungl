set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")

if(EMSCRIPTEN)
    set(CMAKE_EXECUTABLE_SUFFIX ".html")
    add_link_options(-sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1)
endif()

add_custom_target(examples)
add_subdirectory(accessibility)

# Keep build directories separate from the same-named executables on Unix.
set(example_targets
    bouncingball
    fireworks
    fallingsand
    pixelpainter
    instrumentpanel
    meteorcourier
    pushtotalk
    sceneeditor
    texteditor
    experiment
)

foreach(example IN LISTS example_targets)
    add_subdirectory(${example} targets/${example})
    add_dependencies(examples ${example})
endforeach()
fungl_stage_runtime(${example_targets})
