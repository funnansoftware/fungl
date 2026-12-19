project(fungl)


add_library(${PROJECT_NAME})

if(WIN32)
    set(FUNGL_WINDOW_IMPL
        impl/WindowWin32.ixx
    )
elseif(UNIX)
    find_package(X11 REQUIRED)
    target_link_libraries(${PROJECT_NAME} PUBLIC X11::X11)

    set(FUNGL_WINDOW_IMPL
        impl/WindowX11.ixx
    )
endif()

target_sources(${PROJECT_NAME} PUBLIC
    FILE_SET cxx_modules TYPE CXX_MODULES FILES
        impl/WindowImpl.ixx
        ${FUNGL_WINDOW_IMPL}

        CreateWindow.ixx
        Events.ixx
        Module.ixx
        Overloaded.ixx
        Window.ixx
)

find_package(SDL3 3.4 CONFIG REQUIRED)

target_link_libraries(${PROJECT_NAME} PRIVATE
    SDL3::SDL3
)
