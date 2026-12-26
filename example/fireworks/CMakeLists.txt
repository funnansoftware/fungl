project(fireworks)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    Fireworks.cpp
    Spark.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl
)
