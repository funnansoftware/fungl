project(sceneeditor)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    Artwork.cpp
    SceneEditor.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl::scene
)
