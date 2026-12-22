add_executable(fallingsand
    main.cpp
    Brush.cpp
    Sand.cpp
    ../common/PixelLabel.cpp
)
target_link_libraries(fallingsand PRIVATE fungl)
