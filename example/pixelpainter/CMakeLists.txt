project(pixelpainter)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    Artwork.cpp
    Layout.cpp
    Painter.cpp
    Toolbar.cpp
    ToolbarInput.cpp
    View.cpp
    exportPng.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl::scene
    fungl::ui
)
