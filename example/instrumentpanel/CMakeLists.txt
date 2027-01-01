project(instrumentpanel)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    Dashboard.cpp
    Drawing.cpp
    FlightDisplay.cpp
    InstrumentPanel.cpp
    LayoutSettings.cpp
    LayoutStorage.cpp
    LinearLayout.cpp
    PanelButton.cpp
    PanelInput.cpp
    PanelLayout.cpp
    PortalDrag.cpp
    Radar.cpp
    Track.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl::scene
    fungl::ui
)

if(EMSCRIPTEN)
    set(panel_shell "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
    target_link_options(${PROJECT_NAME} PRIVATE --shell-file "${panel_shell}")
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${panel_shell}")
else()
    target_link_libraries(${PROJECT_NAME} PRIVATE SDL3::SDL3)
endif()
