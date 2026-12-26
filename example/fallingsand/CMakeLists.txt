project(fallingsand)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    Brush.cpp
    Sand.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl
)
