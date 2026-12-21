add_executable(meteorcourier main.cpp)
target_link_libraries(meteorcourier PRIVATE fungl)

if(EMSCRIPTEN)
    set(courier_shell "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
    target_link_options(meteorcourier PRIVATE --shell-file "${courier_shell}")
    set_property(TARGET meteorcourier APPEND PROPERTY LINK_DEPENDS "${courier_shell}")
endif()
