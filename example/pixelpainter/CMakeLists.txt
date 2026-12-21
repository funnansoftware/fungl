add_executable(pixelpainter
    main.cpp
    Artwork.cpp
    Layout.cpp
    Painter.cpp
    draw.cpp
    exportPng.cpp
    ../common/PixelLabel.cpp
)
target_link_libraries(pixelpainter PRIVATE fungl)
