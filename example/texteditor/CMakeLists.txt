project(texteditor)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    Benchmark.cpp
    Document.cpp
    EditorFile.cpp
    EditorSession.cpp
    Grapheme.cpp
    Input.cpp
    View.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl
    SDL3::SDL3
    utf8proc::utf8proc
)

if(EMSCRIPTEN)
    set(editor_shell "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
    target_link_options(${PROJECT_NAME} PRIVATE --shell-file "${editor_shell}")
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${editor_shell}")
else()
    target_sources(${PROJECT_NAME} PRIVATE
        ../common/FileDialog.cpp
    )
endif()
