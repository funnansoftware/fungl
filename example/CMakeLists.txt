set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")

if(EMSCRIPTEN)
    set(CMAKE_EXECUTABLE_SUFFIX ".html")
    add_link_options(-sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1)
endif()

add_custom_target(examples)

# Keep build directories separate from the same-named executables on Unix.
foreach(example IN ITEMS bouncingball fireworks pixelpainter meteorcourier)
    add_subdirectory(${example} targets/${example})
    add_dependencies(examples ${example})
endforeach()
