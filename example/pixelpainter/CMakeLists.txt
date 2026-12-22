add_executable(pixelpainter
    main.cpp
    Artwork.cpp
    Layout.cpp
    Painter.cpp
    View.cpp
    exportPng.cpp
)
target_link_libraries(pixelpainter PRIVATE fungl)
