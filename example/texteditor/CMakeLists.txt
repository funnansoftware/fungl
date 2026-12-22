add_executable(texteditor main.cpp Benchmark.cpp Document.cpp Input.cpp View.cpp)
target_link_libraries(texteditor PRIVATE fungl SDL3::SDL3)

if(EMSCRIPTEN)
    set(editor_shell "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
    target_link_options(texteditor PRIVATE --shell-file "${editor_shell}")
    set_property(TARGET texteditor APPEND PROPERTY LINK_DEPENDS "${editor_shell}")
endif()
