project(meteorcourier)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    Artwork.cpp
    Controls.cpp
    Effects.cpp
    Game.cpp
    Ship.cpp
    Simulation.cpp
    View.cpp
    sky.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl::assets
    fungl::audio
    fungl::scene
)

if(EMSCRIPTEN)
    set(courier_shell "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
    target_link_options(${PROJECT_NAME} PRIVATE --shell-file "${courier_shell}")
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${courier_shell}")
endif()
