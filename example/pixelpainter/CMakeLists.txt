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
)
