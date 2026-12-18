project(fungl)

add_library(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PUBLIC
    FILE_SET cxx_modules TYPE CXX_MODULES FILES
        Events.ixx
        Module.ixx
        Overloaded.ixx
        Window.ixx
)

target_link_libraries(${PROJECT_NAME} PUBLIC
)