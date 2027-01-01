project(pixelpainter)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    ../common/FileDialog.cpp
    Artwork.cpp
    Layout.cpp
    Painter.cpp
    PngDialog.cpp
    Toolbar.cpp
    ToolbarInput.cpp
    View.cpp
    exportPng.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    SDL3::SDL3
    fungl::scene
    fungl::ui
    example_accessibility
)

if(EMSCRIPTEN)
    set(example_title "Pixel Painter")
    set(canvas_label "Pixel Painter artwork and preview")
    set(painter_shell "${CMAKE_CURRENT_BINARY_DIR}/shell.html")
    configure_file(../accessibility/shell.html.in "${painter_shell}" @ONLY)
    target_link_options(${PROJECT_NAME} PRIVATE --shell-file "${painter_shell}")
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${painter_shell}")
endif()
